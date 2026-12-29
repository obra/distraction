"""Register one A4 still and compare it with the same freshly cleared page."""
import cv2 as cv
import numpy as np

W, H = 552, 768
INSET = 64
BOTTOM = H-56
CORNERS = [(INSET, 0), (W - 64 - INSET, 0), (W - 64 - INSET, BOTTOM - 64), (INSET, BOTTOM - 64)]
DICT = cv.aruco.getPredefinedDictionary(cv.aruco.DICT_4X4_50)
params = cv.aruco.DetectorParameters()
params.cornerRefinementMethod = cv.aruco.CORNER_REFINE_SUBPIX
params.cornerRefinementWinSize = 3
detector = cv.aruco.ArucoDetector(DICT, params)
inside = np.zeros((H, W), bool)
inside[68:BOTTOM-68, 10:-10] = True


class Unusable(ValueError):
    pass


def target(directory, gray, page, *, dark=False):
    name = 'dark' if dark else 'gray' if gray else 'mono'
    path = directory / f"{name}{page}.pgm"
    image = cv.imread(str(path), cv.IMREAD_GRAYSCALE)
    if image is None or image.shape != (H, W):
        raise Unusable(f"Missing A4 target {path}")
    return 1 - image.astype(np.float32) / 255


def printed_geometry(image, expected):
    """Rounded bezels clip marker borders. Fit the printed page as a plane."""
    sift = cv.SIFT_create(contrastThreshold=.018)
    a, descriptors = sift.detectAndCompute(np.uint8(255*(1-expected)), None)
    b, observed = sift.detectAndCompute(image, None)
    if min(len(a), len(b)) < 60:
        raise Unusable("Too little detail to locate page")
    pairs = cv.BFMatcher().knnMatch(descriptors, observed, k=2)
    good = [m for m, n in pairs if m.distance < .72*n.distance]
    if len(good) < 60:
        raise Unusable("Too few matching features")
    src = np.float32([a[m.queryIdx].pt for m in good])
    dst = np.float32([b[m.trainIdx].pt for m in good])
    transform, mask = cv.findHomography(src, dst, cv.RANSAC, 2)
    if transform is None or mask.sum() < 60:
        raise Unusable("No reliable page geometry")
    keep = mask.ravel() == 1
    diff = cv.perspectiveTransform(src[keep][None], transform)[0] - dst[keep]
    error = np.percentile(np.linalg.norm(diff, axis=1), 95)
    if np.ptp(src[keep], axis=0).min() < 300 or error > 1.5:
        raise Unusable("Page features too localized or inconsistent")
    return transform, error


def geometry(image, expected):
    corners, ids, _ = detector.detectMarkers(image)
    if ids is None or sorted(ids.ravel()) != [0, 1, 2, 3]:
        return printed_geometry(image, expected)
    observed = np.vstack([corners[i][0] for i in ids.ravel().argsort()])
    square = np.float32([[8, 8], [56, 8], [56, 56], [8, 56]]) - .5
    ideal = np.vstack([square + pos for pos in CORNERS]).astype(np.float32)
    transform, _ = cv.findHomography(ideal, observed)
    if transform is None:
        raise Unusable("Degenerate panel geometry")
    projected = cv.perspectiveTransform(ideal[None], transform)[0]
    error = np.linalg.norm(projected - observed, axis=1).max()
    return transform, error


def follow_marks(before, image, pose):
    """Track the same four printed marks when the camera reframes a stripe chart."""
    centers = np.float32(CORNERS)+31.5
    points = cv.perspectiveTransform(centers[None], np.asarray(pose))[0]
    moved = []
    for px, py in points:
        x, y = round(float(px)), round(float(py))
        if x<30 or y<30 or x+30>image.shape[1] or y+30>image.shape[0]:
            raise Unusable("Insufficient margin to track markers")
        tile = before[y-17:y+17, x-17:x+17]
        left, top = max(0,x-55), max(0,y-55)
        window = image[top:y+55, left:x+55]
        response = cv.matchTemplate(window, tile, cv.TM_CCOEFF_NORMED)
        _, peak, _, (i, j) = cv.minMaxLoc(response)
        dx, dy = i+left+17-x, j+top+17-y
        if (peak < .85 or max(abs(dx), abs(dy)) > 36 or
                not 0 < i < response.shape[1]-1 or not 0 < j < response.shape[0]-1):
            raise Unusable("Lost display marker")
        # Fit the correlation peak between samples. Rounding to whole
        # camera pixels biases the contrast of thin strokes in motion.
        def offset(left, right):
            curvature = 2*peak-left-right
            return .5*(right-left)/curvature if curvature > .001 else 0
        dx += offset(response[j,i-1], response[j,i+1])
        dy += offset(response[j-1,i], response[j+1,i])
        moved.append([px+dx, py+dy])
    return cv.getPerspectiveTransform(centers, np.float32(moved))


def marker_rows(row, top):
    # The bezel shades the outward row of the quiet zone. Retain the
    # entire 6x6 marker and all three unobstructed margins.
    return row > 0 if top == 0 else row < 7


def register(image, expected, pose=None):
    """Return calibrated darkness (paper zero, solid ink one) and quality checks."""
    if pose is None:
        transform, error = geometry(image, expected)
    else:
        # Periodic bars do not uniquely locate the display. Reuse the last
        # printed sheet's plane and recheck all four marks and the target.
        transform, error = np.asarray(pose), None
    bounds = np.float32([[0, 0], [W-1, 0], [W-1, BOTTOM-1], [0, BOTTOM-1]])
    box = cv.perspectiveTransform(bounds[None], transform)[0]
    if ((error is not None and error > 2.5) or not cv.isContourConvex(box) or np.any(box < 0)
            or np.any(box >= image.shape[::-1]) or cv.contourArea(box) < W*BOTTOM*.55):
        raise Unusable("Move closer and include all four complete markers")
    panel = cv.warpPerspective(image, transform, (W, H), flags=cv.INTER_LINEAR | cv.WARP_INVERSE_MAP)
    # Sample marker interiors away from blurred edges. Interpolate illumination
    # across the sheet using the paper and ink levels at the four corners.
    samples = []
    for x, y in CORNERS:
        centers = np.arange(4, 64, 8)
        ix = np.ix_(y + centers, x + centers)
        pixels = panel[ix].astype(np.float32)
        ink = expected[ix] > .9
        inner = marker_rows(np.indices((8, 8))[0], y)
        black = np.median(pixels[ink & inner])
        white = np.median(pixels[~ink & inner])
        agreement = ((pixels < (black+white)/2) == ink)[inner].mean()
        # A dim corner can still be unambiguous. Require every exposed
        # cell there and a stronger whole-page match below the normal range.
        if white-black < 40 or white >= 253 or agreement < (1 if white-black < 55 else .88):
            raise Unusable(f"Marker at ({x},{y}) black={black:g} white={white:g} "
                           f"agreement={agreement:.2f}")
        samples.append((black, white))
    # The four marker centers delimit the surfaces interpolated below.
    u = np.clip((np.arange(W, dtype=np.float32)-31.5-INSET)/(W-64-2*INSET), 0, 1)
    v = np.clip((np.arange(H, dtype=np.float32)[:, None]-31.5)/(BOTTOM-64), 0, 1)
    levels = np.float32(samples)
    black, white = [(1-v)*((1-u)*a + u*b) + v*((1-u)*d + u*c)
                    for a, b, c, d in levels.T]
    darkness = (white-panel)/(white-black)
    # Correct curved illumination only from paper away from letter edges.
    paper = cv.erode((expected == 0).astype(np.float32), np.ones((5, 5), np.uint8))
    paper[~inside] = 0
    def smooth(data):
        return cv.GaussianBlur(data, (0, 0), 32)
    darkness -= smooth(paper*darkness)/np.maximum(smooth(paper), .001)
    match = np.corrcoef(darkness[inside], expected[inside])[0, 1]
    if not np.isfinite(match) or match < (.85 if (white-black).min() < 55 else .70):
        raise Unusable("Wrong page, poor focus or glare on the text")
    darkness[BOTTOM:] = 0
    return darkness, dict(match=float(match), corner_error=None if error is None else float(error),
                          contrast=float((white-black).min()), corners=box.tolist(),
                          transform=transform.tolist())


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


def stripe_line(actual, reference, prior, page):
    """Find old paper-to-gray lines on the horizontal gray test bands."""
    gray = (page > 0) & (page < .9)
    interior = cv.erode(gray.astype(np.uint8), np.ones((11, 21), np.uint8))
    y, x = np.where((prior[:, :-1] == 0) & (prior[:, 1:] > 0) &
                    (prior[:, 1:] < .9) & (interior[:, :-1] > 0) & inside[:, :-1])
    if len(x) < 100 or x.min() < 9 or x.max()+10 >= W:
        raise Unusable("Insufficient paper-to-gray boundaries")
    delta = actual-reference
    # Compare the two boundary columns with equal lengths of each
    # adjacent plateau so a step between uniform tones cancels out.
    line = (delta[y, x] + delta[y, x+1])/2
    shoulders = np.mean([delta[y, x-i] + delta[y, x+1+i] for i in range(5, 10)], axis=0)/2
    return float(np.mean(line-shoulders))


def stripe_text(actual, reference, page, text, other):
    """Look for text that predates both charts, within each old vertical stripe."""
    # The first full gray band covers one line of sheet 1 where sheet 0
    # mostly showed paper. Compare inside one old column at a time so
    # different gray levels in adjacent columns cannot imitate letters.
    band = (page > 0) & (page < .9) & (other == 0)
    band = cv.erode(band.astype(np.uint8), np.ones((11, 11), np.uint8)).astype(bool)
    delta = actual-reference
    differences = []
    for x in range(32, W-31, 32):
        area = np.s_[144:180, x+4:x+28]
        ink = band[area] & (text[area] > .9)
        paper = band[area] & (text[area] == 0)
        if ink.sum() >= 10 and paper.sum() >= 50:
            differences.append(delta[area][ink].mean()-delta[area][paper].mean())
    if len(differences)<5:
        raise Unusable("Insufficient lettering within gray")
    return float(np.mean(differences))


def stripe_components(actual, reference, pages):
    """Estimate earlier solid and edge traces across five complete gray bands."""
    last, earlier, absent, _, page = pages
    y, x = np.indices(page.shape)
    area = ((page > 0) & (page < .9) & (y >= 144) & (y < 612) &
            (x > 32) & (x < 512) & (x%32 >= 6) & (x%32 < 26) &
            (y%36 >= 6) & (y%36 < 30))
    # Blur the predictors to approximate camera sampling. The fifth
    # coefficient uses a page never displayed in this sequence.
    predictors = []
    for source in (last, earlier):
        predictors.extend([source > .9, (source > 0) & (source < .9)])
    predictors.append(absent)
    columns = [cv.GaussianBlur(p.astype(np.float32), (7, 7), 1.15)[area] for p in predictors]
    data = np.column_stack([*columns, (actual-reference)[area]])
    # Remove a separate offset in each chart cell so that a change in
    # shade between stripes cannot by itself look like an old stroke.
    cells = x[area]//32 + 16*(y[area]//108)
    for cell in np.unique(cells):
        selected = cells == cell
        data[selected] -= data[selected].mean(axis=0)
    fit, _, rank, _ = np.linalg.lstsq(data[:, :-1], data[:, -1], rcond=None)
    if rank < len(columns):
        raise Unusable("Indistinguishable prior strokes in gray")
    return fit.tolist()


def residuals(actual, reference, page, history):
    """Fit old ink on blank paper jointly. Repeated masks cannot identify age."""
    blank = cv.erode((page == 0).astype(np.uint8), np.ones((5, 5), np.uint8)).astype(bool)
    valid = inside & blank
    x = np.column_stack([np.ones(valid.sum()), *(old[valid] for old in history)])
    coefficients, _, rank, _ = np.linalg.lstsq(x, (actual-reference)[valid], rcond=None)
    if rank < x.shape[1]:
        raise Unusable("History masks are indistinguishable on blank paper")
    return coefficients[1:].tolist()
