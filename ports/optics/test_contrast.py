import subprocess
import unittest

import cv2 as cv
import numpy as np

from contrast import BUILD, BOTTOM, curve, ghost, patches, targets, Unusable
from motion import contrast_masks, contrasts, motion


class NightReading(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.pages = targets()

    def test_washout_and_shutdown(self):
        old, new = self.pages[3:]
        raw = np.uint8(210-170*new)
        raw[(old == 0) & (new == 1)] += 23
        values = patches(raw, old, new)
        self.assertEqual(values['gap'], 23)
        self.assertEqual(values['span'], 147)
        initial = np.uint8(210-170*old)
        final = raw.copy()
        final[new == 1] += 12
        frames = [(t, initial if t < 0 else raw if t < 900 else final) for t in range(-80, 1300, 40)]
        trace = curve(frames, initial, np.eye(3), old, new, 0, 400)
        self.assertEqual(trace[-1]['new_black']-trace[7]['new_black'], 12)
        with self.assertRaises(Unusable):
            curve(frames[6:], initial, np.eye(3), old, new, 0, 400)

    def test_retained_white_text(self):
        old, new = self.pages[:2]
        clean = np.uint8(200-150*new)[:BOTTOM]
        seen = clean.copy()
        seen[old[:BOTTOM] == 0] += 13
        self.assertEqual(ghost(seen, clean, old, new), 13)
        self.assertEqual(ghost(clean+5, clean, old, new), 0)

    def test_white_letter_timing(self):
        old, new = self.pages[:2]
        masks = -contrast_masks(1-old, 1-new, True)
        a, b = [cv.GaussianBlur(np.uint8(210-170*p), (3, 3), .7) for p in (old, new)]
        frames = [(t, a if t < 240 else b) for t in range(-120, 1050, 40)]
        measured = motion(frames, 0, np.eye(3), masks, contrasts(a, np.eye(3), masks),
                          contrasts(b, np.eye(3), masks), a)
        self.assertEqual(measured['read_ms'], 240)
        self.assertEqual(measured['stable_ms'], 240)
        self.assertLess(measured['weight_change'], .001)

    def test_diagnostic_limits(self):
        for commands in (['lamp 41 50'], ['lamp 5 101'], ['bank 1'], ['waveform 1 0 80'],
                         ['reference 3', 'bank 8'], ['reference 3', 'bank 3', 'stage 4'],
                         ['reference 3', 'bank 1', 'turn 4', 'turn 3', 'turn 4'],
                         ['reference 3', 'bank 2', 'turn 0']):
            stream = ''.join(f'lab {i} {s}\n' for i, s in enumerate(['contrast', *commands], 1))
            output = subprocess.check_output([BUILD/'a4-optics'], input=stream.encode())
            self.assertTrue(output.endswith(b'LAB aborted\n'))
            self.assertEqual(output.count(b' ok '), len(commands))


if __name__ == '__main__':
    unittest.main()
