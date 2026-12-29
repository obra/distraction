"""Tiny offline EPUBs with a picture per section and a non-linear insert."""
from pathlib import Path
from struct import pack
from sys import argv
from zipfile import ZipFile, ZipInfo
from zlib import compress, crc32

root = Path(argv[1]).parent / "illustrations" if len(argv) == 2 else Path("build-host/illustrations")
root.mkdir(exist_ok=True)


def chunk(kind, data):
    return pack(">I", len(data)) + kind + data + pack(">I", crc32(kind + data))


def picture(n):
    width, height = 639, 749
    rows = b"".join(b"\0" + bytes((x // 23 * 35 + y // 17 * 19 + n * 51) % 256
                                  for x in range(width)) for y in range(height))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0))
            + chunk(b"IDAT", compress(rows)) + chunk(b"IEND", b""))


images = [picture(i) for i in range(8)]
for version in (0, 1):
    with ZipFile(root / f"plates{version}.epub", "w") as epub:
        epub.writestr(ZipInfo("META-INF/container.xml"),
                      '<container><rootfiles><rootfile full-path="test.opf"/></rootfiles></container>')
        items, order = [], []
        for i in range(7):
            epub.writestr(ZipInfo(f"{i}.png"), images[7 if version and i == 0 else i])
            items.append(f'<item id="p{i}" href="{i}.png" media-type="image/png"/>')
            flag = ' linear="no"' if i == 1 else ""
            order.append(f'<itemref idref="p{i}"{flag}/>')
        epub.writestr(ZipInfo("test.opf"), '<package><metadata><title>Plates</title></metadata><manifest>'
                      + "".join(items) + '</manifest><spine>' + "".join(order) + '</spine></package>')

if len(argv) == 2:
    data = (root / "plates0.epub").read_bytes()
    with Path(argv[1]).open("w") as source:
        source.write('#include "books/sample.h"\nnamespace books {\nconst unsigned char railway[] = {\n')
        for i in range(0, len(data), 24):
            source.write(",".join(map(str, data[i:i+24])) + ",\n")
        source.write("};\nconst size_t railwaySize=sizeof railway;\n}\n")
