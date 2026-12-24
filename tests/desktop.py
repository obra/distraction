"""Bridge the simulator to the local Hub and speech companion via test-only tsnet nodes."""
from contextlib import contextmanager
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import threading
from urllib.request import Request, urlopen

from PIL import Image
import zxingcpp

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from dictation import service


@contextmanager
def child(command, env):
    process = subprocess.Popen(command, env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
    try:
        yield process
    finally:
        process.stdin.close()
        try:
            process.wait(timeout=3)
        except subprocess.TimeoutExpired:
            process.terminate()
            process.wait()


def relay_message(relay):
    line = relay.stdout.readline()
    if not line.startswith(b"{"):
        raise RuntimeError("Local DERP failed", line, relay.stdout.read(2048))
    return json.loads(line)


def launch(binary, port, token, call, approve):
    root = Path(binary).parent
    check = bool(os.getenv("METALIO_CHECK"))
    cloud = os.environ.pop("LUNAROUTE_API_KEY", "") if not check and os.getenv("METALIO_ASR") == "lunaroute" else None
    if cloud == "":
        raise RuntimeError("LunaRoute mode needs LUNAROUTE_API_KEY")
    with service(token, os.environ["MODEL"], cloud) as speech:
        if check and os.getenv("METALIO_LATE_PARTIAL"):
            import time
            handler = speech.RequestHandlerClass
            respond = handler.do_POST

            def late_partial(self):
                if self.path == "/partial":
                    time.sleep(3)
                respond(self)

            handler.do_POST = late_partial
        threading.Thread(target=speech.serve_forever, daemon=True).start()
        env = dict(HOME=os.environ["HOME"], METALIO_HUB=port, METALIO_VOICE=str(speech.server_port))
        with child([root / "relay", "-test.run=^TestSimulator$"], env) as relay:
            login = relay_message(relay)
            origin = "http://" + login["host"] + ":9180"
            invitation = call("evener/devicePairing/create", origin=origin, tailnet=True)
            chirp = subprocess.check_output(["node", Path(__file__).with_name("chirp.mjs"), os.environ["EVENER_ROOT"]],
                                            input=json.dumps(invitation).encode())
            with child([binary], os.environ.copy()) as sim:
                sim.stdin.write((login["url"] + "\n").encode())
                sim.stdin.flush()
                action = sim.stdout.readline().strip()
                if action == b"approve":
                    # The renderer is the source of the approval URL. Never follow a
                    # code that differs from this run's loopback control challenge.
                    frame = sim.stdout.read(86 * 1216)
                    with Image.open(io.BytesIO(b"P4\n684 1216\n" + frame)) as screen:
                        urls = [code.text for code in zxingcpp.read_barcodes(screen.convert("L"))]
                    if urls != [login["url"]]:
                        raise RuntimeError("Could not verify the local enrollment QR")
                    with urlopen(Request(urls[0], data=b""), timeout=3) as response:
                        assert response.status == 200
                    route = relay_message(relay)
                    print("Reader enrolled and DERP route verified")
                    sim.stdin.write(f"{route['ip']} {route['hub']} {route['voice']} {int(bool(cloud))} {len(chirp)}\n".encode())
                    sim.stdin.write(chirp)
                    sim.stdin.flush()
                    comparison = sim.stdout.readline().decode().strip()
                    if comparison:
                        approve(invitation["invitation"], comparison)
                        for message in sim.stdout:
                            print(message.decode().strip())
                if sim.wait():
                    raise RuntimeError("Simulator failed")
        speech.shutdown()
