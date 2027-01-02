# Shapes for the cars: each one a lofted body with wheel arches, a glasshouse, lights and trim,
# all on the coupe's rig, so they drive, crumple and carry the same wheels (RANDVehicle.cpp:
# axles at x 135 and -129). Pure Python, no Unreal calls; make_cars.py turns them into meshes.
#
#   py Scripts/car_kit.py <out.png>      draws the whole range to look at
#
# Centimetres, nose to +X, the road at z = 0. All names are invented.
import math
import sys

PAINT, GLASS, DARK, CHROME, LIGHT, TAIL, PLATE, ACCENT, STROBE, BLUE, GOLD = range(11)
SLOTS = ["Paint", "Glass", "Dark", "Chrome", "Light", "Tail", "Plate", "Accent", "Strobe", "Blue", "Gold"]
AXLES, AXLE_Z = (135.0, -129.0), 34.0


def curve(keys, x):
    """Through the keys, without a kink at any of them."""
    if x <= keys[0][0]:
        return keys[0][1]
    for (a, va), (b, vb) in zip(keys, keys[1:]):
        if x <= b:
            t = (x - a) / (b - a)
            return va + (vb - va) * (0.5 * t + 0.5 * t * t * (3 - 2 * t))
    return keys[-1][1]


class Car:
    def __init__(self):
        self.parts = {}   # slot -> positions, normals, uvs, seeds, triangles

    def tri(self, mat, pts, ns):
        a, b, c = pts
        e, f = [b[k] - a[k] for k in range(3)], [c[k] - a[k] for k in range(3)]
        n = (e[1] * f[2] - e[2] * f[1], e[2] * f[0] - e[0] * f[2], e[0] * f[1] - e[1] * f[0])
        if n[0] * n[0] + n[1] * n[1] + n[2] * n[2] < 1e-6:
            return
        v, nr, u, s, t = self.parts.setdefault(mat, ([], [], [], [], []))
        i = len(v)
        v.extend(pts)
        nr.extend(ns)
        u.extend([(p[0] / 100, (p[1] + p[2]) / 100) for p in pts])
        s.extend([0.0] * 3)
        mean = [sum(q[k] for q in ns) for k in range(3)]
        t.append((i, i + 2, i + 1) if sum(n[k] * mean[k] for k in range(3)) > 0 else (i, i + 1, i + 2))   # Unreal is left-handed

    def quad(self, mat, p, n=None):
        """Flat, facing along n."""
        n = tuple(n)
        self.tri(mat, [p[0], p[1], p[2]], [n] * 3)
        self.tri(mat, [p[0], p[2], p[3]], [n] * 3)

    def box(self, mat, x0, x1, y0, y1, z0, z1, both=False):
        for s in ((1, -1) if both else (1,)):
            a, b = sorted((y0 * s, y1 * s))
            for n, q in (((1, 0, 0), [(x1, a, z0), (x1, b, z0), (x1, b, z1), (x1, a, z1)]), ((-1, 0, 0), [(x0, a, z0), (x0, b, z0), (x0, b, z1), (x0, a, z1)]),
                         ((0, 1, 0), [(x0, b, z0), (x1, b, z0), (x1, b, z1), (x0, b, z1)]), ((0, -1, 0), [(x0, a, z0), (x1, a, z0), (x1, a, z1), (x0, a, z1)]),
                         ((0, 0, 1), [(x0, a, z1), (x1, a, z1), (x1, b, z1), (x0, b, z1)]), ((0, 0, -1), [(x0, a, z0), (x1, a, z0), (x1, b, z0), (x0, b, z0)])):
                self.quad(mat, q, n)

    def sheet(self, grid, mats, out):
        """A smooth surface through a grid of points. mats(i, j) gives the cell's slot, or None to leave it open. out: a point it faces away from."""
        ni, nj = len(grid), len(grid[0])
        face = {}
        for i in range(ni - 1):
            for j in range(nj - 1):
                a, b, c, d = grid[i][j], grid[i + 1][j], grid[i + 1][j + 1], grid[i][j + 1]
                e, f = [c[k] - a[k] for k in range(3)], [d[k] - b[k] for k in range(3)]
                n = [e[1] * f[2] - e[2] * f[1], e[2] * f[0] - e[0] * f[2], e[0] * f[1] - e[1] * f[0]]
                mid = [(a[k] + b[k] + c[k] + d[k]) / 4 for k in range(3)]
                o = out(mid)
                if sum(n[k] * (mid[k] - o[k]) for k in range(3)) < 0:
                    n = [-q for q in n]
                face[i, j] = n
        point = {}
        for i in range(ni):
            for j in range(nj):
                s = [sum(face[a, b][k] for a in (i - 1, i) for b in (j - 1, j) if (a, b) in face) for k in range(3)]
                l = math.sqrt(sum(q * q for q in s)) or 1
                point[i, j] = tuple(q / l for q in s)
        for (i, j) in face:
            mat = mats(i, j)
            if mat is None:
                continue
            at = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
            for q in ((0, 1, 2), (0, 2, 3)):
                self.tri(mat, [grid[at[k][0]][at[k][1]] for k in q], [point[at[k]] for k in q])

    def triangles(self):
        return sum(len(p[4]) for p in self.parts.values())


# deck: the top edge of the lower body, tail to nose. house: where the glass starts and ends at the
# belt and at the roof, rear to front. windows: along the side, 0 rear to 1 front.
MODELS = {
    "Hatch": dict(tail=-196, nose=206, w=86, deck=[(-196, 88), (-150, 95), (60, 92), (110, 86), (180, 76), (206, 66)], roof=147, house=(-190, -158, 28, 98),
                  windows=[(0.06, 0.22), (0.27, 0.56), (0.60, 0.95)], doors=(-78, 4, 88), nosew=0.76, tailw=0.88),
    "Sedan": dict(tail=-236, nose=226, w=90, deck=[(-236, 90), (-200, 99), (-120, 96), (60, 93), (118, 88), (200, 78), (226, 67)], roof=144, house=(-160, -96, 26, 106),
                  windows=[(0.17, 0.51), (0.55, 0.95)], doors=(-88, 0, 90), nosew=0.78, tailw=0.84),
    "Classic": dict(tail=-244, nose=232, w=87, deck=[(-244, 92), (-236, 96), (-120, 97), (70, 95), (222, 88), (232, 84)], roof=141, house=(-150, -112, 32, 84),
                    windows=[(0.09, 0.49), (0.53, 0.95)], doors=(-88, -4, 80), nosew=0.95, tailw=0.95, square=True, chrome=True),
    "Bakkie": dict(tail=-250, nose=228, w=92, deck=[(-250, 104), (-40, 104), (60, 103), (112, 99), (208, 91), (228, 80)], roof=169, house=(-36, -26, 44, 92), bed=(-242, -46),
                   windows=[(0.10, 0.92)], doors=(-26, 84), nosew=0.86, tailw=0.97, flare=True, lift=6),
    "DoubleCab": dict(tail=-256, nose=232, w=95, deck=[(-256, 108), (-100, 108), (60, 106), (112, 102), (212, 95), (232, 82)], roof=176, house=(-112, -100, 44, 98), bed=(-248, -122),
                      windows=[(0.05, 0.46), (0.50, 0.95)], doors=(-102, -12, 84), nosew=0.88, tailw=0.97, flare=True, lift=8, bar=True, rack=True),
    "SUV": dict(tail=-222, nose=222, w=97, deck=[(-222, 100), (-190, 108), (60, 106), (112, 101), (200, 93), (222, 78)], roof=178, house=(-214, -186, 38, 100),
                windows=[(0.05, 0.27), (0.31, 0.62), (0.66, 0.95)], doors=(-82, 6, 88), nosew=0.84, tailw=0.90, flare=True, lift=8, rack=True),
    "Offroader": dict(tail=-212, nose=214, w=94, deck=[(-212, 112), (60, 112), (106, 110), (204, 106), (214, 102)], roof=194, house=(-208, -206, 62, 82),
                      windows=[(0.04, 0.27), (0.31, 0.62), (0.66, 0.95)], doors=(-84, 0, 80), nosew=0.96, tailw=0.98, square=True, flare=True, lift=10, spare=True, bar=True, chrome=True),
    "Minibus": dict(tail=-254, nose=238, w=95, deck=[(-254, 108), (120, 108), (176, 104), (228, 88), (238, 72)], roof=208, house=(-250, -242, 112, 184),
                    windows=[(0.02, 0.20), (0.22, 0.41), (0.43, 0.62), (0.64, 0.78), (0.81, 0.96)], doors=(-46, 54, 150), nosew=0.88, tailw=0.97, stripe=True, lift=4),
    "Van": dict(tail=-256, nose=236, w=96, deck=[(-256, 112), (120, 112), (170, 106), (226, 90), (236, 74)], roof=216, house=(-252, -246, 104, 182),
                windows=[(0.80, 0.96)], doors=(60, 150), nosew=0.88, tailw=0.98, lift=4),
    "Supercar": dict(tail=-222, nose=236, w=99, deck=[(-222, 88), (-190, 92), (-110, 92), (40, 80), (120, 72), (170, 66), (236, 48)], roof=116, house=(-150, -70, 0, 92),
                     windows=[(0.34, 0.90)], doors=(-46, 74), nosew=0.80, tailw=0.90, low=True, wing=True),
    # The one he gets with his first garage: a long bonnet, a fast back, and gold where others have chrome.
    "Egoli": dict(tail=-236, nose=244, w=99, deck=[(-236, 90), (-205, 97), (-120, 99), (20, 88), (110, 84), (196, 74), (244, 55)], roof=123, house=(-206, -70, -14, 72),
                  windows=[(0.30, 0.62), (0.66, 0.94)], doors=(-52, 50), nosew=0.80, tailw=0.90, low=True, egoli=True),
}
MODELS["Police"] = dict(MODELS["Sedan"], police=True)


def build(name, lod=0):
    o, m = MODELS[name], Car()
    W, L0, L1, lift = o["w"], o["tail"], o["nose"], o.get("lift", 0)
    sill, R = (17 if o.get("low") else 24) + lift, 43.0 + lift * 0.5
    square = o.get("square", False)

    def width(x):
        """Seen from above: straight along the doors, drawn in at both ends."""
        t = 0.0
        if x > 120:
            t, k = (x - 120) / (L1 - 120), 1 - o["nosew"]
        elif x < -120:
            t, k = (-120 - x) / (-120 - L0), 1 - o["tailw"]
        return W * (1 - k * t ** (4.0 if square else 2.4)) if t > 0 else W

    def bulge(z):
        return 1 - (0.02 if square else 0.05) * ((z - 62) / 40.0) ** 2

    def low(x):
        z = sill
        for a in AXLES:
            if abs(x - a) < R:
                z = max(z, AXLE_Z + math.sqrt(R * R - (x - a) ** 2))
        return z

    def deck(x):
        return max(curve(o["deck"], x), low(x) + 5.0)

    step = (9.0, 16.0, 40.0)[lod]
    xs = {L0, L1, L0 + 4, L1 - 4, L0 + 10, L1 - 10}
    n = round((L1 - L0) / step)
    xs |= {L0 + (L1 - L0) * k / n for k in range(n + 1)}
    for a in AXLES:
        xs = {x for x in xs if abs(abs(x - a) - R) > step * 0.35} | {a - R, a + R, a - R + 1.5, a + R - 1.5}
        if lod < 2:
            xs |= {a + R * math.cos(math.radians(q)) for q in range(20, 180, 20)}
    bed = o.get("bed")
    if bed:
        xs |= {bed[0], bed[1]}
    xs = sorted(xs)
    crown = 2.0 if square else 6.0

    def end(x):
        """How near the bumper, 0 to 1: there everything is rounded off."""
        return max(0.0, 1 - min(x - L0, L1 - x) / 10.0) ** 2

    # The lower body, one side at a time: sill, flank, shoulder, then in over the bonnet or boot.
    for s in (1, -1):
        grid = []
        for x in xs:
            z0, z1, w = low(x), deck(x) - 3 * end(x), width(x) - 5 * end(x)
            row = [(x, s * w * bulge(z) * k, z) for z, k in ((z0, 1), (z0 + (z1 - z0) * 0.3, 1), (z0 + (z1 - z0) * 0.62, 1), (z1 - 5, 0.995), (z1 - 1.2, 0.975), (z1, 0.945))]
            row += [(x, s * w * 0.86, z1 + crown * 0.35), (x, s * w * 0.45, z1 + crown * 0.85), (x, 0.0, z1 + crown)]
            grid.append(row)
        m.sheet(grid, lambda i, j: None if bed and j >= 6 and bed[0] - 0.1 <= xs[i] and xs[i + 1] <= bed[1] + 0.1 else PAINT, lambda p: (p[0], 0.0, 45.0))
        for i, x, d in ((0, L0, -1), (len(xs) - 1, L1, 1)):       # and shut the ends
            for j in range(8):
                a, b = grid[i][j], grid[i][j + 1]
                m.quad(PAINT, [a, b, (x, 0, b[2]), (x, 0, a[2])], (d, 0, 0))
    F, B = width(L1) - 5, width(L0) - 5

    # Wheel arches: dark inside, with a lip.
    for a in AXLES:
        for s in (1, -1):
            w = width(a)
            for k in range(12 if lod < 2 else 5):
                q0, q1 = (math.pi * (t / (12.0 if lod < 2 else 5.0)) for t in (k, k + 1))
                p, q = ((a + R * math.cos(t), AXLE_Z + R * math.sin(t)) for t in (q0, q1))
                mid = (q0 + q1) / 2
                if min(p[1], q[1]) < sill - 1 and max(p[1], q[1]) < sill:
                    continue
                m.quad(DARK, [(p[0], s * w * 0.985, p[1]), (q[0], s * w * 0.985, q[1]), (q[0], s * (w - 44), q[1]), (p[0], s * (w - 44), p[1])], (-math.cos(mid), 0, -math.sin(mid)))
                m.quad(DARK, [(p[0], s * (w - 44), p[1]), (q[0], s * (w - 44), q[1]), (q[0], s * (w - 44), AXLE_Z - 14), (p[0], s * (w - 44), AXLE_Z - 14)], (0, s, 0))
                if lod < 2:
                    lip, out = (7.0, 3.2) if o.get("flare") else (2.2, 0.8)
                    p2, q2 = ((a + (R + lip) * math.cos(t), AXLE_Z + (R + lip) * math.sin(t)) for t in (q0, q1))
                    ring = [(p[0], s * (w * bulge(p[1]) + out), p[1]), (q[0], s * (w * bulge(q[1]) + out), q[1]), (q2[0], s * (w * bulge(q2[1]) + out * 0.5), q2[1]), (p2[0], s * (w * bulge(p2[1]) + out * 0.5), p2[1])]
                    m.quad(DARK if o.get("flare") else PAINT, ring, (0, s, 0))
    m.box(DARK, L0 + 14, L1 - 14, -(W - 45), W - 45, sill - 4, sill + 10)
    m.box(DARK, AXLES[1] + R, AXLES[0] - R, W * 0.55, W * 0.93, sill - 5, sill + 3, both=True)

    # The load bed.
    if bed:
        b0, b1, z, f, wi = bed[0], bed[1], deck(-180), 64 + lift, W * 0.84
        for s in (1, -1):
            m.quad(DARK, [(b0, s * wi, f), (b1, s * wi, f), (b1, s * wi, z + 2), (b0, s * wi, z + 2)], (0, -s, 0))
            m.quad(PAINT, [(b0, s * W * 0.87, z - 3), (b1, s * W * 0.87, z - 3), (b1, s * W * 0.87, z + 3), (b0, s * W * 0.87, z + 3)], (0, -s, 0))
            m.quad(PAINT, [(b0, s * W * 0.95, z + 1), (b1, s * W * 0.95, z + 1), (b1, s * wi, z + 2), (b0, s * wi, z + 2)], (0, 0, 1))
        m.quad(DARK, [(b0, -wi, f), (b1, -wi, f), (b1, wi, f), (b0, wi, f)], (0, 0, 1))
        m.quad(DARK, [(b0, -wi, f), (b0, wi, f), (b0, wi, z + crown), (b0, -wi, z + crown)], (1, 0, 0))
        m.quad(PAINT, [(b1, -wi, f), (b1, wi, f), (b1, wi, z + crown + 4), (b1, -wi, z + crown + 4)], (-1, 0, 0))
        m.quad(PAINT, [(b0, -wi, f), (b0, wi, f), (b0, wi, z + crown), (b0, -wi, z + crown)], (-1, 0, 0))
        if lod == 0:
            for k in range(9):
                y = -wi + 2 * wi * (k + 0.5) / 9
                m.box(DARK, b0 + 2, b1 - 2, y - 3, y + 3, f, f + 1.5)
        if o.get("bar"):
            m.box(CHROME, b1 - 16, b1 - 9, wi - 10, wi - 3, f, o["roof"] - 12, both=True)
            m.box(CHROME, b1 - 16, b1 - 9, -wi + 3, wi - 3, o["roof"] - 19, o["roof"] - 12)

    # The glasshouse: the sides lean in, the screens lean back.
    r0, r1, r2, r3 = o["house"]
    top = o["roof"]
    lean = 0.86 if square else 0.74 if o.get("low") else 0.80 if top < 160 else 0.86
    round_ = 1.5 if square else 5.0

    def side(u, v):
        x0, x1 = r0 + (r3 - r0) * u, r1 + (r2 - r1) * u
        e = max(0.0, 1 - min(u, 1 - u) / 0.12) ** 2
        z0, z1 = deck(x0) - 2, top - (6 if not square else 2) * abs(2 * u - 1) ** 3
        w = width(x0) * 0.925
        return (x0 + (x1 - x0) * v, w + (W * lean - w) * v - round_ * e * (0.4 + 0.6 * v), z0 + (z1 - z0) * v)

    roof_u = [0.0, 0.04, 0.2, 0.5, 0.8, 0.96, 1.0]
    us = sorted(set(roof_u) | {q for a, b in o["windows"] for q in (a, b, (a + b) / 2)})
    vs = [0.0, 0.10, 0.88, 1.0]
    pane = lambda u: any(a - 1e-6 <= u <= b + 1e-6 for a, b in o["windows"])
    for s in (1, -1):
        grid = [[(p[0], s * p[1], p[2]) for p in (side(u, v) for v in vs)] for u in us]
        m.sheet(grid, lambda i, j: GLASS if j == 1 and pane((us[i] + us[i + 1]) / 2) else PAINT, lambda p: (p[0], 0.0, p[2] - 30))
    ks = [-1.0, -0.8, -0.4, 0.0, 0.4, 0.8, 1.0]
    for u, d, slab in ((1.0, 1, False), (0.0, -1, name == "Van")):
        grid = []
        for v in (0.0, 0.07, 0.92, 1.0):
            p = side(u, v)
            out = (4.0 if square or u == 0 else 10.0) * (1 - 0.4 * v)
            foot = crown * (1 - v)
            grid.append([(p[0] + d * out * (1 - k * k), p[1] * k, p[2] + foot * (1 - k * k) + 3.0 * v * (1 - k * k)) for k in ks])
        m.sheet(grid, lambda i, j, slab=slab: GLASS if i == 1 and 0 < j < 5 and not slab else PAINT, lambda p, d=d: (p[0] - d * 60, 0.0, p[2] - 30))
    grid = []
    for u in us:
        p = side(u, 1.0)
        bow = 4.0 if u in (0.0, 1.0) else 0.0
        grid.append([(p[0] + (4.0 if u == 0 else 10.0) * 0.6 * (1 - k * k) * (1 if u == 1.0 else -1) * (bow > 0), p[1] * k, p[2] + (3.0 + (2.0 if 0 < u < 1 else 0)) * (1 - k * k)) for k in ks])
    m.sheet(grid, lambda i, j: PAINT, lambda p: (p[0], 0.0, 20.0))
    if not o.get("low"):
        m.box(DARK, r0 + 12, r3 - 14, -W * 0.8, W * 0.8, deck(0) - 8, deck(0) + 1)

    # Face, tail and trim.
    dn, dt = deck(L1 - 6), deck(L0 + 6)
    m.box(DARK, L1 - 12, L1 + 5, -F * 0.97, F * 0.97, sill - 2, sill + 20)
    m.box(DARK, L0 - 5, L0 + 12, -B * 0.97, B * 0.97, sill, sill + 21)
    if not o.get("flare"):
        m.box(PAINT, L1 - 10, L1 + 6.5, -F * 0.96, F * 0.96, sill + 9, sill + 21)
        m.box(PAINT, L0 - 6.5, L0 + 10, -B * 0.96, B * 0.96, sill + 9, sill + 22)
    trim = CHROME if o.get("chrome") else DARK
    g0, g1 = sill + 23, dn - 5
    if o.get("low"):
        m.box(DARK, L1 - 8, L1 + 2, F * 0.42, F * 0.90, sill + 4, sill + 17, both=True)
        for s in (1, -1):
            for k in range(4):
                m.box(LIGHT, L1 - 34 + k * 4, L1 - 26 + k * 4, s * F * (0.62 + 0.02 * k), s * F * (0.98 - 0.05 * k), deck(L1 - 30 + k * 4) - 4, deck(L1 - 30 + k * 4) + 1.4 - k * 0.2)
        m.box(DARK, L0 - 2, L0 + 8, -B * 0.9, B * 0.9, dt - 22, dt - 9)
        m.box(TAIL, L0 - 3.4, L0 + 8, -B * 0.93, B * 0.93, dt - 8, dt - 4.5)
    else:
        m.box(DARK, L1 - 8, L1 + 1.0, -F * 0.56, F * 0.56, g0, g1)
        if lod < 2:
            n = max(2, int((g1 - g0) / 6))
            for k in range(n + 1):
                z = g0 + (g1 - g0) * k / n
                m.box(trim if k in (0, n) else DARK, L1 - 6, L1 + 2.2, -F * 0.56, F * 0.56, z - 0.9, z + 0.9)
        m.box(CHROME, L1 - 6, L1 + 1.2, F * 0.58, F * 0.97, g0 + 1, g1 + 1, both=True)
        m.box(LIGHT, L1 - 5, L1 + 2.0, F * 0.61, F * 0.94, g0 + 3, g1 - 1, both=True)
        t0, t1 = (dt - 58, dt - 10) if top > 172 or bed else (dt - 27, dt - 8)
        m.box(TAIL, L0 - 1.8, L0 + 8, B * (0.80 if t1 - t0 > 30 else 0.56), B * 0.985, max(t0, sill + 24), t1, both=True)
        m.box(LIGHT, L0 - 2.2, L0 + 8, B * (0.82 if t1 - t0 > 30 else 0.66), B * 0.95, max(t0, sill + 24) + 4, max(t0, sill + 24) + 9, both=True)
    m.box(PLATE, L1 + 4, L1 + 7.4, -26, 26, sill + 8, sill + 19)
    m.box(PLATE, L0 - 7.4, L0 - 1, -26, 26, sill + 26 if not bed else sill + 7, sill + 37 if not bed else sill + 18)

    if lod < 2:   # shut lines, handles, mirrors
        line = lambda x, s: [(x, s * (width(x) * bulge(z) + 0.35), z) for z in (sill + 6, sill + (deck(x) - sill) * 0.5, deck(x) - 5)]
        for x in o["doors"]:
            if any(abs(x - a) < R - 4 for a in AXLES):
                x = AXLES[0] - R - 2 if x > 0 else AXLES[1] + R + 2
            for s in (1, -1):
                a = line(x, s)
                for p, q in zip(a, a[1:]):
                    m.quad(DARK, [(p[0] - 0.5, p[1], p[2]), (p[0] + 0.5, p[1], p[2]), (q[0] + 0.5, q[1], q[2]), (q[0] - 0.5, q[1], q[2])], (0, s, 0))
        for x in o["doors"][:-1]:
            m.box(trim if trim == CHROME else PAINT, x + 6, x + 22, W * bulge(deck(x) - 13) - 0.5, W * bulge(deck(x) - 13) + 2.2, deck(x) - 15, deck(x) - 11.5, both=True)
        x = r3 - (r3 - r2) * 0.22 - 8
        m.box(PAINT if not o.get("flare") else DARK, x - 5, x + 6, W * (0.80 if o.get("low") else 0.90), W + 19, deck(x) + 4, deck(x) + 17, both=True)
        m.box(GLASS, x - 6, x - 4.8, W + 1, W + 18, deck(x) + 5.5, deck(x) + 15.5, both=True)
        if not square and not o.get("low") and not o.get("police"):
            m.box(DARK, AXLES[1] + R + 6, AXLES[0] - R - 6, W * 0.985, W + 0.7, 52 + lift, 57 + lift, both=True)
        if o.get("rack"):
            m.box(DARK, r1 + 10, r2 - 6, W * lean - 12, W * lean - 8, top + 1, top + 7, both=True)
        if o.get("spare"):
            for k in range(20):
                a, b = 2 * math.pi * k / 20, 2 * math.pi * (k + 1) / 20
                y, z, r = 10, 96, 36
                p, q = ((y + r * math.cos(t), z + r * math.sin(t)) for t in (a, b))
                m.quad(DARK, [(L0 - 24, p[0], p[1]), (L0 - 24, q[0], q[1]), (L0, q[0], q[1]), (L0, p[0], p[1])], (0, math.cos((a + b) / 2), math.sin((a + b) / 2)))
                m.quad(DARK if k % 2 else CHROME, [(L0 - 24, y, z), (L0 - 24, p[0], p[1]), (L0 - 24, q[0], q[1]), (L0 - 24, y, z)], (-1, 0, 0))
        if o.get("bar") and not bed:
            m.box(CHROME, L1 + 6, L1 + 11, -F * 0.6, F * 0.6, sill + 34, sill + 38)
            m.box(CHROME, L1 + 2, L1 + 11, F * 0.5, F * 0.56, sill + 6, sill + 56, both=True)
        if o.get("stripe"):
            for s in (1, -1):
                for x0, x1 in ((L0 + 8, AXLES[1] - R - 9), (AXLES[1] + R + 9, AXLES[0] - R - 9)):
                    m.box(ACCENT, x0, x1, *sorted((s * width(x0) * 0.97, s * (W + 0.6))), 80, 91)
        if o.get("police"):      # the blue band with yellow under it, and the bar on the roof
            band = [L0 + 8 + (L1 - L0 - 20) * k / 40.0 for k in range(41)]
            for xa, xb in zip(band, band[1:]):
                for mat, z0, z1 in ((BLUE, 69.0, 82.0), (ACCENT, 64.5, 67.5)):
                    if max(low(xa), low(xb)) > z0 - 1:
                        continue
                    for s in (1, -1):
                        at = lambda x, z: (x, s * ((width(x) - 5 * end(x)) * bulge(z) + 0.5), z)
                        za, zb = min(z1, deck(xa) - 5), min(z1, deck(xb) - 5)
                        if min(za, zb) > z0 + 1:
                            m.quad(mat, [at(xa, z0), at(xb, z0), at(xb, zb), at(xa, za)], (0, s, 0))
        if o.get("wing"):
            m.box(DARK, L0 + 2, L0 + 32, -W * 0.86, W * 0.86, dt + 22, dt + 25)
            m.box(DARK, L0 + 8, L0 + 26, W * 0.6, W * 0.63, dt - 2, dt + 22, both=True)
            m.box(DARK, -100, -52, W * 0.93, W + 0.8, 58, 76, both=True)          # intakes
            for k in range(4):
                m.box(DARK, -142 + k * 14, -134 + k * 14, -40, 40, 93 + k * 3, 96.5 + k * 3)
    if o.get("egoli"):
        m.box(GOLD, L1 - 7, L1 + 2.6, -F * 0.40, F * 0.40, sill + 22, sill + 23.4)
        m.box(GOLD, L1 - 7, L1 + 2.6, -F * 0.40, F * 0.40, sill + 3, sill + 4.4)
        m.box(DARK, L1 - 8, L1 + 1.8, -F * 0.39, F * 0.39, sill + 4, sill + 22)
        m.box(DARK, L1 - 16, L1 + 2.2, -F * 0.93, F * 0.93, sill + 26, sill + 33.5)       # a dark band across the nose, and in it the lamps
        m.box(GOLD, L1 - 16, L1 + 2.9, -F * 0.93, F * 0.93, sill + 25, sill + 26)
        m.box(LIGHT, L1 - 14, L1 + 3.0, F * 0.42, F * 0.90, sill + 28, sill + 31.5, both=True)
        if lod < 2:
            for k in range(9):
                y = F * 0.72 * (k / 8.0 - 0.5)
                m.box(GOLD, L1 - 7, L1 + 2.4, y - 0.5, y + 0.5, sill + 4, sill + 22)
            m.box(GOLD, AXLES[1] + R + 4, AXLES[0] - R - 4, W * 0.93, W + 0.9, sill + 4, sill + 5.6, both=True)
            for k in range(3):                                # gills behind the front wheel
                x = AXLES[0] - R - 12 - k * 7
                m.box(DARK, x - 4.6, x, W * 0.9, W + 0.3, 50, 72, both=True)
                m.box(GOLD, x - 5.4, x - 4.6, W * 0.9, W + 0.9, 50, 72, both=True)
            for y in (30, 42):                                # four pipes
                m.box(GOLD, L0 - 8, L0 + 8, y - 4, y + 4, sill + 3, sill + 10, both=True)
                m.box(DARK, L0 - 8.4, L0 - 7.8, y - 2.8, y + 2.8, sill + 4.2, sill + 8.8, both=True)
    if o.get("police"):
        m.box(DARK, -53, -21, -55, 55, top + 2, top + 7)
        m.box(STROBE, -51, -23, 6, 54, top + 7, top + 16, both=True)
        m.box(CHROME, -51, -23, -6, 6, top + 7, top + 15)
    return m


# --- what a garage bolts on -----------------------------------------------------
# Epic's coupe was not made here: about how big it is, so that its parts fit.
COUPE = dict(tail=-217, nose=241, w=97, deck=[(-217, 90), (-170, 95), (-90, 94), (60, 86), (120, 82), (200, 72), (241, 54)], roof=111, house=(-175, -80, 0, 88), low=True)
EXTRAS = ("Lip", "Wing", "Kit", "Scoop", "Plates")


def extra(name, part):
    """One of EXTRAS, made to measure for that model; None if it has nowhere to go."""
    o, m = COUPE if name == "Coupe" else MODELS[name], Car()
    W, L0, L1, lift = o["w"], o["tail"], o["nose"], o.get("lift", 0)
    sill = (17 if o.get("low") else 24) + lift
    r0, r1, r2, r3 = o["house"]
    nose_w, tail_w = W * o.get("nosew", 0.8) - 5, W * o.get("tailw", 0.88) - 5
    tall = not o.get("bed") and r1 - L0 < 75          # no boot to speak of: on the roof, at the back
    x, z, w = (r1 - 4, o["roof"] - 1, W * 0.66) if tall else (L0 + 3, curve(o["deck"], L0 + 14), W * 0.80)
    if part == "Lip":
        a, b = [(x + 26, z + 0.5), (x - 5, z + 8.5)], [(x + 26, z - 2), (x - 5, z + 5.5)]
        for (p, q), n, in ((a, (-0.25, 0, 1)), (b, (0.25, 0, -1))):
            m.quad(PAINT, [(p[0], -w, p[1]), (q[0], -w, q[1]), (q[0], w, q[1]), (p[0], w, p[1])], n)
        m.quad(PAINT, [(a[1][0], -w, a[1][1]), (a[1][0], w, a[1][1]), (b[1][0], w, b[1][1]), (b[1][0], -w, b[1][1])], (-1, 0, 0))
        for s in (1, -1):
            m.quad(PAINT, [(a[0][0], s * w, a[0][1]), (a[1][0], s * w, a[1][1]), (b[1][0], s * w, b[1][1]), (b[0][0], s * w, b[0][1])], (0, s, 0))
    elif part == "Wing":
        up = 16 if tall else 27
        m.box(DARK, x + 2, x + 20, w * 0.56, w * 0.60, z - 3, z + up, both=True)
        for k, (x0, x1, dz) in enumerate(((x - 8, x + 4, 3.4), (x + 4, x + 16, 1.4), (x + 16, x + 28, 0.0))):
            m.box(DARK, x0, x1, -W * 0.90, W * 0.90, z + up + dz, z + up + dz + 2.6)
        m.box(PAINT, x - 11, x + 31, W * 0.90, W * 0.925, z + up - 8, z + up + 11, both=True)
    elif part == "Kit":
        m.box(DARK, L1 - 26, L1 + 11, -nose_w * 0.97, nose_w * 0.97, sill - 5, sill - 1.5)
        m.box(PAINT, L1 - 20, L1 + 9, nose_w * 0.95, nose_w * 1.01, sill - 5, sill + 9, both=True)
        R = 43.0 + lift * 0.5
        m.box(PAINT, AXLES[1] + R + 3, AXLES[0] - R - 3, W * 0.90, W + 4.5, sill - 5, sill + 3, both=True)
        m.box(DARK, AXLES[1] + R + 3, AXLES[0] - R - 3, W * 0.88, W + 7.0, sill - 7, sill - 5, both=True)
        m.box(DARK, L0 - 6, L0 + 22, -tail_w * 0.92, tail_w * 0.92, sill - 4, sill + 1)
        for k in (0.14, 0.38, 0.62):
            m.box(DARK, L0 - 10, L0 + 18, tail_w * k - 1, tail_w * k + 1, sill - 7, sill + 5, both=True)
    elif part == "Scoop":
        x0 = r3 + 20
        if L1 - 30 - x0 < 46:
            return None
        zf, zb = curve(o["deck"], x0 + 44) + 4, curve(o["deck"], x0) + 5
        m.quad(PAINT, [(x0, -20, zb), (x0 + 44, -17, zf + 9), (x0 + 44, 17, zf + 9), (x0, 20, zb)], (-0.2, 0, 1))
        m.quad(DARK, [(x0 + 44, -17, zf - 3), (x0 + 44, 17, zf - 3), (x0 + 44, 17, zf + 9), (x0 + 44, -17, zf + 9)], (1, 0, 0))
        for s in (1, -1):
            m.quad(PAINT, [(x0, s * 20, zb - 3), (x0 + 44, s * 17, zf - 3), (x0 + 44, s * 17, zf + 9), (x0, s * 20, zb)], (0, s, 0))
    else:                      # Plates: never seen, it only says where they are
        bed = o.get("bed")
        m.box(PLATE, L1 + 4, L1 + 7.4, -26, 26, sill + 8, sill + 19)
        m.box(PLATE, L0 - 7.4, L0 - 1, -26, 26, sill + (7 if bed else 26), sill + (18 if bed else 37))
    return m


COLOURS = {GOLD: (0.80, 0.55, 0.15), PAINT: (0.62, 0.12, 0.10), GLASS: (0.10, 0.13, 0.16), DARK: (0.07, 0.07, 0.08), CHROME: (0.75, 0.75, 0.78), LIGHT: (0.95, 0.95, 0.85), TAIL: (0.8, 0.05, 0.05), PLATE: (0.9, 0.88, 0.7), ACCENT: (0.85, 0.6, 0.05), STROBE: (0.1, 0.25, 0.95), BLUE: (0.05, 0.12, 0.5)}


def draw(names, path):
    """A plain software picture, good enough to judge the shapes by."""
    import numpy as np
    from PIL import Image
    tiles = []
    for name in names:
        car = build(name)
        for r in range(4):   # stand it on its wheels
            a, s = AXLES[r // 2], 1 if r % 2 else -1
            for k in range(18):
                p, q = 2 * math.pi * k / 18, 2 * math.pi * (k + 1) / 18
                y = s * 80
                car.quad(CHROME if k % 3 else DARK, [(a, y + s * 12, 34), (a + 24 * math.cos(p), y + s * 12, 34 + 24 * math.sin(p)), (a + 24 * math.cos(q), y + s * 12, 34 + 24 * math.sin(q)), (a, y + s * 12, 34)], (0, s, 0))
                car.quad(DARK, [(a + 24 * math.cos(p), y + s * 12, 34 + 24 * math.sin(p)), (a + 34 * math.cos(p), y + s * 12, 34 + 34 * math.sin(p)), (a + 34 * math.cos(q), y + s * 12, 34 + 34 * math.sin(q)), (a + 24 * math.cos(q), y + s * 12, 34 + 24 * math.sin(q))], (0, s, 0))
        for yaw, pitch in ((-38, 14), (146, 16)):
            w, h = 620, 330
            z, img = np.full((h, w), -1e9), np.full((h, w, 3), 0.80)
            cy, sy, cp, sp = math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), math.cos(math.radians(pitch)), math.sin(math.radians(pitch))
            for mat, (v, n, _, _, tris) in car.parts.items():
                v, n = np.array(v), np.array(n)
                x1, y1 = v[:, 0] * cy - v[:, 1] * sy, v[:, 0] * sy + v[:, 1] * cy
                depth, up = y1 * cp + v[:, 2] * sp, v[:, 2] * cp - y1 * sp
                sx, sz = w / 2 + x1 * 1.12, h * 0.80 - up * 1.12
                nz, ny = n[:, 2], n[:, 0] * sy + n[:, 1] * cy
                facing = ny * cp + nz * sp
                light = 0.35 + 0.45 * np.clip(nz, 0, 1) + 0.35 * np.clip(ny, 0, 1) + 0.6 * np.clip(0.5 * nz + 0.8 * ny + 0.3 * (n[:, 0] * cy - n[:, 1] * sy), 0, 1) ** 24
                for a, b, c in tris:
                    if (facing[a] + facing[b] + facing[c]) <= 0:
                        continue
                    xs_, ys_ = sx[[a, b, c]], sz[[a, b, c]]
                    x0, x1_, y0, y1_ = int(max(xs_.min(), 0)), int(min(xs_.max() + 1, w - 1)), int(max(ys_.min(), 0)), int(min(ys_.max() + 1, h - 1))
                    if x1_ < x0 or y1_ < y0:
                        continue
                    gx, gy = np.meshgrid(np.arange(x0, x1_ + 1), np.arange(y0, y1_ + 1))
                    d = (ys_[1] - ys_[2]) * (xs_[0] - xs_[2]) + (xs_[2] - xs_[1]) * (ys_[0] - ys_[2])
                    if abs(d) < 1e-9:
                        continue
                    l0 = ((ys_[1] - ys_[2]) * (gx - xs_[2]) + (xs_[2] - xs_[1]) * (gy - ys_[2])) / d
                    l1 = ((ys_[2] - ys_[0]) * (gx - xs_[2]) + (xs_[0] - xs_[2]) * (gy - ys_[2])) / d
                    l2 = 1 - l0 - l1
                    dep = l0 * depth[a] + l1 * depth[b] + l2 * depth[c]
                    on = (l0 >= -0.01) & (l1 >= -0.01) & (l2 >= -0.01) & (dep > z[y0:y1_ + 1, x0:x1_ + 1])
                    z[y0:y1_ + 1, x0:x1_ + 1][on] = dep[on]
                    img[y0:y1_ + 1, x0:x1_ + 1][on] = np.clip(np.outer((l0 * light[a] + l1 * light[b] + l2 * light[c])[on], COLOURS[mat]), 0, 1)
            tiles.append(img)
    tiles += [np.full_like(tiles[0], 0.8)] * (-len(tiles) % 4)
    rows = [np.concatenate(tiles[i:i + 4], 1) for i in range(0, len(tiles), 4)]
    Image.fromarray((np.concatenate(rows, 0) ** 0.8 * 255).astype("uint8")).save(path)


if __name__ == "__main__":
    for name in MODELS:
        print(name, [build(name, l).triangles() for l in range(3)])
    if len(sys.argv) > 1:
        draw(list(MODELS), sys.argv[1])
