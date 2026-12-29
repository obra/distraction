"""Prepare one-bit reading faces from the web fonts and local reading subsets. Normal builds use the checked-in packs."""
from pathlib import Path
import hashlib
import io
import sys
import zlib

root = Path("fonts")
sys.path.insert(0, "vendor/metalio/tools/firmware-pocket-skill/metalio-plus-firmware/skills/font-support/scripts")
from font_format import decode, encode

# Render at the target density. Scaling the finished one-bit glyphs loses strokes.
a4 = "--a4" in sys.argv
bitmaps = root / "a4" if a4 else root


def pixels_at_density(size):
    return round(size * 238 / 297) if a4 else size


sizes = {26: "Tiny", 30: "Small", 35: "", 42: "Large", 49: "Huge"}
sizes = {pixels_at_density(size): name for size, name in sizes.items()}
threshold = 112


def faces():
    for pixels, prefix in sizes.items():
        yield prefix+"Book", "source-serif-4", pixels, 460 if pixels <= 30 else 450
        yield prefix+"Bold", "source-serif-4", pixels, 700
        yield prefix+"Italic", "source-serif-4", pixels, 460
        yield prefix+"SansBook", "schibsted-grotesk", pixels, 470
        yield prefix+"SansBold", "schibsted-grotesk", pixels, 700
        yield prefix+"LiterataBook", "Literata", pixels, 450
        yield prefix+"AtkinsonBook", "Atkinson", pixels, 460
    yield "Title", "source-serif-4", pixels_at_density(46), 700
    yield "Label", "schibsted-grotesk", pixels_at_density(24), 560
    yield "Mono", "jetbrains-mono", pixels_at_density(28), 510


def prepare(folder, edges=False, cutoff=176):
    from fontTools.ttLib import TTFont
    from PIL import Image, ImageFont

    # Both the upstream OFL file and the embedded Noto Sans JP name table
    # carry Adobe's notice. Preserve both in the generated firmware.
    notices = [
        "Copyright 2014-2021 Adobe (http://www.adobe.com/), with Reserved Font Name 'Source'",
        "(c) 2014-2021 Adobe (http://www.adobe.com/), with Reserved Font Name 'Source'.",
    ]
    bitmaps.mkdir(exist_ok=True)
    for face, family, pixels, weight in faces():
        if a4 and edges and family != "source-serif-4" and face not in ("Mono", "Label"):
            continue
        style = "italic" if face.endswith("Italic") else "normal"
        src = folder / family
        local = family in ("Literata", "Atkinson")
        web = TTFont(root / f"{family}.ttf" if local else src / "files" / f"{family}-latin-wght-{style}.woff2")
        notice = web["name"].getDebugName(0)
        if notice not in notices:
            notices.append(notice)
        web.flavor = None
        ttf = io.BytesIO()
        web.save(ttf)
        ttf.seek(0)
        font = ImageFont.truetype(ttf, pixels)
        if not local:
            font.set_variation_by_axes([weight])
        glyphs = []
        for cp in sorted(web.getBestCmap()):
            if cp < 32:
                continue
            ch = chr(cp)
            mask, (x, y) = font.getmask2(ch, mode="L", anchor="ls")
            # The readers use a single middle gray for text. Keep the ordinary
            # monochrome strike and its advance as the fallback and layout.
            levels = Image.frombytes("L", mask.size, bytes(mask))
            ink = levels.point(lambda v: int(48 <= v < cutoff) if edges else int(v >= threshold))
            # Omit blank borders to fit the extra reading sizes in flash.
            # Adjust the origin so spacing and ink positions stay identical.
            if local or pixels in (26, 49) or "Sans" in face:
                bounds = ink.getbbox()
                if bounds:
                    x += bounds[0]
                    y += bounds[1]
                    ink = ink.crop(bounds)
            width, height = ink.size
            data = bytearray((width*height + 7)//8)
            for i, value in enumerate(ink.tobytes()):
                if value:
                    data[i//8] |= 128 >> (i%8)
            glyphs.append((cp, width, height, x, y, round(font.getlength(ch)), data))
        ascent = max(-g[4] for g in glyphs)
        descent = max(g[4]+g[2] for g in glyphs)
        packed = encode((pixels, weight, threshold, ascent, descent, ascent+descent), glyphs)
        if edges:
            face = ("Edge" if cutoff == 176 else "Dark") + face
        (bitmaps / f"{face}.ntf.zlib").write_bytes(zlib.compress(packed, 9))
    if a4:
        assert all(notice in (root / "OFL.txt").read_text() for notice in notices)
        return
    license = (src / "LICENSE").read_text()
    (root / "OFL.txt").write_text("\n".join(notices) + "\n\n" + license[license.index("This Font Software"):].rstrip() + "\n")


def array(out, name, data):
    out.write(f"static const uint8_t {name}[] = {{\n")
    for offset in range(0, len(data), 24):
        out.write(",".join(map(str, data[offset:offset+24])) + ",\n")
    out.write("};\n")


def trim_glyph(glyph):
    cp, width, _, x, y, advance, mask = glyph
    if not any(mask):
        return glyph
    # NTF rows are continuous, with padding only at the end of the glyph.
    bits = "".join(f"{byte:08b}" for byte in mask)
    top = bits.index("1") // width
    bottom = bits.rindex("1") // width + 1
    rows = [bits[i*width:(i+1)*width] for i in range(top, bottom)]
    left = min(row.index("1") for row in rows if "1" in row)
    right = max(row.rindex("1") for row in rows if "1" in row) + 1
    # Rows starting on half-byte boundaries give zlib more repeated bytes.
    # Retain up to three blank columns within the original bounds.
    cropped = right - left
    aligned = (cropped + 3) // 4 * 4
    if aligned <= width:
        cropped = aligned
        left = min(left, width - cropped)
    bits = "".join(row[left:left+cropped] for row in rows)
    size = (len(bits) + 7) // 8
    mask = int(bits.ljust(size * 8, "0"), 2).to_bytes(size, "big")
    return cp, cropped, len(rows), x + left, y + top, advance, mask


def packed_array(out, name, data, bitmap=False):
    on_card = a4 and name in ("JapaneseData", "BodyData")
    if on_card:
        digest = hashlib.sha256(data).digest()
    # NTF1 uses 20-byte glyph records beginning at byte 64. Nearby glyphs
    # have similar dimensions and consecutive bitmap offsets.
    end = 0
    if bitmap:
        spec, glyphs = decode(data)
        if a4 and not on_card:
            data = encode(spec, [trim_glyph(g) for g in glyphs])
        end = 64 + 20 * len(glyphs)
        delta = bytes((a - b) % 256 for a, b in zip(data[84:end], data[64:end-20]))
        data = data[:84] + delta + data[end:]
    compressed = zlib.compress(data, 9)
    if on_card:
        folder = Path("main/generated/a4-fonts")
        folder.mkdir(exist_ok=True)
        filename = f"{name}-{hashlib.sha256(compressed).hexdigest()[:16]}.z"
        (folder / filename).write_bytes(compressed)
        out.write("#if defined(EEGO_A4_CARD_FONTS) && !defined(EEGO_A4_INSTALL_FONTS)\n")
        out.write(f"static constexpr const uint8_t* {name} = nullptr;\n#else\n")
    array(out, name, compressed)
    if on_card:
        out.write("#endif\n#ifdef EEGO_A4_CARD_FONTS\n")
        array(out, name+"Digest", digest)
        out.write("#endif\n")
        return (f"{{{name}, {len(compressed)}, {len(data)}, {end}\n"
                f'#ifdef EEGO_A4_CARD_FONTS\n, "{filename}", {name}Digest\n#endif\n}}')
    return f"{{{name}, sizeof({name}), {len(data)}, {end}}}"


def resources(out):
    out.write("namespace assets {\n")
    files = {
        "Body": Path("main/generated/body/font.ntf"),
        "Lock": Path("main/assets/app_lockscreen.bin"),
        "Deep": Path("main/assets/app_deep_sleep.bin"),
    }
    for face in ("Grotesk", "Literata", "Atkinson", "Japanese"):
        files[face] = root / f"{face}.ttf"
    for name, path in files.items():
        file = packed_array(out, name+"Data", path.read_bytes(), path.suffix == ".ntf")
        out.write(f"const Packed {name}{file};\n")
    out.write("}\n")
    out.write("const plus_font::Font& BodyFont() {\nstatic const assets::Bitmap body(assets::Body);\nreturn body.font;\n}\n")


def generate(packed=False):
    target = Path("main/generated/packed.cc" if packed else "main/generated/reading.cc")
    if a4:
        target = target.with_name("a4.cc")
    target.parent.mkdir(parents=True, exist_ok=True)
    with target.open("w") as out:
        if packed:
            out.write('#include "packed_font.h"\n')
        out.write('#include "typefaces.h"\nnamespace evener {\n')
        license = (root / "OFL.txt").read_text()
        if packed:
            resources(out)
            license += "\n" + Path("main/generated/body/FONT-NOTICE.txt").read_text()
        out.write('extern "C" const char evener_font_license[] = R"LICENSE(' + license + ')LICENSE";\n')
        for path in sorted(bitmaps.glob("*.ntf.zlib")):
            face = path.name.split(".")[0]
            data = zlib.decompress(path.read_bytes())
            out.write(f"const plus_font::Font& {face}() {{\n")
            if packed:
                file = packed_array(out, "data", data, bitmap=True)
                out.write(f"static const assets::Bitmap bitmap({file});\nreturn bitmap.font;\n}}\n")
            else:
                decode(data)
                array(out, "data", data)
                out.write("static const auto font = [] { plus_font::Font f; f.Open(data, sizeof(data)); return f; }();\nreturn font;\n}\n")
        selectors = [
            ("Serif(int pixels, bool bold, bool italic)", "bold ? {0}Bold() : italic ? {0}Italic() : {0}Book()"),
            ("Sans(int pixels, bool bold)", "bold ? {0}SansBold() : {0}SansBook()"),
            ("Literata(int pixels)", "{0}LiterataBook()"),
            ("Atkinson(int pixels)", "{0}AtkinsonBook()"),
        ]
        for signature, select in selectors[:1] if a4 else selectors.copy():
            selectors.append(("Edge" + signature, select.replace("{0}", "Edge{0}")))
        if a4:
            selectors.append(("DarkSerif(int pixels, bool bold, bool italic)",
                              "bold ? Dark{0}Bold() : italic ? Dark{0}Italic() : Dark{0}Book()"))
        for signature, select in selectors:
            out.write(f"const plus_font::Font& {signature} {{\nswitch (pixels) {{\n")
            for pixels, prefix in sizes.items():
                case = "default" if pixels == pixels_at_density(35) else f"case {pixels}"
                out.write(f"{case}: return {select.format(prefix)};\n")
            out.write("}\n}\n")
        out.write("}\n")


if __name__ == "__main__":
    args = [arg for arg in sys.argv[1:] if arg != "--a4"]
    if args and args != ["--packed"]:
        prepare(Path(args[0]))
        prepare(Path(args[0]), edges=True)
        if a4:
            prepare(Path(args[0]), edges=True, cutoff=144)
    generate(a4 or args == ["--packed"])
