"""Compare the A4 ink and gray planes at their original baselines."""
from pathlib import Path
import sys
import zlib

sys.path.insert(0, "tools")
from typefaces import decode, encode, trim_glyph


def ink(glyph):
    _, width, height, x, y, _, mask = glyph
    return {(x + i % width, y + i // width) for i in range(width * height)
            if mask[i // 8] & (128 >> (i % 8))}


original_size = packed_size = 0
for path in Path("fonts/a4").glob("*.ntf.zlib"):
    data = zlib.decompress(path.read_bytes())
    spec, original = decode(data)
    packed = encode(spec, [trim_glyph(g) for g in original])
    original_size += len(data)
    packed_size += len(packed)
    metrics, glyphs = decode(packed)
    assert metrics == spec and len(original) == len(glyphs)
    for before, after in zip(original, glyphs):
        cp, width, height, x, y, advance, _ = before
        code, w, h, left, top, step, _ = after
        assert (cp, advance) == (code, step)
        assert x <= left and left + w <= x + width
        assert y <= top and top + h <= y + height
        assert ink(before) == ink(after), (path, chr(cp))
assert packed_size < original_size
