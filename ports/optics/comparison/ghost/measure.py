"""Compare the same final tone across different prior ink in nearby cells."""
from collections import defaultdict
from pathlib import Path
import sys
import cv2 as cv
import numpy as np
from patches import cells


def residuals(image):
    # Compare against adjacent paper with the same target tone. For each
    # band normalize by the interpolated local contrast of the fiducials.
    spans = []
    for y in (0, 648):
        samples = np.hstack([image[y+10:y+54,x+10:x+54] for x in (64,424)])
        low, high = np.percentile(samples, [10, 95])
        spans.append(high-low)
    if min(spans) < 32:
        raise ValueError(f'Weak reference marks {spans}')
    triples = defaultdict(dict)
    for band, y, x, h, history, tone in cells():
        group = (band, y, (x-24)//84, tone)
        triples[group][history] = image[y+5:y+h-5,x+7:x+21].mean()
    results = defaultdict(list)
    for (band, y, _, tone), samples in triples.items():
        if len(samples) != 3:
            continue
        span = np.interp(y,[32,680],spans)
        for history in (1,2):
            results[band,tone,history].append(100*(samples[0]-samples[history])/span)
    return {k:np.median(v) for k,v in results.items()}


if __name__ == '__main__':
    groups = defaultdict(list)
    for f in sorted(Path(sys.argv[1]).glob('ghost-*-??[AaBb].png')):
        groups[f.stem[-1]].append(residuals(cv.imread(str(f),0)))
    for mode, rows in sorted(groups.items()):
        print(mode,len(rows),'white, light, dark. Each pair is older then recent')
        for band in range(4):
            print(band, *[round(float(np.median([r[band,t,h] for r in rows])),2)
                         for t in range(3) for h in (1,2)])
