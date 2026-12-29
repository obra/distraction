"""Compare A4 black-on-white text against a cleared page in each mode."""
import argparse
import json
import time
from pathlib import Path

import cv2 as cv
import numpy as np

from contrast import panel
from glass import BOTTOM, Unusable, score, target
from motion import camera, contrast_masks, contrasts, motion
from run import BUILD, Session, transport

MODES = ('direct-gray', 'dark-text', 'deep-ink', 'dark-deep')


def pages(dark):
    return [target(BUILD/'targets', True, i, dark=dark) for i in range(5)]


def measure(raw, clean, old, new):
    # Use camera luma in the body, away from the engraving and markers.
    # Marker normalization alone can hide ink fading along with the marks.
    body = np.s_[350:BOTTOM-76, 30:-30]
    prior, goal = old[body], new[body]
    paper = cv.erode((goal == 0).astype(np.uint8), np.ones((5, 5), np.uint8)).astype(bool)
    blank = paper & (prior == 0)
    ink = (goal == 1) & (prior == 0)
    gray = paper & (prior > 0) & (prior < 1)
    black = paper & (prior == 1)
    if min(m.sum() for m in (blank, ink, gray, black)) < 100:
        raise Unusable('Need isolated lettering, edges and blank paper')
    delta = raw[body].astype(np.float32)-clean[body]
    shift = np.median(delta[blank])
    return dict(core_loss=float(delta[ink].mean()-shift),
                black_ghost=float(shift-delta[black].mean()),
                gray_ghost=float(shift-delta[gray].mean()),
                body_contrast=float(raw[body][blank].mean()-raw[body][goal > 0].mean()),
                paper_shift_luma=float(shift))


def compare(session, index):
    name = MODES[index]
    page, old = pages(index in (1, 3))[:2]
    send = session.link.send

    def capture(label, expected):
        seen = session.capture(f'{name}-{label}', expected)
        pose = session.quality['transform']
        raw = panel(session.frame, pose)
        if not cv.imwrite(str(session.directory/f'{name}-{label}-raw.png'), raw):
            raise OSError(label)
        return seen, raw

    session.pose = None
    clean, baseline = capture('clean', page)
    masks = contrast_masks(old, page, True)
    target = contrasts(session.frame, session.quality['transform'], masks)
    send('reference 1', 1)
    send('idle', 1)
    capture('source', old)
    previous = session.frame
    pose = session.pose = session.quality['transform']
    source = contrasts(previous, pose, masks)
    send('stage 0', 1)
    send('idle', 1)
    turn = send('turn 0', 0)
    start = session.link.sent
    if turn['hit'] != '1' or turn['pending'] != '1':
        raise Unusable('Expected a staged progressive turn')
    send('idle', 0)
    if session.live:
        time.sleep(.37)
        frames = session.frames()
    results = []
    for label, rounds, gap in [('predicted', 0, 0), ('burst', 1, 40), ('settled', 3, 600)]:
        for _ in range(rounds):
            send(f'burst 1 0 8 {gap}', 0)
            send('idle', 0)
        seen, raw = capture(label, page)
        error = score(seen, clean, old, page)
        if error['noise'] > .075 or abs(error['paper_shift']) > .08:
            raise Unusable('Unstable lighting or paper level')
        row = dict(mode=name, sample=label, **measure(raw, baseline, old, page), **error)
        if session.live and label == 'predicted':
            timing = motion(frames, start, np.asarray(pose), masks, source, target, previous)
            session.log(type='day-motion', mode=name, **timing)
            for key in ('read_ms', 'stable_ms', 'weight_change', 'illustration_ms'):
                row[key] = timing.get(key)
        session.log(type='day-reading', **row)
        results.append(row)
    return results


def run(session, crop=None, *, lock=False):
    def reference(index):
        session.link.send(f'day {index}', -1)
        session.link.send('reference 0', 0)
        session.link.send('idle', 0)

    def study():
        samples = []
        for index in range(len(MODES)):
            if index:
                reference(index)
            samples.extend(compare(session, index))
        report = dict(synthetic=not session.live, samples=samples)
        (session.directory/'daylight.json').write_text(json.dumps(report, indent=2, allow_nan=False))
        return report

    reference(0)
    if session.live:
        with camera(BUILD/'a4-camera', session.camera, crop, lock=lock) as frames:
            session.frames = frames
            session.log(type='exposure', locked=lock)
            return study()
    return study()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description='Offline A4 black-on-white comparison')
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    args.out.mkdir(parents=True)
    with transport(None) as stream:
        settings = argparse.Namespace(port=None, camera=None, version='simulator')
        simulator = Session(stream, settings, args.out)
        result = run(simulator)
        simulator.link.send('finish')
        print(len(result['samples']), 'synthetic reading measurements')
