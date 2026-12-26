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

from glass import register, residuals, score, target, Unusable
from simulate import photograph, Pigment

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / 'build-host'
# Mode, preview frames (0 = ordinary, 17 = short Gray3), idle delay in ms.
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
        ready = self.request(0, 'status')
        if ready.get('version') != version:
            raise RuntimeError("Wrong diagnostic version")
        self.seq = int(ready['next'])
        self.connected = True

    def request(self, seq, message):
        packet = f'lab {seq} {message}\n'.encode()
        if self.writer.write(packet) != len(packet):
            raise RuntimeError("Incomplete USB command")
        self.writer.flush()
        deadline = time.monotonic()+25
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
            reply = dict(x.split('=', 1) for x in line[len(expected):].split())
            self.log(type='ack', seq=seq, command=message, **reply)
            return reply
        raise TimeoutError(message)

    def send(self, message, page=None):
        # An unacknowledged page may already be on the glass. Never retry a
        # command or send a follow-up to a controller that may have reset.
        self.connected = False
        reply = self.request(self.seq, message)
        self.connected = True
        self.seq += 1
        if page is not None and int(reply['page']) != page:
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
        self.link = Link(stream, options.version, self.log)

    def log(self, **record):
        with (self.directory/'events.jsonl').open('a') as out:
            print(json.dumps(dict(time=time.time(), **record), allow_nan=False), file=out)

    def capture(self, label, expected, synthetic=None):
        self.index += 1
        if self.live:
            frame = still(self.camera)
        else:
            frame = photograph(expected if synthetic is None else synthetic, self.index)
        normalized, quality = register(frame, expected)
        name = f'{self.index:03d}-{label}.png'
        pixels = np.clip(255*(1-normalized), 0, 255).astype(np.uint8)
        if not cv.imwrite(str(self.directory/name), pixels):
            raise OSError(name)
        self.log(type='capture', image=name, **quality)
        print(name, 'match %.3f, corner error %.2f px' % (
            quality['match'], quality['corner_error']), flush=True)
        return normalized

    def profile(self, gray, first, delay):
        self.link.send(f'waveform {gray} {first} {delay}', -1)
        self.pages = [target(BUILD/'targets', gray, i) for i in range(5)]
        self.profile_id = (gray, first, delay)

    def reference(self, page):
        self.link.send(f'reference {page}', page)
        self.link.send('idle', page)
        return self.capture('reference', self.pages[page])

    def align(self):
        self.profile(1, 0, 80)
        clean = self.reference(0)
        repeat = self.capture('repeat', self.pages[0])
        noise = score(repeat, clean, self.pages[1], self.pages[0])
        self.log(type='repeatability', **noise)
        print("Clean repeat, 95th percentile paper difference %.3f" % noise['noise'])
        if noise['noise']>.055 or abs(noise['black_to_white'])>.01:
            raise Unusable("Unstable control. Check lighting and focus")

    def measure(self, pattern=False):
        gray, first, delay = self.profile_id
        page = 4 if pattern else 0
        history = [3] if pattern else [1, 2]
        self.link.send(f'reference {page}', page)
        if pattern:
            self.link.send('turn 3', 3)
        else:
            self.link.send('burst 2 1 8 40', 1)
        last = self.link.send(f'turn {page}', page)
        if bool(int(last['pending'])) != (first not in (0, 17)):
            raise RuntimeError("Requested waveform did not run")
        self.link.send('idle', page)
        simulated = None
        if not self.live:
            ids = [4,3,4] if pattern else [0]+[2,1]*4+[0]
            simulated = Pigment().experiment([self.pages[i] for i in ids], gray, first, delay)
        expected = self.pages[page]
        held = self.capture('held', expected, simulated)
        clean = self.reference(page)
        old = [self.pages[i] for i in history]
        metrics = score(held, clean, old[0], expected)
        if metrics['noise'] > .075 or abs(metrics['paper_shift']) > .08:
            raise Unusable("Lighting or paper level changed during measurement")
        ages = residuals(held, clean, expected, old)
        self.log(type='measurement', profile=self.profile_id, page=page, previous=history,
                 history_fit=ages, turn_ms=int(last['ms']), **metrics)
        print("profile", self.profile_id, "page", page, "erased black %.4f" %
              metrics['black_to_white'], flush=True)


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
