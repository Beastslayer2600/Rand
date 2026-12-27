# Grows the city's trees and shrubs: a branching skeleton that reaches for light the way a real
# one does (space colonisation), thick where it carries much, with sprays from make_foliage.py's
# sheet at the ends. Pure Python, no Unreal calls. make_trees.py turns each into a mesh with
# three levels of detail; the last is a few crossed pictures. Units are centimetres, z is up.
import math
import random

LEAF, BARK, FAR = range(3)
SLOTS = ["Leaf", "Bark", "Far"]
TILES = {"bloom1": (0, 0, 1), "bloom2": (1, 0, 1), "fern": (2, 0, 1), "plane1": (3, 0, 1), "plane2": (0, 1, 1), "fig1": (1, 1, 1), "fig2": (2, 1, 1), "gum": (3, 1, 1),
         "frond": (0, 2, 2), "shrub": (2, 2, 1), "bougain": (3, 2, 1), "veld": (0, 3, 1), "weeds": (1, 3, 1), "aloe": (2, 3, 1), "petals": (3, 3, 1)}   # as in make_foliage.py
GRID = 4
# What part of its tile each spray fills: left, top, right, bottom. Less empty card is less to draw.
CROP = {"bloom1": (0.0, 0.0, 1.0, 0.86), "bloom2": (0.0, 0.0, 1.0, 0.94), "fern": (0.06, 0.05, 0.98, 0.80), "plane1": (0.03, 0.10, 0.95, 0.80), "plane2": (0.09, 0.04, 0.94, 0.80),
        "fig1": (0.0, 0.06, 0.99, 0.78), "fig2": (0.0, 0.10, 0.95, 0.80), "gum": (0.0, 0.0, 1.0, 0.95), "frond": (0.0, 0.0, 1.0, 0.86), "shrub": (0.0, 0.05, 1.0, 1.0),
        "bougain": (0.0, 0.05, 1.0, 1.0), "veld": (0.0, 0.0, 1.0, 1.0), "weeds": (0.0, 0.35, 1.0, 1.0), "aloe": (0.0, 0.05, 1.0, 1.0), "petals": (0.0, 0.0, 1.0, 1.0)}
CUT = 0.18     # corners cut off a card, as a part of its size


def add(a, b, k=1.0):
    return (a[0] + b[0] * k, a[1] + b[1] * k, a[2] + b[2] * k)


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def size(a):
    return math.sqrt(dot(a, a))


def unit(a):
    n = size(a) or 1.0
    return (a[0] / n, a[1] / n, a[2] / n)


class Mesh:
    """Vertices with a normal, a place on the picture, and a colour: R how much it sways, G when, B how deep in the crown it is."""

    def __init__(self):
        self.parts = {}

    def poly(self, mat, pts, normals, uvs, colours):
        v, n, u, c, t = self.parts.setdefault(mat, ([], [], [], [], []))
        i = len(v)
        v.extend(pts)
        n.extend(normals)
        u.extend(uvs)
        c.extend(colours)
        face = cross(sub(pts[1], pts[0]), sub(pts[2], pts[0]))
        flip = dot(face, normals[0]) > 0          # Unreal is left-handed
        for k in range(1, len(pts) - 1):
            t.append((i, i + k + 1, i + k) if flip else (i, i + k, i + k + 1))

    def triangles(self):
        return sum(len(p[4]) for p in self.parts.values())


# --- the skeleton ----------------------------------------------------------------
def grow(rng, trunk, points, step=38.0, near=62.0, reach=420.0, droop=0.0, steps=90):
    """trunk: list of points to start from. Every free point in the crown pulls the nearest twig towards it until it is reached."""
    at = [trunk[0]]
    parent = [-1]
    for p in trunk[1:]:
        a = at[-1]
        n = max(1, int(size(sub(p, a)) / step))
        for k in range(1, n + 1):
            parent.append(len(at) - 1)
            at.append(tuple(a[i] + (p[i] - a[i]) * k / n for i in range(3)))
    free = list(points)
    start = max(0, len(at) - 4)
    for _ in range(steps):
        pull = {}
        for q in free:
            best, far = -1, reach * reach
            for i in range(start, len(at)):
                d = (at[i][0] - q[0]) ** 2 + (at[i][1] - q[1]) ** 2 + (at[i][2] - q[2]) ** 2
                if d < far:
                    best, far = i, d
            if best >= 0:
                pull.setdefault(best, []).append(unit(sub(q, at[best])))
        if not pull:
            break
        for i, dirs in pull.items():
            d = (sum(k[0] for k in dirs), sum(k[1] for k in dirs), sum(k[2] for k in dirs))
            back = unit(sub(at[i], at[parent[i]])) if parent[i] >= 0 else (0, 0, 1)
            d = unit(add(add(unit(d), back, 0.45), (rng.gauss(0, 0.16), rng.gauss(0, 0.16), rng.gauss(0, 0.10) - droop)))
            parent.append(i)
            at.append(add(at[i], d, step))
        fresh = at[-len(pull):]
        free = [q for q in free if all((p[0] - q[0]) ** 2 + (p[1] - q[1]) ** 2 + (p[2] - q[2]) ** 2 > near * near for p in fresh)]
    return at, parent


def thickness(at, parent, tip, power=2.08):
    """Leonardo's rule: a branch is as thick as all it carries."""
    r = [0.0] * len(at)
    kids = [0] * len(at)
    for p in parent:
        if p >= 0:
            kids[p] += 1
    for i in range(len(at) - 1, -1, -1):
        if kids[i] == 0:
            r[i] = tip ** power
        if parent[i] >= 0:
            r[parent[i]] += r[i]
    return [q ** (1 / power) for q in r], kids


def bark(m, at, parent, r, least, sides, crown, skip=1):
    """Tubes along the branches that are thick enough to be seen."""
    kids = {}
    for i, p in enumerate(parent):
        if p >= 0 and r[i] >= least:
            kids.setdefault(p, []).append(i)
    done = set()

    def ring(i, d, rad, n, along):
        s = (0.0, 0.0, 1.0) if abs(d[2]) < 0.9 else (1.0, 0.0, 0.0)
        x = unit(cross(d, s))
        y = cross(d, x)
        out = []
        for k in range(n + 1):
            w = 2 * math.pi * k / n
            nrm = add((x[0] * math.cos(w), x[1] * math.cos(w), x[2] * math.cos(w)), y, math.sin(w))
            out.append((add(at[i], nrm, rad), nrm, (k / n * max(1.0, round(2 * math.pi * rad / 60)), along / 100)))
        return out

    def run(i, first, along):
        """Follow the thickest child; the others start runs of their own."""
        chain = [first, i] if first is not None else [i]
        while kids.get(chain[-1]):
            k = sorted(kids[chain[-1]], key=lambda q: -r[q])
            for other in k[1:]:
                if other not in done:
                    done.add(other)
                    todo.append((other, chain[-1]))
            chain.append(k[0])
        keep = [chain[0]] + [c for j, c in enumerate(chain[1:-1], 1) if j % skip == 0] + ([chain[-1]] if len(chain) > 1 else [])
        n = max(3, min(sides, int(3 + r[keep[min(1, len(keep) - 1)]] / 3.2)))
        last, dist = None, along
        for j, c in enumerate(keep):
            a, b = at[keep[max(0, j - 1)]], at[keep[min(len(keep) - 1, j + 1)]]
            d = unit(sub(b, a)) if a != b else (0, 0, 1)
            if j:
                dist += size(sub(at[c], at[keep[j - 1]]))
            rad = r[c] if not (first is not None and j == 0) else min(r[first], r[i] * 1.25)
            now = ring(c, d, max(0.8, rad if j < len(keep) - 1 or kids.get(c) else rad * 0.4), n, dist)
            if last:
                for k in range(n):
                    q = [last[k], last[k + 1], now[k + 1], now[k]]
                    sway = [min(1.0, max(0.0, (p[0][2] - 220) / 900)) * 0.35 for p in q]
                    m.poly(BARK, [p[0] for p in q], [p[1] for p in q], [p[2] for p in q], [(s, 0.0, 0.5) for s in sway])
            last = now

    todo = [(0, None)]
    while todo:
        i, first = todo.pop()
        run(i, first, 0.0)


# --- leaves ----------------------------------------------------------------------
def card(m, tile, foot, up, face, wide, crown, spread, sway, phase, cut=CUT, fold=0.0, shade=1.0):
    """A spray: foot is its stalk's end, up where it points. Lit as a part of the whole crown, so the crown reads round and soft."""
    c, r, w = TILES[tile]
    x0, y0, x1, y1 = CROP[tile]
    high = wide * (y1 - y0) / ((x1 - x0) * w)
    up = unit(up)
    side = unit(cross(up, face))
    out = cross(side, up)
    k = cut
    # An oblong with its corners off, from the bottom left round.
    shape = [(-0.5 + k, 0), (0.5 - k, 0), (0.5, k), (0.5, 1 - k), (0.5 - k, 1), (-0.5 + k, 1), (-0.5, 1 - k), (-0.5, k)] if k else [(-0.5, 0), (0.5, 0), (0.5, 1), (-0.5, 1)]
    pts, uv, nrm, col = [], [], [], []
    for a, b in shape:
        p = add(add(add(foot, side, a * wide), up, b * high), out, fold * wide * (0.25 - a * a) * 2)
        pts.append(p)
        uv.append(((c + (x0 + (a + 0.5) * (x1 - x0)) * w) / GRID, (r + y1 - b * (y1 - y0)) / GRID))
        n = unit(add(add(unit(tuple(q / s for q, s in zip(sub(p, crown), spread))), out, 0.25), (0, 0, 0.30)))
        nrm.append(n)
        far = min(1.0, size(tuple(q / s for q, s in zip(sub(p, crown), spread))))
        col.append((sway * (0.35 + 0.65 * b), phase, max(0.0, min(1.0, (0.25 + 0.75 * far ** 1.6) * shade))))
    m.poly(LEAF, pts, nrm, uv, col)


def shell(rng, n, centre, radii, hollow=0.45, flat=-1.0, lean=(0, 0)):
    """Points in the crown: an egg, mostly its outer part, cut off below."""
    out = []
    while len(out) < n:
        p = (rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-1, 1))
        d = size(p)
        if d > 1 or p[2] < flat or d < hollow * rng.random():
            continue
        out.append((centre[0] + p[0] * radii[0] + lean[0] * p[2], centre[1] + p[1] * radii[1] + lean[1] * p[2], centre[2] + p[2] * radii[2]))
    return out


def tree(seed, lod, high, crown, radii, tiles, points=150, trunk=None, spray=170.0, per=2, tip=1.5, droop=0.0, hang=0.0, flat=-0.55, lean=(0, 0), fork=0.34, bare=4.0, reach=420.0):
    """One tree of a kind. The same seed grows the same tree at every level of detail."""
    m, rng = Mesh(), random.Random(seed)
    f = high * fork
    trunk = trunk or [(0, 0, -20), (rng.uniform(-10, 10), rng.uniform(-10, 10), f * 0.5), (rng.uniform(-22, 22), rng.uniform(-22, 22), f)]
    centre = (0, 0, crown)
    at, parent = grow(rng, trunk, shell(rng, points, centre, radii, 0.5, flat, lean), droop=droop, reach=reach)
    r, kids = thickness(at, parent, tip)
    r = [q * (1.0 + 0.55 * max(0.0, 1 - p[2] / 70.0) ** 2) for q, p in zip(r, at)]        # the foot spreads
    if lod < 2:
        bark(m, at, parent, r, (bare, bare * 1.7)[lod], (9, 5)[lod], centre, (2, 3)[lod])
    ends = [i for i in range(len(at)) if kids[i] == 0 and at[i][2] > f * 0.9]
    rng = random.Random(seed + 7)
    rng.shuffle(ends)
    ends.sort(key=lambda i: at[i][2])
    grown = 1.0
    if lod == 1:      # fewer, bigger
        ends, grown = ends[::2], 1.42
    for i in ends:
        d = unit(sub(at[i], at[parent[i]]))
        o = unit(tuple(q / s for q, s in zip(sub(at[i], centre), radii)))
        for k in range(per if lod == 0 else 2):
            up = unit(add(add(add(o, d, 0.5), (0, 0, 0.25 - hang)), (rng.gauss(0, 0.45), rng.gauss(0, 0.45), rng.gauss(0, 0.30))))
            if hang:
                up = unit((o[0] * 0.35 + rng.gauss(0, 0.12), o[1] * 0.35 + rng.gauss(0, 0.12), 1.0))       # the picture hangs from its top edge
            w = 2 * math.pi * (k / max(1, per) * 0.5 + rng.random())
            face = unit((math.cos(w), math.sin(w), rng.uniform(-0.2, 0.7)))
            wide = spray * grown * rng.uniform(0.82, 1.22)
            tile = tiles[rng.randrange(len(tiles))]
            foot = add(at[i], up, -wide * (0.92 if hang else 0.30))
            card(m, tile, foot, up, face, wide, centre, radii, min(1.0, 0.45 + 0.5 * at[i][2] / high), rng.random(), fold=0.35 * rng.choice((-1, 1)) if lod == 0 else 0.0, cut=CUT if lod == 0 else 0.0)
    return m


def palm(seed, lod, high=880, fronds=26):
    """A date palm: a scaled post and a fountain on top."""
    m, rng = Mesh(), random.Random(seed)
    at = [(math.sin(k / 9 * 1.2) * 26, 0, -20 + (high + 20) * k / 9) for k in range(10)]
    r = [34 * (1 - 0.32 * k / 9) + (14 if k == 0 else 0) for k in range(10)]
    if lod < 2:
        bark(m, at, [-1] + list(range(9)), r, 1.0, (10, 6)[lod], (0, 0, high), (1, 3)[lod])
    top = at[-1]
    n = fronds if lod == 0 else fronds // 2
    for i in range(n):
        ring = i % 3
        w = 2 * math.pi * (i / n) * 2.618 + rng.uniform(-0.1, 0.1)
        rise = (0.95, 0.42, -0.12)[ring] + rng.uniform(-0.12, 0.12)
        long_ = rng.uniform(300, 350) * (1.0 if lod == 0 else 1.05)
        out = (math.cos(w), math.sin(w), 0)
        side = (-math.sin(w), math.cos(w), 0)
        parts, last = (4 if lod == 0 else 2), None
        c, row, wide = TILES["frond"]
        x0, y0, x1, y1 = CROP["frond"]
        for k in range(parts + 1):
            t = k / parts
            p = add(add(top, out, long_ * (t - 0.12 * t * t)), (0, 0, 1), 10 + long_ * (rise * t - (0.85 + 0.2 * ring) * t * t))
            half = 62.0 if lod == 0 else 72.0
            nrm = unit(add((0, 0, 1), out, 0.5 * t))
            edge = []
            for s in (-1, 1):
                q = add(p, side, s * half)
                q = add(q, (0, 0, 1), -half * 0.35)      # the leaflets hang either side of the rib
                edge.append((q, unit(add(nrm, side, s * 0.4)), ((c + (x0 + t * (x1 - x0)) * wide) / GRID, (row + (y0 if s < 0 else y1)) / GRID)))
            rib = (p, nrm, ((c + (x0 + t * (x1 - x0)) * wide) / GRID, (row + (y0 + y1) * 0.5 * 0.97) / GRID))
            if last:
                for a, b, c2, d in ((last[0], last[2], rib, edge[0]), (last[2], last[1], edge[1], rib)):
                    q = [a, b, c2, d]
                    m.poly(LEAF, [z[0] for z in q], [z[1] for z in q], [z[2] for z in q], [((t - 1 / parts if z in last else t) * 0.9, i / n, 0.45 + 0.5 * t) for z in q])
            last = (edge[0], edge[1], rib)
    return m


def tuft(tiles, wide, cards, spread, tall=1.0, seed=1):
    """Low growth: cards standing across each other on the ground."""
    def make(lod):
        m, rng = Mesh(), random.Random(seed)
        n = cards if lod == 0 else max(2, cards // 2)
        for k in range(n):
            w = math.pi * k / n + rng.uniform(-0.25, 0.25)
            foot = (rng.uniform(-spread, spread), rng.uniform(-spread, spread), -4)
            card(m, tiles[k % len(tiles)], foot, (rng.uniform(-0.12, 0.12), rng.uniform(-0.12, 0.12), 1), (math.cos(w), math.sin(w), 0), wide * rng.uniform(0.85, 1.15),
                 (0, 0, wide * 0.15), (wide * 0.7, wide * 0.7, wide * 0.8), 0.55, rng.random(), cut=0.0, shade=1.0)
        return m
    return make


def hedge(seed, long_=300.0, deep=70.0, high=150.0, tiles=("shrub",)):
    """A length of hedge along x, clipped but alive."""
    def make(lod):
        m, rng = Mesh(), random.Random(seed)
        n = 12 if lod == 0 else 6
        for i in range(n):
            x = -long_ / 2 + long_ * (i + 0.5) / n
            for y, face in ((-deep * 0.28, -1), (deep * 0.28, 1)) if lod == 0 else ((0, 1),):
                w = rng.uniform(-0.5, 0.5)
                card(m, tiles[i % len(tiles)], (x + rng.uniform(-12, 12), y, -6), (rng.uniform(-0.1, 0.1), face * 0.14, 1), (math.sin(w), face * math.cos(w), 0), high * rng.uniform(0.98, 1.16),
                     (x, 0, high * 0.35), (long_, deep * 0.9, high * 0.8), 0.18, rng.random(), cut=0.0)
        for i in range(n // 2):       # and the top
            x = -long_ / 2 + long_ * (i + 0.5) / (n // 2)
            card(m, tiles[0], (x, -deep * 0.55, high * 0.80), (0, 1, 0.06), (0, 0.1, 1), high * 0.92, (x, 0, high * 0.2), (long_, deep, high * 0.8), 0.18, rng.random(), cut=0.0)
        return m
    return make


# name: how to make it at a level of detail, and how it looks from afar (width, height of the picture, and the middle of it).
KINDS = {
    "Jacaranda1": lambda l: tree(3, l, 820, 610, (430, 430, 235), ("bloom1", "bloom1", "bloom2"), 165, spray=182, per=3, tip=2.1, flat=-0.45, fork=0.30),
    "Jacaranda2": lambda l: tree(21, l, 940, 700, (390, 360, 270), ("bloom1", "bloom2", "bloom2"), 160, spray=182, per=2, tip=2.0, flat=-0.5, fork=0.33, lean=(60, -30)),
    "JacarandaGreen": lambda l: tree(8, l, 860, 640, (420, 400, 250), ("fern", "fern", "fern", "bloom2"), 160, spray=200, per=3, tip=2.1, flat=-0.45, fork=0.30),
    "Plane1": lambda l: tree(31, l, 1050, 740, (330, 330, 370), ("plane1", "plane2"), 190, spray=175, per=3, tip=2.0, flat=-0.85, fork=0.26),
    "Plane2": lambda l: tree(37, l, 900, 640, (300, 320, 320), ("plane2", "plane1"), 165, spray=175, per=3, tip=2.0, flat=-0.85, fork=0.28),
    "Fig1": lambda l: tree(41, l, 680, 450, (430, 410, 260), ("fig1", "fig2"), 200, spray=172, per=3, tip=3.2, flat=-0.7, fork=0.24),
    "Gum1": lambda l: tree(51, l, 1600, 1180, (300, 300, 480), ("gum",), 170, spray=235, per=2, tip=2.1, flat=-0.9, hang=1.0, fork=0.42, reach=700.0),
    "Palm1": lambda l: palm(61, l),
    "Shrub1": tuft(("shrub",), 170, 5, 22, seed=2),
    "Shrub2": tuft(("bougain", "bougain", "shrub"), 230, 5, 30, seed=3),
    "Veld1": tuft(("veld",), 120, 4, 30, seed=4),
    "Veld2": tuft(("veld", "weeds"), 95, 3, 24, seed=5),
    "Weeds1": tuft(("weeds",), 60, 3, 14, seed=6),
    "Aloe1": tuft(("aloe",), 170, 3, 6, seed=7),
    "Hedge1": hedge(9),
    "HedgeBloom": hedge(10, 320, 80, 190, ("bougain", "shrub", "bougain")),
}
TALL = ("Jacaranda1", "Jacaranda2", "JacarandaGreen", "Plane1", "Plane2", "Fig1", "Gum1", "Palm1")     # these stand in for themselves as pictures from afar
FAR_GRID = 4


def bounds(m):
    pts = [p for part in m.parts.values() for p in part[0]]
    return [min(p[k] for p in pts) for k in range(3)], [max(p[k] for p in pts) for k in range(3)]


def far(name):
    """Two crossed pictures of the whole tree, and one laid flat through the crown so it is not hollow from above."""
    m = Mesh()
    lo, hi = bounds(KINDS[name](0))
    i = TALL.index(name)
    half = max(hi[0], -lo[0], hi[1], -lo[1])
    u, v = i % FAR_GRID, (i // FAR_GRID) * 2
    top = hi[2]
    for k, (dx, dy) in enumerate(((1, 0), (0, 1))):      # row v: seen from the south; row v + 1: from the west
        pts = [(-half * dx, -half * dy, 0), (half * dx, half * dy, 0), (half * dx, half * dy, top), (-half * dx, -half * dy, top)]
        n = [unit((p[0] * 0.8 + dy * 0.2, p[1] * 0.8 + dx * 0.2, 0.55 * half + (p[2] - top * 0.6) * 0.6)) for p in pts]
        e = 0.004
        uv = [((u + a) / FAR_GRID, (v + k + b) / FAR_GRID) for a, b in ((e, 1 - e), (1 - e, 1 - e), (1 - e, e), (e, e))]
        m.poly(FAR, pts, n, uv, [(0.0, 0.0, 0.85)] * 4)
    return m, half, top


def build(name, lod):
    if lod == 2 and name in TALL:
        return far(name)[0]
    return KINDS[name](min(lod, 1))


if __name__ == "__main__":
    for name in KINDS:
        lods = [build(name, l) for l in range(3)]
        print(name, [m.triangles() for m in lods], "size", [round(b - a) for a, b in zip(*bounds(lods[0]))])
