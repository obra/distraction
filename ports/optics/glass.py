"""Register one A4 still and compare it with the same freshly cleared page."""
import cv2 as cv
import numpy as np

W, H = 552, 768
CORNERS = [(0, 0), (W - 64, 0), (W - 64, H - 64), (0, H - 64)]
DICT = cv.aruco.getPredefinedDictionary(cv.aruco.DICT_4X4_50)
params = cv.aruco.DetectorParameters()
params.cornerRefinementMethod = cv.aruco.CORNER_REFINE_SUBPIX
params.cornerRefinementWinSize = 3
detector = cv.aruco.ArucoDetector(DICT, params)
inside = np.zeros((H, W), bool)
inside[68:-68, 10:-10] = True


class Unusable(ValueError):
    pass


def target(directory, gray, page):
    path = directory / f"{'gray' if gray else 'mono'}{page}.pgm"
    image = cv.imread(str(path), cv.IMREAD_GRAYSCALE)
    if image is None or image.shape != (H, W):
        raise Unusable(f"Missing A4 target {path}")
    return 1 - image.astype(np.float32) / 255


def register(image, expected):
    """Return calibrated darkness (paper zero, solid ink one) and quality checks."""
    corners, ids, _ = detector.detectMarkers(image)
    if ids is None or sorted(ids.ravel()) != [0, 1, 2, 3]:
        raise Unusable("Need all four distinct corner marks in focus")
    observed = np.vstack([corners[i][0] for i in ids.ravel().argsort()])
    square = np.float32([[8, 8], [56, 8], [56, 56], [8, 56]]) - .5
    ideal = np.vstack([square + pos for pos in CORNERS]).astype(np.float32)
    transform, _ = cv.findHomography(ideal, observed)
    if transform is None:
        raise Unusable("Degenerate panel geometry")
    projected = cv.perspectiveTransform(ideal[None], transform)[0]
    error = np.linalg.norm(projected - observed, axis=1).max()
    bounds = np.float32([[0, 0], [W-1, 0], [W-1, H-1], [0, H-1]])
    box = cv.perspectiveTransform(bounds[None], transform)[0]
    if (error > 2.5 or not cv.isContourConvex(box) or np.any(box < 0)
            or np.any(box >= image.shape[::-1]) or cv.contourArea(box) < W*H*.65):
        raise Unusable("Move closer and include the whole flat display")
    panel = cv.warpPerspective(image, transform, (W, H), flags=cv.INTER_LINEAR | cv.WARP_INVERSE_MAP)
    # Sample marker interiors away from blurred edges. Interpolate illumination
    # across the sheet using the paper and ink levels at the four corners.
    samples = []
    for x, y in CORNERS:
        centers = np.arange(4, 64, 8)
        ix = np.ix_(y + centers, x + centers)
        pixels = panel[ix]
        ink = expected[ix] > .9
        black, white = np.median(pixels[ink]), np.median(pixels[~ink])
        if white-black < 55 or white >= 253:
            raise Unusable("Check exposure, glare and contrast")
        samples.append((black, white))
    # The four marker centers delimit the surfaces interpolated below.
    u = np.clip((np.arange(W, dtype=np.float32)-31.5)/(W-64), 0, 1)
    v = np.clip((np.arange(H, dtype=np.float32)[:, None]-31.5)/(H-64), 0, 1)
    levels = np.float32(samples)
    black, white = [(1-v)*((1-u)*a + u*b) + v*((1-u)*d + u*c)
                    for a, b, c, d in levels.T]
    darkness = (white-panel)/(white-black)
    match = np.corrcoef(darkness[inside], expected[inside])[0, 1]
    if not np.isfinite(match) or match < .70:
        raise Unusable("Wrong page, poor focus or glare on the text")
    return darkness, dict(match=float(match), corner_error=float(error),
                          contrast=float((white-black).min()), corners=box.tolist())


def score(actual, reference, prior, page):
    """Tone errors as fractions of the local black-to-white range."""
    blank = cv.erode((page == 0).astype(np.uint8), np.ones((5, 5), np.uint8)).astype(bool)
    control = inside & blank & (prior == 0)
    if control.sum() < 1000:
        raise Unusable("Insufficient clean paper")
    delta = actual-reference
    offset = np.median(delta[control])
    error = delta-offset
    result = dict(paper_shift=float(offset),
                  noise=float(np.percentile(np.abs(error[control]), 95)))
    for name, old in [('black', prior > .9), ('gray', (prior > 0) & (prior < .9)),
                      ('white', prior == 0)]:
        for new, mask in [('white', blank), ('gray', (page > 0) & (page < .9)),
                          ('black', page > .9)]:
            region = inside & old & mask
            if region.sum() >= 100:
                result[f"{name}_to_{new}"] = float(np.mean(error[region]))
    if 'black_to_white' not in result:
        raise Unusable("Insufficient erased lettering")
    return result


def residuals(actual, reference, page, history):
    """Fit old ink on blank paper jointly. Repeated masks cannot identify age."""
    blank = cv.erode((page == 0).astype(np.uint8), np.ones((5, 5), np.uint8)).astype(bool)
    valid = inside & blank
    x = np.column_stack([np.ones(valid.sum()), *(old[valid] for old in history)])
    coefficients, _, rank, _ = np.linalg.lstsq(x, (actual-reference)[valid], rcond=None)
    if rank < x.shape[1]:
        raise Unusable("History masks are indistinguishable on blank paper")
    return coefficients[1:].tolist()
