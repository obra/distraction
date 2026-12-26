"""Tiny offline EPUBs with a picture per section and a non-linear insert."""
from pathlib import Path
from struct import pack
from zipfile import ZipFile
from zlib import compress, crc32

root = Path("build-host/illustrations")
root.mkdir(exist_ok=True)


def chunk(kind, data):
    return pack(">I", len(data)) + kind + data + pack(">I", crc32(kind + data))


def picture(n):
    width, height = 531, 749
    rows = b"".join(b"\0" + bytes((x // 23 * 35 + y // 17 * 19 + n * 51) % 256
                                  for x in range(width)) for y in range(height))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0))
            + chunk(b"IDAT", compress(rows)) + chunk(b"IEND", b""))


images = [picture(i) for i in range(8)]
for version in (0, 1):
    with ZipFile(root / f"plates{version}.epub", "w") as epub:
        epub.writestr("META-INF/container.xml",
                      '<container><rootfiles><rootfile full-path="test.opf"/></rootfiles></container>')
        items, order = [], []
        for i in range(7):
            epub.writestr(f"{i}.png", images[7 if version and i == 0 else i])
            items.append(f'<item id="p{i}" href="{i}.png" media-type="image/png"/>')
            flag = ' linear="no"' if i == 1 else ""
            order.append(f'<itemref idref="p{i}"{flag}/>')
        epub.writestr("test.opf", '<package><metadata><title>Plates</title></metadata><manifest>'
                      + "".join(items) + '</manifest><spine>' + "".join(order) + '</spine></package>')
