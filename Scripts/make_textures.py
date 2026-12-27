# Paints the city's surfaces: plaster, face brick, concrete, tar, paving, roller
# shutters and the streaks rain leaves. All of it is computed, nothing is downloaded,
# and every one tiles. Writes PNGs to SourceArt/Textures; make_marshalltown.py imports them.
#   py Scripts/make_textures.py
#
# Per surface: _D colour (kept pale so a material can tint it), _N normal (DirectX), _M masks
# (R ambient occlusion, G roughness, B height).
import os
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np
from PIL import Image

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "SourceArt", "Textures")
N = 1024


def noise(rng, beta, lo=1.0, hi=None, stretch=(1.0, 1.0)):
    """Tiling noise, 0 mean and unit spread. beta: how fast fine detail fades; lo..hi: cycles per tile kept."""
    fy, fx = np.meshgrid(np.fft.fftfreq(N) * N * stretch[1], np.fft.fftfreq(N) * N * stretch[0], indexing="ij")
    f = np.hypot(fx, fy)
    keep = (f >= lo) & (f <= (hi or N))
    amp = np.where(keep, 1.0 / np.maximum(f, 1.0) ** beta, 0.0)
    out = np.fft.ifft2(np.fft.fft2(rng.standard_normal((N, N))) * amp).real
    return (out - out.mean()) / (out.std() + 1e-9)


def blur(a, r):
    """Tiling gaussian blur, r in pixels."""
    f = np.fft.fftfreq(N)
    g = np.exp(-2 * (np.pi * r) ** 2 * (f[:, None] ** 2 + f[None, :] ** 2))
    return np.fft.ifft2(np.fft.fft2(a) * g).real


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def worley(rng, count):
    """Distance to the nearest and second nearest of scattered points, and which one it is. Tiles."""
    p = rng.random((count, 2)) * N
    y, x = np.mgrid[0:N, 0:N].astype(np.float32)
    d1, d2, who = np.full((N, N), 1e9, np.float32), np.full((N, N), 1e9, np.float32), np.zeros((N, N), np.int32)
    reach = int(3.2 * N / np.sqrt(count)) + 2
    for i, (px, py) in enumerate(p):
        xs, ys = np.arange(int(px) - reach, int(px) + reach + 1), np.arange(int(py) - reach, int(py) + reach + 1)
        d = np.hypot(xs[None, :] - px, ys[:, None] - py).astype(np.float32)
        at = np.ix_(ys % N, xs % N)
        a1, a2, aw = d1[at], d2[at], who[at]
        near = d < a1
        d2[at] = np.where(near, a1, np.minimum(a2, d))
        d1[at] = np.where(near, d, a1)
        who[at] = np.where(near, i, aw)
    return d1, d2, who


def save(name, colour, height, rough, relief, ao=2.0):
    """height in millimetres; relief: millimetres per pixel, so slopes are true."""
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) / (2 * relief)
    dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) / (2 * relief)
    n = np.stack([-dx, -dy, np.ones_like(dx)], -1)   # image rows run down, as DirectX normals want
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    hollow = np.clip((blur(height, 5) - height) / relief / ao, 0, 1)
    span = height.max() - height.min() + 1e-6
    masks = np.stack([1 - 0.75 * hollow, rough, (height - height.min()) / span], -1)
    for suffix, img in (("D", colour), ("N", n * 0.5 + 0.5), ("M", masks)):
        Image.fromarray((np.clip(img, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(OUT, "T_%s_%s.png" % (name, suffix)))
    return name


def grey(a, tint=(1, 1, 1)):
    return np.stack([a * t for t in tint], -1)


def plaster():  # 3 m a tile: painted, trowelled, hairline cracks, patches where the coat has gone
    rng = np.random.default_rng(1)
    trowel = noise(rng, 1.7, 2, 60, (1, 0.6))
    grain = noise(rng, 0.5, 90)
    d1, d2, _ = worley(rng, 26)
    crack = np.exp(-((d2 - d1 + 9 * noise(rng, 1.4, 8, 90)) / 1.3) ** 2) * smooth(0.2, 1.2, noise(rng, 1.8, 1, 9))
    bare = smooth(1.75, 1.95, noise(rng, 1.35, 3, 160))
    c = 0.80 + 0.022 * trowel + 0.018 * grain + 0.035 * noise(rng, 1.9, 1, 14)
    c = grey(c * (1 - 0.45 * crack))
    c = c * (1 - bare[..., None]) + bare[..., None] * grey(0.50 + 0.05 * grain, (1.0, 0.95, 0.88))
    return save("Plaster", c, 0.9 * trowel + 0.35 * grain - 1.6 * crack - 2.6 * bare, 0.86 + 0.04 * bare - 0.03 * trowel, 2.9)


def brick():  # 1.92 m x 1.92 m: 8 bricks of 240 mm by 24 courses of 80 mm
    rng = np.random.default_rng(2)
    cols, rows, mm = 8, 24, 1920.0 / N
    y, x = np.mgrid[0:N, 0:N] * mm
    wob = 1.3 * noise(rng, 1.2, 12, 200)
    row = np.floor(y / 80).astype(int) % rows
    u = x + (row % 2) * 120
    col = np.floor(u / 240).astype(int) % cols
    ex, ey = np.minimum(u % 240, 240 - u % 240), np.minimum(y % 80, 80 - y % 80)
    edge = np.minimum(ex, ey) + wob
    face = smooth(4.0, 7.5, edge)
    pick = rng.random((rows, cols, 4))[row, col]
    grain, soft = noise(rng, 0.7, 40), noise(rng, 1.6, 4, 80)
    tone = 0.62 + 0.30 * (pick[..., 0] - 0.5) + 0.045 * grain + 0.04 * soft
    burnt = (pick[..., 1] > 0.9) * 0.22
    b = np.stack([tone * (1.06 - burnt), tone * (0.94 + 0.10 * (pick[..., 2] - 0.5) - burnt), tone * (0.90 + 0.12 * (pick[..., 2] - 0.5) - 0.8 * burnt)], -1)
    mortar = grey(0.66 + 0.05 * grain + 0.03 * soft, (1.0, 0.97, 0.92))
    c = mortar + (b - mortar) * face[..., None]
    h = face * (5.0 + 1.2 * pick[..., 3] + 0.35 * grain) + (1 - face) * 0.5 * grain
    return save("Brick", c, h, 0.88 - 0.06 * face * pick[..., 0], mm)


def concrete():  # 3 m: shuttered in 1.5 m sheets, blow holes, water marks
    rng = np.random.default_rng(3)
    mm = 3000.0 / N
    y, x = np.mgrid[0:N, 0:N] * mm
    seam = np.minimum(np.minimum(x % 1500, 1500 - x % 1500), np.minimum(y % 1000, 1000 - y % 1000))
    line = np.exp(-(seam / 4.5) ** 2)
    sheet = rng.random((3, 2))[(y // 1000).astype(int) % 3, (x // 1500).astype(int) % 2]
    tie = np.hypot((x % 750) - 375, (y % 1000) - 200)
    cone = smooth(17, 12, tie)
    d1, _, who = worley(rng, 1500)
    size = rng.random(1500)[who] ** 5 * 3.6
    pit = smooth(0.4, -0.6, d1 - size)
    cloud, grain = noise(rng, 1.7, 1, 40), noise(rng, 0.6, 60)
    c = 0.66 + 0.07 * (sheet - 0.5) + 0.040 * cloud + 0.020 * grain - 0.12 * line - 0.22 * pit - 0.16 * cone
    return save("Concrete", grey(c, (1.0, 0.985, 0.955)), 0.25 * cloud + 0.25 * grain - 1.6 * line - 3.5 * pit - 7 * cone, 0.80 - 0.03 * cloud, mm)


def asphalt():  # 3 m: 8 to 14 mm stone in bitumen, worn, with sealed cracks
    rng = np.random.default_rng(4)
    mm = 3000.0 / N
    d1, d2, who = worley(rng, 42000)
    stone = smooth(0.15, 1.6, d2 - d1)
    tone = rng.random(42000)[who]
    wear, grain = noise(rng, 1.7, 1, 24), noise(rng, 0.4, 100)
    c1, c2, _ = worley(rng, 7)
    seal = smooth(7.0, 3.5, np.abs(c2 - c1 + 26 * noise(rng, 1.5, 3, 60))) * smooth(0.1, 0.8, noise(rng, 1.8, 1, 6))
    c = 0.20 + stone * (0.10 + 0.24 * tone ** 2) + 0.035 * wear + 0.015 * grain
    c = c * (1 - seal) + 0.10 * seal
    h = stone * (0.9 + 1.1 * tone) * (1 - seal) + 1.4 * seal + 0.2 * wear
    return save("Asphalt", grey(c, (1.0, 0.985, 0.96)), h, 0.92 - 0.30 * seal - 0.03 * wear, mm)


def paving():  # 2.4 m: 400 mm cement slabs, stained joints, a few cracked or sunk
    rng = np.random.default_rng(5)
    mm, k = 2400.0 / N, 6
    y, x = np.mgrid[0:N, 0:N] * mm
    wob = 1.5 * noise(rng, 1.2, 10, 120)
    row, col = (y // 400).astype(int) % k, (x // 400).astype(int) % k
    edge = np.minimum(np.minimum(x % 400, 400 - x % 400), np.minimum(y % 400, 400 - y % 400)) + wob
    slab = smooth(3.5, 8.0, edge)
    pick = rng.random((k, k, 4))[row, col]
    fx, fy = (x % 400) / 400 - 0.5, (y % 400) / 400 - 0.5
    a = pick[..., 0] * np.pi
    crack = np.exp(-((fx * np.cos(a) + fy * np.sin(a) + 0.035 * noise(rng, 1.4, 6, 120)) / 0.005) ** 2) * (pick[..., 1] > 0.86)
    grain, cloud = noise(rng, 0.6, 60), noise(rng, 1.7, 1, 30)
    gum = smooth(0.0, -2.0, worley(rng, 60)[0] - rng.random((1,)) * 6 - 3)
    c = 0.62 + 0.10 * (pick[..., 2] - 0.5) + 0.03 * grain + 0.04 * cloud
    c = c * slab + (1 - slab) * (0.24 + 0.03 * grain)
    c = c * (1 - 0.5 * crack) * (1 - 0.4 * gum)
    tilt = 2.2 * (fx * (pick[..., 3] - 0.5) + fy * (pick[..., 0] - 0.5)) * 2
    return save("Paving", grey(c, (1.0, 0.965, 0.90)), slab * (4 + tilt + 0.3 * grain) - 2.5 * crack, 0.88 - 0.10 * gum, mm)


def shutter():  # 1.2 m: 75 mm interlocking slats, dents and scraped paint
    rng = np.random.default_rng(6)
    mm = 1200.0 / N
    y = np.mgrid[0:N, 0:N][0] * mm
    t = (y % 75) / 75
    curve = np.sin(np.pi * np.clip(t / 0.82, 0, 1)) ** 0.6 * 9
    lip = smooth(0.80, 0.84, t) * smooth(1.0, 0.95, t) * 3
    dent, grain, streak = noise(rng, 2.0, 1, 10), noise(rng, 0.8, 40), noise(rng, 1.0, 10, 300, (1, 0.12))
    scrape = smooth(1.5, 2.2, noise(rng, 1.0, 12, 220, (0.25, 1)))
    c = 0.74 + 0.02 * grain + 0.03 * streak - 0.22 * smooth(0.90, 0.99, t) - 0.10 * smooth(0.06, 0.0, t)
    c = c * (1 - 0.35 * scrape)
    return save("Shutter", grey(c), curve + lip + 1.5 * dent, 0.48 + 0.25 * scrape + 0.03 * grain, mm)


def timber():  # 2.4 m: 200 mm boards running up the picture, butted at odd heights
    rng = np.random.default_rng(8)
    mm = 2400.0 / N
    y, x = np.mgrid[0:N, 0:N] * mm
    col = (x // 200).astype(int) % 12
    ends = rng.random(12)[col] * 2400
    along = (y - ends) % 2400
    edge = np.minimum(np.minimum(x % 200, 200 - x % 200), np.minimum(along, 2400 - along))
    board = smooth(1.2, 4.5, edge)
    pick = rng.random((12, 3))[col]
    grain = noise(rng, 0.8, 8, 460, (1, 0.035)) * 0.7 + noise(rng, 1.3, 4, 90, (1, 0.06)) * 0.6
    grain = np.take_along_axis(grain, (np.mgrid[0:N, 0:N][0] + (pick[..., 1] * N).astype(int)) % N, 0)
    fine, cloud = noise(rng, 0.4, 90), noise(rng, 1.8, 1, 12)
    c = (0.60 + 0.20 * (pick[..., 0] - 0.5) + 0.075 * grain + 0.02 * fine + 0.02 * cloud) * (0.22 + 0.78 * board)
    return save("Timber", grey(c, (1.0, 0.97, 0.93)), 3.0 * board + 0.35 * grain, 0.60 + 0.06 * grain, mm)


def render():  # 3 m: plaster somebody looks after, steel-trowelled and freshly painted
    rng = np.random.default_rng(9)
    mm = 3000.0 / N
    sweep = noise(rng, 1.3, 3, 70, (1, 0.45)) * 0.6 + noise(rng, 1.3, 3, 70, (0.45, 1)) * 0.6
    fine = noise(rng, 0.5, 80)
    return save("Render", grey(0.86 + 0.012 * sweep + 0.010 * fine, (1.0, 0.99, 0.97)), 0.9 * sweep + 0.25 * fine, 0.80 + 0.03 * sweep, mm)


def grime():
    """Masks for ageing: R vertical runs of dirty water, G soft blotches, B fine speckle."""
    rng = np.random.default_rng(7)
    runs = noise(rng, 0.9, 6, 400, (1, 0.05)) * 0.7 + noise(rng, 1.2, 3, 60, (1, 0.10)) * 0.5
    img = np.stack([smooth(-0.6, 2.2, runs), smooth(-1.8, 1.8, noise(rng, 1.8, 1, 40)), smooth(-2, 2, noise(rng, 0.6, 30))], -1)
    Image.fromarray((np.clip(img, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(OUT, "T_Grime_X.png"))
    return "Grime"


def clouds():
    """R the bodies of clouds, cauliflower more than fog; G their ragged edges; B high thin streaks."""
    rng = np.random.default_rng(10)
    puff = np.zeros((N, N))
    for count, much in ((26, 1.0), (110, 0.55), (420, 0.28)):       # heaps on heaps
        d1, _, _ = worley(rng, count)
        puff += much * (1 - np.clip(d1 / (0.80 * N / np.sqrt(count)), 0, 1)) ** 1.1
    puff = (puff - puff.mean()) / puff.std()
    big = noise(rng, 1.9, 1, 7)
    body = 0.62 * big + 0.55 * puff + 0.22 * noise(rng, 1.6, 6, 90)
    img = np.stack([smooth(-2.0, 2.1, body), smooth(-2.0, 2.0, noise(rng, 1.45, 3, 200)), smooth(0.1, 2.4, noise(rng, 1.3, 2, 120, (0.30, 1.6)))], -1)
    Image.fromarray((np.clip(img, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(OUT, "T_Clouds_X.png"))
    return "Clouds"


def rain():
    """Streaks, a different handful in each channel. Falls down the picture."""
    rng = np.random.default_rng(11)
    img = np.zeros((N, N, 3))
    y = np.arange(N)
    for ch, (count, long_, wide) in enumerate(((60, 300, 1.7), (130, 190, 1.2), (260, 110, 0.9))):
        for _ in range(count):
            cx, cy, l, k = rng.random() * N, rng.random() * N, long_ * (0.6 + 0.7 * rng.random()), 0.35 + 0.65 * rng.random()
            t = ((y - cy) % N) / l
            along = np.where(t < 1, np.sin(np.pi * np.clip(t, 0, 1)) ** 0.7, 0)
            for dx in range(-3, 4):
                img[:, (int(cx) + dx) % N, ch] += along * k * np.exp(-((dx + int(cx) - cx) / wide) ** 2)
    Image.fromarray((np.clip(img, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(OUT, "T_Rain_X.png"))
    return "Rain"


ALL = [plaster, brick, concrete, asphalt, paving, shutter, timber, render, grime, clouds, rain]

if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    with ProcessPoolExecutor(3) as pool:
        jobs = [pool.submit(f) for f in ALL if len(sys.argv) < 2 or f.__name__ in sys.argv[1:]]
        for j in jobs:
            print("texture", j.result())
