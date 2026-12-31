"""Relate upper paper to the exact exposure counters in the firmware."""
from collections import defaultdict
from pathlib import Path
import re
import sys
import cv2 as cv
import numpy as np
from paper import measure_groups


def report(folder, log, complete=True):
    pairs = defaultdict(list)
    readings = []
    rows = defaultdict(list)
    events = re.findall(r'A4INK result hit=3 finish=(\d) fixes=(\d) cleanups=0 text_us=(\d+) last_us=(\d+) gap_us=(\d+) image_us=(\d+)\s+A4INK done key=(.) ok=1',log.read_text(errors='replace'))
    sequence = 'SsAaIibBaAsSiIBbBbIiAasS'
    assert sequence.startswith(''.join(e[-1] for e in events))
    if complete:
        assert len(events) == len(sequence) and 'A4INK end' in log.read_text(errors='replace')
    for i,(finish,fixes,total,last,gap,image,k) in enumerate(events):
        assert int(finish) == 2 + (k.upper() in 'SA')
        assert int(fixes) == int(k.islower())
        mixed = k.upper() in 'AB'
        path = folder/f'{log.stem}-{i:02}{k}.png'
        if not path.exists():
            if complete:
                raise FileNotFoundError(path)
            print('missing',i,k)
            continue
        frame = cv.imread(str(path),0)
        final = np.load(folder/f'page{5 if mixed else 0}.npy')[:712] != 255
        levels = np.fromfile(folder/('mixed.raw' if mixed else 'train.raw'),np.uint8).reshape(768,552)[:712]
        assert not levels[final].any()
        low = (levels > 0) & (levels < 4)
        high = levels >= 4
        residual = measure_groups(frame,final,(low,high))
        values = np.array([int(total)/3000,int(image)/1000,*residual])
        readings.append((k,values))
        rows[k].append(values)
    for key,values in sorted(rows.items()):
        print(key,len(values),np.round(np.median(values,axis=0),3))
    if complete:
        for (one,first),(two,second) in zip(readings[::2],readings[1::2]):
            assert one == two.swapcase()
            control,trial = (first,second) if one.isupper() else (second,first)
            pairs[one.upper()].append(np.abs(trial)-np.abs(control))
        all_pairs = np.vstack(list(pairs.values()))
        print('paired median change',np.round(np.median(all_pairs,axis=0),3))
        print('pairs with lower values',np.sum(all_pairs < 0,axis=0))
    return rows


if __name__ == '__main__':
    report(Path(sys.argv[1]),Path(sys.argv[2]))
