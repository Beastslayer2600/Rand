# Shapes for Marshalltown's buildings: walls with real openings, recessed windows,
# balconies, shopfronts, canopies and rooftops. Pure Python, no Unreal calls, so it
# can be checked outside the editor. make_marshalltown.py turns each into a mesh.
# Units are centimetres; UV0 is in metres so every brick and tile has its real size.
import math
import random

WALL, TRIM, GLASS, METAL, SHOP, ROOF, SHUTTER, SIGN = range(8)
SLOTS = ["Wall", "Trim", "Glass", "Metal", "ShopGlass", "Roof", "Shutter", "Sign"]
SIGNS = 16            # rows in the sign atlas
GROUND = 460.0        # height of the shop floor
FLOOR = 340.0


class Mesh:
    """Quads per material: positions, one normal each, UV0 and a per-quad random seed."""

    def __init__(self, seed):
        self.rng = random.Random(seed)
        self.extra = random.Random(seed + 1)  # for close-up clutter only, so every level of detail agrees on the rest
        self.parts = {}
        self.signs = []  # shuffled, so a business never appears twice in one building

    def quad(self, mat, pts, n, uv, seed=0.0):
        v, nr, u, c, t = self.parts.setdefault(mat, ([], [], [], [], []))
        i = len(v)
        v.extend(pts)
        nr.extend([n] * 4)
        u.extend(uv)
        c.extend([seed] * 4)
        # Unreal is left-handed: wind so that the face looks along n.
        a, b, d = pts[0], pts[1], pts[2]
        e1 = [b[k] - a[k] for k in range(3)]
        e2 = [d[k] - a[k] for k in range(3)]
        cr = (e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0])
        if cr[0] * n[0] + cr[1] * n[1] + cr[2] * n[2] > 0:
            t.extend([(i, i + 2, i + 1), (i, i + 3, i + 2)])
        else:
            t.extend([(i, i + 1, i + 2), (i, i + 2, i + 3)])

    def triangles(self):
        return sum(len(p[4]) for p in self.parts.values())

    def block(self, mat, x0, x1, y0, y1, z0, z1, bottom=True):
        """An axis-aligned box in building space."""
        F = Face(self, (0, 0), (1, 0), (0, -1))
        F.box(mat, x0, x1, z0, z1, -y1, -y0, back=True, bottom=bottom)

    def cylinder(self, mat, x, y, r, z0, z1, sides=12):
        for i in range(sides):
            a, b = 2 * math.pi * i / sides, 2 * math.pi * (i + 1) / sides
            p, q = (x + r * math.cos(a), y + r * math.sin(a)), (x + r * math.cos(b), y + r * math.sin(b))
            m = (a + b) / 2
            u0, u1 = a * r / 100, b * r / 100
            self.quad(mat, [(p[0], p[1], z0), (q[0], q[1], z0), (q[0], q[1], z1), (p[0], p[1], z1)], (math.cos(m), math.sin(m), 0),
                      [(u0, -z0 / 100), (u1, -z0 / 100), (u1, -z1 / 100), (u0, -z1 / 100)])
            self.quad(mat, [(x, y, z1), (p[0], p[1], z1), (q[0], q[1], z1), (x, y, z1)], (0, 0, 1),
                      [(0, 0), (0.3, 0), (0.3, 0.3), (0, 0)])


class Face:
    """One side of a building: u runs along it, z up, d outwards from the wall."""

    def __init__(self, mesh, origin, along, out):
        self.m, self.o, self.a, self.n = mesh, origin, along, out

    def p(self, u, z, d):
        return (self.o[0] + self.a[0] * u + self.n[0] * d, self.o[1] + self.a[1] * u + self.n[1] * d, z)

    def front(self, mat, u0, u1, z0, z1, d=0.0, uv=None, seed=0.0):
        if u1 - u0 < 0.5 or z1 - z0 < 0.5:
            return
        self.m.quad(mat, [self.p(u0, z0, d), self.p(u1, z0, d), self.p(u1, z1, d), self.p(u0, z1, d)], (self.n[0], self.n[1], 0),
                    uv or [(u0 / 100, -z0 / 100), (u1 / 100, -z0 / 100), (u1 / 100, -z1 / 100), (u0 / 100, -z1 / 100)], seed)

    def flat(self, mat, u0, u1, d0, d1, z, up):
        self.m.quad(mat, [self.p(u0, z, d0), self.p(u1, z, d0), self.p(u1, z, d1), self.p(u0, z, d1)], (0, 0, 1 if up else -1),
                    [(u0 / 100, d0 / 100), (u1 / 100, d0 / 100), (u1 / 100, d1 / 100), (u0 / 100, d1 / 100)])

    def side(self, mat, u, z0, z1, d0, d1, right):
        s = 1 if right else -1
        self.m.quad(mat, [self.p(u, z0, d0), self.p(u, z0, d1), self.p(u, z1, d1), self.p(u, z1, d0)], (self.a[0] * s, self.a[1] * s, 0),
                    [(d0 / 100, -z0 / 100), (d1 / 100, -z0 / 100), (d1 / 100, -z1 / 100), (d0 / 100, -z1 / 100)])

    def box(self, mat, u0, u1, z0, z1, d0, d1, back=False, bottom=True):
        self.front(mat, u0, u1, z0, z1, d1)
        self.side(mat, u0, z0, z1, d0, d1, False)
        self.side(mat, u1, z0, z1, d0, d1, True)
        self.flat(mat, u0, u1, d0, d1, z1, True)
        if bottom:
            self.flat(mat, u0, u1, d0, d1, z0, False)
        if back:
            n = (-self.n[0], -self.n[1], 0)
            self.m.quad(mat, [self.p(u0, z0, d0), self.p(u1, z0, d0), self.p(u1, z1, d0), self.p(u0, z1, d0)], n,
                        [(u0 / 100, -z0 / 100), (u1 / 100, -z0 / 100), (u1 / 100, -z1 / 100), (u0 / 100, -z1 / 100)])

    def hole(self, mat, u0, u1, z0, z1, depth):
        """The four inner sides of an opening."""
        self.side(mat, u0, z0, z1, -depth, 0, True)
        self.side(mat, u1, z0, z1, -depth, 0, False)
        self.flat(mat, u0, u1, -depth, 0, z0, True)
        self.flat(mat, u0, u1, -depth, 0, z1, False)

    def window(self, u0, u1, z0, z1, depth, panes, lod, wall=WALL, sill=True, transom=0.0, far=0.0):
        """Glass set back in the wall. UV is 0..1 over the window: the room behind it is drawn by the material."""
        rng = self.m.rng
        if lod == 2:   # from afar a pane is just a pane
            self.front(GLASS, u0, u1, z0, z1, far, [(0, 1), (1, 1), (1, 0), (0, 0)], rng.random())
            return
        self.hole(wall, u0, u1, z0, z1, depth)
        self.front(GLASS, u0, u1, z0, z1, -depth, [(0, 1), (1, 1), (1, 0), (0, 0)], rng.random())
        if lod == 0:
            f, d = 5.0, -depth + 5.0
            for k in range(panes + 1):
                c = min(max(u0 + (u1 - u0) * k / panes, u0 + f / 2), u1 - f / 2)
                self.front(METAL, c - f / 2, c + f / 2, z0, z1, d)
            for z in (z0, z1 - f) + ((z0 + (z1 - z0) * transom,) if transom else ()):
                self.front(METAL, u0, u1, z, z + f, d + 0.4)
        if sill and lod < 2:
            self.box(TRIM, u0 - 8, u1 + 8, z0 - 9, z0, 0, 11, bottom=lod == 0)

    def around(self, mat, u0, u1, z0, z1, h0, h1, k0, k1):
        """Wall from u0..u1, z0..z1 with one opening h0..h1, k0..k1 left in it."""
        self.front(mat, u0, u1, z0, k0)
        self.front(mat, u0, u1, k1, z1)
        self.front(mat, u0, h0, k0, k1)
        self.front(mat, h1, u1, k0, k1)

    def aircon(self, u, z):
        self.box(METAL, u, u + 82, z, z + 58, 2, 34)


def shopfront(F, width, bays, lod, lobby, lo=-4, hi=4):
    """Street level: glass or a roller shutter per bay, a painted signboard, and the concrete canopy over the pavement."""
    rng, w = F.m.rng, width / bays
    pier = 34.0
    for i in range(bays):
        u0, u1 = i * w, (i + 1) * w
        F.front(TRIM, u0, u0 + pier, 0, 330)
        F.front(TRIM, u1 - pier, u1, 0, 330)
        a, b = u0 + pier, u1 - pier
        F.hole(TRIM, a, b, 0, 300, 28)
        F.front(TRIM, a, b, 300, 330)
        roll = rng.random()
        if roll < 0.38 and not lobby:
            F.front(SHUTTER, a, b, 0, 300, -24, seed=rng.random())
        else:
            door = b - (b - a) / 3
            F.front(TRIM, a, door, 0, 42, -22)
            F.front(METAL if lod < 2 else TRIM, door, b, 0, 42, -21)   # kick plate
            F.front(SHOP, a, b, 42, 300, -28, [(0, 1), (1, 1), (1, 0), (0, 0)], rng.random())
            if lod == 0:
                for k in range(4):
                    c = a + (b - a) * k / 3
                    F.front(METAL, max(a, c - 4), min(b, c + 4), 42, 300, -22)
                F.front(METAL, a, b, 214, 222, -21)
                F.front(METAL, door, door + 9, 0, 214, -20)
                F.front(METAL, b - 9, b, 0, 214, -20)
                F.box(METAL, door + 14, door + 18, 90, 140, -20, -13)
                if roll > 0.8 and not lobby:  # shutter half up
                    F.front(SHUTTER, a, b, 210, 300, -14, seed=roll)
        if lobby:
            F.front(WALL, u0, u1, 330, GROUND)
            continue
        if not F.m.signs:
            F.m.signs = rng.sample(range(SIGNS - 1), SIGNS - 1)
        row = F.m.signs.pop()
        if roll < 0.08:
            row = SIGNS - 1   # "To let", only over a closed shutter
        F.box(METAL if lod < 2 else TRIM, a, b, 334, 412, 0, 7)
        F.front(SIGN, a + 3, b - 3, 337, 409, 7.6, [(0, (row + 1) / SIGNS), (1, (row + 1) / SIGNS), (1, row / SIGNS), (0, row / SIGNS)], rng.random())
        F.front(WALL, u0, a, 330, GROUND)
        F.front(WALL, b, u1, 330, GROUND)
        F.front(WALL, a, b, 412, GROUND)
        F.front(WALL, a, b, 330, 334)
    if not lobby:
        F.box(TRIM, lo, width + hi, 418, 440, 0, 215)
        if lod == 0:
            for i in range(bays + 1):
                F.box(METAL, min(max(i * w - 3, 0), width - 6), min(max(i * w + 3, 6), width), 440, 446, 0, 190, bottom=False)


def upper(F, style, width, bays, floors, lod, street):
    rng, w = F.m.rng, width / bays
    top = GROUND + floors * FLOOR
    for s in range(floors):
        z = GROUND + s * FLOOR
        for i in range(bays):
            u0, u1 = i * w, (i + 1) * w
            if style == "deco":        # 1930s plaster: tall windows between piers
                h0, h1, k0, k1 = u0 + w * 0.22, u1 - w * 0.22, z + 78, z + 288
                F.around(WALL, u0, u1, z, z + FLOOR, h0, h1, k0, k1)
                F.window(h0, h1, k0, k1, 24, 2, lod, transom=0.68)
            elif style == "brick":     # face-brick flats, a balcony on every third bay
                if street and i % 3 == 1 and w > 240:   # not over an alley: the neighbour is too close
                    h0, h1, k0, k1 = u0 + 40, u1 - 40, z + 12, z + 262
                    F.around(WALL, u0, u1, z, z + FLOOR, h0, h1, k0, k1)
                    F.window(h0, h1, k0, k1, 20, 3, lod, sill=False)
                    F.box(TRIM, u0 + 12, u1 - 12, z - 8, z + 10, 0, 118)
                    if lod < 2:
                        F.box(METAL, u0 + 14, u1 - 14, z + 104, z + 109, 112, 117)
                    if lod == 0:
                        bars = int((w - 28) / 26)
                        for k in range(bars + 1):
                            c = u0 + 14 + (w - 30) * k / bars
                            F.front(METAL, c, c + 2.4, z + 10, z + 104, 114)
                        for c, right in ((u0 + 14, False), (u1 - 14, True)):
                            for k in range(5):
                                F.side(METAL, c, z + 10, z + 104, 8 + k * 24, 10.4 + k * 24, right)
                        if F.m.extra.random() < 0.35:  # washing
                            u = u0 + 30
                            while u < u1 - 90:
                                g = F.m.extra.uniform(34, 70)
                                F.front(SIGN, u, u + g, z + 112 - F.m.extra.uniform(55, 95), z + 112, 119, [(0.02, 0.01), (0.03, 0.01), (0.03, 0.012), (0.02, 0.012)], 0.05 + 0.9 * F.m.extra.random())
                                u += g + F.m.extra.uniform(4, 20)
                else:
                    h0, h1, k0, k1 = u0 + w * 0.2, u1 - w * 0.2, z + 92, z + 262
                    F.around(WALL, u0, u1, z, z + FLOOR, h0, h1, k0, k1)
                    F.window(h0, h1, k0, k1, 16, 3, lod)
            elif style == "grid":      # 1960s concrete egg-crate with coloured panels
                F.front(WALL, u0, u1, z, z + 96, -42)
                F.window(u0 + 11, u1 - 11, z + 96, z + 306, 48, 2, lod, wall=TRIM, sill=False, transom=0.75, far=-42)
                F.front(TRIM, u0 + 11, u1 - 11, z + 306, z + FLOOR, -42 if lod == 2 else 0)
            elif style == "ribbon":    # 1970s precast bands and strip windows
                h0, h1 = u0, u1
                e0, e1 = u0 - (14 if i == 0 else 0), u1 + (14 if i == bays - 1 else 0)   # the bands meet round the corner
                F.front(WALL, e0, e1, z, z + 112, 14)
                F.front(WALL, e0, e1, z + 268, z + FLOOR, 14)
                if i == 0:
                    F.front(TRIM, 0, 18, z + 112, z + 268, 0.6)
                if i == bays - 1:
                    F.front(TRIM, width - 18, width, z + 112, z + 268, 0.6)
                F.window(h0, h1, z + 112, z + 268, 16, 2, lod, wall=TRIM, sill=False)
            elif style == "glass":     # curtain wall
                F.front(GLASS, u0, u1, z + 58, z + FLOOR, 0, [(0, 1), (1, 1), (1, 0), (0, 0)], rng.random())
                F.front(WALL, u0, u1, z, z + 58, 0)
            elif style == "curtain":   # glass from slab to slab, a dark line at every floor
                F.front(GLASS, u0, u1, z + 40, z + FLOOR, 0, [(0, 1), (1, 1), (1, 0), (0, 0)], rng.random())
                F.front(TRIM, u0, u1, z, z + 40, 0)
            elif style == "fin":       # white upright fins, glass behind them
                F.front(GLASS, u0 + 34, u1 - 34, z + 30, z + FLOOR, 0, [(0, 1), (1, 1), (1, 0), (0, 0)], rng.random())
                F.front(TRIM, u0 + 34, u1 - 34, z, z + 30, 0)
            elif style == "slab":      # deep white floors with the glass set back between them
                F.front(GLASS, u0, u1, z + 74, z + FLOOR - 22, -34 if lod < 2 else 30, [(0, 1), (1, 1), (1, 0), (0, 0)], rng.random())
            elif style == "mall":      # blank cladding, a glazed strip here and there, and what the shops want to tell the road
                kind = rng.random()
                if s == 0 and kind < 0.30:
                    F.front(GLASS, u0, u1, z, z + FLOOR, 0, [(0, 1), (1, 1), (1, 0), (0, 0)], rng.random())
                else:
                    F.front(WALL if (i // 2 + s) % 3 else TRIM, u0, u1, z, z + FLOOR, 0)
                    if s == floors - 1 and kind > 0.72 and lod < 2:
                        row = rng.randrange(SIGNS - 1)
                        F.box(METAL, u0 + 24, u1 - 24, z + 96, z + 238, 0, 16)
                        F.front(SIGN, u0 + 30, u1 - 30, z + 102, z + 232, 16.6, [(0, (row + 1) / SIGNS), (1, (row + 1) / SIGNS), (1, row / SIGNS), (0, row / SIGNS)], rng.random())
            if lod == 0 and style in ("deco", "brick") and F.m.extra.random() < 0.13:
                F.aircon(u0 + w * 0.5 - 40, z + 14 if style == "deco" else z + 22)
        # What runs along the whole storey.
        if style == "grid" and lod < 2:
            F.box(TRIM, 0, width, z - 11, z + 11, -48, 26)
        if style == "ribbon":
            for a in (z + 112, z + 268):
                F.flat(TRIM, -14, width, -16, 14, a, a < z + 200)
        if style == "glass" and lod < 2:
            F.box(METAL, 0, width, z + 54, z + 62, 0, 7, bottom=False)
        if style == "curtain" and lod == 0:
            F.box(METAL, 0, width, z + 34, z + 44, 0, 9, bottom=False)
        if style == "slab":
            F.box(WALL, -44, width + 44, z - 22, z + 74, -34 if lod < 2 else 0, 44)
    if style == "ribbon":
        F.flat(TRIM, -14, width, 0, 14, GROUND, False)
        F.flat(TRIM, -14, width, 0, 14, top, True)
    for i in range(bays + 1):
        c = i * w
        if style == "deco" and lod < 2:
            F.box(WALL, max(0, c - 21), min(width, c + 21), GROUND + 20, top + 60, 0, 17, bottom=lod == 0)
        elif style == "grid":
            F.box(TRIM, max(0, c - 11), min(width, c + 11), GROUND, top, -48, 22, bottom=False)
        elif style == "glass" and lod < 2:
            F.box(METAL, max(0, c - 4), min(width, c + 4), GROUND, top, 0, 10, bottom=False)
        elif style == "curtain" and lod < 2:
            F.box(METAL, max(0, c - 3), min(width, c + 3), GROUND, top, 0, 13, bottom=False)
        elif style == "fin":
            if lod < 2:
                F.box(WALL, max(-30, c - 34), min(width + 30, c + 34), GROUND, top + 60, 0, 46, bottom=lod == 0)
            else:
                F.front(WALL, max(0, c - 34), min(width, c + 34), GROUND, top, 20)
    if style == "brick" and lod < 2:   # rain pipes
        for c in (w * 0.5 if bays < 3 else w, width - 26):
            F.box(METAL, c - 5, c + 5, GROUND, top, 0, 11, bottom=False)
    if style == "slab":
        F.box(WALL, -44, width + 44, top - 22, top + 40, -34 if lod < 2 else 0, 44)
    if style in ("deco", "brick"):
        F.box(TRIM, 0, width, GROUND - 6, GROUND + 18, 0, 13 if style == "brick" else 22)


def roof(m, w, d, top, lod):
    """Gravel, a parapet with thickness, and what collects up there."""
    rng, hw, hd, t, p = m.rng, w / 2, d / 2, 24.0, 95.0
    F = Face(m, (0, 0), (1, 0), (0, 1))
    F.flat(ROOF, -hw + t, hw - t, -hd + t, hd - t, top + 4, True)
    for f, width in sides(m, w, d):
        f.front(WALL, 0, width, top, top + p)
        f.side(WALL, 0, top, top + p, -t, 0, False)
        f.side(WALL, width, top, top + p, -t, 0, True)
        f.box(TRIM, -5, width + 5, top + p, top + p + 13, -t - 5, 6)
        n = (-f.n[0], -f.n[1], 0)
        m.quad(WALL, [f.p(t, top, -t), f.p(width - t, top, -t), f.p(width - t, top + p, -t), f.p(t, top + p, -t)], n,
               [(0, 0), (width / 100, 0), (width / 100, -p / 100), (0, -p / 100)])
    if lod == 2:
        return
    x, y = rng.uniform(-0.18, 0.18) * w, rng.uniform(-0.18, 0.18) * d
    a, b = w * rng.uniform(0.13, 0.18), d * rng.uniform(0.13, 0.18)
    m.block(WALL, x - a, x + a, y - b, y + b, top, top + 330, bottom=False)          # lift room
    m.block(TRIM, x - a - 16, x + a + 16, y - b - 16, y + b + 16, top + 330, top + 348)
    if lod:
        return
    sx = -1 if x > 0 else 1
    for k in range(rng.choice([1, 2, 2, 3])):                                         # water tanks
        m.cylinder(SHUTTER, sx * w * 0.33, -d * 0.3 + k * 235, 95, top + 40, top + 250)
        m.block(TRIM, sx * w * 0.33 - 90, sx * w * 0.33 + 90, -d * 0.3 + k * 235 - 90, -d * 0.3 + k * 235 + 90, top, top + 40)
    for k in range(rng.randint(2, 4)):                                                # air handling
        u, v = -sx * w * rng.uniform(0.28, 0.36), -d * 0.32 + k * d * 0.2
        m.block(METAL, u - 85, u + 85, v - 60, v + 60, top + 20, top + 140)
    m.block(METAL, x - 3, x + 3, y - 3, y + 3, top + 348, top + 760)                  # mast
    m.block(METAL, x - 70, x + 70, y - 2, y + 2, top + 690, top + 694)


def sides(m, w, d):
    hw, hd = w / 2, d / 2
    # u runs left to right as seen from the street, or every sign reads backwards.
    return [(Face(m, (hw, -hd), (-1, 0), (0, -1)), w), (Face(m, (hw, hd), (0, -1), (1, 0)), d),
            (Face(m, (-hw, hd), (1, 0), (0, 1)), w), (Face(m, (-hw, -hd), (0, 1), (-1, 0)), d)]


BAY = {"deco": 300, "brick": 330, "grid": 290, "ribbon": 360, "glass": 180, "curtain": 260, "fin": 300, "slab": 420, "mall": 640}


def building(style, w, d, floors, seed, lod=0, street=(True, True, False, False), lobby=False):
    """Centred on the origin, standing on z = 0. The same seed gives the same building at every level of detail.
    street: which of the -Y, +X, +Y and -X sides have shops and a canopy. lobby: plain glass there instead."""
    m = Mesh(seed)
    for i, ((f, width), shops) in enumerate(zip(sides(m, w, d), street)):
        bays = max(2, round(width / BAY[style]))
        if shops:
            # Two canopies meet over the street corner that the first two sides share.
            shopfront(f, width, max(2, round(width / 520)), lod, lobby, -215 if i == 0 and street[1] else -4, 0 if i == 1 and street[0] else 4)
        else:
            f.front(WALL, 0, width, 0, GROUND)
        upper(f, style, width, bays, floors, lod, shops)
    top = GROUND + floors * FLOOR
    if style == "grid":   # corners behind the egg-crate
        for f, width in sides(m, w, d):
            f.front(WALL, 0, 11, GROUND, top, -40)
    roof(m, w, d, top, lod)
    return m


# --- low buildings: houses, sheds -------------------------------------------------
def slope(m, mat, a, b, c, d, seed=0.0):
    """A roof sheet: a-b along the gutter, c-d along the ridge above b and a. The ribs run up it."""
    e1 = [b[k] - a[k] for k in range(3)]
    e2 = [d[k] - a[k] for k in range(3)]
    n = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]]
    if n[2] < 0:
        n = [-k for k in n]
    size = math.sqrt(sum(k * k for k in n))
    wide, high = math.sqrt(sum(k * k for k in e1)) / 100, math.sqrt(sum(k * k for k in e2)) / 100
    m.quad(mat, [a, b, c, d], tuple(k / size for k in n), [(0, 0), (0, wide), (high, wide), (high, 0)], seed)


def gable(m, x0, x1, y0, y1, z, rise, seed, lod, over=45.0, sheet=SHUTTER, end=WALL):
    """A pitched roof with its ridge along x, over walls that stop at z."""
    my, k = (y0 + y1) / 2, rise / ((y1 - y0) / 2)
    lo = z - over * k
    slope(m, sheet, (x0 - over, y0 - over, lo), (x1 + over, y0 - over, lo), (x1 + over, my, z + rise), (x0 - over, my, z + rise), seed)
    slope(m, sheet, (x1 + over, y1 + over, lo), (x0 - over, y1 + over, lo), (x0 - over, my, z + rise), (x1 + over, my, z + rise), seed)
    for x, s in ((x0, -1), (x1, 1)):
        m.quad(end, [(x, y0, z), (x, y1, z), (x, my, z + rise), (x, my, z + rise)], (s, 0, 0), [(y0 / 100, 0), (y1 / 100, 0), (my / 100, -rise / 100), (my / 100, -rise / 100)])
    if lod < 2:   # under the eaves, and the ridge
        for y, s in ((y0, -1), (y1, 1)):
            m.block(TRIM, x0 - over, x1 + over, min(y + s * over - 6, y + s * over + 6), max(y + s * over - 6, y + s * over + 6), lo - 16, lo + 3)
        m.block(sheet, x0 - over, x1 + over, my - 14, my + 14, z + rise - 3, z + rise + 7, bottom=False)


def house(w, d, seed, lod=0, storeys=1):
    """A Highveld bungalow on z = 0, its front door and stoep on -Y: plaster, a tin roof, burglar bars, a chimney."""
    m = Mesh(seed)
    rng, hw, hd, top, stoep = m.rng, w / 2, d / 2, 20 + 290.0 * storeys, 230.0
    m.block(TRIM, -hw - 8, hw + 8, -hd + stoep - 8, hd + 8, 0, 20, bottom=False)
    walls = [(Face(m, (hw, -hd + stoep), (-1, 0), (0, -1)), w, True), (Face(m, (hw, hd), (0, -1), (1, 0)), d - stoep, False),
             (Face(m, (-hw, hd), (1, 0), (0, 1)), w, False), (Face(m, (-hw, -hd + stoep), (0, 1), (-1, 0)), d - stoep, False)]
    for F, wide, front in walls:
        bays = max(2, round(wide / 330))
        b = wide / bays
        for s in range(storeys):
            z = 20 + 290 * s
            for i in range(bays):
                u0, u1 = i * b, (i + 1) * b
                if front and s == 0 and i == bays // 2:      # the door
                    a0, a1 = u0 + b / 2 - 48, u0 + b / 2 + 48
                    F.front(WALL, u0, a0, z, z + 290)
                    F.front(WALL, a1, u1, z, z + 290)
                    F.front(WALL, a0, a1, z + 210, z + 290)
                    F.hole(TRIM, a0, a1, z, z + 210, 14)
                    F.front(SHUTTER, a0, a1, z, z + 210, -14, [(0, 0.02), (0.02, 0.02), (0.02, 0), (0, 0)], rng.random())
                    continue
                h0, h1, k0, k1 = u0 + b * 0.22, u1 - b * 0.22, z + 92, z + 218
                F.around(WALL, u0, u1, z, z + 290, h0, h1, k0, k1)
                F.window(h0, h1, k0, k1, 12, 3, lod)
                if lod == 0:                                  # burglar bars
                    for j in range(1, 8):
                        F.front(METAL, h0 + (h1 - h0) * j / 8 - 0.8, h0 + (h1 - h0) * j / 8 + 0.8, k0, k1, -3)
    seed_ = rng.random()
    gable(m, -hw, hw, -hd + stoep, hd, top, (d - stoep) * 0.24, seed_, lod)
    m.block(TRIM, -hw, hw, -hd, -hd + stoep, 0, 18, bottom=False)          # the stoep
    slope(m, SHUTTER, (-hw - 20, -hd - 25, 238), (hw + 20, -hd - 25, 238), (hw + 20, -hd + stoep, 292), (-hw - 20, -hd + stoep, 292), seed_)
    F = Face(m, (0, 0), (1, 0), (0, 1))
    F.flat(TRIM, -hw - 20, hw + 20, -hd - 25, -hd + stoep, 236, False)
    if lod < 2:
        n = max(2, round(w / 380))
        for i in range(n + 1):
            x = -hw + 14 + (w - 28) * i / n
            m.block(TRIM, x - 9, x + 9, -hd + 5, -hd + 23, 18, 238, bottom=False)
        m.block(WALL, hw * 0.45, hw * 0.45 + 70, hd * 0.35, hd * 0.35 + 60, top, top + (d - stoep) * 0.24 + 80, bottom=False)
    return m


def shed(w, d, seed, lod=0, high=620.0):
    """A warehouse: brick to shoulder height, sheet iron above it, roller doors and a dock on -Y."""
    m = Mesh(seed)
    rng, hw, hd, base = m.rng, w / 2, d / 2, 240.0
    paint = rng.random()
    for i, (F, wide) in enumerate(sides(m, w, d)):
        doors = max(1, round(wide / 900)) if i == 0 else 0
        b = wide / max(doors, 1)
        if not doors:
            F.front(WALL, 0, wide, 0, base)
            F.front(SHUTTER, 0, wide, base, high, 3, [(-0.01 * base, 0), (-0.01 * base, wide / 100), (-0.01 * high, wide / 100), (-0.01 * high, 0)], paint)
        for k in range(doors):
            u0, u1 = k * b, (k + 1) * b
            a0, a1 = u0 + b / 2 - 210, u0 + b / 2 + 210
            for s0, s1 in ((u0, a0), (a1, u1)):
                F.front(WALL, s0, s1, 0, base)
                F.front(SHUTTER, s0, s1, base, high, 3, [(-0.01 * base, s0 / 100), (-0.01 * base, s1 / 100), (-0.01 * high, s1 / 100), (-0.01 * high, s0 / 100)], paint)
            F.front(SHUTTER, a0, a1, 440, high, 3, [(-4.4, a0 / 100), (-4.4, a1 / 100), (-0.01 * high, a1 / 100), (-0.01 * high, a0 / 100)], paint)
            F.hole(TRIM, a0, a1, 0, 440, 30)
            F.front(SHUTTER, a0, a1, 0, 440, -30, seed=rng.random())
            if lod < 2:
                F.box(METAL, a0 - 25, a0 - 5, 0, 110, 0, 26)
                F.box(METAL, a1 + 5, a1 + 25, 0, 110, 0, 26)
        if lod < 2 and i != 0:
            n = round(wide / 600)
            for k in range(n + 1):
                u = min(max(wide * k / n, 14), wide - 14)
                F.box(TRIM, u - 14, u + 14, 0, high, 0, 14, bottom=False)
        F.box(TRIM, 0, wide, base - 6, base + 8, 0, 9, bottom=False)
    row = rng.randrange(SIGNS - 1)
    F = Face(m, (hw, -hd), (-1, 0), (0, -1))
    F.front(SIGN, w / 2 - 330, w / 2 + 330, high - 118, high - 26, 9, [(0, (row + 1) / SIGNS), (1, (row + 1) / SIGNS), (1, row / SIGNS), (0, row / SIGNS)], 0.5)
    gable(m, -hw, hw, -hd, hd, high, d * 0.13, 0.36, lod, over=30.0, end=SHUTTER)
    if lod == 0:
        for k in range(max(2, round(w / 700))):   # turning ventilators
            m.cylinder(METAL, -hw + w * (k + 0.5) / max(2, round(w / 700)), 0, 34, high + d * 0.13, high + d * 0.13 + 62)
    return m


def container(seed, lod=0):
    """A twenty-foot container on z = 0, its doors to +X."""
    m = Mesh(seed)
    s, hw, hd, top = (seed + 0.5) / 6.0, 303.0, 122.0, 259.0
    for i, (F, wide) in enumerate(sides(m, 606, 244)):
        ribs = [(-0.01 * 8, 0), (-0.01 * 8, wide / 60), (-0.01 * top, wide / 60), (-0.01 * top, 0)]
        F.front(SHUTTER, 0, wide, 8, top, 0, ribs, s)
        if lod == 0:
            for a, b in ((0, 12), (wide - 12, wide)):
                F.box(SHUTTER, a, b, 0, top, 0, 4)
            F.box(SHUTTER, 12, wide - 12, 0, 14, 0, 4)
            F.box(SHUTTER, 12, wide - 12, top - 12, top, 0, 4)
            if i == 1:
                for u in (62, 104, 140, 182):
                    F.box(METAL, u - 2, u + 2, 14, top - 12, 4, 9)
                    F.box(METAL, u - 2, u + 14, 108, 114, 9, 13)
    F = Face(m, (0, 0), (1, 0), (0, 1))
    m.quad(SHUTTER, [(-hw, -hd, top), (hw, -hd, top), (hw, hd, top), (-hw, hd, top)], (0, 0, 1), [(0, 0), (0, 10), (2.4, 10), (2.4, 0)], s)
    for p, v in m.parts.items():   # one colour all over, frame and all
        if p == SHUTTER:
            v[3][:] = [s] * len(v[3])
    return m


def low(kind, w, d, seed, lod, storeys):
    return house(w, d, seed, lod, storeys) if kind == "house" else shed(w, d, seed, lod) if kind == "shed" else container(seed, lod)


def solid(kind, w, d, storeys):
    """What a low building is to bump into: x0, x1, y0, y1, height. The stoep of a house can be stood on."""
    if kind == "house":
        return -w / 2, w / 2, -d / 2 + 230, d / 2, 20 + 290 * storeys + (d - 230) * 0.12
    return -w / 2, w / 2, -d / 2, d / 2, 660 if kind == "shed" else 259


if __name__ == "__main__":
    for style in BAY:
        lods = [building(style, 2000, 1900, 8, 1, l) for l in (0, 1, 2)]
        print(style, [m.triangles() for m in lods])
        seeds = [m.parts[GLASS][3] for m in lods]
        assert seeds[0] == seeds[1] == seeds[2], "windows must match at every level of detail"
