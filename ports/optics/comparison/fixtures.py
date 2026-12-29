"""Prepare the very same Tidal Railway pages for both hardware drivers."""
from pathlib import Path
import hashlib
import numpy as np
import cv2 as cv

root = Path(__file__).resolve().parents[3]
target = root / 'build-host/targets'
out = root / 'build-host/comparison/pages.h'
out.parent.mkdir(parents=True,exist_ok=True)
with out.open('w') as f:
    print('#pragma once\nnamespace comparison {', file=f)
    print('constexpr size_t bytes = 552 * 768 / 8;', file=f)
    for device in ('CROSSPOINT', 'DISTRACTION'):
        print(f'#ifdef {device}_COMPARISON', file=f)
        print('static const uint8_t sheets[][bytes] = {',file=f)
        for color, ids in [('gray', range(5)), ('mono', range(3))]:
            for index in ids:
                page = cv.imread(str(target / f'{color}{index}.pgm'), 0)
                assert page.shape == (768,552)
                for raw in (page != 255, page == 128) if color == 'gray' else (page != 255,):
                    bits = np.rot90(raw) if device == 'CROSSPOINT' else raw
                    plane = np.packbits(bits)
                    assert plane.size == 52992
                    print('{', file=f)
                    for row in plane.reshape(-1,96):
                        print(','.join(map(str,row))+',', file=f)
                    print('},', file=f)
                print(device, color, index, hashlib.sha256(page.tobytes()).hexdigest()[:16])
        print('};\n#endif',file=f)
    print('}',file=f)
