"""Measure the two A4 reading paths with identical rendered content."""
import json
import re
import time
from pathlib import Path
import cv2 as cv
import numpy as np
from glass import register, score, target, Unusable
from motion import camera, contrast_masks, contrasts, motion

BUILD = Path(__file__).resolve().parents[3] / 'build-host'
clock = lambda: time.monotonic_ns() / 1e6


class Display:
    def __init__(self, port, name, folder):
        self.name = name
        self.folder = folder
        self.port = port
        self.port.timeout = .08
        self.sequence = 0
        self.start = clock()
        while clock()-self.start < 20000:
            port.write(b'?')
            port.flush()
            line = self.reply(350)
            if line == f'ready {name} 0':
                print('Ready', name, flush=True)
                return
        raise RuntimeError('No verified response from comparison boot')

    def reply(self, timeout):
        deadline = clock()+timeout
        while clock() < deadline:
            line = self.port.readline().decode(errors='ignore').strip()
            if any(s in line for s in ['Guru Meditation', 'assert failed', 'PAIR end',
                                       'Brownout', 'Startup failed', 'could not verify fallback']):
                raise RuntimeError('Device stopped during trial')
            if 'PAIR ' in line:
                return line.split('PAIR ')[-1]
        return ''

    def show(self, page, action='turn', hit=False):
        letter = chr(ord(dict(clear='A', turn='I', load='Q')[action])+page)
        self.sequence += 1
        self.start = clock()
        self.port.write(letter.encode())
        self.port.flush()
        while (line := self.reply(9000)).startswith('ready '):
            pass
        end = clock()
        parts = re.fullmatch(r'done (.) (\d+) (\d+) (\d+) (\d)',line)
        if not parts or parts[1]!=letter or int(parts[2])!=self.sequence or int(parts[5])!=int(hit):
            raise RuntimeError('Lost command or unexpected prediction result: '+line[:65])
        return dict(action=action, target=page, sequence=self.sequence,
                    preview_ms=int(parts[3])/1000, complete_ms=int(parts[4])/1000,
                    wall_ms=end-self.start, hit=hit)


def average(snap):
    return np.mean([frame for _,frame in snap()[-5:]], axis=0).astype(np.uint8)


def measure(port, folder):
    name = re.sub('[0-9]+$', '', folder.name)
    display = Display(port, dict(stock='crosspoint',dist='distraction',port='port')[name],folder)
    first = display.show(1, 'clear')
    print('Alignment page', first, flush=True)
    with camera(BUILD/'a4-camera','MacBook Pro Camera',(0,0,1920,1080)) as snap:
        s = clock()
        while True:
            try:
                frame = average(snap)
                _, q = register(frame, target(BUILD/'targets',True,1))
                print('Aligned', q['match'], np.int32(q['corners']).tolist(),flush=True)
                break
            except Unusable as e:
                print('Alignment',str(e),flush=True)
                if clock()-s > 120000:
                    raise
                time.sleep(3)
        if not (folder/'settled-only').exists():
            from series import run
            run(display,snap,folder,first)
        from settled import compare
        compare(display,snap,folder)
