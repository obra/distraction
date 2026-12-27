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


def strike(filename):
    return decode(zlib.decompress(filename.read_bytes()))


# A darker edge may promote gray to solid ink only where the base glyph
# already contains ink. This preserves the silhouette and spacing.
for path in Path("fonts/a4").glob("Edge*.ntf.zlib"):
    suffix = path.name.removeprefix("Edge")
    spec, edges = strike(path)
    dark_spec, dark = strike(path.with_name("Dark" + suffix))
    _, base = strike(path.with_name(suffix))
    assert spec == dark_spec
    promoted = 0
    for normal, shade, solid in zip(edges, dark, base, strict=True):
        assert normal[0] == shade[0] == solid[0]
        assert normal[5] == shade[5] == solid[5]
        assert ink(shade) <= ink(normal)
        changed = ink(normal) - ink(shade)
        assert changed <= ink(solid)
        promoted += len(changed)
    assert promoted, path
