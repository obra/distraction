"""Exercise a USB return to the current trial without opening the device."""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from rearm import activate
from trial import APP1, selector


class MemoryFlash:
    def __init__(self):
        self.records = selector(1, 0xffffffff) + selector(2, 4)
        self.writes = []
        self.verified = []
        self.mismatch = None

    def read(self):
        return self.records

    def verify(self, offset, data):
        if offset == self.mismatch:
            raise ValueError("Different image")
        self.verified.append((offset, data))

    def write(self, offset, data):
        self.writes.append((offset, data))
        self.records = self.records[:4096] + data


def run(flash):
    activate(flash.read, flash.verify, flash.write, baseline, app)


def rejects(flash):
    try:
        run(flash)
    except ValueError:
        assert not flash.writes
        return
    raise AssertionError("Unexpected activation")


baseline = bytes(0x1000000)
app = b"test trial"
for state in [0, 1, 2, 3, 0xffffffff]:
    flash = MemoryFlash()
    flash.records = flash.records[:4096] + selector(2, state)
    rejects(flash)
flash = MemoryFlash()
flash.records = selector(3, 2) + flash.records[4096:]
rejects(flash)
for offset in [0x2000, 0x10000, APP1]:
    flash = MemoryFlash()
    flash.mismatch = offset
    rejects(flash)
flash = MemoryFlash()
run(flash)
assert flash.verified == [(0x2000, baseline[0x2000:0x8c00]), (0x10000, baseline[0x10000:APP1]), (APP1, app)]
assert flash.writes == [(0xf000, selector(2, 0))]
assert flash.records == selector(1, 0xffffffff) + selector(2, 0)
print("USB trial activation and refusal paths passed offline")
