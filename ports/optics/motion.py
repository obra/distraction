"""Measure the appearance of new ink and disappearance of old ink on the glass."""
from collections import deque
from contextlib import contextmanager
import subprocess
import threading
import time

import cv2 as cv
import numpy as np

from glass import BOTTOM, CORNERS, H, W, follow_marks, marker_rows, Unusable


@contextmanager
def camera(executable, name, crop, lock=False):
    """Keep two seconds of cropped video in memory. No audio or video files."""
    _, _, width, height = crop
    frames = deque(maxlen=64)
    command = [executable, name, *map(str, crop)]
    if lock:
        command.append('--lock')
    with subprocess.Popen(command, stdout=subprocess.PIPE) as proc:
        def read():
            size = width*height+8
            while len(data := proc.stdout.read(size)) == size:
                timestamp = int.from_bytes(data[:8], 'little') / 1e6
                frames.append((timestamp, np.frombuffer(data, np.uint8, offset=8).reshape(height, width)))

        def recent():
            snapshot = list(frames)
            if not snapshot or not 0 <= time.monotonic()*1000-snapshot[-1][0] < 250:
                raise Unusable("Check camera clock and video stream")
            return snapshot

        thread = threading.Thread(target=read, daemon=True)
        thread.start()
        try:
            limit = time.monotonic()+10
            while len(frames) < 45 and time.monotonic() < limit and proc.poll() is None:
                time.sleep(.05)
            if proc.poll() in (5, 6):
                raise Unusable("Camera cannot lock exposure. Use paired relative measurements only")
            yield recent
        finally:
            proc.terminate()
            thread.join(timeout=2)


def contrast_masks(old, new, illustration=False):
    # Compare isolated strokes to adjacent paper to suppress lighting gradients.
    def mask(page, other, top=350, bottom=BOTTOM-76, edges=False):
        paper = cv.erode((other == 0).astype(np.uint8), np.ones((5, 5), np.uint8))
        tone = ((page > 0) & (page < .9)) if edges else page > .9
        ink = tone & (paper > 0)
        # The illustration above the body text can reach full contrast early.
        ink[:top] = ink[bottom:] = False
        ink[:, :30] = ink[:, -30:] = False
        if ink.sum() < 200:
            raise Unusable("Need distinct text on both pages")
        weights = ink.astype(np.float32) / ink.sum()
        return weights - cv.GaussianBlur(weights, (21, 21), 3)
    # The printed marks stay fixed throughout a turn. Compare ink to
    # paper within each one, excluding the rounded bezel and blurred edges.
    marks = np.zeros_like(old, dtype=np.float32)
    y, x = np.indices((64, 64))
    center = (x%8 >= 3) & (x%8 <= 4) & (y%8 >= 3) & (y%8 <= 4)
    for left, top in CORNERS:
        region = np.s_[top:top+64, left:left+64]
        inner = marker_rows(y//8, top)
        ink = center & inner & (old[region] > .9)
        paper = center & inner & (old[region] == 0)
        if not ink.any() or not paper.any():
            raise Unusable("Missing marker contrast")
        marks[region] = (ink/ink.sum() - paper/paper.sum())/4
    masks = [mask(old, new), mask(new, old), marks]
    if illustration:
        # The railway engraving sits between the heading and the body.
        masks.extend([mask(old, new, 160, 320), mask(new, old, 160, 320),
                      mask(new, old, edges=True)])
    return np.stack(masks).astype(np.float32)


def contrasts(image, transform, masks):
    page = cv.warpPerspective(image, np.asarray(transform), (W, H),
                              flags=cv.INTER_LINEAR | cv.WARP_INVERSE_MAP)
    return -(masks*page).sum(axis=(1, 2))


def motion(frames, start, transform, masks, previous, clean, anchor=None):
    """Normalize both contrasts using independent cleared references."""
    def pose(image):
        return transform if anchor is None else follow_marks(anchor, image, transform)
    samples = [(t-start, contrasts(image, pose(image), masks))
               for t, image in frames if -130 < t-start < 1050]
    if len(samples) < 24 or samples[0][0] > -35 or samples[-1][0] < 850:
        raise Unusable("Incomplete turn recording")
    times, values = map(np.asarray, zip(*samples))
    if np.diff(times).max() > 75 or np.diff(times).min() <= 0:
        raise Unusable("Camera dropped frames during turn")
    scale = np.array([previous[0]-clean[0], clean[1]-previous[1]])
    if scale.min() < 5:
        raise Unusable("Insufficient reference text contrast")
    normalized = (values[:, :2]-[clean[0], previous[1]])/scale
    if np.max(np.abs(np.median(normalized[times < 0], axis=0)-[1, 0])) > .3:
        raise Unusable("Incorrect start page or lighting change")
    old, new = normalized.T
    def first(mask):
        indices = np.flatnonzero(mask[:-1] & mask[1:] & (times[:-1] >= 0))
        return float(times[indices[0]]) if len(indices) else None
    # Preserve the original endpoint. A separate sensitivity measurement
    # divides out per-frame camera gain using the constant corner targets.
    if min(previous[2], clean[2], values[:, 2].min()) < 20:
        raise Unusable("Marker contrast lost during turn")
    start_ink = previous[:2]/previous[2]
    end_ink = clean[:2]/clean[2]
    span = (start_ink-end_ink)*[1, -1]
    if span.min() <= 0:
        raise Unusable("Inconsistent marker and text references")
    corrected = (values[:, :2]/values[:, 2:3] - [end_ink[0], start_ink[1]])/span
    prior, current = corrected.T
    extra = {}
    if len(masks)==6:
        # Report the illustration separately. Its large features should
        # never decide the reading threshold for the body text.
        scale = np.array([previous[3]-clean[3], clean[4]-previous[4]])
        if scale.min() >= 5:
            erased, ink = ((values[:, 3:5]-[clean[3], previous[4]])/scale).T
            extra['illustration_ms'] = first((abs(erased) <= .10) & (ink >= .85))
            extra['illustration_trace'] = np.column_stack([times, erased, ink]).round(4).tolist()
        # Relative edge/core contrast is a proxy for changing type weight.
        # Divide by simultaneous marker contrast for the solid-black test.
        # A stable reading must stay within tolerance through the last frame.
        edge_span = clean[5]/clean[2] - previous[5]/previous[2]
        if edge_span <= .01:
            raise Unusable("Insufficient gray edge contrast")
        edge = (values[:, 5]/values[:, 2]-previous[5]/previous[2])/edge_span
        weight = edge/np.maximum(.4, current)
        final = np.median(weight[-6:])
        core = np.median(current[-6:])
        readable = (abs(old) <= .10) & (new >= .85)
        steady = (abs(weight-final) <= .05) & (abs(current-core) <= .05)
        stable = np.logical_and.accumulate((steady & readable)[::-1])[::-1]
        crossing = first(readable)
        extra.update(stable_ms=first(stable), final_core=float(core), final_weight=float(final),
                     weight_trace=np.column_stack([times, weight]).round(4).tolist())
        if crossing is not None:
            after = times >= crossing
            extra.update(weight_change=float(np.max(abs(weight[after]-final))),
                         overshoot=float(np.max(current[after])-core))
    return dict(**extra, read_ms=first((abs(old) <= .10) & (new >= .85)),
                marker_gain=(values[:, 2]/clean[2]).round(4).tolist(),
                calibrated_trace=np.column_stack([times, corrected]).round(4).tolist(),
                calibrated_ms=first((abs(prior) <= .10) & (current >= .85)),
                ink_ms=first(new >= .85), clear_ms=first(abs(old) <= .10),
                trace=np.column_stack([times, normalized]).round(4).tolist())
