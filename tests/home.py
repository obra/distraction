"""Reconstruct both full-device digests from a private Home or trial install receipt, entirely offline."""
import argparse
from hashlib import sha256
from pathlib import Path

from trial import APP1, SECTOR, require, selector, verify_app, verify_baseline


def check(receipt, archive, stock, recovery, *, trial=False):
    def matches(name, content):
        require(sha256(content).hexdigest() == (receipt / name).read_text().strip(),
                f"Mismatch for {name}")

    original = stock.read_bytes()
    table = (archive / "partition-table.bin").read_bytes()
    verify_baseline(original, table)
    data = bytearray((receipt / "before.bin").read_bytes())
    matches("before.sha256", data)
    require(len(data) == len(original) and data[0x2000:0x8c00] == original[0x2000:0x8c00],
            "Unexpected bootloader or partition layout")
    require(data[0xe000:0xf000] == selector(1, 0xffffffff), "Unexpected first selector")
    cp = recovery.read_bytes()
    matches("crosspoint.sha256", cp)
    require(sha256(cp).hexdigest() == "c105e56361d730d61105beb8b57a8b327f4e79b0afad315c3f3debcb0eb8cf04",
            "Unexpected recovery build")
    boundary = (len(cp)+SECTOR-1)//SECTOR*SECTOR
    fallback = cp.ljust(boundary, b"\xff") + original[0x10000+boundary:APP1]
    require(data[0x10000:APP1] == fallback, "Recovery slot differs from the installed fork")
    app = (archive / "metalio_agent.bin").read_bytes()
    matches("staged.sha256", app)
    verify_app(app, archive / "metalio_agent.elf", cp, home=not trial)

    # A confirmed installation is deselected before app1 is replaced. For a
    # pending or aborted trial the existing selector already protects app0.
    second = data[0xf000:0x10000]
    if second == selector(2, 2):
        data[0xf000:0x10000] = selector(2, 4)
    else:
        require(second in (selector(2, 1), selector(2, 4)), "Unexpected second selector")
    extent = (len(app)+SECTOR-1)//SECTOR*SECTOR
    data[APP1:APP1+extent] = app.ljust(extent, b"\xff")
    matches("verified.sha256", data)
    data[0xf000:0x10000] = selector(2, 0)
    matches("armed.sha256", data)
    print("Both 16 MiB digests match. Only app1 and its selector changed.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("receipt", "archive", "stock", "recovery"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--trial", action="store_true", help="Require an unconfirmed one-boot image")
    check(**vars(parser.parse_args()))
