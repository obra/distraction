"""A4 black endpoints, power-down, frontlight crossover and night reading."""
import argparse
import json
import time
from pathlib import Path

import cv2 as cv
import numpy as np

from glass import BOTTOM, W, H, Unusable, follow_marks
from motion import camera, contrast_masks, contrasts, motion
from run import BUILD, Session, transport

BANKS = ('held-eight', 'tail', 'solid', 'lead', 'short', 'split', 'brief')


def targets():
    result = []
    for i in range(5):
        image = cv.imread(str(BUILD/'targets'/f'night{i}.pgm'), 0)
        if image is None or image.shape != (H, W):
            raise Unusable('Build the night targets first')
        result.append(1-image.astype(np.float32)/255)
    return result


def panel(image, pose):
    return cv.warpPerspective(image, np.asarray(pose), (W, BOTTOM),
                              flags=cv.INTER_LINEAR | cv.WARP_INVERSE_MAP)


def patches(raw, old, new):
    # The 8x8 chart repeats all four transitions in each group of rows.
    # Keep raw luma so normalizing against a fading black cannot hide it.
    y, x = np.mgrid[118:636:69, 66:516:60]
    samples = np.array([np.median(raw[j-16:j+16, i-16:i+16])
                        for i, j in zip(x.flat, y.flat)]).reshape(x.shape)
    values = {}
    for prior in (0, 1):
        for goal in (0, 1):
            group = samples[(old[y, x] == prior) & (new[y, x] == goal)]
            if len(group) != 16:
                raise Unusable('Need all four chart transitions')
            name = ('held_' if prior == goal else 'new_') + ('black' if goal else 'white')
            values[name] = float(np.median(group))
    values['span'] = values['new_white']-values['new_black']
    values['gap'] = values['new_black']-values['held_black']
    values['black_white'] = values['new_black']/max(values['new_white'], 1)
    return values


def curve(frames, before, pose, old, new, start, complete):
    trace = []
    for timestamp, frame in frames:
        if start-85 <= timestamp <= complete+850:
            image = panel(frame, follow_marks(before, frame, pose))
            trace.append(dict(ms=round(timestamp-start, 2), **patches(image, old, new)))
    if (len(trace) < 12 or trace[0]['ms'] > 0 or
            trace[-1]['ms'] < complete-start+700 or
            np.max(np.diff([r['ms'] for r in trace])) > 90):
        raise Unusable('Incomplete settling curve')
    return trace


def summarize(rows):
    def median(group, column):
        return float(np.median([r[column] for r in group]))
    full = median([r for r in rows if r['label'] in ('full', 'reset')], 'span')
    banks = {}
    for name in BANKS:
        pair = [r for r in rows if r['label'] == name]
        banks[name] = dict(fraction_of_full=median(pair, 'span')/full,
                           worst_gap=max(abs(r['gap']) for r in pair))
    effects = []
    lamps = [r for r in rows if r['label'] == 'lamp']
    for level, warmth in sorted({(r['strength'], r['warmth']) for r in lamps}):
        def ratio(drive, view):
            return median([r for r in lamps if (r['strength'], r['warmth'], r['drive'], r['view']) ==
                           (level, warmth, drive, view)], 'black_white')
        off = ratio(0, 0)
        effects.append(dict(level=level, warmth=warmth, writing=ratio(level, 0)-off,
                            viewing=ratio(0, level)-off, both=ratio(level, level)-off))
    retained = [r for r in rows if r['label'] == 'retention']
    return dict(banks=banks, lamp=effects,
                retention_change=median(retained[-2:], 'black_white')-median(retained[:2], 'black_white'))


def ghost(raw, clean, old, new):
    # Compare former letters against nearby dark background on the same
    # sheet. Use a cleared reference to remove texture from the new type.
    background = cv.erode((new[:BOTTOM] > .99).astype(np.uint8), np.ones((7, 7), np.uint8)).astype(bool)
    background[:95] = background[620:] = False
    old_text = background & (old[:BOTTOM] == 0)
    plain = background & (old[:BOTTOM] == 1)
    if old_text.sum() < 200 or plain.sum() < 1000:
        raise Unusable('Need distinct old white lettering')
    delta = raw.astype(np.float32)-clean
    return float(delta[old_text].mean()-delta[plain].mean())


def run(session, crop=None, *, lock=True, align_only=False):
    pages = targets()
    send = session.link.send
    send('contrast', -1)
    send('reference 0', 0)
    send('idle', 0)
    if session.live:
        with camera(BUILD/'a4-camera', session.camera, crop, lock=lock) as frames:
            session.frames = frames
            session.log(type='exposure', locked=lock)
            return measure(session, pages, align_only)
    return measure(session, pages, align_only)


def measure(session, pages, align_only):
    send = session.link.send
    session.capture('alignment', pages[0])
    # Periodic charts are ambiguous when an A4 bezel clips a marker.
    # Start from the printed page and follow the same fiducials.
    session.pose = session.quality['transform']
    initial = session.quality['contrast']
    if session.live:
        time.sleep(.35)
    session.capture('repeat', pages[0])
    if abs(session.quality['contrast']/initial-1) > .08:
        raise Unusable('Unstable alignment contrast')
    if align_only:
        return
    data = []

    def capture(label, page, **details):
        session.capture(label, pages[page])
        raw = panel(session.frame, session.quality['transform'])
        if not cv.imwrite(str(session.directory/f'{session.index:03d}-{label}-raw.png'), raw):
            raise OSError(label)
        if page >= 3:
            stats = patches(raw, pages[7-page], pages[page])
            if stats['span'] < 35 or stats['new_white'] >= 253 or stats['new_black'] <= 2:
                raise Unusable('Chart clipped or too little contrast')
            data.append(dict(label=label, page=page, **details, **stats))
            session.log(type='patches', **data[-1])
        return raw

    def present(page, label, **details):
        before, pose = session.frame, session.quality['transform']
        send(f'turn {page}', page)
        start, complete = session.link.sent, time.monotonic()*1000
        idle = send('idle', page)
        if session.live:
            if int(idle['power_ms']) < 500:
                raise Unusable('Idle power-off not observed')
            time.sleep(.19)
            if label in BANKS:
                trace = curve(session.frames(), before, pose, pages[7-page], pages[page], start, complete)
                session.log(type='settling', bank=label, page=page, return_ms=complete-start,
                            power_off_after_refresh_ms=int(idle['power_ms']), trace=trace)
        capture(label, page, **details)

    send('reference 3', 3)
    send('idle', 3)
    capture('full', 3)
    for bank, name in enumerate(BANKS, 1):
        send(f'bank {bank}')
        for page in (4, 3):
            present(page, name)

    # Restore a reference before the balanced turns. Repeat the same
    # transition with light present at write time or at observation only.
    send('reference 3', 3)
    send('idle', 3)
    capture('reset', 3)

    def lamp(level, warmth):
        send(f'lamp {level} {warmth}')
        if session.live:
            time.sleep(.65)

    for level, warmth in ((12, 0), (12, 100), (32, 100), (32, 0)):
        for drive in (0, level):
            lamp(drive, warmth)
            send('turn 4', 4)
            send('idle', 4)
            for view in (drive, level-drive, drive):
                lamp(view, warmth)
                capture('lamp', 4, drive=drive, view=view, strength=level, warmth=warmth)
            lamp(0, warmth)
            send('turn 3', 3)
            send('idle', 3)
    for i in range(12):
        present(4-i%2, 'retention', step=i+1)
    # A clear reference for each text page includes AA and a real book image.
    references = []
    for i in (1, 0):
        session.pose = None
        send(f'reference {i}', i)
        send('idle', i)
        capture('clean', i)
        references.append((session.frame, session.quality['transform']))
    before, pose = references[1]
    session.pose = pose
    send('stage 1')
    send('idle', 0)
    if int(send('turn 1', 1)['hit']) != 1:
        raise Unusable('Lost page prediction')
    start = session.link.sent
    send('idle', 1)
    if session.live:
        time.sleep(.37)
        masks = -contrast_masks(1-pages[0], 1-pages[1], True)
        baseline = [contrasts(frame, transform, masks) for frame, transform in references]
        reading = motion(session.frames(), start, np.asarray(pose), masks, baseline[1], baseline[0], before)
        session.log(type='night-turn', **reading)
    clean = panel(*references[0])
    predicted = capture('predicted', 1)
    send('burst 0 1 8 40', 1)
    send('idle', 1)
    burst = capture('after-burst', 1)
    report = dict(synthetic=not session.live, samples=data, summary=summarize(data),
                  old_text_luma=dict(predicted=ghost(predicted, clean, pages[0], pages[1]),
                                     burst=ghost(burst, clean, pages[0], pages[1])))
    (session.directory/'contrast.json').write_text(json.dumps(report, indent=2, allow_nan=False))
    return report


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description='Offline contrast sequence')
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    args.out.mkdir(parents=True)
    with transport(None) as stream:
        options = argparse.Namespace(port=None, camera=None, version='simulator')
        simulator = Session(stream, options, args.out)
        result = run(simulator)
        simulator.link.send('finish')
        print(len(result['samples']), 'synthetic chart measurements')
