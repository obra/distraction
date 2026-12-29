"""Generate a deterministic single-section EPUB for native reader timing."""
from pathlib import Path
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED
import io

root=Path(__file__).resolve().parents[3]
sample=(root/'main/generated/railway.cc').read_text()
data=bytes(map(int,sample.split('[] = {')[1].split('}')[0].strip(' \n,').split(',')))
archive=ZipFile(io.BytesIO(data))
text=archive.read('Book/text/low water.xhtml').decode().split('<body>')[1].split('</body>')[0]
output=io.BytesIO()
with ZipFile(output,'w') as z:
    z.writestr(ZipInfo('mimetype'),archive.read('mimetype'))
    z.writestr(ZipInfo('META-INF/container.xml'),archive.read('META-INF/container.xml'))
    z.writestr(ZipInfo('Book/railway.opf'),'''<package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="id">
<metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:title>Train timetable</dc:title><dc:identifier id="id">urn:a4:timing</dc:identifier><dc:language>en</dc:language></metadata>
<manifest><item id="start" href="section.xhtml" media-type="application/xhtml+xml"/>
<item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/></manifest>
<spine><itemref idref="start"/></spine></package>''')
    z.writestr(ZipInfo('Book/nav.xhtml'),'''<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops"><head><title>Contents</title></head><body><nav epub:type="toc"><ol><li><a href="section.xhtml">Train timetable</a></li></ol></nav></body></html>''')
    body=''.join(f'<p>Train {i+1}</p>'+text for i in range(18))
    z.writestr(ZipInfo('Book/section.xhtml'),f'''<html xmlns="http://www.w3.org/1999/xhtml"><head><title>Train timetable</title></head><body>{body}</body></html>''',compress_type=ZIP_DEFLATED)
out=root/'build-host/comparison/book.h'
out.parent.mkdir(parents=True,exist_ok=True)
out.write_text('static constexpr unsigned char timetable[]={'+','.join(map(str,output.getvalue()))+'};\n')
print(len(output.getvalue()),len(body))
