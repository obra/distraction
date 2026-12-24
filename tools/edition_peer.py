"""Resolve the selected Edition appliance at build time, without copying the peer list."""
import ipaddress
import json
import re
import subprocess
import sys


def selected(peers, name):
    matches = [p for p in peers if p["HostName"] == name]
    if len(matches) != 1:
        raise ValueError("Expected one Edition peer")
    return matches[0]


def relay(peers, name, mapping):
    code = selected(peers, name).get("Relay")
    regions = [r["RegionID"] for r in mapping["Regions"].values() if code and r["RegionCode"] == code]
    if len(regions) != 1 or not 0 < regions[0] <= 65535:
        raise ValueError("Edition peer has no known relay")
    return regions[0]


def address(peers, name):
    peer = selected(peers, name)
    host = peer["DNSName"].rstrip(".")
    if not re.fullmatch(r"[a-zA-Z0-9-]+\.[a-zA-Z0-9.-]+\.ts\.net", host):
        raise ValueError("Expected Tailscale Serve hostname")
    ips = [ip for ip in map(ipaddress.ip_address, peer["TailscaleIPs"])
           if ip in ipaddress.ip_network("100.64.0.0/10")]
    if len(ips) != 1:
        raise ValueError("Expected a Tailscale IPv4 address")
    return ips[0], host


if __name__ == "__main__":
    peers = json.loads(subprocess.check_output(["tailscale", "status", "--json"]))["Peer"]
    if sys.argv[2:] == ["--relay"]:
        mapping = json.loads(subprocess.check_output(["tailscale", "debug", "derp-map"]))
        print(relay(peers.values(), sys.argv[1], mapping))
    else:
        print(*address(peers.values(), sys.argv[1]), sep=";")
