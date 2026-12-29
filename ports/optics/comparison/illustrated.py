"""Run a matched pair of cold illustrated chapters in a native CrossPoint probe."""
from pathlib import Path
import io
import sys
from zipfile import ZipFile, ZIP_DEFLATED, ZipInfo

root=Path(sys.argv[1])
project=Path(__file__).resolve().parents[3]
out=project/'build-host/comparison/pictures.h'
sample=(project/'main/generated/railway.cc').read_text()
data=bytes(map(int,sample.split('[] = {')[1].split('}')[0].strip(' \n,').split(',')))
railway=ZipFile(io.BytesIO(data))
png=railway.read('Book/railway.png')
src=(out.parent/'book.h').read_text()
original=ZipFile(io.BytesIO(bytes(map(int,src.split('{')[1].split('}')[0].split(',')))))
book=io.BytesIO()
with ZipFile(book,'w') as archive:
    for name in ('mimetype','META-INF/container.xml','Book/nav.xhtml'):
        archive.writestr(ZipInfo(name),original.read(name))
    items=[]
    body=[]
    for i in range(56):
        name=f'plate{i}.png'
        archive.writestr(ZipInfo('Book/'+name),png)
        items.append(f'<item id="plate{i}" href="{name}" media-type="image/png"/>')
        body.append(f'<p>Station {i+1}. A morning train will leave this platform with the tide.</p><img src="{name}" alt="Railway"/>')
    opf=original.read('Book/railway.opf').decode()
    archive.writestr(ZipInfo('Book/railway.opf'),opf.replace('</manifest>',''.join(items)+'</manifest>'))
    archive.writestr(ZipInfo('Book/section.xhtml'),'<html xmlns="http://www.w3.org/1999/xhtml"><head><title>Trains</title></head><body>'+''.join(body)+'</body></html>',compress_type=ZIP_DEFLATED)
out.write_text('static constexpr unsigned char timetable[]={'+','.join(map(str,book.getvalue()))+'};\n')

def change(path,old,new):
    src=path.read_text()
    assert src.count(old)==1,old
    path.write_text(src.replace(old,new))

main=root/'src/main.cpp'
activity=root/'src/activities/reader/EpubReaderActivity.cpp'
driver=root/'freeink-sdk/libs/display/FreeInkDisplay/src/driver/Uc8279cA4Driver.cpp'
change(main,'comparison/book.h','comparison/pictures.h')
change(main,'extern unsigned a4PreloadHits;','extern unsigned a4PreloadHits;\nbool predictIllustrations=false;')
change(main,'    constexpr const char* folder = "/.a4-turns-cp-0526";\n    constexpr const char* path = "/.a4-turns-cp-0526/clock.epub";','''    bool allOk=true, allRemoved=true;
    for(int pass=0;pass<2;pass++) {
    predictIllustrations=pass!=0;
    const char* folder = pass ? "/.a4-img-next-0526" : "/.a4-img-base-0526";
    const char* path = pass ? "/.a4-img-next-0526/train.epub" : "/.a4-img-base-0526/train.epub";''')
change(main,'    logSerial.printf("BOOK begin crosspoint\\n");','    logSerial.printf("BOOK begin %s\\n",pass ? "next" : "base");')
change(main,'''      logSerial.printf("BOOK end %d %d\\n", int(ok), int(removed));
    } else logSerial.printf("BOOK unavailable\\n");''','''      allOk &= ok;
      allRemoved &= removed;
    } else { allOk=false; allRemoved=false; }
    }
    logSerial.printf("BOOK end %d %d\\n", int(allOk), int(allRemoved));''')
change(activity,'  epub->setupCacheDir();\n  pagesUntilFullRefresh = 1;', '''  ImageBlock::clearRenderFailures();
  ImageBlock::setExtractor(epub.get(), [](void* ctx, const char* src, const char* dest) {
    return static_cast<Epub*>(ctx)->extractItemToFile(src, dest);
  });
  epub->setupCacheDir();
  pagesUntilFullRefresh = 1;''')
change(activity,'  for (unsigned i = 1; i <= 12; ++i) {','  for (unsigned i = 1; i <= 10; ++i) {')
change(activity,'    extern unsigned a4PreloadHits;\n    const auto beforeHits = a4PreloadHits;','    extern unsigned pageCheck;\n    pageCheck=0;')
change(activity,'int(predicted && a4PreloadHits==beforeHits+1),\n                     unsigned(uxTaskGetStackHighWaterMark(nullptr))','int(predicted), pageCheck')
change(driver,'unsigned a4PreloadHits = 0;','''#include <esp_rom_crc.h>
unsigned pageCheck=0;
unsigned a4PreloadHits = 0;''')
change(driver,'    const bool twoGrays = _fullTone && _gray3Light && _gray3Lighten;', '''    const bool twoGrays = _fullTone && _gray3Light && _gray3Lighten;
    if (twoGrays) pageCheck=esp_rom_crc32_le(esp_rom_crc32_le(esp_rom_crc32_le(0,_grayBase,n),_grayLsb,n),_grayMsb,n);''')
change(activity,'  const bool predictImages =','  extern bool predictIllustrations;\n  const bool predictImages = predictIllustrations &&')
change(activity,'  if (!p || (p->hasImages() && !canPredictImages())) return;', '''  extern bool predictIllustrations;
  if (!p || (p->hasImages() && (!predictIllustrations || !canPredictImages()))) return;''')
