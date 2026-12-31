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
