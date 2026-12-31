"""Measure only the strip between the upper markers when the base has glare."""
from pathlib import Path
from collections import defaultdict
import sys
import cv2 as cv
import numpy as np
from patches import cells


def upper(frame):
    marks = np.hstack([frame[10:54,x+10:x+54] for x in (64,424)])
    low,high = np.percentile(marks,[10,95])
    if high-low < 32:
        raise ValueError('Weak top reference')
    rows = defaultdict(dict)
    for band,y,x,h,history,tone in cells():
        if band == 0:
            rows[y,(x-24)//84,tone][history] = frame[y+5:y+h-5,x+7:x+21].mean()
    return [[np.median([100*(v[0]-v[t])/(high-low)
                        for (_,_,color),v in rows.items() if color==target and len(v)==3])
             for t in (1,2)] for target in range(3)]


if __name__ == '__main__':
    folder,stem = sys.argv[1:]
    for k in 'AaBb':
        files = sorted(Path(folder).glob(f'{stem}-??{k}.png'))
        assert len(files)==3
        values = np.array([upper(cv.imread(str(f),0)) for f in files])
        print(k,'abs',np.round(np.median(abs(values),axis=0),2).tolist(),
              'signed',np.round(np.median(values,axis=0),2).tolist())
