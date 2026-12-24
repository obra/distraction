"""Build the short illustrated book available even without a card."""
from pathlib import Path
import io
import struct
import zlib
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED, ZIP_STORED

def chunk(name, data):
    return struct.pack(">I",len(data)) + name + data + struct.pack(">I",zlib.crc32(name + data))

def tracks():
    """A one-bit woodcut of the track meeting the tide."""
    rows = bytearray()
    for y in range(180):
        row = bytearray(72)
        for x in range(576):
            dx = abs(x-288)
            ink = (x-435)**2 + (y-44)**2 < 27**2
            if 74 <= y <= 77 or (y > 80 and y%6 == 0 and (x*23+y*17)//237%3):
                ink = True
            if y >= 74 and dx < (y-70)*1.6:
                ink = abs(dx-(y-70)*1.12) < 4 or any(0 <= y-k < (k-63)/13 for k in (79,83,89,97,109,125,147,173))
            if not ink:
                row[x//8] |= 128 >> (x%8)
        rows += b'\0' + row
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR',struct.pack(">IIBBBBB",576,180,1,0,0,0,0))
            + chunk(b'IDAT',zlib.compress(rows,9)) + chunk(b'IEND',b''))

def build():
    output = io.BytesIO()
    with ZipFile(output, "w") as book:
        def add(name, data):
            book.writestr(ZipInfo(name), data, ZIP_STORED if name=="mimetype" else ZIP_DEFLATED)
        add("mimetype", "application/epub+zip")
        add("META-INF/container.xml", """<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles>
          <rootfile full-path="Book/railway.opf" media-type="application/oebps-package+xml"/></rootfiles></container>""")
        add("Book/railway.opf", """<package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="uid">
        <metadata xmlns:dc="http://purl.org/dc/elements/1.1/">
        <dc:identifier id="uid">urn:metalio:railway</dc:identifier><dc:title>The Tidal Railway</dc:title>
        <dc:creator>Metalio Library</dc:creator><dc:language>en</dc:language>
        <meta property="dcterms:modified">2026-12-23T00:00:00Z</meta></metadata>
        <manifest><item id="nav" properties="nav" href="nav.xhtml" media-type="application/xhtml+xml"/>
        <item id="one" href="text/departure.xhtml" media-type="application/xhtml+xml"/>
        <item id="two" href="text/low%20water.xhtml" media-type="application/xhtml+xml"/>
        <item id="notes" href="notes.xhtml" media-type="application/xhtml+xml"/>
        <item id="rails" href="railway.png" media-type="image/png"/></manifest>
        <spine><itemref idref="one"/><itemref idref="two"/><itemref idref="notes"/></spine></package>""")
        def page(name, title, body):
            add("Book/"+name, f"""<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops">
              <head><title>{title}</title></head><body><h1>{title}</h1>{body}</body></html>""")
        page("nav.xhtml", "Contents", """<nav epub:type="toc"><ol>
          <li><a href="text/departure.xhtml">The last train</a></li>
          <li><a href="text/low%20water.xhtml">Low water</a></li>
          <li><a href="notes.xhtml#tide">A note on the timetable</a></li></ol></nav>""")
        add("Book/railway.png", tracks())
        page("text/departure.xhtml", "The last train", """
        <img src="../railway.png" alt="Rails crossing the tidal flats"/>
        <p>From the harbor the island looks close enough to touch. At low tide a pair of silver rails runs out from the end of the pier, across the mud and into the mist.</p>
        <p id="clock">A little before noon the station master goes out to read a second timetable. The first is printed on a card in the window. <em>This one is written in the water.</em></p>
        <p>He bends over the edge of the pier and counts the wet rungs on a ladder. Then he takes a piece of chalk from behind his ear and writes <strong>12.17</strong> on the slate.</p>
        <p>“Six minutes earlier than yesterday,” I say.</p>
        <p>“Six minutes earlier than tomorrow,” he says, and hands me a ticket. “Yesterday we took the boat.”</p>
        <p>It is the last day of the railway. I have come to buy a clock.</p>
        <p>The advertisement was short. <em>One station clock, brass surround, keeps excellent time. Buyer to collect.</em> My father had made it, a fact I could establish from a photograph of the works and a small dent in the minute hand.</p>
        <p>I ask if there will be a return train.</p>
        <p>“There will be a return journey,” says the station master. “Mind the <a href="../notes.xhtml#tide" epub:type="noteref">tide</a>.”</p>""")
        page("text/low water.xhtml", "Low water", """
        <p>We travel at the speed of a man carrying a very full cup of tea.</p>
        <p>The carriage is a garden bench bolted to a flat truck. At intervals the driver stops, climbs down and lifts a fistful of bladderwrack from the points with a silver fork.</p>
        <p>When we arrive the clock is already wrapped in newspaper. The woman who sold it to me is painting the station door blue. She hands me a square brown envelope.</p>
        <p>Inside is a list of names in my father’s handwriting. Mine is last. Beside it, in pencil, someone has added a time.</p>
        <blockquote>12.17. Bring the little one.</blockquote>
        <p>“He brought you every Sunday,” she says. “You used to insist on winding it.”</p>
        <p>I have no memory of these journeys. But when I undo the string and put my hand behind the clock, my fingers find a tiny brass key tucked into a groove in the wood.</p>
        <p>By the time the boat comes, the water has covered the rails. There is one bright line where the sun catches a wave.</p>
        <p>I wind the clock. The first tick is so loud that we both laugh.</p>""")
        page("notes.xhtml", "A note on the timetable", """
        <p id="tide">The chalk time belongs to this imaginary railway alone. The tide has an edition of its own each day.</p>
        <p><a href="text/departure.xhtml#clock">Return to the pier</a></p>""")
    return output.getvalue()

if __name__ == "__main__":
    data = build()
    out = Path("main/generated")
    out.mkdir(exist_ok=True)
    (out/"railway.epub").write_bytes(data)
    with (out/"railway.cc").open("w") as cpp:
        cpp.write('#include "books/sample.h"\nnamespace books {\nconst unsigned char railway[] = {\n')
        for i in range(0,len(data),24):
            cpp.write(",".join(map(str,data[i:i+24]))+",\n")
        cpp.write("};\nconst size_t railwaySize = sizeof(railway);\n}\n")
