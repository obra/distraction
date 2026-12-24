"""Decode the rendered setup screens independently of the firmware encoder."""

from pathlib import Path

from PIL import Image
import zxingcpp


for name in ("home", "shelf", "book-menu", "book-type", "edition-login", "edition-qr", "edition", "edition-feeds", "edition-article",
             "networks", "keyboard", "pairing", "online", "sound", "starting", "listening",
             "settings", "hubs", "forget-hub", "approval", "sessions", "projects", "project", "start", "folders", "models", "selected-model", "first-prompt", "conversation", "markdown", "reading", "recording", "draft", "correction"):
    path = Path("build-host") / f"{name}.pbm"
    frame = Image.open(path).convert("L")
    assert frame.size == (684, 1216)
    expected = ["https://login.tailscale.com/a/example"] if name == "pairing" else []
    if name == "edition-qr":
        expected = ["https://edition.example/device?code=PD7F-X3K9"]
    codes = [code.text for code in zxingcpp.read_barcodes(frame)]
    assert codes == expected, (name, codes)
    frame.save(path.with_suffix(".png"))
    print(f"{name} passed with {len(codes)} QR codes")
