"""Open a read-only reader window with the Mac Hub and an independently approved Edition login."""
import argparse
import http.client
import json
import os
from pathlib import Path
import re
import subprocess
import time
import webbrowser

from edition_peer import address
from live_hub import settings

service = "Distraction Mac Simulator"
security = "/usr/bin/security"


def approval(host, start):
    code = start["user_code"]
    if not re.fullmatch(r"[A-Z2-9]{4}-[A-Z2-9]{4}", code):
        raise ValueError("Invalid Edition approval code.")
    return f"https://{host}/device?code={code}"


def request(ip, action, data):
    # Connect to the selected peer through Tailscale, ignoring HTTP proxies
    # and redirects. The browser approval uses its HTTPS Serve name.
    client = http.client.HTTPConnection(ip, 8080, timeout=12)
    try:
        client.request("POST", "/api/auth/device/"+action, json.dumps(data),
                       {"Content-Type": "application/json"})
        response = client.getresponse()
        return response.status, json.loads(response.read(16384))
    finally:
        client.close()


def login(ip, host):
    status, start = request(ip, "start", {"client_name": service})
    if status != 200:
        raise ValueError("Edition refused device login.")
    if not webbrowser.open(approval(host, start)):
        raise ValueError("Could not open Edition approval in the browser.")
    print("Waiting for Edition approval in your browser.", flush=True)
    deadline = time.monotonic() + start["expires_in"]
    delay = max(1, start["interval"])
    while time.monotonic() + delay < deadline:
        time.sleep(delay)
        status, data = request(ip, "token", {"device_code": start["device_code"]})
        if status == 200 and data.get("token_type") == "Bearer":
            return data["access_token"]
        if status == 400 and data.get("error") == "slow_down":
            delay += 5
        elif status != 400 or data.get("error") != "authorization_pending":
            raise ValueError("Edition login was not approved.")
    raise ValueError("Edition approval expired.")


def lookup(host):
    result = subprocess.run([security, "find-generic-password", "-s", service, "-a", host, "-w"],
                            capture_output=True)
    if result.returncode == 44:  # Keychain item not found.
        return None
    if result.returncode:
        raise ValueError("Could not access the simulator login in Keychain.")
    return result.stdout.decode().strip()


def credential(ip, host):
    token = lookup(host)
    if token is None:
        token = login(ip, host)
        # Send only hex data over a private pipe. No secret on the command
        # line, in the environment, or in the simulator's temporary card.
        if not re.fullmatch(r"[a-zA-Z0-9.-]+", host) or not re.fullmatch(r"[!-~]{1,511}", token):
            raise ValueError("Invalid Edition login.")
        command = f'add-generic-password -s "{service}" -a {host} -X {token.encode().hex()}\n'
        subprocess.run([security, "-i"], input=command.encode(), capture_output=True, check=True)
        if lookup(host) != token:
            raise ValueError("Could not verify the Edition login in Keychain.")
    return token


def configuration(mac, url, hub, peer, edition):
    _, port = settings(mac, url)
    settings(peer, url)
    if (mac == peer or hub == edition or
            not all(re.fullmatch(r"[!-~]{1,511}", value) for value in (hub, edition))):
        raise ValueError("Expected two distinct, valid simulator logins.")
    return f"{mac} {port} {hub} {peer} {edition}\n"


def launch(config, plus, check):
    program = "simulator" if plus else "a4-simulator"
    binary = Path(__file__).resolve().parents[1]/"build-host"/program
    # The Plus --live command runs the writable dictation client.
    mode = "--browse" if plus else "--live"
    if check:
        mode += "-check"
    return subprocess.run([binary, mode], input=config.encode()).returncode


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("node", help="Edition Tailscale machine name")
    parser.add_argument("--check", action="store_true", help="Verify live reads without opening a window")
    parser.add_argument("--plus", action="store_true", help="Use the Metalio Plus screen")
    args = parser.parse_args()
    if "METALIO_CHECK" in os.environ:
        raise SystemExit("Use --check to verify read-only access to real sessions.")
    # macOS strips DYLD settings on the way into the system Python.
    prefix = subprocess.check_output(["sdl2-config", "--prefix"], text=True).strip()
    os.environ["DYLD_FALLBACK_LIBRARY_PATH"] = str(Path(prefix)/"lib")
    status = json.loads(subprocess.check_output(["tailscale", "status", "--json"]))
    peer, host = address(status["Peer"].values(), args.node)
    mac = subprocess.check_output(["tailscale", "ip", "-4"], text=True).strip()
    state = Path(os.environ.get("XDG_STATE_HOME") or Path.home()/".local/state")/"evener"
    url = json.loads((state/"hub-endpoint.json").read_text())["loopback_url"]
    hub = (state/"auth-token").read_text().strip()
    config = configuration(mac, url, hub, str(peer), credential(str(peer), host))
    os.umask(0o077)
    return launch(config, args.plus, args.check)


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (KeyError, OSError, subprocess.CalledProcessError, ValueError, http.client.HTTPException) as exc:
        raise SystemExit(str(exc) if type(exc) is ValueError else "Cannot open the live simulator.")
