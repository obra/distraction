"""Serve final dictation for one paired Plus on this Hub's Tailscale address."""
import argparse
import ipaddress
import json
import os
from pathlib import Path
import subprocess
import tomllib
from urllib.parse import urlsplit

from dictation import service, speech_token


def tailnet(value):
    ip = ipaddress.IPv4Address(value)
    if ip not in ipaddress.IPv4Network("100.64.0.0/10"):
        raise ValueError("Expected a Tailscale address")
    return str(ip)


def companion(reader):
    state = Path(os.getenv("XDG_STATE_HOME") or Path.home()/".local/state") / "evener"
    endpoint = urlsplit(json.loads((state/"hub-endpoint.json").read_text())["loopback_url"])
    if endpoint.hostname not in ("localhost", "127.0.0.1", "::1") or not endpoint.port or endpoint.port == 65535:
        raise ValueError("Expected a local Hub endpoint with a companion port")
    host = tailnet(subprocess.check_output(["tailscale", "ip", "-4"], text=True, timeout=5).strip())
    reader = tailnet(reader)
    if host == reader:
        raise ValueError("Specify the reader's address")
    key = os.getenv("LUNAROUTE_API_KEY")
    if not key:
        config = Path(os.getenv("XDG_CONFIG_HOME") or Path.home()/".config") / "evener"
        with (config/"credentials.toml").open("rb") as credentials:
            key = tomllib.load(credentials)["providers"]["lunaroute"]["api_key"]
    token = speech_token((state/"auth-token").read_text().strip())
    return service(token, None, key, address=(host, endpoint.port + 1), reader=reader)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reader", type=tailnet, required=True)
    with companion(parser.parse_args().reader) as server:
        print("LunaRoute dictation ready on the Hub tailnet address.", flush=True)
        server.serve_forever()
