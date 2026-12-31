"""Explore retained lettering above the illustration using the two prior masks."""
from pathlib import Path
import sys
import cv2 as cv
import numpy as np


def measure(frame, final, older, recent):
    return measure_groups(frame,final,(older & ~recent, recent & ~older, recent & older))


def measure_groups(frame, final, groups):
    def dilate(mask, size):
        return cv.dilate(mask.astype(np.uint8), np.ones((size,size),np.uint8)) != 0

    def blur(values):
        return cv.GaussianBlur(values.astype(np.float32),(0,0),9)

    valid = ~dilate(final,9)
    valid[:12] = False
    valid[209:] = False
    valid[:,:24] = False
    valid[:,-24:] = False
    paper = valid & ~dilate(np.logical_or.reduce(groups),5)
    weight = blur(paper)
    reference = blur(paper * frame) / np.maximum(weight,0.01)
    marks = np.hstack([frame[10:54,x+10:x+54] for x in (64,424)])
    low,high = np.percentile(marks,[10,95])
    if high-low < 32:
        raise ValueError('Weak top reference')
    darkness = 100*(reference-frame)/(high-low)
    return [float(darkness[valid & (weight > 0.04) & mask].mean()) for mask in groups]


if __name__ == '__main__':
    targets, folder, stem = sys.argv[1:]
    pages = [cv.imread(str(Path(targets)/f'gray{i}.pgm'),0)[:712] != 255 for i in range(3)]
    for k in 'SsIi':
        crops = sorted(Path(folder).glob(f'{stem}-??{k}.png'))
        assert len(crops) == 3
        values = [measure(cv.imread(str(f),0),*pages) for f in crops]
        print(k,'older, recent, both',np.round(np.median(values,axis=0),2))
