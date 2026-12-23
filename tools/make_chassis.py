# Builds Assets/chassis.jpg from the interface mock-up: keeps the metal case (bezel, grips, wear) and removes everything
# the plugin draws live in vector (wordmark, lettering, LEDs, knobs, keys, fader).
# Usage: python3 tools/make_chassis.py design/interface.png Assets/chassis.jpg   (needs numpy + pillow)
import sys
import numpy as np
from PIL import Image, ImageFilter

src = Image.open(sys.argv[1]).convert("RGB")
img = np.asarray(src).astype(np.float32)
H, W, _ = img.shape

def blur(a, s):
    r = int(3 * s); k = np.exp(-0.5 * (np.arange(-r, r + 1) / s) ** 2); k /= k.sum()
    for ax in (0, 1):
        pad = [(r, r) if i == ax else (0, 0) for i in range(a.ndim)]
        a = np.apply_along_axis(lambda v: np.convolve(v, k, "valid"), ax, np.pad(a, pad, mode="reflect"))
    return a

# fine metal grain, taken from a clean stretch of the top rail
patch = img[10:74, 662:758].mean(axis=2)
patch_std = (patch - blur(patch, 3.0)).std()
# synthetic grain with the same strength, slightly stretched sideways like brushed metal (a tiled patch would repeat visibly)
noise = blur(np.random.RandomState(7).randn(H, W), 0.7)
brush = blur(np.random.RandomState(11).randn(H, W).T, 0.5).T
brush = np.apply_along_axis(lambda v: np.convolve(v, np.ones(15) / 15, "same"), 1, brush)
grain = noise / noise.std() * 0.8 + brush / brush.std() * 0.6
grain *= patch_std * 0.8

def fill(x0, y0, x1, y1):
    # smooth (harmonic) fill from the border of the box, coarse to fine, then the grain on top
    sub = img[y0 - 1:y1 + 1, x0 - 1:x1 + 1]
    h, w, _ = sub.shape
    t = np.linspace(0, 1, h)[:, None, None]; u = np.linspace(0, 1, w)[None, :, None]
    edge = lambda line, n: np.stack([np.convolve(np.pad(line[:, c], 6, mode="edge"), np.ones(13) / 13, "valid") for c in range(3)], 1)
    top, bot, lef, rig = edge(sub[0], w), edge(sub[-1], w), edge(sub[:, 0], h), edge(sub[:, -1], h)
    coons = ((1 - t) * top[None] + t * bot[None] + (1 - u) * lef[:, None] + u * rig[:, None]
             - ((1 - t) * (1 - u) * top[0] + (1 - t) * u * top[-1] + t * (1 - u) * bot[0] + t * u * bot[-1]))
    f = coons.copy(); f[0], f[-1], f[:, 0], f[:, -1] = top, bot, lef, rig
    for _ in range(600):
        f[1:-1, 1:-1] = 0.25 * (f[:-2, 1:-1] + f[2:, 1:-1] + f[1:-1, :-2] + f[1:-1, 2:])
    out = f[1:-1, 1:-1] + grain[y0:y1, x0:x1, None]
    # feather into the original
    yy = np.minimum(np.arange(y1 - y0) + 1, np.arange(y1 - y0)[::-1] + 1)[:, None]
    xx = np.minimum(np.arange(x1 - x0) + 1, np.arange(x1 - x0)[::-1] + 1)[None, :]
    a = np.clip(np.minimum(yy, xx) / 4.0, 0, 1)[..., None]
    img[y0:y1, x0:x1] = img[y0:y1, x0:x1] * (1 - a) + out * a

fill(62, 14, 180, 72)        # speaker slots
fill(188, 16, 660, 72)       # wordmark, star, DATA DEGRADER
fill(1088, 24, 1498, 64)     # MODEM and its LEDs
fill(17, 813, 1392, 981)     # line control, degradation, constellation, connection
fill(1384, 816, 1522, 981)   # mix

out = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))
out = out.resize((2400, 1556), Image.LANCZOS).filter(ImageFilter.UnsharpMask(radius=1.4, percent=60, threshold=2))
out.save(sys.argv[2], quality=92, subsampling=0)
