"""Select an already verified Evener trial once from the original CrossPoint."""
import argparse
import hashlib
from pathlib import Path
import re
import subprocess
import sys

import esptool
from esptool.targets.esp32s31 import ESP32S31ROM
from serial.tools.list_ports import comports

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tests"))
from trial import APP1, require, selector, verify_app, verify_baseline


def activate(read, verify, write, baseline, app):
    first = selector(1, 0xffffffff)
    returned = first + selector(2, 4)
    require(read() == returned, "Expected the original CrossPoint after a completed trial.")
    verify(0x2000, baseline[0x2000:0x8c00])
    verify(0x10000, baseline[0x10000:APP1])
    verify(APP1, app)
    require(read() == returned, "Boot records changed.")
    new = selector(2, 0)
    write(0xf000, new)
    require(read() == first + new, "Boot selection could not be verified.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("backup", type=Path)
    parser.add_argument("archive", type=Path)
    parser.add_argument("--boot-once", action="store_true", help="Reset and select Evener over USB")
    args = parser.parse_args()
    baseline = args.backup.read_bytes()
    app = (args.archive / "metalio_agent.bin").read_bytes()
    for path, data in [(args.backup, baseline), (args.archive / "metalio_agent.bin", app)]:
        manifest = path.with_name("SHA256SUMS").read_text().splitlines()
        require(f"{hashlib.sha256(data).hexdigest()}  {path.name}" in manifest, "Checksum mismatch")
    verify_baseline(baseline, (args.archive / "partition-table.bin").read_bytes())
    verify_app(app, args.archive / "metalio_agent.elf", baseline[0x10000:APP1])
    if not args.boot_once:
        print("Verified local images. No device access.")
        return

    security = args.backup.with_name("security.log").read_text()
    match = re.search(r"MAC:\s*([0-9a-fA-F:]+)", security)
    require(match is not None, "Missing Plus identity.")
    mac = bytes.fromhex(match[1].replace(":", ""))
    ports = [p.device for p in comports() if (p.vid, p.pid) == (0x303a, 0x1001)
             and (p.serial_number or "").lower().replace(":", "") == mac.hex()]
    require(len(ports) == 1, "Connect the awake Plus with a USB data cable.")
    result = subprocess.run(["lsof", ports[0]], stdout=subprocess.DEVNULL)
    require(result.returncode == 1, "Close the serial monitor before starting Evener.")
    rom = ESP32S31ROM(ports[0])
    rom.connect(mode="default-reset", attempts=4)
    require(bytes(rom.read_mac()) == mac and rom.get_chip_description() == "ESP32-S31NRV16 (revision v0.0)"
            and not rom.secure_download_mode and not rom.get_flash_encryption_enabled()
            and not rom.get_secure_boot_enabled(), "Unexpected Plus hardware or security state.")
    esp = esptool.run_stub(rom)
    esptool.attach_flash(esp)
    require(esp.IS_STUB and esp.flash_id(cache=False) & 0xffffff == 0x182085, "Unexpected flash.")
    esp.change_baud(921600)

    def read():
        return esptool.read_flash(esp, 0xe000, 8192, flash_size="16MB", no_progress=True)

    def verify(address, data):
        esptool.verify_flash(esp, [(address, data)], flash_size="16MB")

    def write(address, data):
        esptool.write_flash(esp, [(address, data)], flash_size="16MB", erase_all=False, no_progress=True)

    activate(read, verify, write, baseline, app)
    esp.hard_reset()
    print("Evener selected for one boot. The next normal restart returns to CrossPoint.")


if __name__ == "__main__":
    main()
