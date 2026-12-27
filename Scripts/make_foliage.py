# Paints what grows: sprays of leaves and blossom on one sheet with a cut-out edge, and, from
# tree_kit.py's trees, the pictures that stand in for them far away. All computed, nothing
# downloaded. Writes SourceArt/Textures/T_Foliage_D.png and T_TreeFar_D.png (colour + alpha).
#   py Scripts/make_foliage.py            the sheet, then the far trees
#   py Scripts/make_foliage.py look       also a picture of every tree, in Saved/Playtest/trees.png
import math
import os
import random
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "SourceArt", "Textures")
TILE, GRID, SUPER = 512, 4, 3

# Where each spray is on the sheet: column, row, how many tiles wide. tree_kit.py asks for them by name.
TILES = {"bloom1": (0, 0, 1), "bloom2": (1, 0, 1), "fern": (2, 0, 1), "plane1": (3, 0, 1), "plane2": (0, 1, 1), "fig1": (1, 1, 1), "fig2": (2, 1, 1), "gum": (3, 1, 1),
         "frond": (0, 2, 2), "shrub": (2, 2, 1), "bougain": (3, 2, 1), "veld": (0, 3, 1), "weeds": (1, 3, 1), "aloe": (2, 3, 1), "petals": (3, 3, 1)}


def mix(a, b, t):
    return tuple(a[k] + (b[k] - a[k]) * t for k in range(3))


def rgb(c, k=1.0):
    return tuple(int(max(0, min(255, q * k))) for q in c) + (255,)


class Spray:
    """One tile, painted big and shrunk. Things painted first are at the back, and darker."""

    def __init__(self, seed, wide=1):
        self.w, self.h = TILE * wide * SUPER, TILE * SUPER
        self.im = Image.new("RGBA", (self.w, self.h), (0, 0, 0, 0))
        self.d = ImageDraw.Draw(self.im)
        self.rng = random.Random(seed)

    def leaf(self, x, y, a, long_, wide, colour, rib=1.22, bend=0.0, tip=0.0, fold=0.12):
        """A leaf from its stalk at x, y pointing along a. tip: where it is widest, 0 in the middle. One half catches more light."""
        n, left, right, mid = 9, [], [], []
        for i in range(n + 1):
            t = i / n
            b = a + bend * t
            cx, cy = x + math.cos(b) * long_ * t, y + math.sin(b) * long_ * t
            w = wide * 0.5 * math.sin(math.pi * min(1.0, t ** (1.0 + tip))) ** 0.85
            left.append((cx - math.sin(b) * w, cy + math.cos(b) * w))
            right.append((cx + math.sin(b) * w, cy - math.cos(b) * w))
            mid.append((cx, cy))
        self.d.polygon(left + right[::-1], fill=rgb(colour))
        up = left if left[n // 2][1] < right[n // 2][1] else right
        self.d.polygon(up + mid[::-1], fill=rgb(colour, 1.0 + fold))
        self.d.line(mid[: n - 1], fill=rgb(colour, rib), width=max(1, int(wide * 0.05)))

    def twig(self, pts, width, colour):
        for i in range(len(pts) - 1):
            w = max(2, int(width * (1 - 0.7 * i / len(pts))))
            self.d.line((pts[i], pts[i + 1]), fill=rgb(colour), width=w)

    def done(self):
        small = self.im.resize((self.w // SUPER, self.h // SUPER), Image.LANCZOS)
        return small


def depth(i, n):
    """How lit the i-th of n things is, back to front."""
    return 0.58 + 0.50 * (i / max(1, n - 1)) ** 0.8


def bloom(seed, green):
    """Jacaranda in November: loose cones of mauve trumpets on bare twigs, a little new fern between them."""
    s, r = Spray(seed), random.Random(seed)
    W, H = s.w, s.h
    bark, dark, light, leafy = (86, 72, 62), (92, 74, 148), (176, 158, 224), (92, 124, 52)
    heads = []
    for k in range(9):
        a = -math.pi / 2 + (k - 4) * 0.34 + r.uniform(-0.15, 0.15)
        l = H * r.uniform(0.30, 0.43)
        heads.append((W / 2 + math.cos(a) * l, H * 0.60 + math.sin(a) * l, a))
    for x, y, a in heads:
        s.twig([(W / 2, H * 0.98), (W / 2 + (x - W / 2) * 0.4, H * 0.62), (x, y)], 15, bark)
    if green:
        for k in range(16):
            a = r.uniform(0, 2 * math.pi)
            ferny(s, W / 2 + math.cos(a) * W * 0.16, H * 0.52 + math.sin(a) * H * 0.16, a, H * r.uniform(0.20, 0.28), mix(leafy, (150, 176, 84), r.random()), depth(k, 24))
    bells = []
    for x, y, a in heads:
        for _ in range(46):
            t = r.random()
            q = a + r.uniform(-2.4, 2.4)
            d = H * 0.135 * math.sqrt(r.random()) * (1.15 - 0.5 * t)
            bells.append((x + math.cos(a) * H * 0.075 * (t * 2 - 1) + math.cos(q) * d, y + math.sin(a) * H * 0.075 * (t * 2 - 1) + math.sin(q) * d, q))
    for _ in range(90):      # loose ones between the cones
        a, d = r.uniform(0, 2 * math.pi), H * 0.38 * math.sqrt(r.random())
        bells.append((W / 2 + math.cos(a) * d, H * 0.44 + math.sin(a) * d * 0.9, a))
    r.shuffle(bells)
    for i, (x, y, q) in enumerate(bells):
        c = mix(dark, light, min(1.0, 0.15 + 0.6 * (i / len(bells)) + r.uniform(-0.15, 0.25)))
        k = depth(i, len(bells)) * (1.10 - 0.25 * y / H)
        c = tuple(q_ * k for q_ in c)
        l = H * r.uniform(0.030, 0.043)
        s.leaf(x, y, q, l * 1.45, l * 0.72, c, 1.12, tip=-0.45)
        ex, ey = x + math.cos(q) * l * 1.35, y + math.sin(q) * l * 1.35
        for p in range(5):   # the mouth of the trumpet
            w = p * 2 * math.pi / 5 + q
            m = l * 0.30
            s.d.ellipse((ex + math.cos(w) * m - m * 0.72, ey + math.sin(w) * m - m * 0.72, ex + math.cos(w) * m + m * 0.72, ey + math.sin(w) * m + m * 0.72), fill=rgb(c, 1.16))
        s.d.ellipse((ex - l * 0.2, ey - l * 0.2, ex + l * 0.2, ey + l * 0.2), fill=rgb(c, 0.72))
    return s.done()


def ferny(s, x, y, a, l, colour, k):
    """One feathered jacaranda leaf."""
    c = tuple(q * k for q in colour)
    n = 11
    bend = s.rng.uniform(-0.5, 0.5)
    pts = []
    for i in range(n + 1):
        t = i / n
        b = a + bend * t
        pts.append((x + math.cos(b) * l * t, y + math.sin(b) * l * t, b))
    s.twig([(p[0], p[1]) for p in pts], 5, mix(c, (90, 80, 50), 0.4))
    for i, (px, py, b) in enumerate(pts[1:]):
        out = l * 0.24 * math.sin(math.pi * (i + 1.2) / (n + 1.4))
        for side in (-1, 1):
            q = b + side * 1.05
            m = 6
            for j in range(m):
                u = (j + 0.6) / m * out
                cx, cy = px + math.cos(q) * u, py + math.sin(q) * u
                for s2 in (-1, 1):
                    s.leaf(cx, cy, q + s2 * 0.9, l * 0.050, l * 0.021, tuple(z * s.rng.uniform(0.85, 1.15) for z in c), 1.0)


def fern(seed):
    s, r = Spray(seed), random.Random(seed)
    W, H = s.w, s.h
    s.twig([(W / 2, H * 0.99), (W * 0.51, H * 0.7), (W / 2, H * 0.45)], 14, (86, 72, 62))
    n = 26
    for k in range(n):
        a = -math.pi / 2 + r.uniform(-2.2, 2.2)
        d = H * r.uniform(0.02, 0.22)
        ferny(s, W / 2 + math.cos(a) * d * 0.7, H * 0.52 + math.sin(a) * d * 0.7, a, H * r.uniform(0.24, 0.34), mix((70, 104, 40), (140, 168, 74), r.random()), depth(k, n))
    return s.done()


def plane_leaf(s, x, y, a, l, c):
    """Five points, like a maple's: the London planes along half the pavements of the city."""
    pts = []
    for ang, far in ((-2.75, 0.30), (-1.9, 0.62), (-1.45, 0.36), (-0.95, 0.88), (-0.45, 0.46), (0, 1.0), (0.45, 0.46), (0.95, 0.88), (1.45, 0.36), (1.9, 0.62), (2.75, 0.30)):
        far *= s.rng.uniform(0.92, 1.08)
        pts.append((x + math.cos(a + ang) * l * far, y + math.sin(a + ang) * l * far))
    s.d.polygon(pts, fill=rgb(c))
    s.d.polygon([(x, y)] + pts[5:], fill=rgb(c, 1.12))
    for ang, far in ((-0.95, 0.75), (0, 0.9), (0.95, 0.75)):
        s.d.line((x, y, x + math.cos(a + ang) * l * far, y + math.sin(a + ang) * l * far), fill=rgb(c, 1.28), width=max(1, int(l * 0.035)))


def broad(seed, kind):
    """A spray of broad leaves: plane or fig."""
    s, r = Spray(seed), random.Random(seed)
    W, H = s.w, s.h
    stems = []
    for k in range(7):
        a = -math.pi / 2 + (k - 3) * 0.42 + r.uniform(-0.12, 0.12)
        l = H * r.uniform(0.34, 0.46)
        stems.append((W / 2 + math.cos(a) * l, H * 0.62 + math.sin(a) * l, a))
        s.twig([(W / 2, H * 0.99), (W / 2 + math.cos(a) * l * 0.35, H * 0.64 + math.sin(a) * l * 0.35), stems[-1][:2]], 15, (92, 78, 62) if kind == "plane" else (70, 62, 54))
    at = []
    for x, y, a in stems:
        for _ in range(17 if kind == "plane" else 24):
            t = r.random() ** 0.7
            at.append((W / 2 + (x - W / 2) * t + r.gauss(0, W * 0.045), H * 0.62 + (y - H * 0.62) * t + r.gauss(0, H * 0.045), a + r.uniform(-1.7, 1.7)))
    r.shuffle(at)
    lo, hi = ((78, 98, 36), (152, 164, 70)) if kind == "plane" else ((34, 62, 24), (92, 124, 48))
    for i, (x, y, a) in enumerate(at):
        c = tuple(q * depth(i, len(at)) for q in mix(lo, hi, min(1, max(0, i / len(at) * 0.7 + r.uniform(-0.1, 0.3)))))
        if r.random() < 0.05:
            c = mix(c, (150, 120, 46), 0.6)          # one on its way out
        if kind == "plane":
            plane_leaf(s, x, y, a, H * r.uniform(0.066, 0.096), c)
        else:
            s.leaf(x, y, a, H * r.uniform(0.115, 0.155), H * r.uniform(0.052, 0.070), c, 1.35, r.uniform(-0.3, 0.3), 0.1, 0.16)
    return s.done()


def gum(seed):
    """Blue gum: long sickles that hang."""
    s, r = Spray(seed), random.Random(seed)
    W, H = s.w, s.h
    at = []
    for k in range(9):
        x = W * (0.14 + 0.09 * k) + r.uniform(-20, 20)
        top = H * r.uniform(0.04, 0.16)
        low = H * r.uniform(0.55, 0.80)
        s.twig([(W / 2, 0), (W / 2 + (x - W / 2) * 0.6, top + H * 0.05), (x, H * 0.4), (x + r.uniform(-60, 60), low)], 11, (118, 92, 74))
        for _ in range(19):
            t = r.random()
            at.append((x + r.uniform(-24, 24), top + (low - top) * t, math.pi / 2 + r.uniform(-0.8, 0.8)))
    r.shuffle(at)
    for i, (x, y, a) in enumerate(at):
        c = tuple(q * depth(i, len(at)) for q in mix((62, 86, 66), (142, 156, 118), min(1, i / len(at) * 0.6 + r.uniform(0, 0.35))))
        s.leaf(x, y, a, H * r.uniform(0.17, 0.25), H * r.uniform(0.018, 0.028), c, 1.2, r.uniform(-0.7, 0.7), 0.25, 0.10)
    return s.done()


def frond(seed):
    """One palm frond, root on the left."""
    s, r = Spray(seed, 2), random.Random(seed)
    W, H = s.w, s.h
    mid = [(W * t, H * (0.56 - 0.22 * math.sin(math.pi * t * 0.8) + 0.10 * t)) for t in [i / 40 for i in range(41)]]
    n = 118
    for i in range(n):
        t = 0.10 + 0.88 * i / n
        j = min(39, int(t * 40))
        x, y = mid[j][0] + (t * 40 - j) * (mid[j + 1][0] - mid[j][0]), mid[j][1] + (t * 40 - j) * (mid[j + 1][1] - mid[j][1])
        along = math.atan2(mid[j + 1][1] - mid[j][1], mid[j + 1][0] - mid[j][0])
        l = H * 0.44 * math.sin(math.pi * (0.16 + 0.80 * t)) ** 0.7
        for side in (-1, 1):
            c = tuple(q * (0.72 if side > 0 else 1.0) * r.uniform(0.85, 1.12) for q in mix((74, 98, 44), (136, 146, 72), r.random()))
            s.leaf(x, y, along + side * (1.12 - 0.55 * t), l * r.uniform(0.9, 1.06), H * 0.024, c, 1.25, side * 0.35, 0.0, 0.08)
    s.d.line(mid, fill=rgb((150, 134, 74)), width=11, joint="curve")
    return s.done()


def shrub(seed, bougain=False):
    s, r = Spray(seed), random.Random(seed)
    W, H = s.w, s.h
    for k in range(9):
        a = -math.pi / 2 + (k - 4) * 0.32
        s.twig([(W / 2 + (k - 4) * 14, H), (W / 2 + math.cos(a) * H * 0.42, H * 0.95 + math.sin(a) * H * 0.62)], 9, (84, 66, 50))
    n = 380
    for i in range(n):
        a, d = r.uniform(0, 2 * math.pi), math.sqrt(r.random())
        x, y = W / 2 + math.cos(a) * d * W * 0.43, H * 0.55 + math.sin(a) * d * H * 0.42
        k = depth(i, n) * (1.12 - 0.3 * y / H)
        if bougain and r.random() < 0.62:
            c = tuple(q * k for q in mix((150, 18, 88), (236, 72, 158), r.random()))
            for p in range(3):
                s.leaf(x, y, a + p * 2.09, H * 0.042, H * 0.034, tuple(q * r.uniform(0.88, 1.1) for q in c), 1.18)
        else:
            c = tuple(q * k for q in mix((42, 72, 28), (118, 148, 58), r.random()))
            s.leaf(x, y, a + r.uniform(-0.8, 0.8), H * r.uniform(0.052, 0.076), H * r.uniform(0.024, 0.034), c, 1.25)
    return s.done()


def grass(seed, dry):
    s, r = Spray(seed), random.Random(seed)
    W, H = s.w, s.h
    n = 210 if dry else 150
    for i in range(n):
        x = W * (0.5 + r.gauss(0, 0.13))
        lean = (x - W / 2) / W * 1.5 + r.uniform(-0.22, 0.22)
        l = H * (r.uniform(0.45, 0.93) if dry else r.uniform(0.25, 0.62))
        c = mix((122, 98, 48), (222, 190, 112), r.random()) if dry else mix((62, 92, 34), (150, 172, 74), r.random())
        c = tuple(q * depth(i, n) for q in c)
        s.leaf(x, H * 0.995, -math.pi / 2 + lean, l, H * (0.010 if dry else 0.020), c, 1.1, lean * 0.9, -0.3, 0.05)
        if dry and r.random() < 0.35:      # the seed head
            q = -math.pi / 2 + lean * 1.9
            hx, hy = x + math.cos(-math.pi / 2 + lean * 1.4) * l * 0.97, H * 0.995 + math.sin(-math.pi / 2 + lean * 1.4) * l * 0.97
            for _ in range(7):
                s.leaf(hx, hy, q + r.uniform(-0.5, 0.5), H * 0.055, H * 0.009, tuple(z * 1.08 for z in c))
    return s.done()


def aloe(seed):
    s, r = Spray(seed), random.Random(seed)
    W, H = s.w, s.h
    s.d.line((W * 0.5, H * 0.7, W * 0.53, H * 0.12), fill=rgb((132, 84, 56)), width=13)
    for i in range(70):               # the red candle
        t = r.random()
        x, y = W * (0.5 + 0.03 * (1 - t)) + r.uniform(-1, 1) * W * 0.030 * (0.4 + t), H * (0.08 + 0.24 * t)
        s.leaf(x, y, math.pi / 2 + r.uniform(-0.9, 0.9), H * 0.055, H * 0.016, mix((176, 44, 14), (246, 122, 30), r.random()))
    n = 26
    for i in range(n):
        a = -math.pi / 2 + (i % 13 - 6) * 0.235 + r.uniform(-0.05, 0.05)
        k = depth(i, n)
        s.leaf(W / 2 + math.cos(a) * W * 0.03, H * 0.95, a, H * r.uniform(0.40, 0.55), H * 0.066, tuple(q * k for q in mix((74, 104, 82), (138, 158, 118), r.random())), 1.12, (a + math.pi / 2) * 0.35, -0.35, 0.2)
    return s.done()


def petals(seed):
    """What lies under a jacaranda, thickest in the middle."""
    s, r = Spray(seed), random.Random(seed)
    W, H = s.w, s.h
    for _ in range(1500):
        a, d = r.uniform(0, 2 * math.pi), abs(r.gauss(0, 0.21))
        if d > 0.48:
            continue
        x, y = W * (0.5 + math.cos(a) * d), H * (0.5 + math.sin(a) * d)
        c = mix((104, 86, 158), (190, 174, 230), r.random())
        l = H * r.uniform(0.010, 0.019)
        s.leaf(x, y, r.uniform(0, 6.28), l * 1.7, l * 0.9, tuple(q * r.uniform(0.75, 1.05) for q in c), 1.1)
    return s.done()


def bleed(sheet, colour):
    """Colour under the see-through parts, so that no dark rim shows when the picture is shrunk."""
    a = np.asarray(sheet).astype(np.float32)
    rgb_, alpha = a[..., :3], a[..., 3:] / 255.0
    out, seen = rgb_ * alpha, alpha.copy()
    for radius in (2, 5, 12, 30):
        f = ImageFilter.GaussianBlur(radius)
        soft = np.stack([np.asarray(Image.fromarray(out[..., k].astype(np.float32), "F").filter(f) if False else Image.fromarray(np.clip(out[..., k], 0, 255).astype(np.uint8)).filter(f)).astype(np.float32) for k in range(3)], -1)
        weight = np.asarray(Image.fromarray((seen[..., 0] * 255).astype(np.uint8)).filter(f)).astype(np.float32)[..., None] / 255.0
        fill = np.where(weight > 0.004, soft / np.maximum(weight, 0.004), 0)
        empty = seen < 0.02
        out = np.where(empty & (weight > 0.004), fill, out)
        seen = np.where(empty & (weight > 0.004), 1.0, seen)
    out = np.where(seen < 0.02, np.array(colour, np.float32), np.where(alpha > 0.02, rgb_, out))
    return Image.fromarray(np.concatenate([np.clip(out, 0, 255), a[..., 3:]], -1).astype(np.uint8), "RGBA")


def sheet():
    made = {"bloom1": bloom(11, False), "bloom2": bloom(12, True), "fern": fern(13), "plane1": broad(14, "plane"), "plane2": broad(15, "plane"), "fig1": broad(16, "fig"), "fig2": broad(17, "fig"),
            "gum": gum(18), "frond": frond(19), "shrub": shrub(20), "bougain": shrub(21, True), "veld": grass(22, True), "weeds": grass(23, False), "aloe": aloe(24), "petals": petals(25)}
    out = Image.new("RGBA", (TILE * GRID, TILE * GRID), (0, 0, 0, 0))
    for name, (c, r, w) in TILES.items():
        im = np.asarray(made[name]).copy()
        im[:3, :, 3] = im[:, :3, 3] = im[:, -3:, 3] = 0      # nothing touches the next tile
        if name not in ("veld", "weeds", "aloe", "shrub", "bougain"):
            im[-3:, :, 3] = 0
        solid = im[im[..., 3] > 128][:, :3]
        out.paste(bleed(Image.fromarray(im, "RGBA"), solid.mean(0) if len(solid) else (90, 100, 60)), (c * TILE, r * TILE))
    return out


# --- pictures of whole trees -----------------------------------------------------
def draw(mesh, look, right, up, centre, half_w, half_h, w, h, sun=None):
    """An orthographic picture of a tree_kit mesh: its colours, or lit if there is a sun. Back to front does not matter: it has a depth buffer."""
    import tree_kit as kit
    toward = np.cross(np.array(right, float), np.array(up, float))
    colour, alpha, depth_ = np.zeros((h, w, 3), np.float32), np.zeros((h, w), np.float32), np.full((h, w), 1e9, np.float32)
    H, W = look.shape[:2]
    for mat, (v, n, uv, c, tris) in mesh.parts.items():
        if not tris:
            continue
        v, n, uv, c = (np.array(q, np.float64) for q in (v, n, uv, c))
        rel = v - np.array(centre, float)
        sx, sy = (rel @ np.array(right, float) / half_w + 1) * w / 2, (1 - rel @ np.array(up, float) / half_h) * h / 2
        sz = rel @ toward
        for a, b, d in tris:
            x, y = sx[[a, b, d]], sy[[a, b, d]]
            x0, x1, y0, y1 = max(0, int(x.min())), min(w - 1, int(x.max()) + 1), max(0, int(y.min())), min(h - 1, int(y.max()) + 1)
            area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])
            if x1 < x0 or y1 < y0 or abs(area) < 1e-6:
                continue
            px, py = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
            k1 = ((px - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (py - y[0])) / area
            k2 = ((x[1] - x[0]) * (py - y[0]) - (px - x[0]) * (y[1] - y[0])) / area
            k0 = 1 - k1 - k2
            inside = (k0 >= 0) & (k1 >= 0) & (k2 >= 0)
            if not inside.any():
                continue
            z = k0 * sz[a] + k1 * sz[b] + k2 * sz[d]
            if mat == kit.LEAF:
                q = k0[..., None] * uv[a] + k1[..., None] * uv[b] + k2[..., None] * uv[d]
                t = look[np.clip((q[..., 1] * H).astype(int), 0, H - 1), np.clip((q[..., 0] * W).astype(int), 0, W - 1)]
                hit, rgb_ = inside & (t[..., 3] > 0.42), (t[..., :3] ** 2.2) * 1.0
            else:
                hit, rgb_ = inside, np.broadcast_to(np.array((0.105, 0.080, 0.062)), inside.shape + (3,))
            box = (slice(y0, y1 + 1), slice(x0, x1 + 1))
            hit &= z < depth_[box]
            if not hit.any():
                continue
            deep = (k0 * c[a, 2] + k1 * c[b, 2] + k2 * c[d, 2])[..., None] if mat == kit.LEAF else 0.8
            out = rgb_ * (0.35 + 0.65 * deep)
            if sun is not None:
                nn = k0[..., None] * n[a] + k1[..., None] * n[b] + k2[..., None] * n[d]
                nn /= np.linalg.norm(nn, axis=-1, keepdims=True) + 1e-9
                lit = np.clip(nn @ sun, 0, 1)[..., None]
                out = out * (1.9 * lit * np.array((1.0, 0.90, 0.72)) + (0.45 + 0.25 * nn[..., 2:3]) * np.array((0.75, 0.88, 1.0)))
            depth_[box] = np.where(hit, z, depth_[box])
            alpha[box] = np.where(hit, 1.0, alpha[box])
            colour[box] = np.where(hit[..., None], out, colour[box])
    return colour, alpha


def as_picture(colour, alpha):
    return Image.fromarray((np.concatenate([np.clip(colour, 0, 1) ** (1 / 2.2), alpha[..., None]], -1) * 255).astype(np.uint8), "RGBA")


def far_one(job):
    """One tree from the south and from the west, as make_trees.py puts it on two crossed cards."""
    import tree_kit as kit
    name, look = job
    m = kit.KINDS[name](0)
    _, half, top = kit.far(name)
    out = []
    for right in ((1, 0, 0), (0, 1, 0)):
        colour, alpha = draw(m, look, right, (0, 0, 1), (0, 0, top / 2), half, top / 2, TILE * 3 // 2, TILE * 3 // 2)
        out.append(as_picture(colour, alpha).resize((TILE, TILE), Image.LANCZOS))
    return name, out


def look_one(job):
    import tree_kit as kit
    name, lod, look = job
    m = kit.KINDS[name](lod)
    lo, hi = kit.bounds(m)
    tall = max(hi[2], (hi[0] - lo[0]), 200) * 0.54
    s = np.array((0.55, -0.45, 0.70))
    a = math.radians(24)
    colour, alpha = draw(m, look, (1, 0, 0), (0, math.sin(a) * -1, math.cos(a)), (0, 0, hi[2] / 2), tall, tall, 420, 420, s / np.linalg.norm(s))
    im = as_picture(colour, alpha)
    ground = Image.new("RGBA", im.size, (158, 172, 188, 255))
    ground.alpha_composite(im)
    return name, lod, ground.convert("RGB")


if __name__ == "__main__":
    from concurrent.futures import ProcessPoolExecutor
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import tree_kit
    os.makedirs(OUT, exist_ok=True)
    s = sheet()
    s.save(os.path.join(OUT, "T_Foliage_D.png"))
    a = np.asarray(s)[..., 3] / 255.0
    print("foliage sheet", s.size, "covered", {n: round(float(a[r * TILE:(r + 1) * TILE, c * TILE:(c + w) * TILE].mean()), 2) for n, (c, r, w) in TILES.items()})
    look = np.asarray(s).astype(np.float32) / 255
    G = tree_kit.FAR_GRID
    with ProcessPoolExecutor(6) as pool:
        whole = Image.new("RGBA", (TILE * G, TILE * G), (0, 0, 0, 0))
        for name, pair in pool.map(far_one, [(n, look) for n in tree_kit.TALL]):
            i = tree_kit.TALL.index(name)
            for k, im in enumerate(pair):
                px = np.asarray(im)
                body = px[px[..., 3] > 128][:, :3]
                whole.paste(bleed(im, body.mean(0)), ((i % G) * TILE, ((i // G) * 2 + k) * TILE))
        whole.save(os.path.join(OUT, "T_TreeFar_D.png"))
        print("far trees", whole.size)
        if "look" in sys.argv:
            names = list(tree_kit.KINDS)
            board = Image.new("RGB", (420 * 8, 420 * 4))
            for name, lod, im in pool.map(look_one, [(n, l, look) for l in (0, 1) for n in names]):
                i = names.index(name)
                board.paste(im, (420 * (i % 8), 420 * (i // 8 + 2 * lod)))
            os.makedirs(os.path.join(ROOT, "Saved", "Playtest"), exist_ok=True)
            board.save(os.path.join(ROOT, "Saved", "Playtest", "trees.png"))
