"""Synthetic optical fixture for the measurement pipeline, with no device I/O."""
import cv2 as cv
import numpy as np

from glass import W, H


class Pigment:
    """Deliberately approximate. Coefficients are test inputs, not panel data."""
    def __init__(self):
        self.dark = np.zeros((H, W), np.float32)
        self.history = np.zeros_like(self.dark)
        self.balance = np.zeros_like(self.dark)
        self.direction = np.zeros_like(self.dark)
        self.age = np.zeros_like(self.dark)
        self.confidence = np.ones_like(self.dark)
        self.previous = self.dark.copy()
        self.owed = np.zeros_like(self.dark)
        self.middle = self.dark > 1

    def pulse(self, frames):
        driven = frames != 0
        reversal = driven & (self.direction*frames < 0)
        self.confidence[reversal] *= .93
        self.balance += frames
        self.direction[driven] = np.sign(frames[driven])
        self.age[driven] = 0
        self.dark = np.clip(self.dark + frames/10, 0, 1)

    def preview(self, page, gray, first):
        self.history = self.history*.25 + self.previous*.75
        self.confidence *= .99
        self.age += 40
        self.middle &= (page > 0) & (page < .9)
        erasing = (page == 0) & (self.previous > 0)
        black = (page > 0) & ~self.middle
        self.pulse(np.where(black, first, -np.where(erasing, first, self.owed)).astype(np.float32))
        self.owed = np.where(erasing, (24 if gray else 12)-first, 0)
        self.previous = page

    def finish(self, gray, first):
        ink = (self.previous > 0) & ~self.middle
        self.pulse(np.where(ink, (18 if gray else 12)-first, -self.owed))
        self.owed.fill(0)
        edges = ink & (self.previous < .9)
        self.pulse(np.where(edges, -5, 0))
        self.middle |= edges

    def experiment(self, sequence, gray, first, delay):
        # The direct and short controls finish each target before the next.
        for index, page in enumerate(sequence):
            if not first or first == 17:
                self.history = self.history*.25 + self.previous*.75
                self.dark = self.previous = page
            else:
                self.preview(page, gray, first)
                if delay <= 40 or index == len(sequence)-1:
                    self.finish(gray, first)
        return self.dark + np.where(self.previous == 0, self.history*.055, 0)


def photograph(page, seed=0, sideways=True, noise=1.4):
    """Project known darkness through a synthetic tilted, unevenly lit lens."""
    rng = np.random.default_rng(seed)
    y, x = np.mgrid[:H, :W].astype(np.float32)
    light = 206 + 19*x/W - 13*y/H
    signal = light - (light-35)*page
    src = np.float32([[0, 0], [W-1, 0], [W-1, H-1], [0, H-1]])
    dst = np.float32([[148, 90], [940, 110], [907, 1190], [119, 1210]])
    dst += rng.normal(0, .55, dst.shape).astype(np.float32)
    image = cv.warpPerspective(signal, cv.getPerspectiveTransform(src, dst),
                               (1080, 1344), borderValue=65)
    image = cv.GaussianBlur(image, (5, 5), .78)
    image += rng.normal(0, noise, image.shape).astype(np.float32)
    image = np.clip(image, 0, 255).astype(np.uint8)
    return cv.rotate(image, cv.ROTATE_90_CLOCKWISE) if sideways else image
