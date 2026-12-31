"""Use four different text layouts and the railway in light and mixed tones."""
from pathlib import Path
import sys
import re
import textwrap
import io
import zipfile
import cv2 as cv
import numpy as np


def write(targets, header):
    pages = [cv.imread(str(targets/f'gray{i}.pgm'),0) for i in range(3)]
    source = (targets.parents[1]/'main/generated/railway.cc').read_text()
    raw = bytes(map(int,source.split('[] = {')[1].split('}')[0].strip(' \n,').split(',')))
    book = zipfile.ZipFile(io.BytesIO(raw))
    for section in ('departure','low water'):
        body = book.read(f'Book/text/{section}.xhtml').decode().split('<body>')[-1]
        text = ' '.join(re.sub('<[^>]*>', ' ',body).split()).encode('ascii','replace').decode()
        layout = pages[0].copy()
        layout[65:648] = 255
        for j,line in enumerate(textwrap.wrap(text,36)[:16]):
            cv.putText(layout,line,(22,92+35*j),cv.FONT_HERSHEY_COMPLEX,0.63,0,1,cv.LINE_AA)
        pages.append(np.where(layout<80,0,np.where(layout<210,128,255)).astype(np.uint8))
    assert len({page.tobytes() for page in pages}) == 5
    mixed = pages[0].copy()
    rails = cv.imdecode(np.frombuffer(book.read('Book/railway.png'),np.uint8),0)
    art = cv.resize(rails,(496,155),interpolation=cv.INTER_AREA)
    mixed[135:315] = 255
    mixed[145:300,28:524] = np.where(art<45,0,np.where(art<225,128,255))
    dark = np.zeros_like(mixed,dtype=bool)
    dark[145:300,28:524] = (art>=45) & (art<132)
    assert dark.any()
    for i,frame in enumerate(pages+[mixed]):
        np.save(header.parent/f'page{i}.npy',frame)
    with header.open('w') as out:
        print('#pragma once\nnamespace comparison { constexpr size_t bytes = 52992;',file=out)
        print('static const uint8_t sheets[][bytes] = {',file=out)
        def plane(mask):
            print('{',file=out)
            for row in np.packbits(np.rot90(mask)).reshape(-1,96):
                print(','.join(map(str,row))+',',file=out)
            print('}',file=out)
        for page in pages+[mixed]:
            plane(page != 255)
            print(',',file=out)
            plane(page == 128)
            print(',',file=out)
        print('}; static const uint8_t dark[bytes] = ',file=out)
        plane(dark)
        print('; }',file=out)


if __name__ == '__main__':
    write(Path(sys.argv[1]),Path(sys.argv[2]))
