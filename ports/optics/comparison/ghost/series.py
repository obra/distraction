"""Summarize one interleaved hardware run, keeping each timing control separate."""
from collections import defaultdict
from pathlib import Path
import re
import sys
import cv2 as cv
import numpy as np
from measure import residuals


def series(log, photos):
    text = log.read_text(errors='replace')
    assert 'A4INK end' in text
    turns = re.findall(r'A4INK result settled=(\d) light=(\d) hit=1 finish=(\d) text_us=(\d+) gap_us=(\d+) image_us=(\d+)\s+A4INK done key=(.) ok=1',text)
    assert ''.join(t[-1] for t in turns) == 'AaBbbBaAaAbBSsiIiIsSsSIi'
    timings = defaultdict(list)
    contrast = defaultdict(list)
    for i,(settled,chart,finish,preview,gap,image,key) in enumerate(turns):
        assert settled == finish and int(settled) == (key.upper() in 'AS')
        assert int(chart) == (key.upper() in 'AB')
        timings[key].append([int(preview),int(gap),int(image)])
        path = photos / f'{log.stem}-{i:02}{key}.png'
        frame = cv.imread(str(path),0)
        assert frame.shape == (712,552)
        if int(chart):
            contrast[key].append(residuals(frame))
    for key in 'AaBbSsIi':
        print(key, 'median ms', np.round(np.median(timings[key],axis=0)/1000,2))
        if key not in contrast:
            continue
        # Keep signs in the spatial profile. Aggregate absolute differences
        # before taking the median so opposing errors do not cancel.
        data = np.array([[[[r[b,t,h] for h in (1,2)] for t in range(3)]
                         for b in range(4)] for r in contrast[key]])
        print('absolute older, recent by tone',np.round(np.median(abs(data),axis=(0,1)),2).tolist())
        print('recent signed by height',np.round(np.median(data[:,:,:,1],axis=0),2).tolist())


if __name__ == '__main__':
    series(Path(sys.argv[1]),Path(sys.argv[2]))
