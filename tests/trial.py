"""Exercise the Plus bootloader on local bytes, without a serial or network connection."""
import argparse
from hashlib import sha256
from pathlib import Path
import struct
import subprocess
import tempfile
from zlib import crc32

from elftools.elf.elffile import ELFFile
from esptool.bin_image import LoadFirmwareImage


def run_bootloader(bootloader, records):
    # Preserve the original RV32 addresses and relative calls. The ELF supplies
    # the test entry point, simulated hardware, and image acceptance decisions.
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        fixture = work / "fixture.elf"
        subprocess.run([
            "riscv32-esp-elf-gcc", "-Os", "-Wall", "-Werror", "-ffreestanding",
            "-ffunction-sections", "-nostdlib", "-march=rv32imac_zcmp_zcb", "-mabi=ilp32",
            "-Wl,-T,tests/trial_boot.ld,-n", "tests/trial_boot.c", "-lc", "-o", fixture,
        ], check=True)
        image = LoadFirmwareImage("esp32s31", bootloader)
        code = next(s for s in image.segments if s.addr == 0x2f06cfb0)
        memory = bytearray(code.data)
        args = ["qemu-system-riscv32", "-M", "none", "-m", "768M",
                "-cpu", "rv32,d=false,zcmp=true,zcb=true,zba=true,zbb=true",
                "-nographic", "-monitor", "none", "-serial", "none", "-semihosting"]

        def load(addr, data):
            path = work / f"{addr:x}.bin"
            path.write_bytes(data)
            args.extend(["-device", f"loader,file={path},addr={addr},force-raw=on"])

        with fixture.open("rb") as f:
            elf = ELFFile(f)
            for section in elf.iter_sections():
                addr = section["sh_addr"]
                if not addr or not section.data_size:
                    continue
                offset = addr - code.addr
                if 0 <= offset < len(memory):
                    memory[offset:offset + section.data_size] = section.data()
                else:
                    load(addr, section.data())
            args.extend(["-device", f"loader,addr={elf.header['e_entry']},cpu-num=0"])
        load(code.addr, memory)
        load(0x30000, records)
        result = subprocess.run(args, timeout=5)
        if result.returncode:
            raise RuntimeError(f"RV32 boot check failed at tests/trial_boot.c line or exit {result.returncode}")


SECTOR = 4096
APP1 = 0x650000
END = 0xc90000
BUILD = Path("build-trial")


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def verify_baseline(data, table):
    # The harness uses the absolute addresses of this bootloader revision.
    # Pin only public firmware and layout bytes, never user settings.
    require(len(data) == 0x1000000, "Expected a 16 MiB Plus backup")
    require(sha256(data[0x2000:0x8000]).hexdigest() ==
            "645f3ef6043ec6ec121f8b0bc58256b8bdb475b0711f445a3edf8ba65fde901e",
            "Unrecognized CrossPoint bootloader")
    require(sha256(data[0x10000:APP1]).hexdigest() ==
            "fa3144d779fdf2e2d2c01ff623b8a4e9e5359b96ce97302ea0a21d22de2e5533",
            "CrossPoint fallback differs from the verified app0")
    require(sha256(table).hexdigest() ==
            "bd0f7954aca2ef7d925ee21aaa1f3dc8822d1d6ce5cbbd26a135e5886bfff6ce"
            and table == data[0x8000:0x8c00], "Partition layout mismatch")
    require(data[0xe000:0x10000] == selector(1, 0xffffffff) + selector(0, 0xffffffff),
            "Expected CrossPoint selected and the original second OTA record")


def selector(sequence, state):
    counter = struct.pack("<I", sequence)
    record = counter + b"\xff" * 20 + struct.pack("<II", state, crc32(counter, 0xffffffff))
    return record.ljust(SECTOR, b"\xff")


def verify_app(app, elf, crosspoint, *, home=False, card=False):
    require(0 < len(app) <= END - APP1, "Trial does not fit app1")
    image = LoadFirmwareImage("esp32s31", app)
    require(image.chip_id == 32 and image.min_rev_full == 0 and
            image.checksum == image.calculate_checksum() and image.append_digest and
            image.data_length + 32 == len(app) and image.stored_digest == image.calc_digest,
            "Invalid Plus application image")
    prefix = b"home-" if home else b"trial-"
    require(app[80:112].split(b"\0", 1)[0] == b"metalio_agent" and
            app[48:80].startswith(prefix) and app[48+len(prefix)] != 0,
            "Application mode differs from the requested boot policy")
    # esp_app_desc_t embeds the SHA-256 of the ELF at byte 144.
    require(app[176:208] == sha256(elf.read_bytes()).digest(), "Application and ELF differ")
    with elf.open("rb") as f:
        binary = ELFFile(f)
        table = binary.get_section_by_name(".symtab")
        # CrossPoint's bootloader uses PMA 7 for executable flash. The S31 must
        # run the PMA transition from internal RAM while remapping that region.
        routines = table.get_symbol_by_name("esp_cpu_configure_invalid_regions") or []
        require(len(routines) == 1, "Missing CrossPoint-compatible S31 memory setup")
        routine = routines[0]
        start, size = routine["st_value"], routine["st_size"]
        require(size > 0 and 0x2f000000 <= start < start + size <= 0x2f080000 and
                binary.get_section(routine["st_shndx"]).name == ".iram0.text",
                "S31 memory setup must execute from IRAM")
        segment = next((seg for seg in image.segments
                        if seg.addr <= start and start + size <= seg.addr + len(seg.data)), None)
        require(segment is not None, "S31 memory setup missing from the application image")
        offset = start - segment.addr
        code = segment.data[offset:offset + size]
        fallback = LoadFirmwareImage("esp32s31", crosspoint)
        require(any(0x2f000000 <= seg.addr < 0x2f080000 and code in seg.data
                    for seg in fallback.segments), "S31 memory setup differs from installed CrossPoint")
        symbols = {s.name for s in table.iter_symbols() if s["st_shndx"] != "SHN_UNDEF"}
    require({"esp_ota_get_state_partition", "esp_restart"} <= symbols, "Missing trial boot checks")
    require(("edition_card_benchmark" in symbols) == card, "Unexpected card benchmark mode")
    if card:
        require(not home and {"sqlite3_open_v2", "sqlite3_os_init"} <= symbols and
                not {"nvs_set_blob", "microlink_start"} & symbols, "Expected isolated SQLite benchmark")
    else:
        require("books_inflate" in symbols,
                "Missing EPUB inflater. The ESP32-S31 ROM inflater has a different state layout.")
        require({"nvs_flash_init", "nvs_get_blob", "nvs_set_blob", "nvs_commit"} <= symbols,
                "Missing internal settings storage")
        require({"uart_read_bytes", "i2s_channel_read", "chirp_feed", "chirp_complete"} <= symbols,
                "Missing microphone setup sound receiver")
    require(("esp_ota_mark_app_valid_cancel_rollback" in symbols) == home,
            "Startup confirmation capability differs from the requested boot policy")
    if home:
        require(not any("ReadingCheck" in s for s in symbols) and b"home=confirmed" in app and
                b"probe_target=" not in app and b"turn_us=" not in app, "Home must run without automatic input")
    forbidden = {"esp_ota_set_boot_partition",
                 "esp_ota_set_boot_partition_skip_validate", "nvs_flash_init_partition_bdl",
                 "esp_blockdev_memory_create_with_heap_caps", "nvs_flash_erase",
                 "nvs_flash_erase_partition", "nvs_flash_erase_partition_ptr", "nvs_erase_all"}
    require(not symbols & forbidden, f"Unsafe trial operations: {symbols & forbidden}")


def rehearse(data, app, activate, recover):
    staged = bytearray(data)
    extent = (len(app) + SECTOR - 1) // SECTOR * SECTOR
    staged[APP1:APP1 + extent] = app.ljust(extent, b"\xff")
    require(staged[:APP1] == data[:APP1] and staged[APP1 + extent:] == data[APP1 + extent:],
            "App staging modified another region")
    require(staged[APP1:APP1 + len(app)] == app, "App staging truncated the candidate")
    staged[0xf000:0x10000] = activate
    run_bootloader(data[0x2000:0x8000], staged[0xe000:0x10000] + recover)
    staged[0xf000:0x10000] = recover
    require(staged[:APP1] == data[:APP1] and staged[END:] == data[END:],
            "Manual fallback did not preserve the original data outside app1")
    staged[APP1:APP1 + extent] = data[APP1:APP1 + extent]
    require(staged == data, "Full snapshot recovery differs from the original")
    print(f"Staged {len(app):,} bytes at {APP1:#x}, sector extent {extent:#x}")
    print("RV32 passed: baseline, one boot, rollback, repeated reset, bad CRC, erased record,")
    print("manual recovery from confirmed state and fallback after image rejection.")
    print("Restoring the original app1 sectors and selector reproduced all 16 MiB.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("backup", type=Path)
    parser.add_argument("--output", type=Path, help="New private directory for verified trial files")
    parser.add_argument("--home", action="store_true", help="Verify persistent Home instead of a one-boot trial")
    parser.add_argument("--card", action="store_true", help="Verify the isolated card benchmark trial")
    args = parser.parse_args()
    if args.card and args.home:
        parser.error("Card benchmark requires a one-boot image")
    if args.home and args.output:
        parser.error("Trial artifacts require a one-boot image")
    build = Path("build-home") if args.home else Path("build-card") if args.card else BUILD
    require(args.backup.is_file(), "Pass the verified local backup file as BACKUP")
    data = args.backup.read_bytes()
    digest = sha256(data).hexdigest()
    manifest = args.backup.with_name("SHA256SUMS").read_text().splitlines()
    require(f"{digest}  {args.backup.name}" in manifest, "Backup checksum mismatch")
    verify_baseline(data, (build / "partition_table/partition-table.bin").read_bytes())
    app = (build / "metalio_agent.bin").read_bytes()
    verify_app(app, build / "metalio_agent.elf", data[0x10000:APP1], home=args.home, card=args.card)
    diagnostics = (b"drop_fields=", b"drop_map=", b"drop_peer=", b"transfer=authorized")
    if any(line.startswith("EVENER_TRANSFER_CHECK:") and line.endswith("=ON")
           for line in (build / "CMakeCache.txt").read_text().splitlines()):
        require(all(tag in app for tag in diagnostics),
                "Missing MicroLink transfer diagnostics")
    if args.home:
        require(not any(tag in app for tag in diagnostics), "Home includes transfer diagnostics")
    activate = selector(2, 0)  # ESP_OTA_IMG_NEW in the second sector only.
    recover = data[0xf000:0x10000]
    rehearse(data, app, activate, recover)
    if args.output:
        args.output.mkdir(mode=0o700)
        files = {"evener-app1.bin": app, "trial-ota1.bin": activate, "crosspoint-ota1.bin": recover}
        checks = []
        for name, content in files.items():
            (args.output / name).write_bytes(content)
            checks.append(f"{sha256(content).hexdigest()}  {name}")
        (args.output / "SHA256SUMS").write_text("\n".join(checks) + "\n")
        print(f"Verified trial files in {args.output}")


if __name__ == "__main__":
    main()
