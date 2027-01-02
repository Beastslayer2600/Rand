# What stands in the street: robots (traffic lights), signs, bins, hawkers' tables, shelters,
# power poles, razor wire, billboards. Pure Python, no Unreal calls. Colours are painted on the
# corners of the mesh, so everything shares one material; pictures come off make_street_art.py's
# sheet. make_street.py turns each into a mesh. Units are centimetres; the front of a thing is
# -Y, which is where the road is when it stands at a kerb.
import math
import random

from make_street_art import CELLS, SHEET
from tree_kit import Mesh, add, cross, sub, unit

PAINT, ART, ROBOT, NAMES, GLOW = range(5)
SLOTS = ["Paint", "Art", "Robot", "Names", "Glow"]

DARK, STEEL, GALV, WHITE = (0.030, 0.030, 0.032), (0.17, 0.17, 0.17), (0.36, 0.37, 0.37), (0.62, 0.61, 0.57)
CONCRETE, WOOD, PALE, RUST = (0.33, 0.31, 0.28), (0.19, 0.105, 0.052), (0.42, 0.30, 0.17), (0.20, 0.075, 0.032)
YELLOW, RED, GREEN, BLUE, ORANGE = (0.66, 0.38, 0.02), (0.42, 0.022, 0.018), (0.030, 0.155, 0.050), (0.018, 0.070, 0.27), (0.72, 0.17, 0.012)


class Prop(Mesh):
    def __init__(self, seed=1):
        super().__init__()
        self.rng = random.Random(seed)
        self.solid = []          # x0, x1, y0, y1, z0, z1: what it is to bump into

    def face(self, pts, colour, gloss=0.25, normal=None):
        n = normal or unit(cross(sub(pts[1], pts[0]), sub(pts[-1], pts[0])))
        c = (*colour, gloss)
        self.poly(PAINT, pts, [n] * len(pts), [(p[0] / 100 + p[1] / 100, -p[2] / 100) for p in pts], [c] * len(pts))

    def box(self, x0, x1, y0, y1, z0, z1, colour, gloss=0.25, turn=0.0, about=None, bottom=False):
        cx, cy = about or ((x0 + x1) / 2, (y0 + y1) / 2)
        c, s = math.cos(turn), math.sin(turn)

        def at(x, y, z):
            return (cx + (x - cx) * c - (y - cy) * s, cy + (x - cx) * s + (y - cy) * c, z)

        def n(x, y):
            return (x * c - y * s, x * s + y * c, 0)
        self.face([at(x0, y0, z0), at(x1, y0, z0), at(x1, y0, z1), at(x0, y0, z1)], colour, gloss, n(0, -1))
        self.face([at(x1, y1, z0), at(x0, y1, z0), at(x0, y1, z1), at(x1, y1, z1)], colour, gloss, n(0, 1))
        self.face([at(x0, y1, z0), at(x0, y0, z0), at(x0, y0, z1), at(x0, y1, z1)], colour, gloss, n(-1, 0))
        self.face([at(x1, y0, z0), at(x1, y1, z0), at(x1, y1, z1), at(x1, y0, z1)], colour, gloss, n(1, 0))
        self.face([at(x0, y0, z1), at(x1, y0, z1), at(x1, y1, z1), at(x0, y1, z1)], colour, gloss, (0, 0, 1))
        if bottom:
            self.face([at(x0, y1, z0), at(x1, y1, z0), at(x1, y0, z0), at(x0, y0, z0)], colour, gloss, (0, 0, -1))

    def rod(self, a, b, r, colour, gloss=0.35, sides=6, r2=None, caps=False):
        d = unit(sub(b, a))
        s = (0.0, 0.0, 1.0) if abs(d[2]) < 0.9 else (1.0, 0.0, 0.0)
        x = unit(cross(d, s))
        y = cross(d, x)
        r2 = r if r2 is None else r2
        ring = [(math.cos(2 * math.pi * k / sides), math.sin(2 * math.pi * k / sides)) for k in range(sides + 1)]
        col = (*colour, gloss)
        for k in range(sides):
            n0, n1 = (tuple(x[i] * u + y[i] * v for i in range(3)) for u, v in (ring[k], ring[k + 1]))
            self.poly(PAINT, [add(a, n0, r), add(a, n1, r), add(b, n1, r2), add(b, n0, r2)], [n0, n1, n1, n0], [(0, 0)] * 4, [col] * 4)
        if caps:
            for p, q, rad in ((a, tuple(-k for k in d), r), (b, d, r2)):
                pts = [add(p, tuple(x[i] * u + y[i] * v for i in range(3)), rad) for u, v in ring[:-1]]
                self.poly(PAINT, pts, [q] * sides, [(0, 0)] * sides, [col] * sides)

    def drum(self, x, y, r, z0, z1, colour, gloss=0.3, sides=12, r2=None):
        self.rod((x, y, z0), (x, y, z1), r, colour, gloss, sides, r2, True)

    def art(self, cell, corner, right, up, both=False, row=None, turn=False):
        """A picture: corner is its bottom left as you look at it, right and up its edges. row: a slice of the cell, (0..1, 0..1, 0..1, 0..1)."""
        x, y, w, h = CELLS[cell]
        a, b, c, d = row or (0, 0, 1, 1)
        u0, u1, v0, v1 = (x + w * a + 1) / SHEET, (x + w * c - 1) / SHEET, (y + h * b + 1) / SHEET, (y + h * d - 1) / SHEET
        pts = [corner, add(corner, right), add(add(corner, right), up), add(corner, up)]
        n = unit(cross(right, up))
        # Unreal's axes are left-handed: who stands in front of a wall that looks to -Y has +X on their left.
        for s in ((1, -1) if both else (1,)):
            a_, b_ = (u1, u0) if s > 0 else (u0, u1)
            uv = [(a_, v1), (b_, v1), (b_, v0), (a_, v0)]
            if turn:
                uv = uv[1:] + uv[:1]
            self.poly(ART, pts if s > 0 else pts[::-1], [tuple(k * s for k in n)] * 4, uv if s > 0 else uv[::-1], [(1, 1, 1, 0.3)] * 4)

    def bump(self, *box):
        self.solid.append(box)


# --- robots and signs -----------------------------------------------------------
def robot(p):
    """At the corner of a crossing: one head for the traffic that stops here, facing -X, one for those across the street, facing -Y after a quarter turn. The
    lamps know which way they look; the crossing's clock comes with the instance (RANDCity::Signal keeps the same time)."""
    p.drum(0, 0, 9, 0, 60, YELLOW, 0.3, 8)
    p.rod((0, 0, 60), (0, 0, 372), 5.5, GALV, 0.4, 8)
    p.bump(-9, 9, -9, 9, 0, 360)
    for look, side in (((-1, 0, 0), (0, 1, 0)), ((0, 1, 0), (1, 0, 0))):
        def at(s, o, z):
            return (side[0] * s + look[0] * o, side[1] * s + look[1] * o, z)
        z0 = 262
        for s in (1,):
            # the board behind the lamps, black with a white edge
            for w, o, col in ((25, 9.0, WHITE), (22, 9.6, DARK)):
                pts = [at(-w, o, z0 - w + 22), at(w, o, z0 - w + 22), at(w, o, z0 + 88 + w), at(-w, o, z0 + 88 + w)]
                p.face(pts, col, 0.3, look)
                p.face(pts[::-1], DARK, 0.3, tuple(-k for k in look))
        for k in range(3):       # red on top; the colour channel says which lamp it is
            z = z0 + 92 - k * 33
            n = 10
            pts = [at(12 * math.cos(2 * math.pi * i / n), 11, z + 12 * math.sin(2 * math.pi * i / n)) for i in range(n)]
            p.poly(ROBOT, pts, [look] * n, [(0, 0)] * n, [((k + 0.5) / 3, 0, 0, 1)] * n)
            hood = [(at(14 * math.cos(a), 10, z + 14 * math.sin(a)), at(14 * math.cos(a), 25, z + 14 * math.sin(a))) for a in [math.pi * i / 5 for i in range(6)]]
            for i in range(5):
                q = [hood[i][0], hood[i + 1][0], hood[i + 1][1], hood[i][1]]
                p.face(q, DARK, 0.3, (0, 0, 1) if i == 2 else None)
                p.face(q[::-1], DARK, 0.3, (0, 0, -1))
    p.rod((0, 0, 372), (0, 0, 378), 6.5, DARK, 0.3, 8, 3, True)


def post(p, high, r=3.6, colour=GALV):
    p.rod((0, 0, 0), (0, 0, high), r, colour, 0.4, 6)
    p.bump(-5, 5, -5, 5, 0, high)


def sign(cell, high=252, w=62, h=None):
    def make(p):
        post(p, high)
        tall = h or w * CELLS[cell][3] / CELLS[cell][2]
        p.art(cell, (-w / 2, -4.4, high - tall), (w, 0, 0), (0, 0, tall))
        p.face([(w * 0.42, -3.9, high - tall * 0.9), (-w * 0.42, -3.9, high - tall * 0.9), (-w * 0.42, -3.9, high - tall * 0.1), (w * 0.42, -3.9, high - tall * 0.1)], GALV, 0.3, (0, 1, 0))
    return make


def names(p):
    """Two boards on a short post: the street that runs north and south, and the one across it. Which rows comes with the instance."""
    post(p, 262, 3.4, DARK)
    for k, (along, z) in enumerate((((0, 1, 0), 238), ((1, 0, 0), 222))):
        a = 78
        n = (1, 0, 0) if along[1] else (0, -1, 0)
        for s in (1, -1):
            nn = tuple(q * s for q in n)
            right = cross(nn, (0, 0, 1))          # as the reader sees it
            start = add((nn[0] * 4, nn[1] * 4, z), right, -a / 2)
            x, y, w, h = CELLS["names"]
            u0, u1 = (x + w * k / 2 + 6) / SHEET, (x + w * (k + 1) / 2 - 6) / SHEET
            v0, v1 = (y + 5) / SHEET, (y + h / 12 - 5) / SHEET
            pts = [start, add(start, right, a), add(add(start, right, a), (0, 0, 14.6)), add(start, (0, 0, 14.6))]
            # blue says "move down by the row that came with the instance", green which of the two it is
            p.poly(ART, pts, [nn] * 4, [(u0, v1), (u1, v1), (u1, v0), (u0, v0)], [(1, k, 0, 0.0)] * 4)


# --- for streets that run any way they like (town_plan.py) ------------------------
def robot_one(p):
    """One head on a post, for whoever drives towards +X. Its clock and whose turn it is come with the instance."""
    p.drum(0, 0, 9, 0, 60, YELLOW, 0.3, 8)
    p.rod((0, 0, 60), (0, 0, 372), 5.5, GALV, 0.4, 8)
    p.bump(-9, 9, -9, 9, 0, 360)
    z0 = 262
    for w, o, col in ((25, 9.0, WHITE), (22, 9.6, DARK)):
        pts = [(-o, -w, z0 - w + 22), (-o, w, z0 - w + 22), (-o, w, z0 + 88 + w), (-o, -w, z0 + 88 + w)]
        p.face(pts, col, 0.3, (-1, 0, 0))
        p.face(pts[::-1], DARK, 0.3, (1, 0, 0))
    for k in range(3):
        z, n = z0 + 92 - k * 33, 10
        p.poly(ROBOT, [(-11, 12 * math.cos(2 * math.pi * i / n), z + 12 * math.sin(2 * math.pi * i / n)) for i in range(n)], [(-1, 0, 0)] * n, [(0, 0)] * n, [((k + 0.5) / 3, 0, 0, 1)] * n)
        hood = [((-10, 14 * math.cos(a), z + 14 * math.sin(a)), (-25, 14 * math.cos(a), z + 14 * math.sin(a))) for a in [math.pi * i / 5 for i in range(6)]]
        for i in range(5):
            q = [hood[i][0], hood[i + 1][0], hood[i + 1][1], hood[i][1]]
            p.face(q, DARK, 0.3, (0, 0, 1) if i == 2 else None)
            p.face(q[::-1], DARK, 0.3, (0, 0, -1))


def town_name(p):
    """A street's name on a post, readable from both sides, along the street it names (X). Which name comes with the instance."""
    post(p, 262, 3.4, DARK)
    for s in (1, -1):
        n = (0, -s, 0)
        right = cross(n, (0, 0, 1))
        a = add((0, -4.0 * s, 0), right, -66.0)
        for z, in ((238.0,),):
            pts = [(a[0], a[1], z), (a[0] + right[0] * 132, a[1] + right[1] * 132, z), (a[0] + right[0] * 132, a[1] + right[1] * 132, z + 17), (a[0], a[1], z + 17)]
            p.poly(NAMES, pts, [n] * 4, [(0, 1), (1, 1), (1, 0), (0, 0)], [(1, 1, 1, 1)] * 4)


def lamp_tall(p, arms=1):
    """Nine metres of steel with the light over the road: the road is at -Y."""
    p.drum(0, 0, 13, 0, 30, CONCRETE, 0.1, 8)
    p.rod((0, 0, 30), (0, 0, 880), 7.5, GALV, 0.35, 8, 4.5)
    p.bump(-9, 9, -9, 9, 0, 600)
    for s in ((-1,) if arms == 1 else (-1, 1)):
        p.rod((0, 0, 872), (0, 210 * s, 902), 3.6, GALV, 0.35, 6)
        y0, y1 = sorted((200 * s, 292 * s))
        p.box(-17, 17, y0, y1, 898, 911, STEEL, 0.4)
        q = [(-13, y0 + 8, 897.4), (13, y0 + 8, 897.4), (13, y1 - 8, 897.4), (-13, y1 - 8, 897.4)]
        p.poly(GLOW, q, [(0, 0, -1)] * 4, [(0, 0)] * 4, [(1, 1, 1, 1)] * 4)


def rail(p):
    """Four metres of steel guard rail along X, its face to -Y."""
    for x in (-100, 100):
        p.box(x - 5, x + 5, 0, 14, 0, 74, GALV, 0.2)
    for z0, z1, y in ((44, 58, -7), (58, 62, 0), (62, 76, -7)):
        p.box(-200, 200, y, 0 if y else 2, z0, z1, GALV, 0.3, bottom=True)
    p.bump(-200, 200, -8, 14, 0, 78)


def median(p):
    """Four metres of concrete barrier along X, the same on both sides."""
    shape = ((-30, 0), (-30, 8), (-14, 33), (-8, 81), (8, 81), (14, 33), (30, 8), (30, 0))
    for (a, za), (b, zb) in zip(shape, shape[1:]):
        p.face([(-200, a, za), (200, a, za), (200, b, zb), (-200, b, zb)], CONCRETE, 0.1, unit((0, za - zb, b - a)) if a != b else (0, -1 if a < 0 else 1, 0))
    p.bump(-200, 200, -24, 24, 0, 81)


def gantry(p):
    """Two legs and a blue board over the verge: what is on it is written by make_towns.py. It is read from +Y, looking to -Y... its face is -Y."""
    for x in (-210, 210):
        p.box(x - 9, x + 9, 10, 28, 0, 560, GALV, 0.3)
    p.box(-300, 300, 0, 10, 300, 580, (0.02, 0.07, 0.30), 0.35, bottom=True)
    p.box(-300, 300, -1, 0, 300, 308, WHITE, 0.3, bottom=True)
    p.box(-300, 300, -1, 0, 572, 580, WHITE, 0.3, bottom=True)
    p.bump(-219, -201, 10, 28, 0, 560)
    p.bump(201, 219, 10, 28, 0, 560)


def viaduct(p):
    """Thirty metres of raised railway along X: a hollow concrete beam, two tracks, walls, and the masts for the wire."""
    pale = (0.46, 0.44, 0.40)
    for y0, y1, z0, z1 in ((-300, 300, 760, 880), (-430, 430, 880, 915)):
        p.box(-1500, 1500, y0, y1, z0, z1, pale, 0.1, bottom=True)
    for y in (-430, 414):
        p.box(-1500, 1500, y, y + 16, 915, 1010, pale, 0.1)
    for y in (-200, 200):
        for r in (-72, 72):
            p.box(-1500, 1500, y + r - 4, y + r + 4, 915, 930, STEEL, 0.5)
        for k in range(25):
            p.box(-1470 + k * 122.5, -1444 + k * 122.5, y - 120, y + 120, 915, 920, CONCRETE, 0.1)
    p.rod((0, 0, 915), (0, 0, 1560), 11, GALV, 0.3, 8, 8)
    p.rod((0, -260, 1500), (0, 260, 1500), 5, GALV, 0.3, 6)
    for y in (-200, 200):
        p.rod((-1500, y, 1440), (1500, y, 1440), 1.6, DARK, 0.2, 3)
    p.bump(-1500, 1500, -430, 430, 760, 1010)


def pier(p):
    """What it stands on."""
    pale = (0.46, 0.44, 0.40)
    p.box(-95, 95, -120, 120, 0, 640, pale, 0.1)
    for k in range(4):              # it opens out towards the beam
        p.box(-95 - 8 * k, 95 + 8 * k, -120 - 46 * k, 120 + 46 * k, 600 + 40 * k, 640 + 40 * k, pale, 0.1, bottom=True)
    p.bump(-95, 95, -120, 120, 0, 600)


# --- by the kerb ------------------------------------------------------------------
def bin_(p):
    p.drum(0, 0, 27, 0, 84, CONCRETE, 0.1, 10, 31)
    p.drum(0, 0, 22, 84.2, 85, DARK, 0.1, 10)
    p.rod((0, 0, 40), (0, 0, 52), 30.5, GREEN, 0.3, 10)
    p.bump(-28, 28, -28, 28, 0, 85)


def wheelie(p, colour=GREEN):
    p.box(-28, 28, -32, 32, 12, 98, colour, 0.45)
    p.box(-31, 31, -36, 36, 98, 106, tuple(k * 0.8 for k in colour), 0.45)
    p.box(-24, 24, 32, 38, 92, 97, DARK)
    for x in (-24, 24):
        p.rod((x - 4, 28, 11), (x + 4, 28, 11), 11, DARK, 0.2, 8, None, True)
    p.bump(-30, 30, -36, 38, 0, 106)


def bollard(p):
    p.drum(0, 0, 10, 0, 78, CONCRETE, 0.1, 8, 8.5)
    p.rod((0, 0, 58), (0, 0, 68), 9.4, YELLOW, 0.3, 8)
    p.bump(-10, 10, -10, 10, 0, 78)


def bench(p):
    for x in (-62, 62):
        p.box(x - 9, x + 9, -22, 22, 0, 40, CONCRETE, 0.1)
    for k in range(4):
        p.box(-88, 88, -21 + k * 11, -12 + k * 11, 40, 45, WOOD, 0.3, bottom=True)
    p.bump(-88, 88, -22, 22, 0, 45)


def substation(p):
    """The green box that hums on every second corner, until it does not."""
    p.box(-78, 78, -46, 46, 0, 12, CONCRETE, 0.1)
    p.box(-72, 72, -40, 40, 12, 138, (0.052, 0.135, 0.075), 0.35)
    p.box(-77, 77, -45, 45, 138, 147, (0.045, 0.115, 0.065), 0.35, bottom=True)
    for x in (-36, 36):
        p.box(x - 32, x + 32, -41.2, -40, 20, 130, (0.045, 0.118, 0.066), 0.35)
        for k in range(5):
            p.box(x - 20, x + 20, -42, -41, 104 + k * 4, 105.8 + k * 4, DARK)
    p.art("nostop", (-16, -42.2, 60), (30, 0, 0), (0, 0, 30))
    p.bump(-78, 78, -46, 46, 0, 147)


def postbox(p):
    p.drum(0, 0, 22, 0, 12, DARK, 0.2, 10)
    p.drum(0, 0, 20, 12, 128, RED, 0.5, 12)
    p.drum(0, 0, 24, 128, 138, RED, 0.5, 12, 15)
    p.box(-11, 11, -21.5, -18, 104, 108, DARK)
    p.bump(-20, 20, -20, 20, 0, 138)


def cone(p):
    p.box(-19, 19, -19, 19, 0, 4, ORANGE, 0.3)
    p.rod((0, 0, 4), (0, 0, 34), 14, ORANGE, 0.3, 8, 9.5)
    p.rod((0, 0, 34), (0, 0, 50), 9.5, WHITE, 0.3, 8, 6.2)
    p.rod((0, 0, 50), (0, 0, 68), 6.2, ORANGE, 0.3, 8, 2.6, True)
    p.bump(-14, 14, -14, 14, 0, 66)


def barrier(p):
    for x in (-80, 80):
        p.rod((x, -26, 0), (x, 0, 104), 2.6, STEEL, 0.4, 5)
        p.rod((x, 26, 0), (x, 0, 104), 2.6, STEEL, 0.4, 5)
    for z in (62, 88):
        for k in range(8):
            p.box(-96 + k * 24, -72 + k * 24, -4, -1, z, z + 18, RED if k % 2 else WHITE, 0.35, bottom=True)
    p.bump(-96, 96, -16, 16, 0, 106)


def digging(p):
    """Someone opened the pavement to look for a pipe, and went to lunch."""
    rng = p.rng
    for k in range(5):
        x, y, r = rng.uniform(-60, 60), rng.uniform(-24, 24), rng.uniform(44, 80)
        n = 9
        rim = [(x + r * math.cos(2 * math.pi * i / n) * rng.uniform(0.85, 1.1), y + r * 0.8 * math.sin(2 * math.pi * i / n) * rng.uniform(0.85, 1.1), 0) for i in range(n)]
        top = (x, y, r * rng.uniform(0.5, 0.66))
        for i in range(n):
            q = [rim[i], rim[(i + 1) % n], top]
            c = rng.uniform(0.85, 1.12)
            nn = unit((q[0][0] + q[1][0] - 2 * x, q[0][1] + q[1][1] - 2 * y, r * 1.3))
            p.poly(PAINT, q, [nn] * 3, [(0, 0)] * 3, [(0.24 * c, 0.125 * c, 0.062 * c, 0.05)] * 3)
    p.rod((70, -20, 4), (118, 38, 92), 2.0, WOOD, 0.2, 5)
    p.box(112, 134, 36, 40, 84, 112, STEEL, 0.3, 0.6)
    p.bump(-110, 110, -50, 50, 0, 40)


def skip(p):
    for y0, y1, z0, z1 in ((-85, 85, 0, 12),):
        p.box(-140, 140, y0, y1, z0, z1, YELLOW)
    a, b = [(-140, -80, 10), (140, -80, 10), (140, 80, 10), (-140, 80, 10)], [(-185, -92, 130), (185, -92, 130), (185, 92, 130), (-185, 92, 130)]
    for i in range(4):
        q = [a[i], a[(i + 1) % 4], b[(i + 1) % 4], b[i]]
        n = unit(cross(sub(q[1], q[0]), sub(q[3], q[0])))
        p.face(q, YELLOW, 0.3, n)
        p.face(q[::-1], (0.22, 0.13, 0.02), 0.1, tuple(-k for k in n))
    for i in range(14):
        x, y, s = p.rng.uniform(-130, 130), p.rng.uniform(-60, 60), p.rng.uniform(16, 38)
        p.box(x - s, x + s, y - s * 0.7, y + s * 0.7, 74, 104 + p.rng.uniform(0, 34), p.rng.choice((CONCRETE, PALE, (0.33, 0.12, 0.07), DARK, WHITE)), 0.1, p.rng.uniform(0, 3))
    p.bump(-180, 180, -90, 90, 0, 132)


# --- trade ------------------------------------------------------------------------
def umbrella(p, x, y, z, r, colours, lean=0.10):
    top = (x + lean * 40, y, z + 34)
    p.rod((x, y, 0), top, 1.9, WHITE, 0.4, 6)
    n = 8
    for i in range(n):
        a, b = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
        q = [(x + r * math.cos(a) + lean * 40, y + r * math.sin(a), z - 6 + lean * 30 * math.cos(a)), (x + r * math.cos(b) + lean * 40, y + r * math.sin(b), z - 6 + lean * 30 * math.cos(b)), top]
        c = colours[i % len(colours)]
        nn = unit((math.cos((a + b) / 2) * 0.35, math.sin((a + b) / 2) * 0.35, 1))
        p.poly(PAINT, q, [nn] * 3, [(0, 0)] * 3, [(*c, 0.15)] * 3)
        p.poly(PAINT, q[::-1], [(0, 0, -1)] * 3, [(0, 0)] * 3, [(*(k * 0.55 for k in c), 0.05)] * 3)


def crate(p, x, y, z, colour, turn=0.0, h=26):
    p.box(x - 23, x + 23, y - 17, y + 17, z, z + h, colour, 0.35, turn)
    p.box(x - 20, x + 20, y - 14, y + 14, z + h, z + h + 0.6, DARK, 0.0, turn, (x, y))


def tray(p, cell, x0, x1, y, z, tilt=9.0, deep=58.0):
    p.art(cell, (x0, y - deep / 2, z), (x1 - x0, 0, 0), (0, deep, tilt))


def table(p, x0, x1, y0, y1, z, cloth=None):
    p.box(x0, x1, y0, y1, z - 5, z, PALE, 0.2, bottom=True)
    if cloth:
        for a, b, n in (((x0, y0), (x1, y0), (0, -1, 0)), ((x1, y0), (x1, y1), (1, 0, 0)), ((x0, y1), (x0, y0), (-1, 0, 0))):
            q = [(a[0] + n[0], a[1] + n[1], z - 46), (b[0] + n[0], b[1] + n[1], z - 46), (b[0] + n[0], b[1] + n[1], z + 0.4), (a[0] + n[0], a[1] + n[1], z + 0.4)]
            p.face(q, cloth, 0.05, n)
            p.face(q[::-1], tuple(k * 0.5 for k in cloth), 0.05, tuple(-k for k in n))
    for x in (x0 + 6, x1 - 6):
        for y in (y0 + 6, y1 - 6):
            p.rod((x, y, 0), (x, y, z - 5), 2.4, WOOD, 0.2, 4)


def stall_fruit(p):
    table(p, -92, 92, -32, 32, 74, (0.05, 0.13, 0.30))
    for i, c in enumerate(("tomato", "banana", "orange")):
        tray(p, c, -89 + i * 60, -31 + i * 60, 0, 75.5)
    for x, y, c in ((-120, 18, BLUE), (-118, -14, RED), (122, 10, GREEN)):
        crate(p, x, y, 0, c, 0.2)
    crate(p, -119, 6, 26.8, YELLOW, -0.15)
    tray(p, "avo", -139, -99, 6, 55, 2, 30)
    umbrella(p, -34, 26, 208, 122, (RED, WHITE))
    p.art("fruitboard", (30, -36, 6), (76, 0, 0), (0, 0, 38))
    p.box(60, 92, 44, 74, 40, 44, RED, 0.4)
    for x in (63, 89):
        for y in (47, 71):
            p.rod((x, y, 0), (x, y, 40), 1.6, RED, 0.4, 4)
    p.box(60, 92, 71, 74, 44, 86, RED, 0.4)
    p.bump(-142, 142, -34, 34, 0, 78)


def stall_sweets(p):
    table(p, -78, 78, -30, 30, 72)
    tray(p, "crisps", -74, -14, 0, 73, 16)
    tray(p, "sweets", -10, 50, 0, 73, 16)
    p.box(52, 74, -20, 18, 72, 96, (0.55, 0.52, 0.44), 0.3)
    umbrella(p, 0, 30, 206, 116, (YELLOW, YELLOW, WHITE))
    p.art("airtime", (-76, -31.4, 24), (90, 0, 0), (0, 0, 44))
    crate(p, 98, 4, 0, RED)
    crate(p, 98, 4, 26.8, RED, 0.1)
    p.box(84, 112, -14, 14, 55, 58, (0.60, 0.58, 0.52), 0.1)
    p.bump(-80, 122, -32, 32, 0, 76)


def stall_phones(p):
    table(p, -86, 86, -30, 30, 76, DARK)
    for i, c in enumerate(("phones", "caps", "shoes")):
        tray(p, c, -83 + i * 56, -29 + i * 56, 0, 77, 7)
    for x in (-88, 88):
        p.rod((x, 34, 0), (x, 34, 206), 2.0, GALV, 0.4, 5)
    p.rod((-88, 34, 204), (88, 34, 204), 1.8, GALV, 0.4, 5)
    for k in range(7):
        x = -76 + k * 25
        c = p.rng.choice((RED, BLUE, WHITE, YELLOW, DARK, GREEN, ORANGE))
        q = [(x - 11, 33, 120), (x + 11, 33, 120), (x + 11, 33, 200), (x - 11, 33, 200)]
        p.face(q, c, 0.05, (0, -1, 0))
        p.face(q[::-1], c, 0.05, (0, 1, 0))
    p.bump(-90, 90, -32, 38, 0, 80)


def stall_hair(p):
    """Sis Grace under her gazebo, two chairs, and everybody's cousin."""
    for x in (-140, 140):
        for y in (-120, 120):
            p.rod((x, y, 0), (x, y, 214), 2.4, WHITE, 0.4, 5)
    n = [(-150, -130, 214), (150, -130, 214), (150, 130, 214), (-150, 130, 214)]
    top = (0, 0, 292)
    c = (0.48, 0.16, 0.030)
    for i in range(4):
        q = [n[i], n[(i + 1) % 4], top]
        m = unit((q[0][0] + q[1][0], q[0][1] + q[1][1], 420))
        p.poly(PAINT, q, [m] * 3, [(0, 0)] * 3, [(*c, 0.12)] * 3)
        p.poly(PAINT, q[::-1], [(0, 0, -1)] * 3, [(0, 0)] * 3, [(*(k * 0.6 for k in c), 0.05)] * 3)
        a, b = n[i], n[(i + 1) % 4]
        o = unit((a[0] + b[0], a[1] + b[1], 0))
        q = [(a[0], a[1], 190), (b[0], b[1], 190), b, a]
        p.face(q, c, 0.1, o)
        p.face(q[::-1], tuple(k * 0.6 for k in c), 0.05, tuple(-k for k in o))
    p.art("hair", (-88, -131.5, 150), (120, 0, 0), (0, 0, 90))
    for x in (-52, 44):
        p.box(x - 21, x + 21, -20, 20, 42, 46, BLUE, 0.4, bottom=True)
        p.box(x - 21, x + 21, 17, 21, 46, 92, BLUE, 0.4)
        for u in (-18, 18):
            for y in (-17, 17):
                p.rod((x + u, y, 0), (x + u, y, 42), 1.7, BLUE, 0.4, 4)
    table(p, 78, 134, 40, 110, 74)
    p.box(84, 128, 98, 104, 76, 132, (0.32, 0.38, 0.42), 0.9)
    for k in range(6):
        p.drum(88 + (k % 3) * 16, 54 + (k // 3) * 18, 4, 74, 88 + 3 * (k % 2), p.rng.choice((RED, BLUE, GREEN, WHITE, YELLOW)), 0.5, 6)
    for x0, x1, y0, y1 in ((-143, -137, -123, -117), (137, 143, -123, -117), (-143, -137, 117, 123), (137, 143, 117, 123)):
        p.bump(x0, x1, y0, y1, 0, 214)
    p.bump(78, 134, 40, 110, 0, 80)
    p.bump(-73, -31, -20, 21, 0, 60)
    p.bump(23, 65, -20, 21, 0, 60)


def stall_mielies(p):
    """A cut drum with coals in it: mielies on the grid."""
    p.drum(0, 0, 40, 34, 62, RUST, 0.1, 12, 44)
    p.drum(0, 0, 41, 62.2, 63, (0.55, 0.075, 0.010), 0.0, 12)
    for k in range(3):
        a = 2 * math.pi * k / 3
        p.rod((34 * math.cos(a), 34 * math.sin(a), 0), (30 * math.cos(a), 30 * math.sin(a), 36), 2.2, DARK, 0.1, 4)
    for k in range(7):
        p.rod((-42, -30 + k * 10, 66), (42, -30 + k * 10, 66), 0.9, DARK, 0.2, 4)
    for k in range(7):
        x, y = p.rng.uniform(-22, 22), -26 + k * 8.5
        p.rod((x - 11, y, 69), (x + 11, y, 69), 3.0, (0.60, 0.34, 0.05), 0.2, 6, 2.2, True)
    crate(p, 72, 8, 0, GREEN)
    tray(p, "mielie", 50, 94, 8, 27, 2, 32)
    crate(p, -70, 20, 0, RED)
    p.bump(-44, 44, -44, 44, 0, 70)


def trolley(p):
    """A recycler's trolley: a bag the size of a car on four small wheels."""
    p.box(-46, 46, -72, 72, 22, 27, PALE, 0.2, bottom=True)
    for x in (-38, 38):
        for y in (-60, 60):
            p.rod((x - 3, y, 9), (x + 3, y, 9), 9, DARK, 0.2, 8, None, True)
    for x in (-44, 44):
        for y in (-70, 70):
            p.rod((x, y, 27), (x, y, 150), 1.8, STEEL, 0.4, 4)
    a, b = (-52, 52, -78, 78, 30), (-66, 66, -92, 92, 168)
    lo = [(a[0], a[2], a[4]), (a[1], a[2], a[4]), (a[1], a[3], a[4]), (a[0], a[3], a[4])]
    hi = [(b[0], b[2], b[4]), (b[1], b[2], b[4]), (b[1], b[3], b[4]), (b[0], b[3], b[4])]
    top = (6, -4, 204)
    c = (0.50, 0.49, 0.44)
    for i in range(4):
        q = [lo[i], lo[(i + 1) % 4], hi[(i + 1) % 4], hi[i]]
        p.face(q, c, 0.1, unit(cross(sub(q[1], q[0]), sub(q[3], q[0]))))
        q = [hi[i], hi[(i + 1) % 4], top]
        p.poly(PAINT, q, [unit((q[0][0] + q[1][0], q[0][1] + q[1][1], 260))] * 3, [(0, 0)] * 3, [(*(k * 0.92 for k in c), 0.1)] * 3)
    for k in range(9):
        x, y = p.rng.uniform(-44, 44), p.rng.uniform(-66, 66)
        p.box(x - 14, x + 14, y - 10, y + 10, 160, 190 + p.rng.uniform(0, 18), p.rng.choice((PALE, WHITE, (0.32, 0.20, 0.11), BLUE)), 0.1, p.rng.uniform(0, 3))
    p.bump(-60, 60, -86, 86, 0, 190)


# --- shelter, light, power -------------------------------------------------------
def shelter(p, ad="ad1"):
    """Where the bus stops, when it does."""
    for x in (-190, 190):
        p.box(x - 5, x + 5, 52, 62, 0, 240, DARK, 0.4)
        p.box(x - 5, x + 5, -62, -52, 0, 236, DARK, 0.4)
    p.box(-214, 214, -92, 80, 236, 246, DARK, 0.4, bottom=True)
    p.face([(-190, 58, 20), (190, 58, 20), (190, 58, 224), (-190, 58, 224)], (0.13, 0.17, 0.18), 0.95, (0, -1, 0))
    p.face([(190, 60, 20), (-190, 60, 20), (-190, 60, 224), (190, 60, 224)], (0.13, 0.17, 0.18), 0.95, (0, 1, 0))
    p.box(-150, 70, 22, 50, 42, 47, STEEL, 0.5, bottom=True)
    for x in (-130, 50):
        p.box(x - 4, x + 4, 32, 40, 0, 42, DARK, 0.4)
    p.box(176, 188, -52, 52, 14, 216, DARK, 0.4)
    p.art(ad, (189, -48, 20), (0, 96, 0), (0, 0, 190))
    p.art(ad, (175, 48, 20), (0, -96, 0), (0, 0, 190))
    p.art("busstop", (-214, -92.8, 204), (34, 0, 0), (0, 0, 34))
    p.bump(-195, 195, 50, 64, 0, 240)
    p.bump(174, 190, -56, 56, 0, 240)
    p.bump(-150, 70, 22, 50, 0, 47)
    p.bump(-195, -185, -62, -52, 0, 236)


def pole(p, transformer=False):
    """Timber, three wires a side."""
    p.rod((0, 0, 0), (0, 0, 860), 13, WOOD, 0.1, 8, 9, True)
    p.box(-110, 110, -6, 6, 800, 812, WOOD, 0.1, bottom=True)
    for x in (-98, 0, 98):
        p.drum(x, 0, 4.5, 812, 828, (0.24, 0.12, 0.08), 0.8, 6, 3)
    if transformer:
        p.drum(0, -38, 27, 610, 700, GALV, 0.4, 12)
        p.box(-20, 20, -14, 14, 640, 650, STEEL)
        for x in (-12, 12):
            p.drum(x, -38, 3.5, 700, 722, (0.24, 0.12, 0.08), 0.8, 6)
            p.rod((x, -38, 722), (x * 8, 0, 812), 0.8, DARK, 0.2, 3)
    p.bump(-13, 13, -13, 13, 0, 800)


def wires(p):
    """One span of 2400 along x between two poles: sagging, seen from any side."""
    for y in (-98, 0, 98):
        n, sag = 8, 46.0
        pts = [(2400 * k / n, y, 829 - sag * 4 * (k / n) * (1 - k / n)) for k in range(n + 1)]
        for k in range(n):
            p.rod(pts[k], pts[k + 1], 1.1, DARK, 0.2, 3)


def razor(p):
    """Two metres of coiled wire for the top of a wall, along x."""
    turns, r = 7, 23.0
    for s in (0, 1):
        last = None
        for k in range(turns * 9 + 1):
            t = k / 9.0
            a = 2 * math.pi * t + s * math.pi
            q = (-100 + 200 * t / turns, r * math.cos(a), 26 + r * math.sin(a))
            if last:
                d = unit(sub(q, last))
                side = unit(cross(d, (0.3, math.cos(a), math.sin(a))))
                w = 1.5 if k % 2 else 0.7
                f = [add(last, side, -w), add(q, side, -w), add(q, side, w), add(last, side, w)]
                p.face(f, GALV, 0.6, (0, 0, 1))
                p.face(f[::-1], GALV, 0.6, (0, 0, -1))
            last = q
    for x in (-98,):
        p.rod((x, 0, -4), (x, 14, 46), 1.6, STEEL, 0.4, 4)


def palisade(p):
    """Three metres of steel spikes, along x."""
    for k in range(17):
        x = -150 + 300 * (k + 0.5) / 17
        q = [(x - 3.4, -2, 4), (x + 3.4, -2, 4), (x + 3.4, -2, 204), (x, -2, 222), (x - 3.4, -2, 204)]
        p.face(q, GALV, 0.35, (0, -1, 0))
        p.face(q[::-1], GALV, 0.35, (0, 1, 0))
    for z in (44, 168):
        p.box(-150, 150, 0, 3, z, z + 5, GALV, 0.35, bottom=True)
    p.box(-153, -147, -4, 6, 0, 214, STEEL, 0.35)
    p.bump(-150, 150, -4, 6, 0, 216)


def hut(p):
    """A guard's hut, one chair, one window, twelve hours."""
    c = (0.52, 0.47, 0.36)
    p.box(-75, 75, -72, 72, 0, 8, CONCRETE, 0.1)
    for x0, x1, y0, y1 in ((-70, 70, 64, 70), (-70, -64, -70, 64), (64, 70, -70, 64)):
        p.box(x0, x1, y0, y1, 8, 212, c, 0.1)
    p.box(-70, 18, -70, -64, 8, 96, c, 0.1)
    p.box(-70, 18, -70, -64, 172, 212, c, 0.1)
    p.box(-70, -62, -70, -64, 96, 172, c, 0.1)
    p.face([(-62, -66, 96), (18, -66, 96), (18, -66, 172), (-62, -66, 172)], (0.05, 0.07, 0.08), 0.95, (0, -1, 0))
    p.box(-86, 86, -92, 84, 212, 222, GREEN, 0.2, bottom=True)
    p.art("armed", (-104 + 38, -70.6, 20), (44, 0, 0), (0, 0, 66))
    p.bump(-70, 70, -70, 70, 0, 212)


def boom(p):
    p.box(-22, 22, -16, 16, 0, 104, YELLOW, 0.4)
    for k in range(9):
        p.box(22 + k * 40, 62 + k * 40, -4, 4, 90, 100, RED if k % 2 else WHITE, 0.4, bottom=True)
    p.bump(-22, 22, -16, 16, 0, 104)


# --- up on the buildings --------------------------------------------------------
def billboard(cell, wide=960.0):
    """On a frame, for a roof: its foot is the roof, its face -Y."""
    def make(p):
        high = wide / 2
        z = 150.0
        for k in range(5):
            x = -wide / 2 + 40 + (wide - 80) * k / 4
            p.rod((x, 8, 0), (x, 8, z + high), 7, STEEL, 0.3, 4)
            p.rod((x, 190, 0), (x, 12, z + high * 0.75), 5, STEEL, 0.3, 4)
        for q in (z + 20, z + high * 0.5, z + high - 20):
            p.rod((-wide / 2, 10, q), (wide / 2, 10, q), 4, STEEL, 0.3, 4)
        p.face([(wide / 2, 4, z), (-wide / 2, 4, z), (-wide / 2, 4, z + high), (wide / 2, 4, z + high)], (0.10, 0.10, 0.10), 0.1, (0, 1, 0))
        p.art(cell, (-wide / 2, 0, z), (wide, 0, 0), (0, 0, high))
        for k in range(4):
            x = -wide / 2 + wide * (k + 0.5) / 4
            p.rod((x, 0, z - 6), (x, -92, z - 26), 2.4, STEEL, 0.3, 4)
            p.box(x - 24, x + 24, -104, -86, z - 32, z - 24, DARK, 0.4)
    return make


def card(p):
    """One metre by one, lying down, its top to -Y. Every picture on a wall or on the ground is this card: the instance says which part of the sheet it shows."""
    p.poly(ART, [(-50, 50, 0), (50, 50, 0), (50, -50, 0), (-50, -50, 0)], [(0, 0, 1)] * 4, [(0, 1), (1, 1), (1, 0), (0, 0)], [(1, 1, 1, 1)] * 4)


def newsboard(p):
    """A headline tied to a lamp post. The words on it are the game's (RANDPosters)."""
    p.art("headline", (-22, 0, 0), (44, 0, 0), (0, 0, 66))
    p.face([(22, 1.2, 0), (-22, 1.2, 0), (-22, 1.2, 66), (22, 1.2, 66)], (0.30, 0.22, 0.13), 0.05, (0, 1, 0))



# --- between the towns ------------------------------------------------------------
def lathe(p, profile, colour, sides=20, gloss=0.1, at=(0.0, 0.0), inside=False):
    """A shape of revolution through (radius, height), bottom to top."""
    ring = [(math.cos(2 * math.pi * k / sides), math.sin(2 * math.pi * k / sides)) for k in range(sides + 1)]
    for (r0, z0), (r1, z1) in zip(profile, profile[1:]):
        for (a, b), (c, d) in zip(ring, ring[1:]):
            n = unit(((a + c) * (z1 - z0), (b + d) * (z1 - z0), 2 * (r0 - r1))) if (r0, z0) != (r1, z1) else (0, 0, 1)
            n = tuple(-q for q in n) if inside else n
            pts = [(at[0] + a * r0, at[1] + b * r0, z0), (at[0] + c * r0, at[1] + d * r0, z0), (at[0] + c * r1, at[1] + d * r1, z1), (at[0] + a * r1, at[1] + b * r1, z1)]
            if r1 < 0.01:
                pts = pts[:3]
            elif r0 < 0.01:
                pts = [pts[0], pts[2], pts[3]]
            p.face(pts, colour, gloss, n)


def station(p):
    """The way down to the fast train: a glass hood over stairs, and a gold mast that is seen from afar."""
    navy, gold, pane = (0.03, 0.10, 0.26), (0.62, 0.36, 0.05), (0.34, 0.46, 0.50)
    for x in (-170, 170):
        p.box(x - 6, x + 6, -120, 260, 0, 250, pane, 0.9)
    p.box(-176, 176, 250, 260, 0, 250, pane, 0.9)
    p.box(-200, 200, -130, 275, 250, 262, navy, 0.4, bottom=True)
    p.box(-200, 200, -130, -120, 262, 306, navy, 0.4)
    p.box(-200, 200, -131, -129, 258, 262, gold, 0.6)
    p.box(-164, 164, -60, 250, 0, 3, DARK, 0.1)
    for k in range(6):
        p.box(-164, 164, -60 + k * 50, -10 + k * 50, 3, 5 + 1.2 * k, tuple(0.16 - 0.02 * k for _ in range(3)), 0.1)
    for x in (-60, 0, 60):
        p.box(x - 9, x + 9, -80, -30, 0, 104, STEEL, 0.6)
    p.box(232, 262, -130, -100, 0, 620, navy, 0.4)
    p.box(228, 266, -134, -96, 560, 620, gold, 0.6, bottom=True)
    for x in (-170, 170):
        p.bump(x - 6, x + 6, -120, 260, 0, 250)
    p.bump(-170, 170, -30, 260, 0, 250)
    p.bump(232, 262, -130, -100, 0, 620)


def pylon(p):
    """Forty metres of lattice; the lines run along Y."""
    def leg(z):
        return 330 - 270 * min(1.0, z / 2600.0) if z < 2600 else 60 - 30 * (z - 2600) / 1500.0
    steps = [0, 700, 1300, 1800, 2200, 2600, 3100, 3600, 4100]
    for z0, z1 in zip(steps, steps[1:]):
        a, b = leg(z0), leg(z1)
        c0, c1 = [(a, a), (-a, a), (-a, -a), (a, -a)], [(b, b), (-b, b), (-b, -b), (b, -b)]
        for k in range(4):
            p.rod((*c0[k], z0), (*c1[k], z1), 9, GALV, 0.3, 4)
            p.rod((*c0[k], z0), (*c1[(k + 1) % 4], z1), 5, GALV, 0.3, 3)
            p.rod((*c0[(k + 1) % 4], z0), (*c1[k], z1), 5, GALV, 0.3, 3)
    for z, w in ((2750, 760), (3250, 620), (3750, 480)):
        for s in (1, -1):
            p.rod((0, 0, z + 90), (s * w, 0, z), 7, GALV, 0.3, 4)
            p.rod((0, 0, z - 20), (s * w, 0, z), 7, GALV, 0.3, 4)
            p.rod((s * w, 0, z), (s * w, 0, z - 130), 6, (0.16, 0.07, 0.03), 0.6, 5)
    p.bump(-330, 330, -330, 330, 0, 400)


def span(p):
    """The lines between two pylons, 200 m along Y from the middle of the one to the next, with the sag in them."""
    for z, w in ((2620, 760), (3120, 620), (3620, 480)):
        for s in (1, -1):
            pts = [(s * w, 2000.0 * k, z - 620 * (1 - (k / 5.0 - 1) ** 2)) for k in range(11)]
            for a, b in zip(pts, pts[1:]):
                p.rod(a, b, 3.2, DARK, 0.2, 3)


def tower(p):
    """A cooling tower, a hundred metres high, with the painted bands of the old power station."""
    prof = [(3600 * math.sqrt(0.36 + 0.64 * ((z - 7400) / 7400.0) ** 2), z) for z in range(600, 10001, 940)]
    for k, (a, b) in enumerate(zip(prof, prof[1:])):
        lathe(p, [a, b], (0.40, 0.37, 0.33) if k != 7 else (0.45, 0.16, 0.05), 36, 0.05)
    lathe(p, [prof[-1], (prof[-1][0] - 60, 10000), (prof[-1][0] - 90, 9000)], DARK, 36, 0.05)
    for k in range(24):
        t = 2 * math.pi * k / 24
        p.rod((3750 * math.cos(t), 3750 * math.sin(t), 0), (3560 * math.cos(t), 3560 * math.sin(t), 640), 40, CONCRETE, 0.05, 4)
    p.bump(-2700, 2700, -2700, 2700, 0, 3000)


def canopy(p):
    """A filling station's roof on four posts, with the pumps under it. 24 by 13 m."""
    p.box(-1200, 1200, -650, 650, 470, 560, WHITE, 0.4, bottom=True)
    for a, b in ((-652, -650), (650, 652)):
        p.box(-1202, 1202, a, b, 490, 540, (0.60, 0.05, 0.03), 0.5)
    for x in (-800, 800):
        for y in (-300, 300):
            p.box(x - 20, x + 20, y - 20, y + 20, 0, 470, WHITE, 0.3)
            p.bump(x - 20, x + 20, y - 20, y + 20, 0, 470)
    for x in (-400, 400):
        p.box(x - 300, x + 300, -60, 60, 0, 16, CONCRETE, 0.1)
        for dx in (-160, 160):
            p.box(x + dx - 42, x + dx + 42, -28, 28, 16, 190, (0.60, 0.05, 0.03), 0.5)
            p.box(x + dx - 34, x + dx + 34, -29.5, 29.5, 110, 165, DARK, 0.7)
            p.bump(x + dx - 42, x + dx + 42, -28, 28, 0, 190)


def windpump(p):
    """The farm's: a lattice mast, a wheel of blades and a tail."""
    for a, b in ((1, 1), (-1, 1), (-1, -1), (1, -1)):
        p.rod((a * 110, b * 110, 0), (a * 14, b * 14, 1000), 5, GALV, 0.3, 4)
    for z in (200, 420, 620, 800):
        r = 110 - 96 * z / 1000.0
        c = [(r, r, z), (-r, r, z), (-r, -r, z), (r, -r, z)]
        for k in range(4):
            p.rod(c[k], c[(k + 1) % 4], 3, GALV, 0.3, 3)
    for k in range(18):
        t, u = 2 * math.pi * k / 18, 2 * math.pi * (k + 0.62) / 18
        for s in (1, -1):
            p.face([(40 * math.cos(t), -40, 1010 + 40 * math.sin(t)), (40 * math.cos(u), -46, 1010 + 40 * math.sin(u)), (150 * math.cos(u), -50, 1010 + 150 * math.sin(u)), (150 * math.cos(t), -36, 1010 + 150 * math.sin(t))], GALV, 0.5, (0, -s, 0))
    p.rod((0, -40, 1010), (0, 190, 1010), 6, GALV, 0.3, 4)
    for s in (1, -1):
        p.face([(0, 120, 985), (0, 240, 950), (0, 240, 1080), (0, 120, 1035)], (0.42, 0.05, 0.03), 0.3, (s, 0, 0))
    lathe(p, [(260, 0), (260, 190), (250, 190), (250, 150), (0, 150)], GALV, 18, 0.3, (620, 0))
    p.bump(-110, 110, -110, 110, 0, 600)
    p.bump(400, 840, -220, 220, 0, 190)


def plane(p, body=(0.62, 0.61, 0.57), line=(0.42, 0.03, 0.02)):
    """A small one with a high wing, nose to +X."""
    hull = [(330, 12, 110), (300, 42, 110), (200, 56, 112), (60, 62, 120), (-60, 54, 126), (-260, 24, 138), (-420, 8, 146)]
    for (x0, r0, z0), (x1, r1, z1) in zip(hull, hull[1:]):
        for k in range(10):
            a, b = 2 * math.pi * k / 10, 2 * math.pi * (k + 1) / 10
            m = (a + b) / 2
            at = lambda x, r, z, t: (x, r * math.cos(t) * 0.86, z + r * math.sin(t))
            c = line if 3 < k < 6 or k in (0, 9) else body
            p.face([at(x0, r0, z0, a), at(x0, r0, z0, b), at(x1, r1, z1, b), at(x1, r1, z1, a)], DARK if x0 == 200 and 0 < k < 4 else c, 0.6, (0, math.cos(m), math.sin(m)))
    p.box(20, 170, -540, 540, 186, 200, body, 0.5, bottom=True)
    p.box(-440, -360, -170, 170, 146, 153, body, 0.5, bottom=True)
    p.box(-450, -360, -4, 4, 146, 270, line, 0.5)
    for y in (-300, 300):
        p.rod((90, y, 186), (80, 45 if y > 0 else -45, 92), 4, GALV, 0.4, 4)
    for x, y in ((240, 0), (40, 110), (40, -110)):
        p.rod((x, y * 0.4, 80), (x, y, 26), 5, GALV, 0.4, 4)
        p.rod((x, y - 8, 22), (x, y + 8, 22), 22, DARK, 0.1, 10, caps=True)
    p.box(332, 336, -95, 95, 105, 115, DARK, 0.4)
    p.bump(-420, 330, -56, 56, 60, 190)


def cow(p, coat=(0.20, 0.075, 0.03)):
    """Nguni, more or less: patches on a barrel. Head to +X."""
    pale = (0.55, 0.49, 0.38)
    p.box(-75, 65, -30, 30, 66, 128, coat, 0.15, bottom=True)
    p.box(-30, 25, -31, 31, 80, 120, pale, 0.15)
    p.box(60, 96, -15, 15, 98, 134, coat, 0.15, bottom=True)
    p.box(90, 134, -13, 13, 104, 132, pale, 0.15, bottom=True)
    for s in (1, -1):
        p.rod((100, s * 12, 132), (104, s * 42, 150), 3.5, pale, 0.4, 4, r2=1.0)
        for x in (-62, 50):
            p.box(x - 9, x + 9, s * 20 - 8, s * 20 + 8, 0, 68, coat, 0.1)
    p.rod((-75, 0, 120), (-84, 0, 62), 3, coat, 0.1, 4)
    p.bump(-75, 130, -30, 30, 0, 130)


def floodlight(p):
    """Over a stadium: a mast and a board of lamps, its face to -Y and down."""
    p.rod((0, 0, 0), (0, 0, 3300), 46, GALV, 0.3, 10, r2=26)
    p.box(-420, 420, -30, 0, 3100, 3640, STEEL, 0.3, bottom=True)
    for i in range(7):
        for j in range(5):
            x, z = -360 + i * 120, 3160 + j * 104
            p.box(x - 44, x + 44, -38, -30, z - 40, z + 40, (0.75, 0.74, 0.68), 0.9)
    p.bump(-46, 46, -46, 46, 0, 800)


def stand(p):
    """Thirty metres of stadium: steps going up to +Y under a white roof."""
    for k in range(12):
        p.box(-1500, 1500, k * 110, k * 110 + 110, 0, 120 + k * 62, CONCRETE if k % 4 else (0.10, 0.30, 0.16), 0.1)
        if k % 4:
            p.box(-1480, 1480, k * 110 + 55, k * 110 + 90, 120 + k * 62, 150 + k * 62, (0.10, 0.34, 0.18) if k % 2 else (0.62, 0.42, 0.06), 0.3)
    for x in (-1400, 0, 1400):
        p.rod((x, 1290, 800), (x, 1290, 1480), 26, WHITE, 0.3, 6)
        p.rod((x, 1290, 1480), (x, 120, 1330), 16, WHITE, 0.3, 5)
    p.box(-1500, 1500, 60, 1330, 1390, 1408, WHITE, 0.4, bottom=True)
    p.bump(-1500, 1500, 0, 1320, 0, 800)


def mosque(p):
    """White stone, one great dome with four half domes against it, and a minaret at every corner, as it stands beside the N1."""
    stone, lead, gold = (0.74, 0.71, 0.64), (0.30, 0.34, 0.39), (0.60, 0.38, 0.08)
    p.box(-1700, 1700, -1700, 1700, 0, 1100, stone, 0.2)
    p.box(-1250, 1250, -1250, 1250, 1100, 1750, stone, 0.2)
    for s in (1, -1):
        for k in range(7):
            x = -1380 + k * 460
            for z0, z1 in ((180, 560), (680, 960)):
                p.box(x - 95, x + 95, *sorted((s * 1700, s * 1704)), z0, z1, DARK, 0.8)
                p.box(*sorted((s * 1700, s * 1704)), x - 95, x + 95, z0, z1, DARK, 0.8)
    half = lambda r, z, n=7: [(r * math.cos(math.pi / 2 * k / n), z + r * 0.92 * math.sin(math.pi / 2 * k / n)) for k in range(n + 1)]
    lathe(p, [(1130, 1750), (1130, 2050)], stone, 28, 0.2)
    lathe(p, half(1150, 2050), lead, 28, 0.35)
    p.rod((0, 0, 3100), (0, 0, 3320), 12, gold, 0.8, 5)
    for x, y in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        lathe(p, half(640, 1750, 5), lead, 18, 0.35, (x * 820, y * 820))
    for x, y in ((1, 1), (1, -1), (-1, 1), (-1, -1)):
        lathe(p, half(330, 1100, 4), lead, 14, 0.35, (x * 1350, y * 1350))
        c = (x * 1900, y * 1900)
        lathe(p, [(170, 0), (170, 900), (125, 940), (125, 2500), (200, 2540), (200, 2640), (110, 2640), (110, 3500), (180, 3540), (180, 3630), (95, 3630), (95, 4300), (120, 4320), (0, 5150)], stone, 12, 0.2, c)
        lathe(p, [(122, 4322), (0, 5180)], lead, 12, 0.35, c)
        p.bump(c[0] - 170, c[0] + 170, c[1] - 170, c[1] + 170, 0, 1500)
    p.bump(-1700, 1700, -1700, 1700, 0, 1750)


def shack(wall, roof, door):
    """Corrugated iron, a door, a window and stones on the roof."""
    def make(p):
        p.box(-230, 230, -180, 180, 0, 228, wall, 0.25)
        for s in (1, -1):
            for k in range(8):
                x = -210 + k * 60
                p.box(x - 3, x + 3, *sorted((s * 180, s * 183)), 4, 226, tuple(q * 0.72 for q in wall), 0.25)
        p.face([(-255, -205, 226), (255, -205, 226), (255, 205, 262), (-255, 205, 262)], roof, 0.3, (0, -0.09, 1))
        p.face([(-255, -205, 222), (255, -205, 222), (255, 205, 258), (-255, 205, 258)], tuple(q * 0.5 for q in roof), 0.1, (0, 0.09, -1))
        p.box(-230, 230, 150, 180, 226, 256, wall, 0.25)
        p.box(-130, -45, -184, -180, 0, 198, door, 0.3)
        p.box(40, 130, -184, -180, 100, 170, DARK, 0.7)
        for _ in range(5):
            x, y = p.rng.uniform(-210, 210), p.rng.uniform(-160, 160)
            p.box(x - 14, x + 14, y - 11, y + 11, 240 + y * 0.088, 258 + y * 0.088, CONCRETE, 0.1)
        if p.rng.random() < 0.6:
            p.rod((150, 90, 250), (150, 90, 330), 3, GALV, 0.4, 4)
            lathe(p, [(8, 300), (44, 322)], GALV, 10, 0.4, (150, 70))
        p.bump(-230, 230, -180, 180, 0, 250)
    return make


def reservoir(p):
    """A water tower like a toadstool."""
    lathe(p, [(260, 0), (190, 900), (200, 2200), (900, 2900), (960, 3300), (880, 3420), (0, 3560)], CONCRETE, 26, 0.1)
    lathe(p, [(962, 3050), (966, 3180)], (0.03, 0.12, 0.30), 26, 0.3)
    p.bump(-220, 220, -220, 220, 0, 2200)


def rocks(p):
    """A koppie's worth of boulders, lying in a heap ten metres across."""
    for k in range(16):
        r = p.rng.uniform(90, 260)
        d, t = p.rng.uniform(0, 420), p.rng.uniform(0, 2 * math.pi)
        c, tone = (d * math.cos(t), d * math.sin(t)), p.rng.uniform(0.75, 1.15)
        z = r * 0.25 + max(0.0, 260 - d * 0.7)
        prof = [(r * math.cos(a) * p.rng.uniform(0.85, 1.1), z + r * 0.8 * math.sin(a)) for a in (-0.9, -0.3, 0.25, 0.8, 1.2)] + [(0, z + r * 0.82)]
        lathe(p, prof, tuple(q * tone for q in (0.30, 0.20, 0.13)), 7, 0.05, c)
    p.bump(-380, 380, -380, 380, 0, 380)


PARTS = {
    # name: how, which are pushed over by a car, how far they are drawn
    "Robot": (robot, "loose", 26000), "StreetName": (names, "loose", 9000), "Stop": (sign("stop", 240, 64), "loose", 9000), "Sixty": (sign("sixty", 250, 56), "loose", 9000),
    "NoStopping": (sign("nostop", 236, 46), "loose", 8000), "RankSign": (sign("ranksign", 260, 62), "loose", 9000), "Works": (sign("roadworks", 170, 74), "loose", 8000),
    "Bin": (bin_, "loose", 7000), "Wheelie": (wheelie, "loose", 7000), "WheelieBlack": (lambda p: wheelie(p, (0.035, 0.035, 0.038)), "loose", 7000), "Bollard": (bollard, "stay", 6000), "Bench": (bench, "loose", 7000),
    "Substation": (substation, "stay", 9000), "Postbox": (postbox, "loose", 7000), "Cone": (cone, "loose", 6000), "Barrier": (barrier, "loose", 7000), "Digging": (digging, "soft", 8000), "Skip": (skip, "stay", 10000),
    "StallFruit": (stall_fruit, "loose", 11000), "StallSweets": (stall_sweets, "loose", 11000), "StallPhones": (stall_phones, "loose", 11000), "StallHair": (stall_hair, "loose", 13000), "StallMielies": (stall_mielies, "loose", 9000),
    "Trolley": (trolley, "loose", 9000), "Shelter1": (lambda p: shelter(p, "ad1"), "stay", 13000), "Shelter2": (lambda p: shelter(p, "ad4"), "stay", 13000), "Shelter3": (lambda p: shelter(p, "ad2"), "stay", 13000),
    "Pole": (pole, "stay", 22000), "PoleBox": (lambda p: pole(p, True), "stay", 22000), "Wires": (wires, "air", 16000), "Razor": (razor, "air", 5200), "Palisade": (palisade, "stay", 12000), "Hut": (hut, "stay", 12000), "Boom": (boom, "loose", 9000),
    "Billboard1": (billboard("big1"), "air", 60000), "Billboard2": (billboard("big2"), "air", 60000), "Billboard3": (billboard("big3"), "air", 60000), "Billboard4": (billboard("big4"), "air", 60000),
    "Newsboard": (newsboard, "air", 5000),
    "RobotOne": (robot_one, "loose", 26000), "TownName": (town_name, "loose", 9000), "LampTall": (lamp_tall, "stay", 24000), "LampTwo": (lambda p: lamp_tall(p, 2), "stay", 34000),
    "Rail": (rail, "stay", 16000), "Median": (median, "stay", 24000), "Gantry": (gantry, "stay", 60000),
    "Viaduct": (viaduct, "stay", 110000), "Pier": (pier, "stay", 110000),
    "Station": (station, "stay", 30000), "Pylon": (pylon, "stay", 190000), "Span": (span, "air", 90000), "Tower": (tower, "stay", 0), "Canopy": (canopy, "stay", 60000), "Windpump": (windpump, "stay", 45000),
    "Plane": (plane, "stay", 40000), "PlaneBlue": (lambda p: plane(p, line=(0.02, 0.08, 0.30)), "stay", 40000), "Cow": (cow, "loose", 22000), "CowDark": (lambda p: cow(p, (0.03, 0.025, 0.022)), "loose", 22000), "Flood": (floodlight, "stay", 200000), "Stand": (stand, "stay", 120000),
    "Mosque": (mosque, "stay", 0), "Shack1": (shack((0.44, 0.46, 0.46), (0.34, 0.14, 0.06), (0.05, 0.16, 0.24)), "stay", 32000), "Shack2": (shack((0.14, 0.36, 0.42), (0.46, 0.46, 0.45), (0.30, 0.06, 0.03)), "stay", 32000),
    "Shack3": (shack((0.50, 0.26, 0.11), (0.44, 0.44, 0.43), (0.06, 0.18, 0.08)), "stay", 32000), "Shack4": (shack((0.56, 0.52, 0.42), (0.32, 0.13, 0.06), (0.34, 0.22, 0.03)), "stay", 32000), "Reservoir": (reservoir, "stay", 0), "Rocks": (rocks, "stay", 60000),
    "Card": (card, "flat", 6000),
}
# The pictures and how big they are, in centimetres: width, and height if it is not the picture's own shape.
PICTURES = {
    "mural1": (1000,), "mural2": (1000,), "mural3": (1000,), "mural4": (1000,), "tag1": (300,), "tag2": (300,), "tag3": (300,), "tag4": (300,), "paste": (190,), "healer1": (40,), "healer2": (40,), "party1": (58,), "party2": (58,),
    "gig": (44,), "missing": (44,), "camera": (44,), "armed": (34,), "forsale": (74,), "tyres": (260,), "prices": (62,), "kota": (150,), "shoeboard": (120,), "airtime": (110,),
    "zebra": (760, 330), "stopline": (560, 46), "ahead": (120, 330), "left": (130, 330), "right": (130, 330), "taxi": (300, 420), "bay": (180, 92), "manhole": (74,), "drain": (62,), "oil": (190,), "hole": (130,), "patch": (330,),
    "cracks": (420,), "litter1": (190,), "litter2": (210,), "leaves": (260,), "chalk": (110,),
}


def picture(cell):
    """Width and height in metres, and the part of the sheet: what an instance of the card needs."""
    x, y, w, h = CELLS[cell]
    size = PICTURES[cell]
    wide, high = size[0], size[1] if len(size) > 1 else size[0] * h / w
    e = 2
    return wide / 100.0, high / 100.0, ((x + e) / SHEET, (y + e) / SHEET, (x + w - e) / SHEET, (y + h - e) / SHEET)


def build(name):
    p = Prop(sum(ord(c) for c in name))
    PARTS[name][0](p)
    return p


if __name__ == "__main__":
    for name in PARTS:
        p = build(name)
        print(name, p.triangles(), {SLOTS[k]: len(v[4]) for k, v in p.parts.items()}, len(p.solid))
