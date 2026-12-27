import subprocess
import unittest

import cv2 as cv
import numpy as np

from daylight import measure, pages
from motion import contrast_masks, contrasts, motion
from run import BUILD


class DayReading(unittest.TestCase):
    def commands(self, *lines):
        stream = ''.join(f'lab {i} {s}\n' for i, s in enumerate(lines, 1))
        return subprocess.check_output([BUILD/'a4-optics'], input=stream.encode())

    def test_switch_requires_new_reference(self):
        valid = ['day 0', 'reference 1', 'stage 0', 'turn 0', 'idle', 'day 3']
        log = self.commands(*valid, 'reference 0', 'stage 1', 'turn 1', 'idle', 'finish')
        self.assertTrue(log.endswith(b'LAB finished\n'))
        self.assertEqual(log.count(b'hit=1'), 2)
        for steps in (['day 4'], ['day 1 0'], ['day 1', 'waveform 1 0 80'],
                      ['contrast', 'day 0'], ['waveform 1 0 80', 'day 1'],
                      ['day 0', 'reference 0', 'stage 1', 'day 3'], valid+['turn 1']):
            log = self.commands(*steps)
            self.assertTrue(log.endswith(b'LAB aborted\n'))
            self.assertEqual(log.count(b' ok '), len(steps)-1)

    def test_text_curve_and_fixed_illustration(self):
        standard, dark = pages(False), pages(True)
        for n, (before, after) in enumerate(zip(standard, dark, strict=True)):
            change = before != after
            if n < 3:
                self.assertGreater(change.sum(), 500)
                self.assertTrue(np.all((before[change] > 0) & (before[change] < 1)))
                self.assertTrue(np.all(after[change] == 1))
            else:
                self.assertFalse(change.any())
        np.testing.assert_array_equal(standard[0][160:320], dark[0][160:320])

    def test_core_contrast_and_ghost_have_independent_signals(self):
        page, old = pages(False)[:2]
        clean = np.uint8(220-180*page)
        seen = clean.copy()
        seen[page == 1] += 20
        seen[(old == 1) & (page == 0)] -= 9
        seen[(old > 0) & (old < 1) & (page == 0)] -= 4
        metrics = measure(seen, clean, old, page)
        self.assertAlmostEqual(metrics['core_loss'], 20)
        self.assertAlmostEqual(metrics['black_ghost'], 9)
        self.assertAlmostEqual(metrics['gray_ghost'], 4)
        shifted = measure(clean+8, clean, old, page)
        self.assertAlmostEqual(shifted['core_loss'], 0)
        self.assertAlmostEqual(shifted['black_ghost'], 0)

    def test_motion_observes_the_body_independently_of_the_image(self):
        for dark in (False, True):
            page, old = pages(dark)[:2]
            masks = contrast_masks(old, page, True)
            a, b = [cv.GaussianBlur(np.uint8(220-180*p), (3, 3), .7) for p in (old, page)]
            image = a.copy()
            image[160:320] = b[160:320]
            frames = [(t, a if t < 120 else image if t < 280 else b) for t in range(-120, 1050, 40)]
            pose = np.eye(3)
            result = motion(frames, 0, pose, masks, contrasts(a, pose, masks), contrasts(b, pose, masks), a)
            self.assertEqual(result['read_ms'], 280)
            self.assertEqual(result['stable_ms'], 280)
            self.assertEqual(result['illustration_ms'], 120)
            self.assertLess(result['weight_change'], .001)
