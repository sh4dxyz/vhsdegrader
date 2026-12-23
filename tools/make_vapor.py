# Builds Assets/chassis_vapor.jpg and Assets/vapor_cap.png (fader cap) from the pink VAPOR GRID mock-up.
# The art (metal, screws, ornaments, knob bodies, keys, dots, slots) is kept; only what the plugin draws live is removed:
# lettering, knob pointers and the fader cap.  Usage: python3 tools/make_vapor.py design/vapor-grid.png Assets
import sys
import numpy as np
from PIL import Image, ImageFilter

img = np.asarray(Image.open(sys.argv[1]).convert("RGB")).astype(np.float32)
H, W, _ = img.shape

def luma(a): return a @ np.array([0.299, 0.587, 0.114], np.float32)

def blur(a, s):
    r = int(3 * s); k = np.exp(-0.5 * (np.arange(-r, r + 1) / s) ** 2); k /= k.sum()
    for ax in (0, 1):
        pad = [(r, r) if i == ax else (0, 0) for i in range(a.ndim)]
        a = np.apply_along_axis(lambda v: np.convolve(v, k, "valid"), ax, np.pad(a, pad, mode="reflect"))
    return a

# fader cap: cut out as its own sprite
CAP = (1223, 879, 1254, 926)
cap = Image.fromarray(img[CAP[1]:CAP[3], CAP[0]:CAP[2]].astype(np.uint8))
cap.resize((cap.width * 4, cap.height * 4), Image.LANCZOS).filter(ImageFilter.UnsharpMask(2.0, 60, 2)).save(sys.argv[2] + "/vapor_cap.png")
# the slot and its surroundings run horizontally: bridge the hole row by row
x0, x1 = 1217, 1264
u = np.linspace(0, 1, x1 - x0)[None, :, None]
img[874:918, x0:x1] = img[874:918, x0 - 1:x0] * (1 - u) + img[874:918, x1:x1 + 1] * u + np.random.RandomState(3).randn(44, x1 - x0, 1) * 3
# the cap's shadow on the plate below the slot: borrow the clean plate beside it (same rows) and blend the seam
sub = img[917:948, 1208:1274]; src = img[917:948, 1150:1216].copy()
diff = sub - src; f = diff.copy(); f[1:-1, 1:-1] = 0
for _ in range(2000):
    f[1:-1, 1:-1] = 0.25 * (f[:-2, 1:-1] + f[2:, 1:-1] + f[1:-1, :-2] + f[1:-1, 2:])
sub[:] = src + f

# lettering: inside each tight box, the strokes (and their light edge) differ strongly from the local background
TEXT = [(1108, 30, 1172, 54), (1211, 30, 1256, 54), (1293, 30, 1330, 54), (1370, 30, 1405, 54), (1445, 30, 1492, 54),
        (86, 807, 214, 828), (374, 801, 492, 820), (762, 801, 901, 820), (1161, 807, 1270, 826), (1435, 807, 1470, 826),
        (339, 831, 387, 849), (459, 831, 520, 849), (630, 831, 672, 849), (744, 831, 787, 849), (857, 831, 915, 849),
        (319, 939, 333, 957), (368, 939, 416, 957), (447, 939, 462, 957), (497, 939, 544, 957), (607, 939, 622, 957), (655, 939, 702, 957),
        (721, 939, 747, 957), (784, 939, 808, 957), (848, 939, 860, 957), (910, 939, 924, 957),
        (953, 912, 966, 928), (936, 871, 971, 888), (973, 840, 994, 856), (1015, 840, 1044, 856), (1047, 871, 1069, 888), (1042, 912, 1069, 928),
        (980, 939, 1031, 957), (1095, 939, 1140, 957), (1284, 939, 1341, 957), (1391, 939, 1427, 957), (1478, 939, 1513, 957)]
mask = np.zeros((H, W), bool)
for (a, b, c, d) in TEXT:
    box = img[b:d, a:c]
    rim = np.concatenate([box[0], box[-1], box[:, 0], box[:, -1]])
    ref = np.median(luma(rim))
    m = (luma(box) < ref - 26) | (luma(box) > ref + 45)
    mask[b:d, a:c] |= m
grow = mask.copy()
for _ in range(2):
    grow = grow | np.roll(grow, 1, 0) | np.roll(grow, -1, 0) | np.roll(grow, 1, 1) | np.roll(grow, -1, 1)
for (a, b, c, d) in TEXT:
    pad = 4
    sub = img[b - pad:d + pad, a - pad:c + pad]; m = grow[b - pad:d + pad, a - pad:c + pad].copy()
    m[:2] = m[-2:] = False; m[:, :2] = m[:, -2:] = False
    f = sub.copy(); f[m] = np.median(sub[~m], axis=0)
    for _ in range(300):
        avg = 0.25 * (np.roll(f, 1, 0) + np.roll(f, -1, 0) + np.roll(f, 1, 1) + np.roll(f, -1, 1))
        f[m] = avg[m]
    detail = luma(sub - blur(sub, 2.0))[~m].std()
    noise = blur(np.random.RandomState(a * 7 + b).randn(*m.shape), 0.7)
    f[m] += (noise / noise.std() * min(detail, 7.0))[m][:, None]
    sub[:] = f

# key legends: the key face is smooth, so bridge each legend row by row
for (a, b, c, d) in [(33, 885, 94, 908), (126, 885, 173, 908), (208, 880, 256, 915)]:
    t = np.linspace(0, 1, c - a)[None, :, None]
    edge = lambda x: img[b:d, x - 3:x + 3].mean(axis=1)[:, None].copy()
    img[b:d, a:c] = edge(a) * (1 - t) + edge(c) * t + blur(np.random.RandomState(a).randn(d - b, c - a), 0.6)[..., None] * 5

# knobs: find each axis (best left/right and half-turn symmetry), then erase the pointer by sweeping the spun metal around it
def sample(a, x, y):
    xi = np.clip(x.astype(int), 0, W - 2); yi = np.clip(y.astype(int), 0, H - 2)
    fx = (x - xi)[..., None]; fy = (y - yi)[..., None]
    return (a[yi, xi] * (1 - fx) * (1 - fy) + a[yi, xi + 1] * fx * (1 - fy) + a[yi + 1, xi] * (1 - fx) * fy + a[yi + 1, xi + 1] * fx * fy)

def axis(cx, cy, r):
    yy, xx = np.mgrid[-r:r + 1, -r:r + 1]; disc = xx * xx + yy * yy <= r * r
    g = luma(img); best = None
    for dy in np.arange(-6, 6.5, 0.5):
        for dx in np.arange(-8, 8.5, 0.5):
            X = cx + dx + xx[disc]; Y = cy + dy + yy[disc]
            a = sample(img, X, Y); b = sample(img, cx + dx - xx[disc], Y)
            cost = np.abs(luma(a) - luma(b)).mean()
            if best is None or cost < best[0]: best = (cost, cx + dx, cy + dy)
    return best[1], best[2]

KNOBS = {"noise": (362, 896, 38), "biterr": (490, 896, 38), "snap": (650, 896, 38), "baud": (765, 896, 38),
         "rotate": (887, 896, 38), "order": (1007, 896, 27), "mix": (1454, 896, 46)}
for name, (cx, cy, r) in KNOBS.items():
    cx, cy = axis(cx, cy, r)
    cap_r = r * 0.74
    ang = np.radians(np.arange(360))
    rad = np.linspace(cap_r * 0.30, cap_r * 0.92, 24)
    prof = sample(img, cx + np.sin(ang)[:, None] * rad, cy - np.cos(ang)[:, None] * rad)
    smooth = np.stack([np.median(np.take(prof, range(i - 20, i + 21), axis=0, mode="wrap"), axis=0) for i in range(360)])
    score = np.abs(prof - smooth).sum(axis=2).mean(axis=1)
    score = np.convolve(np.concatenate([score[-4:], score, score[:4]]), np.ones(9) / 9, "valid")
    a0 = {"order": -4, "mix": 130}.get(name, int(score.argmax()))
    # the cap is spun metal: its colour depends on the angle only. Rebuild it from that profile (the median over the radii,
    # with the pointer's wedge bridged from its two sides), and bridge the wedge the same way on the chamfer around it
    half = 19
    ang = np.radians(np.arange(360))
    rad = np.linspace(cap_r * 0.25, cap_r * 0.85, 30)
    table = np.median(sample(img, cx + np.sin(ang)[:, None] * rad, cy - np.cos(ang)[:, None] * rad), axis=1)
    lo, hi = table[(a0 - half) % 360], table[(a0 + half) % 360]
    for i in range(-half, half + 1):
        table[(a0 + i) % 360] = lo + (hi - lo) * (i + half) / (2 * half)
    table = np.stack([np.take(table, range(i - 3, i + 4), axis=0, mode="wrap").mean(axis=0) for i in range(360)])
    R = int(cap_r * 1.08) + 2
    y0, y1, x0, x1 = int(cy) - R, int(cy) + R, int(cx) - R, int(cx) + R
    yy, xx = np.mgrid[y0:y1, x0:x1].astype(np.float32)
    dist = np.hypot(xx - cx, yy - cy); th = np.degrees(np.arctan2(xx - cx, cy - yy))
    d = (th - a0 + 180) % 360 - 180
    face = table[np.round(th).astype(int) % 360] + blur(np.random.RandomState(int(cx)).randn(*dist.shape), 0.6)[..., None] * 4
    w = np.clip((cap_r * 0.90 - dist) / 2.5, 0, 1)[..., None]
    base = img[y0:y1, x0:x1].copy()
    def at(deg):
        t = np.radians(deg)
        return sample(img, cx + np.sin(t) * dist, cy - np.cos(t) * dist)
    k = ((d + half) / (2 * half))[..., None]
    rim = at(np.full_like(d, a0 - half - 1)) * (1 - k) + at(np.full_like(d, a0 + half + 1)) * k
    m = (np.abs(d) < half) & (dist < cap_r * 1.06) & (dist > cap_r * 0.8)
    base[m] = rim[m]
    img[y0:y1, x0:x1] = base * (1 - w) + face * w
    print(name, "centre", cx, cy, "pointer", (a0 + 180) % 360 - 180)

out = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))
out.resize((2400, 1554), Image.LANCZOS).filter(ImageFilter.UnsharpMask(radius=1.4, percent=55, threshold=2)).save(sys.argv[2] + "/chassis_vapor.jpg", quality=92, subsampling=0)
