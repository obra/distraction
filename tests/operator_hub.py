"""Create and approve one invitation on the disposable loopback Hub."""

import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import time

from websockets.sync.client import connect


def call(method, **params):
    ws.send(json.dumps(dict(id=1, method=method, params=params)))
    while True:
        reply = json.loads(ws.recv(timeout=15))
        if reply.get("id") == 1:
            if "error" in reply:
                raise RuntimeError(method, reply["error"]["code"])
            return reply["result"]


def start(prompt, mutation, title):
    response = call("thread/start", cwd=str(Path.cwd()), source="local", modelProvider="fake",
                    model="fake-test-model", input=[dict(type="text", text=prompt)],
                    nonInteractive=True, clientMutationId=mutation)
    session = response["thread"]["evener"]
    wait_for_reply(session["ref"], prompt)
    call("evener/thread/name/set", ref=session["ref"], name=title)
    return session


def wait_for_reply(ref, prompt):
    deadline = time.monotonic() + 20
    while time.monotonic() < deadline:
        response = call("thread/read", ref=ref, includeTurns=True, turnWindow={"latest": 1}, itemTypes=["messages"])
        thread = response["thread"]
        items = [item for turn in thread.get("turns", []) for item in turn.get("items", [])]
        if (thread["status"]["type"] == "idle" and items and items[-1]["type"] == "agentMessage" and
                any(item.get("text") == prompt for item in items)):
            return
        time.sleep(0.15)
    raise TimeoutError("Fake provider did not complete the requested turn")


def approve(secret, comparison):
    pending = call("evener/devicePairing/read", invitation=secret)
    assert len(pending["claims"]) == 1 and pending["claims"][0]["comparison"] == comparison
    call("evener/devicePairing/approve", invitation=secret, publicKey=pending["claims"][0]["publicKey"])


port, client = sys.argv[1:]
token = (Path.home() / ".local/state/evener/auth-token").read_text().strip()
with connect(f"ws://127.0.0.1:{port}/rpc", additional_headers={"Authorization": "Bearer " + token},
             proxy=None) as ws:
    call("initialize", protocolVersion="evener-appwire-v7", clientInfo=dict(name="operator", version="0.1.0"),
         capabilities=dict(experimentalApi=False))
    ws.send('{"method":"initialized","params":{}}')
    settings = call("evener/settings/overview")["hub"]["speech"]
    assert not settings["available"] and not settings["provider"] and not settings["model"]
    selected = call("evener/settings/speech/set", expectedRevision=settings["revision"],
                    provider="fake", model="whisper-large-v3")
    assert selected["available"] and selected["wireModel"] == "whisper-large-v3"
    if Path(client).name == "desk-test":
        for index in range(7):
            start(f"Check page {index}", f"fixture-page-{index}", f"Proof {index}")
    session = start("Small screen test", "metalio-fixture", "Check small screen layout")
    if Path(client).name == "simulator":
        prompt = "Plan the first field test for the e-ink reader.\n\n" + "\n\n".join([
            "Start at home on a known network. Check that the clock is set, then compare every line of the pairing code.",
            "Open the live list. Pick a conversation with a long reply and read it to the end. Turn back a page and check that the first paragraph is still there.",
            "Move to a phone hotspot. While the reader reconnects, the last page should stay readable. Check whether it keeps its place.",
            "Try this again with the Hub on a different network. Record the time it takes to open the same session through a relay.",
            "Put the reader to sleep. Confirm that no conversation text or setup code remains visible. Wake it again and check the saved Hub.",
            "What would you measure first, and which failures would keep you from using it every day?",
        ])
        prompt += "\n\n## Acceptance checks\n- Preserve position\n- Show new replies\n\n```sh\nmake simulator-check\n```"
        start(prompt, "metalio-long", "Plan the field test")
        import desktop
        desktop.launch(client, port, token, call, approve)
        sys.exit(0)
    else:
        for index in range(1, 10):
            prompt = f"Read history {index}"
            call("turn/start", ref=session["ref"], expectedInstanceId=session["instanceId"],
                 clientMutationId=f"fixture-turn-{index}", input=[dict(type="text", text=prompt)])
            wait_for_reply(session["ref"], prompt)
    # A long tailnet address makes the Hub split the invitation across two sound frames.
    host = b"100.100.100.101"
    invitation = call("evener/devicePairing/create", origin=f"http://{host.decode()}:9180", tailnet=True)
    secret = invitation["invitation"]
    qr = b"EVI1" + struct.pack(">BHBB", 1, 9180, len(host), 4) + bytes.fromhex(secret) + host + b"/rpc"
    sound = subprocess.check_output(["node", Path(__file__).with_name("chirp.mjs"), os.environ["EVENER_ROOT"]],
                                    input=json.dumps(invitation).encode())
    with subprocess.Popen([client, port], text=True, stdin=subprocess.PIPE, stdout=subprocess.PIPE) as process:
        process.stdin.buffer.write(b"EVENER-INVITE1:" + qr.hex().encode() + b"\n" + sound)
        process.stdin.close()
        comparison = process.stdout.readline().strip()
        if comparison:
            approve(secret, comparison)
            for line in process.stdout:
                print(line.strip())
        if process.wait():
            raise RuntimeError("The client exited unsuccessfully")
