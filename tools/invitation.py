"""Copy the temporary invitation in a Hub QR screenshot to an existing card directory."""

import argparse
import ipaddress
from pathlib import Path
import re

from PIL import Image
import zxingcpp


def invitation(text):
    if not re.fullmatch(r"EVENER-INVITE1:[0-9a-f]{76,104}", text):
        return False
    try:
        data = bytes.fromhex(text.split(":")[1])
        address = ipaddress.IPv4Address(data[33:-4].decode("ascii"))
    except ValueError:
        return False
    return (data[:5] == b"EVI1\x01" and any(data[5:7]) and data[7] == len(data)-37 and
            data[8] == 4 and data[-4:] == b"/rpc" and address in ipaddress.ip_network("100.64.0.0/10"))


parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("screenshot", type=Path)
parser.add_argument("card", type=Path)
args = parser.parse_args()
with Image.open(args.screenshot) as image:
    codes = [code.text for code in zxingcpp.read_barcodes(image.convert("L")) if invitation(code.text)]
if len(codes) != 1:
    parser.error("Expected one temporary Tailscale invitation using HTTP and a numeric tailnet IPv4 address.")
try:
    with (args.card / "evener.invite").open("x", encoding="ascii") as stream:
        stream.write(codes[0] + "\n")
except FileExistsError:
    parser.error("An evener.invite file already exists. Move the old invitation before replacing it.")
print("Saved evener.invite. Keep the Hub invitation open for approval.")
