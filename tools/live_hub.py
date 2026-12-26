"""Listen for a real sound invitation from Evener running on this Mac."""
from ipaddress import IPv4Address, IPv4Network
import json
import os
from pathlib import Path
import secrets
import socket
import subprocess
import tempfile
import threading
from urllib.parse import urlsplit


def settings(host, loopback):
    endpoint = urlsplit(loopback)
    if IPv4Address(host) not in IPv4Network("100.64.0.0/10"):
        raise ValueError("Start Tailscale on this Mac before opening the live simulator.")
    if (endpoint.scheme != "http" or endpoint.hostname not in ("127.0.0.1", "::1", "localhost")
            or not endpoint.port):
        raise ValueError("Expected a local Evener Hub endpoint.")
    return host, endpoint.port


def run_reader(binary, host, port, voice_port, cloud, credential):
    env = os.environ.copy()
    env.pop("LUNAROUTE_API_KEY", None)
    with tempfile.TemporaryDirectory(prefix="metalio-live-") as work:
        config = f"{host} {port} {voice_port} {int(cloud)} {credential}\n"
        subprocess.run([binary, "--live"], input=config.encode(), env=env, cwd=work, check=True)


def main():
    from dictation import service
    if "METALIO_CHECK" in os.environ:
        raise SystemExit("Automated input is disabled for real sessions.")
    cloud = os.getenv("METALIO_ASR") == "lunaroute"
    key = os.environ.pop("LUNAROUTE_API_KEY", None) if cloud else None
    if cloud and not key:
        raise SystemExit("LunaRoute mode needs LUNAROUTE_API_KEY.")
    state = Path(os.environ.get("XDG_STATE_HOME") or Path.home() / ".local/state")
    endpoint = json.loads((state / "evener/hub-endpoint.json").read_text())
    ip = subprocess.check_output(["tailscale", "ip", "-4"], text=True).strip()
    host, port = settings(ip, endpoint["loopback_url"])
    with socket.create_connection(("127.0.0.1", port), timeout=3):
        pass
    binary = Path(__file__).resolve().parents[1] / "build-host/simulator"
    # The speech companion gets an independent per-run capability. Only the
    # reader learns the Hub credential, through the approved sound invitation.
    credential = secrets.token_hex(32)
    with service(credential, os.environ["MODEL"], key) as speech:
        threading.Thread(target=speech.serve_forever, daemon=True).start()
        try:
            print(f"Live Mac Hub. Pair using sound with http://{host}:{port} and Tailscale.", flush=True)
            run_reader(binary, host, port, speech.server_port, cloud, credential)
        finally:
            speech.shutdown()


if __name__ == "__main__":
    main()
