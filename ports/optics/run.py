"""Run a finite A4 measurement. Default to a local process and synthetic light."""
import argparse
import contextlib
import json
import os
from pathlib import Path
import re
import select
import subprocess
import time

import cv2 as cv
import numpy as np

from glass import BOTTOM, follow_marks, register, residuals, score, stripe_components, stripe_line, stripe_text, target, Unusable
from simulate import photograph, Pigment
from motion import camera, contrast_masks, contrasts, motion

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / 'build-host'
# Mode, frame choice (0, 17, 20 and 24 are direct drives), idle delay in ms.
DIRECT = (0, 17, 20, 24)
CONTROL = [(1, 0, 80), (1, 12, 80), (1, 17, 80), (0, 0, 80), (0, 8, 80)]
SWEEP = [(1, i, 80) for i in (8, 10, 12, 14)] + [(1, 12, 40), (1, 12, 160),
                                                 (0, 6, 80), (0, 10, 80)]


def still(camera):
    # AVFoundation only delivers video to this short-lived process. Use one
    # frame after exposure settles. No raw camera data goes to disk.
    data = subprocess.run([
        'ffmpeg', '-nostdin', '-loglevel', 'error', '-f', 'avfoundation',
        '-framerate', '30', '-video_size', '1920x1080', '-pixel_format', 'uyvy422',
        '-i', camera + ':none', '-ss', '1.2', '-an', '-frames:v', '1',
        '-c:v', 'png', '-f', 'image2pipe', 'pipe:1'
    ], check=True, stdout=subprocess.PIPE, timeout=12).stdout
    image = cv.imdecode(np.frombuffer(data, np.uint8), cv.IMREAD_GRAYSCALE)
    if image is None:
        raise Unusable("No camera frame")
    return image


@contextlib.contextmanager
def transport(port):
    if port:
        import serial
        from serial.tools.list_ports import comports
        candidates = [p.device for p in comports() if (p.vid,p.pid) == (0x303a,0x1001)]
        if candidates != [port]:
            raise RuntimeError("Expected the specified A4 as the sole ESP USB device")
        wire = serial.Serial(None, 115200, timeout=1, write_timeout=2, exclusive=True)
        wire.dtr = wire.rts = False
        wire.port = port
        with wire:
            yield wire, wire
    else:
        with subprocess.Popen([BUILD/'a4-optics'], stdin=subprocess.PIPE,
                              stdout=subprocess.PIPE, bufsize=0) as sim:
            try:
                yield sim.stdout, sim.stdin
            finally:
                sim.stdin.close()
                sim.wait(timeout=5)


class Link:
    def __init__(self, streams, version, log):
        self.reader, self.writer = streams
        self.log = log
        self.buffer = b''
        self.version = version
        ready = self.request(0, 'status')
        if ready.get('version') != version:
            raise RuntimeError("Wrong diagnostic version")
        self.seq = int(ready['next'])
        self.connected = True

    def request(self, seq, message):
        packet = f'lab {seq} {message}\n'.encode()
        # With double-digit drive counts the idle reply can fill a 64-byte
        # USB packet. Queue a read-only status line to end the transfer
        # with a short packet and verify that the trial is still in sync.
        if message=='idle':
            packet += b'lab 0 status\n'
        self.sent = time.monotonic()*1000
        if self.writer.write(packet) != len(packet):
            raise RuntimeError("Incomplete USB command")
        self.writer.flush()
        deadline = time.monotonic()+25
        reply = self.read_reply(seq, message, deadline)
        if message=='idle':
            status = self.read_reply(0, 'status', deadline)
            if status.get('version')!=self.version or status.get('next')!=str(seq+1):
                raise RuntimeError("Diagnostic changed during idle")
        self.log(type='ack', seq=seq, command=message, **reply)
        return reply

    def read_reply(self, seq, message, deadline):
        while time.monotonic() < deadline:
            if b'\n' not in self.buffer:
                if not select.select([self.reader], [], [], 1)[0]:
                    continue
                block = os.read(self.reader.fileno(), 2048)
                if not block or len(self.buffer)>4096:
                    raise RuntimeError("Lost panel console")
                self.buffer += block
                continue
            raw, self.buffer = self.buffer.split(b'\n', 1)
            line = raw.decode(errors='replace').strip()
            if any(x in line for x in ('LAB aborted', 'unconfirmed', 'confirmed=0',
                                       'Guru Meditation', 'ESP-ROM:', 'Rebooting')):
                raise RuntimeError("Display run interrupted")
            if 'Panel: wave=' in line or 'Panel: refine ' in line:
                self.log(type='timing', line=line.split('Panel: ')[1])
            if not line.startswith("LAB "):
                continue
            expected = f'LAB {seq} ' + ('ok ' if seq else 'ready ')
            if not line.startswith(expected):
                raise RuntimeError("Unexpected response sequence")
            return dict(x.split('=', 1) for x in line[len(expected):].split())
        raise TimeoutError(message)

    def send(self, message, page=None):
        # An unacknowledged page may already be on the glass. Never retry a
        # command or send a follow-up to a controller that may have reset.
        self.connected = False
        reply = self.request(self.seq, message)
        self.connected = True
        self.seq += 1
        self.page = int(reply['page'])
        if page is not None and self.page != page:
            raise RuntimeError("Wrong page returned")
        if message=='idle' and reply['pending']!='0':
            raise RuntimeError("Unfinished refinement")
        return reply


class Session:
    def __init__(self, stream, options, directory):
        self.live = bool(options.port)
        self.camera = options.camera
        self.directory = directory
        self.index = 0
        self.frames = None
        self.pose = None
        self.link = Link(stream, options.version, self.log)

    def log(self, **record):
        with (self.directory/'events.jsonl').open('a') as out:
            print(json.dumps(dict(time=time.time(), **record), allow_nan=False), file=out)

    def capture(self, label, expected, synthetic=None):
        # Sample a stationary sheet again if the camera was reframing.
        # A failed timing trace is never retried or shifted.
        for attempt in range(3):
            try:
                return self.still_page(label, expected, synthetic)
            except Unusable as exc:
                if not self.live or not self.frames or attempt==2:
                    raise
                self.log(type='unstable', label=label, reason=str(exc))
                time.sleep(.35)

    def still_page(self, label, expected, synthetic):
        self.index += 1
        if self.frames:
            frames = self.frames()[-5:]
            frame = np.mean([f for _, f in frames], axis=0).round().astype(np.uint8)
        elif self.live:
            frame = still(self.camera)
        else:
            frame = photograph(expected if synthetic is None else synthetic, self.index)
        pose = follow_marks(self.frame, frame, self.pose) if self.pose is not None else None
        normalized, quality = register(frame, expected, pose)
        if self.live and self.frames:
            # Averaging moving text can lower the reference contrast even
            # when every marker on the averaged image still decodes.
            corners = np.float32([[[0, 0], [551, 0], [551, BOTTOM-1], [0, BOTTOM-1]]])
            poses = [follow_marks(frame, sample, quality['transform']) for _, sample in frames]
            points = [cv.perspectiveTransform(corners, matrix)[0] for matrix in poses]
            drift = float(np.linalg.norm(np.ptp(points, axis=0), axis=1).max())
            if drift > 1:
                raise Unusable(f"Display moved {drift:.2f} pixels during capture")
            quality['drift'] = drift
        if pose is not None:
            self.pose = pose
        self.frame = frame
        self.quality = quality
        name = f'{self.index:03d}-{label}.png'
        pixels = np.clip(255*(1-normalized[:BOTTOM]), 0, 255).astype(np.uint8)
        if not cv.imwrite(str(self.directory/name), pixels):
            raise OSError(name)
        self.log(type='capture', image=name, **quality)
        print(name, 'match %.3f' % quality['match'], flush=True)
        return normalized

    def profile(self, gray, first, delay, *edges):
        self.link.send(f'waveform {gray} {first} {delay}', -1)
        self.edges = edges
        if edges:
            balance = edges[-1] if isinstance(edges[-1], (tuple, list)) else None
            lift, redraw, *trim = edges[:-1] if balance is not None else edges
            self.link.send(f'edges {lift} {redraw}', -1)
            if trim:
                amount, *border = trim
                self.link.send(f'trim {amount}', -1)
                if border:
                    side, *solid = border
                    self.link.send(f'border {side}', -1)
                    if solid:
                        ink, release = solid
                        self.link.send(f'solid {ink} {release}', -1)
            if balance is not None:
                paper, middle, unfinished, short_ink = balance
                self.link.send(f'balance {paper} {middle} {unfinished} {short_ink}', -1)
        self.pose = None
        self.pages = [target(BUILD/'targets', gray, i) for i in range(5)]
        self.profile_id = (gray, first, delay)

    def reference(self, page):
        self.link.send(f'reference {page}', page)
        self.link.send('idle', page)
        return self.capture('reference', self.pages[page])

    def align(self, levels=()):
        self.profile(1, 0, 80)
        self.link.send('reference 0', 0)
        self.link.send('idle', 0)
        if levels:
            # Keep the target unchanged while the camera adjusts. Reject
            # clipped paper and dim marks just as for an actual measurement.
            choices = []
            for level in levels:
                self.link.send(f'light {level}', 0)
                time.sleep(1.6)
                try:
                    self.capture('illumination', self.pages[0])
                    choices.append((self.quality['contrast'], level))
                except Unusable as exc:
                    self.log(type='illumination', level=level, reason=str(exc))
            if not choices:
                raise Unusable("No usable illumination for the reference")
            contrast, selected = max(choices)
            self.link.send(f'light {selected}', 0)
            self.log(type='lamp', level=selected, contrast=contrast)
            time.sleep(2)
        clean = self.capture('reference', self.pages[0])
        if self.frames:
            time.sleep(.3)
        repeat = self.capture('repeat', self.pages[0])
        noise = score(repeat, clean, self.pages[1], self.pages[0])
        self.log(type='repeatability', **noise)
        print("Clean repeat, 95th percentile paper difference %.3f" % noise['noise'])
        if noise['noise']>.055 or abs(noise['black_to_white'])>.01:
            raise Unusable("Unstable control. Check lighting and focus")
        return repeat

    def depth_cycle(self, clean, steps):
        # Take every clear before the sequence. Never reset pigment history
        # between settings, including when the forecast is deliberately wrong.
        self.profile(1, 18, 80, 3, 2, 2, 1)
        page, old = self.pages[:2]
        masks = contrast_masks(old, page, illustration=True)
        reference = contrasts(self.frame, self.quality['transform'], masks)
        prior = self.reference(1)
        previous = contrasts(self.frame, self.quality['transform'], masks)
        if any(step[0] in ('refined', 'rapid') for step in steps):
            self.pose = self.quality['transform']
            chart = self.reference(4)
            self.pose = None
        self.link.send('depth 1 18 24')
        self.link.send('turn 0', 0)
        self.link.send('idle', 0)
        rejected = 0
        prepared = None
        for pair, (kind, ink, paper, forecast, *pigment) in enumerate(steps, 1):
            if prepared is not None and kind not in ('text', 'staged'):
                raise ValueError("A source needs a timed return")
            if len(pigment) not in ((0, 4, 5) if ink=='reader' else (0, 2, 3)):
                raise ValueError("Expected leading pulse, history correction and optional onset")
            drive = ' '.join(map(str, (ink, paper, *pigment)))
            self.profile_id = (1, 18 if ink else 0, 0 if ink=='reader' and paper>=4 else 80)
            self.edges = (ink, paper, forecast, *pigment) if ink else ()
            reader = ink=='reader'
            command = drive if reader else f'depth {forecast} {drive}'
            self.link.send(command)
            try:
                if kind in ('refined', 'rapid'):
                    self.pose = self.quality['transform']
                    self.measure(pattern=True, round_trip=kind=='refined', clean=chart,
                                 after=None if reader else f'depth 3 {drive}', check_text=reader)
                elif kind in ('text', 'staged', 'source'):
                    self.pose = None
                    if prepared is None:
                        source = self.link.send('turn 1', 1)
                        if bool(int(source['pending'])) != bool(ink):
                            raise RuntimeError("Unexpected drive during conditioning")
                        self.link.send('idle', 1)
                        prepared = self.edges
                    if kind=='source':
                        continue
                    source_edges, prepared = prepared, None
                    if not reader:
                        self.link.send(f'depth 1 {drive}', 1)
                    original = self.capture('conditioned', old)
                    self.log(type='source', pair=pair, edges=self.edges, **score(original, prior, page, old))
                    condition = 'cycle-staged' if kind=='staged' else 'cycle-wake' if ink else 'cycle'
                    self.turn(condition, original, masks, previous, [], pair, clean, reference,
                              source_edges=source_edges)
                else:
                    raise ValueError("Expected text pairs followed by chart pairs")
                rejected = 0
            except Unusable as exc:
                self.log(type='rejected', pair=pair, condition=kind, edges=self.edges, reason=str(exc))
                rejected += 1
                if rejected >= 3:
                    raise
                if self.link.page==1:
                    self.link.send('turn 0', 0)
                    self.link.send('idle', 0)

        if prepared is not None:
            raise ValueError("Missing return after source")

    def cycle(self, condition):
        # A full reference resets the pigment history under test. Use the
        # same two independent references for four consecutive round trips.
        if condition not in ('cycle', 'cycle-staged', 'cycle-wake'):
            raise ValueError(condition)
        page, old = self.pages[:2]
        masks = contrast_masks(old, page)
        self.reference(1)
        previous = contrasts(self.frame, self.quality['transform'], masks)
        clean = self.reference(0)
        reference = contrasts(self.frame, self.quality['transform'], masks)
        for pair in range(1, 5):
            source = self.link.send('turn 1', 1)
            if bool(int(source['pending'])) != (self.profile_id[1] not in DIRECT):
                raise RuntimeError("Unexpected clear during conditioning")
            self.link.send('idle', 1)
            original = self.capture('conditioned', old)
            self.turn(condition, original, masks, previous, [], pair, clean, reference)

    def timed(self, condition):
        _, first, _ = self.profile_id
        series = condition in ('series', 'series-staged', 'series-wake')
        if not series and condition not in ('wake','probe1','probe2','rested','staged','miss',
                                             'warm','warm-staged','burst','burst-staged'):
            raise ValueError(condition)
        rapid = condition.startswith('burst')
        page, old = self.pages[:2]
        masks = contrast_masks(old, page)
        original = self.reference(1)
        previous = contrasts(self.frame, self.quality['transform'], masks)
        if rapid:
            self.link.send('reference 0', 0)
            self.link.send('burst 2 1 8 40', 1)
        prior_turns = []
        if series:
            # Let every correction finish. The ninth turn is the last one
            # before the regular ten-page cleanup, including prediction hits.
            self.link.send('reference 0', 0)
            for target_id in [2, 1]*4:
                reply = self.link.send(f'turn {target_id}', target_id)
                if bool(int(reply['pending'])) != (first not in DIRECT):
                    raise RuntimeError("Unexpected clear during reading sequence")
                prior_turns.append(reply)
                self.link.send('idle', target_id)
            original = self.capture('settled', old)
        self.turn(condition, original, masks, previous, prior_turns)

    def turn(self, condition, original, masks, previous, prior_turns, pair=None, clean=None,
             reference=None, source_edges=None):
        _, first, _ = self.profile_id
        page, old, older = self.pages[:3]
        rapid = condition.startswith('burst')
        probe = {'wake': 0, 'series-wake': 0, 'cycle-wake': 0, 'probe1': 1, 'probe2': 2}.get(condition)
        staged = condition.endswith('staged') or probe is not None
        transform = self.quality['transform']
        anchor = self.frame
        corners = np.asarray(self.quality['corners'])
        if condition.startswith('warm'):
            # Allow identical time for the glass to settle, within the stock
            # half-second power hold. Never extend the panel's power policy.
            self.link.send('reference 1', 1)
            warm_until = time.monotonic()+.25
        preparation = wake = 0
        if staged or condition=='miss':
            command = 'stage 0' if staged else 'stage 2'
            if probe:
                command = f'probe 0 {probe}'
            preparation = int(self.link.send(command, 1)['ms'])
            if condition in ('staged','miss','series-staged','cycle-staged') or probe is not None:
                self.link.send('idle', 1)
                unchanged = self.capture('loaded', old)
                check = score(unchanged, original, page, old)
                self.log(type='staged', condition=condition, **check)
                # A partial pulse only counts if it leaves both pages'
                # isolated strokes indistinguishable from the control.
                if (check['noise']>.055 or abs(check['black_to_white'])>.01 or
                        (probe and abs(check['white_to_black'])>.01)):
                    if probe:
                        self.link.send('turn 0', 0)
                        self.link.send('idle', 0)
                    raise Unusable("Unstable image before the trigger")
                if probe is not None:
                    wake = int(self.link.send('wake', 1)['ms'])
                    time.sleep(.1)
        if condition.startswith('warm'):
            time.sleep(max(0, warm_until-time.monotonic()))
        last = self.link.send('turn 0', 0)
        start = self.link.sent
        if bool(int(last['hit'])) != staged:
            raise RuntimeError("Unexpected staged page selection")
        if bool(int(last['pending'])) != (first not in DIRECT):
            raise RuntimeError("Wrong display profile")
        self.link.send('idle', 0)
        while time.monotonic()*1000-start < 1170:
            time.sleep(.01)
        frames = self.frames()
        held = self.capture('held', page)
        shift = np.linalg.norm(corners-self.quality['corners'], axis=1).max()
        tracked = follow_marks(anchor, self.frame, transform)
        panel = np.float32([[[0, 0], [551, 0], [551, BOTTOM-1], [0, BOTTOM-1]]])
        predicted = cv.perspectiveTransform(panel, tracked)[0]
        error = np.linalg.norm(predicted-self.quality['corners'], axis=1).max()
        if error > 1.5:
            raise Unusable(f"Tracked and printed corners disagree by {error:.2f} pixels")
        if clean is None:
            clean = self.reference(0)
            reference = contrasts(self.frame, self.quality['transform'], masks)
        metrics = score(held, clean, old, page)
        if metrics['noise'] > .075 or abs(metrics['paper_shift']) > .08:
            raise Unusable("Lighting or paper level changed during measurement")
        history = residuals(held, clean, page, [old, older])
        timing = motion(frames, start, transform, masks, previous, reference, anchor)
        source = np.median([prior for t, prior, _ in timing['trace'] if t < 0])
        self.log(type='optical', profile=self.profile_id, edges=self.edges, source_edges=source_edges,
                 condition=condition, stage_ms=preparation, wake_ms=wake,
                 prior_turns=prior_turns, pair=pair, source_contrast=float(source),
                 shift=float(shift), tracking_error=float(error), rapid=rapid,
                 history_fit=history, turn_ms=int(last['ms']), **metrics, **timing)
        print('profile', self.profile_id, condition, 'optical', timing['read_ms'],
              'ms, history', history, flush=True)

    def stripe_cycle(self):
        # Reuse the alignment sheet's pose. Every return after the first
        # carries the preceding turn's pigment history into the next pair.
        if self.live:
            self.pose = self.quality['transform']
        clean = self.reference(4)
        for refined in (True, False, False, True):
            self.measure(pattern=True, round_trip=refined, clean=clean)

    def measure(self, pattern=False, settled=False, round_trip=False, clean=None, after=None, check_text=False):
        if round_trip and (not pattern or settled):
            raise ValueError("A round trip needs an uncleared intermediate chart")
        gray, first, delay = self.profile_id
        page = 4 if pattern else 0
        history = [3] if pattern else [1, 2]
        if pattern and self.live and clean is None:
            self.reference(0)
            self.pose = self.quality['transform']
        source = 3 if pattern and settled else page
        if clean is None:
            self.link.send(f'reference {source}', source)
        if pattern and settled:
            self.link.send('idle', source)
        elif pattern:
            self.link.send('turn 3', 3)
            if round_trip:
                self.link.send('idle', 3)
        else:
            self.link.send('burst 2 1 8 40', 1)
        if after is not None:
            self.link.send(after, 3)
        staged = round_trip and clean is not None
        if staged:
            self.link.send('stage 4', 3)
        last = self.link.send(f'turn {page}', page)
        if bool(int(last['hit'])) != staged:
            raise RuntimeError("Unexpected staged chart selection")
        if bool(int(last['pending'])) != (first not in DIRECT):
            raise RuntimeError("Requested waveform did not run")
        self.link.send('idle', page)
        simulated = None
        if not self.live:
            ids = ([3,4] if settled else [4,3,4]) if pattern else [0]+[2,1]*4+[0]
            simulated = Pigment().experiment([self.pages[i] for i in ids], gray, first, 40 if round_trip else delay)
        expected = self.pages[page]
        held = self.capture('held', expected, simulated)
        if clean is None:
            clean = self.reference(page)
        old = [self.pages[i] for i in history]
        metrics = score(held, clean, old[0], expected)
        if metrics['noise'] > .075 or abs(metrics['paper_shift']) > .08:
            raise Unusable("Lighting or paper level changed during measurement")
        if pattern and gray:
            metrics['stripe_line'] = stripe_line(held, clean, old[0], expected)
            if check_text or after is not None:
                metrics['stroke_fit'] = stripe_components(held, clean, self.pages)
                metrics['prior_text'] = stripe_text(held, clean, expected, self.pages[1], self.pages[0])
                metrics['absent_text'] = stripe_text(held, clean, expected, self.pages[2], self.pages[0])
        ages = residuals(held, clean, expected, old)
        self.log(type='measurement', profile=self.profile_id, edges=self.edges, page=page, previous=history,
                 source='cleared' if pattern and settled else 'refined' if round_trip else 'rapid',
                 history_fit=ages, turn_ms=int(last['ms']), **metrics)
        print("profile", self.profile_id, "page", page, "erased black %.4f" %
              metrics['black_to_white'], flush=True)


def review(link, inspect):
    """Hold the ordinary turn, corrected turn and clear for an observer."""
    for page in (4, 0):
        for corrected in (False, True):
            if corrected:
                link.send('waveform 1 18 80', -1)
                link.send('edges 3 2', -1)
                link.send('trim 2', -1)
                link.send('border 1', -1)
            else:
                link.send('waveform 1 0 80', -1)
            if page==4:
                link.send('reference 3', 3)
                link.send('idle', 3)
            else:
                link.send('reference 0', 0)
                for target_id in [2, 1]*4:
                    link.send(f'turn {target_id}', target_id)
                    link.send('idle', target_id)
                if corrected:
                    link.send('stage 0', 1)
                    link.send('wake', 1)
            result = link.send(f'turn {page}', page)
            if bool(int(result['pending'])) != corrected or bool(int(result['hit'])) != (corrected and not page):
                raise RuntimeError("Review waveform was not applied")
            link.send('idle', page)
            inspect('corrected' if corrected else 'ordinary')
        link.send(f'reference {page}', page)
        link.send('idle', page)
        inspect('cleared')


def on_boot(port, version, directory, name, crop, profiles, observer=None, levels=(), study=None):
    """Continue on the installer's open USB stream. Reopening can reset an A4."""
    port.timeout = .25
    deadline = time.monotonic()+13
    milestones = [version, 'A4 trial running in app1, next boot app0', 'Distraction: card=0']
    with (directory/'events.log').open('x', buffering=1) as log:
        while milestones and time.monotonic() < deadline:
            line = port.readline().decode(errors='replace')
            if any(x in line for x in ('assert failed', 'Guru Meditation', 'Startup failed')):
                raise RuntimeError("Trial failed during boot")
            if milestones[0] in line:
                print(milestones.pop(0), file=log)
    if milestones:
        raise RuntimeError("Unverified startup or boot selector")
    time.sleep(.45)
    options = argparse.Namespace(port='active', camera=name, version=version)
    session = Session((port, port), options, directory)
    try:
        if study is not None:
            return study(session, crop)
        if observer is not None:
            review(session.link, observer)
            return
        with camera(BUILD/'a4-camera', name, crop) as frames:
            session.frames = frames
            clean = session.align(levels)
            if len(profiles)==1 and profiles[0][0]=='depth':
                session.depth_cycle(clean, profiles[0][1:])
                return
            rejected = 0
            for first, condition, *edges in profiles:
                session.profile(1, first, 80, *edges)
                try:
                    if condition=='stripe-cycle':
                        session.stripe_cycle()
                    elif condition.startswith('cycle'):
                        session.cycle(condition)
                    elif condition in ('bars','settled-bars','round-trip-bars'):
                        session.measure(pattern=True, settled=condition=='settled-bars',
                                        round_trip=condition=='round-trip-bars')
                    else:
                        session.timed(condition)
                    rejected = 0
                except Unusable as exc:
                    session.log(type='rejected', profile=session.profile_id, edges=edges, condition=condition,
                                reason=str(exc))
                    rejected += 1
                    if rejected >= 3:
                        raise
    finally:
        if session.link.connected:
            session.link.send('finish')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--job', choices=['align','controls','sweep','all'], default='align')
    parser.add_argument('--port')
    parser.add_argument('--camera')
    parser.add_argument('--version', default='simulator')
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    if args.port:
        if (not args.camera or ':' in args.camera or
                not re.fullmatch('a4-lab-[0-9a-f]{12}',args.version)):
            parser.error("Live runs require --camera NAME and --version a4-lab-REVISION")
    elif args.camera or args.version!='simulator':
        parser.error("Camera access requires --port, --version and --camera together")
    os.umask(0o077)
    args.out.mkdir(parents=True, exist_ok=False)
    print('LIVE A4' if args.port else 'SYNTHETIC ONLY', flush=True)
    with transport(args.port) as stream:
        session = Session(stream, args, args.out)
        session.log(type='start', live=session.live, job=args.job)
        try:
            session.align()
            if args.job=='align':
                return
            profiles = {'controls': CONTROL, 'sweep': SWEEP, 'all': CONTROL+SWEEP}
            for profile in profiles[args.job]:
                session.profile(*profile)
                session.measure()
                session.measure(pattern=True)
                if session.live:
                    time.sleep(2)
        except Exception as exc:
            session.log(type='stop', reason=type(exc).__name__)
            raise
        finally:
            # Alignment leaves the page up for positioning. On lost USB the
            # firmware also enforces its own idle and absolute time limits.
            if session.link.connected and (args.job!='align' or not session.live):
                session.link.send('finish')


if __name__=='__main__':
    main()
