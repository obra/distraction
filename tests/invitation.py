from pathlib import Path
from tempfile import TemporaryDirectory
import json
import subprocess
import sys

from PIL import Image
import zxingcpp

with TemporaryDirectory() as directory:
    root = Path(directory)
    png = root / "invitation.png"
    output = root / "evener.invite"
    invitation = json.loads(Path("tests/tailnet.json").read_text())["qr"]

    def extract(text):
        barcode = zxingcpp.create_barcode(text, zxingcpp.BarcodeFormat.QRCode)
        raw = zxingcpp.write_barcode_to_image(barcode, scale=6)
        Image.frombytes("L", (raw.shape[1], raw.shape[0]), bytes(raw)).save(png)
        result = subprocess.run([sys.executable, "tools/invitation.py", png, root], capture_output=True)
        assert text.encode() not in result.stdout + result.stderr
        return result.returncode

    assert extract("http://100.64.1.2:9180/auth/example") and not output.exists()
    assert extract(invitation) == 0 and output.read_text().strip() == invitation
    assert extract(invitation) != 0
    print("Invitation extraction and no-overwrite checks passed")
