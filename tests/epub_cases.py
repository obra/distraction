"""Small local EPUB 2 and invalid archives exercising the card reader."""
from base64 import b64decode
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

import struct
import zlib

root = Path("build-host")


def chunk(tag, data):
    return struct.pack(">I",len(data)) + tag + data + struct.pack(">I",zlib.crc32(tag + data))


# Transparent black, opaque black, solid red and white at a two-to-one reduction.
row = b"\0" + bytes([0,0,0,0, 0,0,0,255, 255,0,0,255, 255,255,255,255])
picture = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR",struct.pack(">IIBBBBB",4,2,8,6,0,0,0))
           + chunk(b"IDAT",zlib.compress(row*2)) + chunk(b"IEND",b""))
(root / "alpha.png").write_bytes(picture)

# Eleven samples per row leave five padding bits after the last sample.
header = chunk(b"IHDR",struct.pack(">IIBBBBB",11,2,1,0,0,0,0))
rows = b"\0\xb1\x5f\0\x9a\x7f"
for name, transparency in [("mono", b""), ("clear", chunk(b"tRNS", b"\0\0"))]:
    (root / (name+".png")).write_bytes(b"\x89PNG\r\n\x1a\n" + header + transparency
                                     + chunk(b"IDAT",zlib.compress(rows)) + chunk(b"IEND",b""))

# Two 8x8 JPEG blocks, black then white. APP segments make the zipped
# member exceed the page decoder's input limit without a large fixture.
split = b64decode(
    "/9j/4AAQSkZJRgABAQAAAQABAAD/2wBDAAICAgICAQICAgIDAgIDAwYEAwMDAwcFBQQGCAcJCAgH"
    "CAgJCg0LCQoMCggICw8LDA0ODg8OCQsQERAOEQ0ODg7/wAALCAAIABABAREA/8QAFAABAAAAAAAA"
    "AAAAAAAAAAAACv/EABQQAQAAAAAAAAAAAAAAAAAAAAD/2gAIAQEAAD8AP+f4/9k=")
large = split[:2] + (b"\xff\xee\x80\x02" + bytes(32768))*64 + split[2:]

# A 1001 x 805 split at x=501, encoded with cjpeg -quality 90 -progressive
# -restart 4. The split runs through a block and the final MCU is padded.
progressive = Path(__file__).with_name("split-progressive.jpg").read_bytes()
with ZipFile(root / "pictures.epub", "w", ZIP_DEFLATED) as z:
    z.writestr("META-INF/container.xml", '<container><rootfile full-path="cover.opf"/></container>')
    z.writestr("cover.opf", """<package><metadata><title>Light</title></metadata>
        <manifest><item id="art" href="art.jpg" media-type="image/jpeg" properties="cover-image"/></manifest>
        <spine><itemref idref="art"/></spine></package>""")
    z.writestr("art.jpg", progressive)
    z.writestr("cut.jpg", progressive[:-2])
    scan = picture[:33] + chunk(b"tEXt", b"Notes\0" + b"x" * 2097152) + picture[33:]
    z.writestr("scan.png", scan)
    z.writestr("cut.png", scan[:-8])

# Undeclared front matter. Only the opening leaf can stand in for a jacket.
def opening_page(name, body):
    with ZipFile(root / (name+".epub"), "w", ZIP_DEFLATED) as z:
        z.writestr("META-INF/container.xml", '<container><rootfile full-path="book.opf"/></container>')
        z.writestr("book.opf", """<package><metadata><title>Light</title></metadata>
            <manifest><item id="leaf" href="text/first.xhtml" media-type="application/xhtml+xml"/></manifest>
            <spine><itemref idref="leaf"/></spine></package>""")
        z.writestr("text/first.xhtml", "<html><body>" + body + "</body></html>")
        for i in range(4):
            z.writestr(f"scan {i}.png", portrait)
        z.writestr("dark.png", dark)


# Distinct black and white halves, tall enough to be a book page.
portrait = (picture[:8] + chunk(b"IHDR", struct.pack(">IIBBBBB", 96,144,8,0,0,0,0))
            + chunk(b"IDAT", zlib.compress((bytes(49)+b"\xff"*48)*144)) + chunk(b"IEND", b""))
dark = (portrait[:33] + chunk(b"IDAT", zlib.compress((b"\0"+bytes([12])*48+bytes([62])*48)*144))
        + chunk(b"IEND", b""))
opening_page("dim", '<img src="../dark.png"/>')
opening_page("scan", '<figure><img src="../scan%200.png"/></figure><p class="ocr-text"><span>Light</span></p>')
opening_page("svg", '<svg><image xlink:href="../scan%200.png"/></svg>')
opening_page("chapter", '<h1>Chapter one</h1><p>Read on.</p><img src="../scan%200.png"/>')
opening_page("title", '<section epub:type="titlepage"><h1>Light</h1><p class="author">A. Poet</p></section>')
opening_page("outside", '<img src="https://example.invalid/scan%200.png"/>')
links = "".join(f'<a href="../scan%20{i}.png">Plate {i}</a>'*2 for i in range(4))
opening_page("collection", '<h1>Index</h1><table><tr><td>'+links+'</td></tr></table>')

# Distinct publications with a known black-and-white jacket across three shelves.
jackets = root / "jackets"
jackets.mkdir(exist_ok=True)
for i in range(13):
    title = f"Jacket {i:02d}"
    with ZipFile(jackets / (title + ".epub"), "w", ZIP_DEFLATED) as z:
        z.writestr("META-INF/container.xml", '<container><rootfile full-path="cover.opf"/></container>')
        z.writestr("cover.opf", f"""<package><metadata><title>{title}</title></metadata>
            <manifest><item id="art" href="art.jpg" media-type="image/jpeg" properties="cover-image"/></manifest>
            <spine><itemref idref="art"/></spine></package>""")
        z.writestr("art.jpg", split)

# Several chapters in one XHTML file, with a non-navigable title page.
chapters = root / "chapters"
chapters.mkdir(exist_ok=True)
with ZipFile(chapters / "harbor.epub", "w", ZIP_DEFLATED) as z:
    z.writestr("META-INF/container.xml", '<container><rootfiles><rootfile full-path="harbor.opf"/></rootfiles></container>')
    z.writestr("harbor.opf", """<package version="3.0"><metadata><title>Harbor signals</title></metadata>
        <manifest><item id="title" href="title.xhtml" media-type="application/xhtml+xml"/>
        <item id="body" href="text.xhtml" media-type="application/xhtml+xml"/>
        <item id="nav" href="nav.xhtml" properties="nav" media-type="application/xhtml+xml"/></manifest>
        <spine><itemref idref="title"/><itemref idref="body"/></spine></package>""")
    z.writestr("title.xhtml", "<html><body><h1>Harbor signals</h1></body></html>")
    headings = ["Dawn", "Fog", "The turning tide", "Open water", "Over the bar", "The blue hour",
                "Last light", "Home", "Dock lights", "Crossing", "Landfall"]
    links = "".join(f'<a href="text.xhtml#part{i}">{name}</a>' for i, name in enumerate(headings))
    z.writestr("nav.xhtml", f'<html><body><nav role="doc-toc">{links}</nav></body></html>')
    sections = "".join(f'<h1 style="break-before: page" id="part{i}">{name}</h1>' +
                       "<p>The lamps along the seawall blinked in pairs.</p>" * (i+1)
                       for i, name in enumerate(headings))
    z.writestr("text.xhtml", f"<html><body>{sections}</body></html>")

with ZipFile(root / "poems.epub", "w", ZIP_DEFLATED) as z:
    z.writestr("META-INF/container.xml", '<container><rootfiles><rootfile full-path="poems.opf"/></rootfiles></container>')
    z.writestr("jacket.JPG", large)
    z.writestr("poems.opf", """<package version="2.0" xmlns:dc="http://purl.org/dc/elements/1.1/">
        <metadata><dc:title>High Water</dc:title><dc:creator>A poet</dc:creator><meta name="cover" content="jacket"/></metadata>
        <manifest>
          <item id="jacket" href="jacket.JPG" media-type="image/jpeg"/>
          <item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>
          <item id="a" href="text/poem.xhtml" media-type="application/xhtml+xml"/>
          <item id="b" href="notes.xhtml" media-type="application/xhtml+xml"/>
          <item id="c" href="end.xhtml" media-type="application/xhtml+xml"/>
          <item id="d" href="art" media-type="image/png"/>
        </manifest>
        <spine toc="ncx"><itemref idref="a"/><itemref idref="b" linear="no"/><itemref idref="c"/><itemref idref="d"/></spine>
        </package>""")
    z.writestr("toc.ncx", """<ncx><navMap><navPoint id="p1">
        <navLabel><text>Midnight</text></navLabel><content src="text/poem.xhtml#start"/></navPoint>
        <navPoint id="p2"><navLabel><text>Dawn</text></navLabel><content src="end.xhtml"/></navPoint></navMap></ncx>""")
    z.write("fonts/Grotesk.ttf", "faces/Book.ttf")
    z.writestr("style.css", """@font-face {font-family: 'Book Test'; src: url('faces/Book.ttf') format('truetype');}
        body { font-family: 'Book Test', serif }
        /* simple publisher rules */ .secret { display: none }
        p.epigraph { font-style: italic; text-align: right; }
        .strong, b {font-weight: 700}""")
    z.writestr("text/poem.xhtml", """<html><head><link rel="stylesheet" href="../style.css"/>
        <style>.stanza { text-align:center }</style></head>
        <body><h1 id="start">Midnight</h1>
        <p class="secret">invisible</p>
        <p class="epigraph">A &amp; B&mdash;C</p>
        <p class="stanza">Tide <span class="strong">table</span></p>
        <p><a href="../notes.xhtml#n">Note</a></p></body></html>""")
    z.writestr("notes.xhtml", '<html><body><p id="n">Lunar tide</p></body></html>')
    z.writestr("end.xhtml", """<html><body><p>We&nbsp;wait.</p>
        <ol start="8"><li>The sun is up.</li><li value="11">One</li><li>Two</li></ol>
        <p style="break-after:page">Night&shy;fall</p><p>Dawn H<sub>2</sub>O<sup>3</sup></p><pre>a  b\n    c</pre></body></html>""")
    z.writestr("art", picture)
    z.writestr("oversize", b"A"*2097153)

with ZipFile(root / "broken.epub", "w") as z:
    z.writestr("META-INF/container.xml", "<bad>")
