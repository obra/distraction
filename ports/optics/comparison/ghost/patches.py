"""Three independent prior states and three final tones across the panel."""
from pathlib import Path
import sys
import cv2 as cv
import numpy as np

def cells():
    # Keep all four registration marks. The strip between the upper marks
    # includes paper previously excluded by the page comparison.
    for band, top in enumerate((12, 116, 304, 516)):
        for row in range(3):
            for col in range(18):
                x = 24 + 28 * col
                if band == 0 and (x < 136 or x + 28 > 416):
                    continue
                y = top + row * (16 if band == 0 else 36)
                h = 16 if band == 0 else 36
                history = (col + row + band) % 3
                tone = (col // 3 + row + band) % 3
                yield band, y, x, h, history, tone

def panels(page):
    panels = np.full((3, 768, 552), 255, np.uint8)
    for y in (0,648):
        for x in (64,424):
            panels[:,y:y+64,x:x+64] = page[y:y+64,x:x+64]
    for _, y, x, h, history, tone in cells():
        panels[0,y:y+h,x:x+28] = (255, 192, 128)[tone]
        if history:
            panels[history,y:y+h,x:x+28] = 0
    return panels

def write(targets, output):
    pages = [cv.imread(str(targets / f'gray{i}.pgm'),0) for i in range(3)]
    with output.open('w') as out:
        print('#pragma once\nnamespace comparison { constexpr size_t bytes = 52992;',file=out)
        print('static const uint8_t sheets[][bytes] = {',file=out)
        for page in pages + list(panels(pages[0])):
            for bits in (page != 255, (page == 128) | (page == 192)):
                plane = np.packbits(np.rot90(bits))
                assert plane.size == 52992
                print('{',file=out)
                for row in plane.reshape(-1,96):
                    print(','.join(map(str,row))+',',file=out)
                print('},',file=out)
        dark = np.packbits(np.rot90(panels(pages[0])[0] == 128))
        print('}; static const uint8_t dark[bytes] = {', file=out)
        for row in dark.reshape(-1,96):
            print(','.join(map(str,row))+',',file=out)
        print('}; }',file=out)

if __name__ == '__main__':
    write(Path(sys.argv[1]),Path(sys.argv[2]))
