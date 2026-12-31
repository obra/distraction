import unittest
import numpy as np
from patches import panels
from measure import residuals


class PatchTest(unittest.TestCase):
    def setUp(self):
        reference = np.full((768,552),255,np.uint8)
        for y in (0,648):
            for x in (64,424):
                reference[y:y+64,x:x+32] = 55
        self.target,self.older,self.recent = panels(reference)

    def test_clean(self):
        results = residuals(self.target)
        self.assertEqual(len(results),24)
        self.assertTrue(all(value == 0 for value in results.values()))

    def test_localize_signed_residue(self):
        simulated = self.target.copy()
        upper = np.indices(simulated.shape)[0] < 64
        simulated[upper & (self.older == 0) & (self.target == 255)] -= 10
        simulated[(self.recent == 0) & (self.target == 192)] += 6
        for (band,tone,history),value in residuals(simulated).items():
            expected = 0
            if (band,tone,history) == (0,0,1):
                expected = 5
            if (tone,history) == (1,2):
                expected = -3
            self.assertAlmostEqual(value,expected)


class PaperTest(unittest.TestCase):
    def test_separate_two_generations_and_exclude_visible_art(self):
        from paper import measure
        frame = np.full((712,552),220,np.uint8)
        final = np.zeros_like(frame,bool)
        recent = final.copy()
        older = final.copy()
        for x in (64,424):
            frame[8:56,x:x+32] = 20
        older[110:114,120:150] = True
        recent[110:114,130:160] = True
        final[110:114,140:150] = True
        frame[older] -= 4
        frame[recent] -= 8
        frame[final] = 0
        np.testing.assert_allclose(measure(frame,final,older,recent),[2,4,6],atol=0.001)


class TopTest(unittest.TestCase):
    def test_ignore_lower_glare_but_require_upper_reference(self):
        from top import upper
        reference = np.full((768,552),255,np.uint8)
        for x in (64,424):
            reference[:64,x:x+32] = 55
        frame,_,recent = panels(reference)
        frame[(recent == 0) & (frame == 128)] -= 12
        np.testing.assert_allclose(upper(frame),[[0,0],[0,0],[0,6]])
        frame[:64] = 255
        with self.assertRaises(ValueError):
            upper(frame)
