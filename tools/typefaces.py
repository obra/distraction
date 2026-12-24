"""Prepare one-bit reading faces from the Evener web fonts. Normal builds use the checked-in packs."""
from pathlib import Path
import io
import sys
import zlib

root = Path("fonts")
sys.path.insert(0, "vendor/metalio/tools/firmware-pocket-skill/metalio-plus-firmware/skills/font-support/scripts")
from font_format import decode, encode


def prepare(folder):
    from fontTools.ttLib import TTFont
    from PIL import ImageFont

    # Both the upstream OFL file and the embedded Noto Sans JP name table
    # carry Adobe's notice. Preserve both in the generated firmware.
    notices = [
        "Copyright 2014-2021 Adobe (http://www.adobe.com/), with Reserved Font Name 'Source'",
        "(c) 2014-2021 Adobe (http://www.adobe.com/), with Reserved Font Name 'Source'.",
    ]
    for face, family, pixels, weight in [
        ("Book", "source-serif-4", 35, 450),
        ("Bold", "source-serif-4", 35, 700),
        ("Italic", "source-serif-4", 35, 460),
        ("SmallBook", "source-serif-4", 30, 460),
        ("SmallBold", "source-serif-4", 30, 700),
        ("SmallItalic", "source-serif-4", 30, 460),
        ("LargeBook", "source-serif-4", 42, 450),
        ("LargeBold", "source-serif-4", 42, 700),
        ("LargeItalic", "source-serif-4", 42, 460),
        ("Title", "source-serif-4", 46, 700),
        ("Label", "schibsted-grotesk", 24, 560),
        ("Mono", "jetbrains-mono", 28, 510),
    ]:
        style = "italic" if face.endswith("Italic") else "normal"
        src = folder / family
        web = TTFont(src / "files" / f"{family}-latin-wght-{style}.woff2")
        notice = web["name"].getDebugName(0)
        if notice not in notices:
            notices.append(notice)
        web.flavor = None
        ttf = io.BytesIO()
        web.save(ttf)
        ttf.seek(0)
        font = ImageFont.truetype(ttf, pixels)
        font.set_variation_by_axes([weight])
        glyphs = []
        for cp in sorted(web.getBestCmap()):
            if cp < 32:
                continue
            ch = chr(cp)
            mask, (x, y) = font.getmask2(ch, mode="L", anchor="ls")
            width, height = mask.size
            data = bytearray((width*height + 7)//8)
            for i, value in enumerate(bytes(mask)):
                if value >= 112:
                    data[i//8] |= 128 >> (i%8)
            glyphs.append((cp, width, height, x, y, round(font.getlength(ch)), data))
        ascent = max(-g[4] for g in glyphs)
        descent = max(g[4]+g[2] for g in glyphs)
        packed = encode((pixels, weight, 112, ascent, descent, ascent+descent), glyphs)
        (root / f"{face}.ntf.zlib").write_bytes(zlib.compress(packed, 9))
    license = (src / "LICENSE").read_text()
    (root / "OFL.txt").write_text("\n".join(notices) + "\n\n" + license[license.index("This Font Software"):].rstrip() + "\n")


def generate():
    target = Path("main/generated/reading.cc")
    target.parent.mkdir(parents=True, exist_ok=True)
    with target.open("w") as out:
        out.write('#include "typefaces.h"\nnamespace evener {\n')
        license = (root / "OFL.txt").read_text()
        out.write('extern "C" const char evener_font_license[] = R"LICENSE(' + license + ')LICENSE";\n')
        for path in sorted(root.glob("*.ntf.zlib")):
            face = path.name.split(".")[0]
            data = zlib.decompress(path.read_bytes())
            decode(data)
            out.write(f"const plus_font::Font& {face}() {{\nstatic const uint8_t data[] = {{\n")
            for offset in range(0, len(data), 24):
                out.write(",".join(map(str, data[offset:offset+24])) + ",\n")
            out.write("};\nstatic const auto font = [] { plus_font::Font f; f.Open(data, sizeof(data)); return f; }();\nreturn font;\n}\n")
        out.write("}\n")


if __name__ == "__main__":
    if len(sys.argv) == 2:
        prepare(Path(sys.argv[1]))
    generate()
