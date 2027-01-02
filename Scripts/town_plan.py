# Sandton and Centurion as something to build: from the table of real streets (Source/RAND/
# RANDRoadsData.inl) to tar, kerbs, pavements and ground, what stands on every block and what stands
# along every street. Runs outside the editor (needs shapely); make_towns.py puts the result on the map.
#
#   py Scripts/town_plan.py            writes Saved/Towns/<town>.json and a picture of each
#
# Centimetres in the world of the game: x east, y south. Streets: (c) OpenStreetMap contributors, ODbL.
# Only the streets are real; every building is made up.
import json
import math
import os
import random
import re
import sys

import shapely
from shapely.geometry import LineString, MultiPolygon, Point, Polygon, box
from shapely.ops import unary_union
from shapely.prepared import prep

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "Saved", "Towns")
KERB = 14.0
TILE = 15000.0
# As in RANDRoads.cpp, which reads the same table: half the tar, and how far from the middle people drive.
HALF = {0: 540.0, 1: 470.0, 2: 620.0, 3: 980.0, 4: 1450.0}
LANE = {0: 0.0, 1: 225.0, 2: 290.0, 3: 470.0, 4: 700.0}
DRIVE, SMALL, STREET, AVENUE, HIGHWAY = range(5)
MIDDLE = {"Sandton": (30000.0, -272000.0), "Centurion": (120000.0, -612000.0)}
REACH = {"Sandton": (83000.0, 74000.0), "Centurion": (88000.0, 97000.0)}


NAMES = []              # every street name, in the order of the table


def boards(path):
    """The name boards of the towns: two columns of 32, white on green, as M_TownNames looks them up."""
    from PIL import Image, ImageDraw, ImageFont
    im = Image.new("RGB", (1024, 1024), (16, 74, 40))
    d = ImageDraw.Draw(im)
    assert len(NAMES) <= 64
    for i, name in enumerate(NAMES):
        x, y = 512 * (i // 32), 32 * (i % 32)
        size = 29
        while True:
            f = ImageFont.truetype("C:/Windows/Fonts/ARIALNB.TTF", size)
            a, b, c, e = d.textbbox((0, 0), name.upper(), font=f)
            if c - a < 488:
                break
            size -= 1
        d.text((x + 256 - (a + c) / 2, y + 16 - (b + e) / 2), name.upper(), fill=(238, 238, 232), font=f)
        d.rectangle([x + 3, y + 1, x + 508, y + 30], outline=(238, 238, 232), width=1)
    im.save(path)


class Road:
    def __init__(self, a, b, line, kind, oneway, name):
        self.a, self.b, self.line, self.kind, self.oneway, self.name = a, b, line, kind, oneway, name
        self.half, self.lane, self.shape = HALF[kind], LANE[kind], LineString(line)
        self.long = self.shape.length

    def at(self, u):
        """A point so far along, and the way the road runs there."""
        u = min(max(u, 0.0), self.long)
        for (x0, y0), (x1, y1) in zip(self.line, self.line[1:]):
            m = math.hypot(x1 - x0, y1 - y0)
            if u <= m or (x1, y1) == self.line[-1]:
                k = u / m if m else 0.0
                return (x0 + (x1 - x0) * k, y0 + (y1 - y0) * k), ((x1 - x0) / (m or 1.0), (y1 - y0) / (m or 1.0))
            u -= m

    def out(self, node):
        """The way it leaves that end."""
        p, q = (self.line[0], self.line[1]) if node == self.a else (self.line[-1], self.line[-2])
        m = math.dist(p, q)
        return (q[0] - p[0]) / m, (q[1] - p[1]) / m


def read():
    """The table the game reads, so that the two can never disagree."""
    path = os.path.join(ROOT, "Source", "RAND", "RANDRoadsData.inl")
    t = open(path if os.path.exists(path) else os.path.join(ROOT, "Saved", "wip", "roads", "RANDRoadsData.inl"), encoding="utf-8").read()

    def part(name):
        return t.split(name + "[] = {", 1)[1].split("\n};", 1)[0]
    pairs = lambda s: [(float(x), float(y)) for x, y in re.findall(r"\{ (-?[\d.]+)f, (-?[\d.]+)f \}", s)]
    names = re.findall(r'TEXT\("(.*?)"\)', part("RoadNames"))
    NAMES[:] = names
    towns = {}
    for town, (mx, my) in MIDDLE.items():
        nodes = [(x + mx, y + my) for x, y in pairs(part(town + "Points"))]
        bends = [(x + mx, y + my) for x, y in pairs(part(town + "Bends"))]
        roads = []
        for a, b, first, num, kind, one, name in re.findall(r"\{ (\d+), (\d+), (\d+), (\d+), (\d+), (true|false), (\d+) \}", part(town + "Roads")):
            a, b, first, num = int(a), int(b), int(first), int(num)
            line = bends[first:first + num]
            line[0], line[-1] = nodes[a], nodes[b]
            roads.append(Road(a, b, line, int(kind), one == "true", names[int(name)]))
        towns[town] = (nodes, roads)
    bends, high = pairs(part("HighwayBends")), []
    for name, kind, first, num in re.findall(r'\{ TEXT\("(.*?)"\), (\d+), (\d+), (\d+) \}', part("HighwayRoads")):
        high.append(Road(-1, -2, bends[int(first):int(first) + int(num)], int(kind), False, name))
    return towns, high


def polygons(g):
    if g.is_empty:
        return []
    return [p for p in (g.geoms if hasattr(g, "geoms") else [g]) if isinstance(p, Polygon) and p.area > 1.0]


class Ground:
    """Tar with round corners, and what is left between it: the blocks."""

    def __init__(self, town, nodes, roads, high):
        self.town, self.nodes, self.roads = town, nodes, roads
        (mx, my), (rx, ry) = MIDDLE[town], REACH[town]
        self.box = box(mx - rx, my - ry, mx + rx, my + ry)
        self.meet = {}
        for r in roads:
            self.meet.setdefault(r.a, []).append(r)
            if r.b != r.a:
                self.meet.setdefault(r.b, []).append(r)
        self.high = [h for h in high if h.shape.intersects(self.box)]
        tar = unary_union([r.shape.buffer(r.half, quad_segs=8) for r in roads] + [h.shape.buffer(h.half, quad_segs=8, cap_style="flat") for h in self.high])
        x0, y0, x1, y1 = self.box.bounds
        self.joined = {n for n in self.meet if any(min(math.dist(h.line[0], nodes[n]), math.dist(h.line[-1], nodes[n])) < 100.0 for h in self.high)}
        self.leaves = set()
        more = []
        for n, some in self.meet.items():
            if len(some) > 1 or n in self.joined:
                continue
            (x, y), r, o = nodes[n], some[0], some[0].out(n)
            edge = min(x - x0, x1 - x, y - y0, y1 - y)
            if edge < 10500.0:          # it leaves the map: behind what closes it the tar goes on as far as there is ground
                self.leaves.add(n)
                more.append(LineString([(x, y), (x - o[0] * 4200.0, y - o[1] * 4200.0)]).buffer(r.half, cap_style="flat"))
            else:                       # a dead end has room to turn round in
                more.append(Point(x, y).buffer(max(900.0, r.half * 1.4)))
        tar = unary_union([tar] + more).buffer(600.0, quad_segs=6).buffer(-600.0, quad_segs=6)            # a kerb goes round a corner, it does not make one
        keep = [Polygon(p.exterior, [h for h in p.interiors if Polygon(h).area > 1.5e6]) for p in polygons(tar)]
        self.tar = unary_union(keep).intersection(self.box).simplify(3.0)
        land = self.box.difference(self.tar)
        self.blocks = sorted(polygons(land), key=lambda p: -p.area)
        self.deg = {n: len(v) for n, v in self.meet.items()}


PAVE = 380.0            # kerb to the back of the pavement
ZONES = ("core", "office", "home")


def zone(town, x, y):
    """How a piece of town is built up. Metres from the middle of each: Sandton is densest between Rivonia Road and Alice Lane, Centurion along West Avenue."""
    mx, my = MIDDLE[town]
    u, v = (x - mx) / 100.0, (y - my) / 100.0
    if town == "Sandton":
        d = math.hypot(u + 60, v + 10)
        return "core" if d < 400 else "office" if d < 640 else "home"
    if math.hypot(u - 60, v + 120) < 560 or math.hypot(u - 330, v + 330) < 330:
        return "office"
    return "home"


def zone_shapes(town):
    mx, my = MIDDLE[town]
    at = lambda u, v, r: Point(mx + u * 100, my + v * 100).buffer(r * 100, quad_segs=16)
    if town == "Sandton":
        core, office = at(-60, -10, 400), at(-60, -10, 640)
        return {"core": core, "office": office.difference(core)}
    return {"core": Polygon(), "office": at(60, -120, 560).union(at(330, -330, 330))}


def sizes():
    """Width, depth and height of every building there is, from make_city_assets.py."""
    src = open(os.path.join(ROOT, "Scripts", "make_city_assets.py"), encoding="utf-8").read()
    body = src[src.index("BUILDINGS = {") + len("BUILDINGS = "):]
    body = "\n".join(l for l in body[:body.index("\n}\n") + 2].splitlines() if not l.strip().startswith("#"))
    table = eval(body, {"CORNER": 1, "FRONT": 2})
    return {n[3:]: (v[1], v[2], 460 + 340 * v[3]) for n, v in table.items()}


SIZE = sizes()
# Walk-in shops: kind, name (all made up), where in town they ought to be, metres from its middle.
SHOPS = {
    "Sandton": [("Dealer", "Maude Street Exotics", 60, -250), ("Clothes", "Fifth & Alice", -330, -60), ("Food", "The Corner Kitchen", 210, 60), ("Medic", "West Street Pharmacy", 330, -120)],
    "Centurion": [("Food", "Heuwel Grill", -330, 60), ("Medic", "Lakeside Pharmacy", 140, 60), ("Guns", "Lenchen Arms", 60, 330), ("Workshop", "South Street Tyre & Exhaust", -120, 420), ("Dealer", "Hendrik Motors", -380, -260)],
}
TOWERS = {"Sandton": [("Curtain46", 95, -290), ("Curtain32", 215, 95), ("Curtain32", -330, -190)], "Centurion": [("Curtain22", 350, -160)]}
# And what he can buy to live in: name, price, rent an hour, what kind of building, where.
HOMES = {
    "Sandton": [("Penthouse, Maude Street", 1450000.0, 14500.0, ("Curtain32", "Curtain46", "Curtain22"), 60, -230)],
    "Centurion": [("Lakeside apartment", 420000.0, 4600.0, ("Slab5", "Slab9", "Fin6"), 60, -60)],
}
PALETTE = {
    ("Sandton", "core"): [("Curtain14", 3), ("Curtain22", 3), ("Curtain32", 2), ("Fin12", 4), ("Slab9", 4), ("Fin6", 3), ("Slab5", 2), ("Glass16", 1), ("Row19", 1)],
    ("Sandton", "office"): [("Slab5", 4), ("Fin6", 4), ("Slab3", 4), ("Slab9", 2), ("Fin12", 2), ("Curtain14", 1), ("Lot", 2)],
    ("Centurion", "office"): [("Slab3", 4), ("Slab5", 4), ("Fin6", 4), ("Row5", 1), ("Slab9", 2), ("Fin12", 1), ("Ribbon6", 2), ("Lot", 3), ("Curtain14", 1)],
}
COATS = {"Curtain": ("Slate", "Slate", "Blue"), "Fin": ("White", "White", "Pale", "Cream"), "Slab": ("White", "Pale", "White", "Raw"), "Mall": ("Cream", "Pale"), "Flats": ("Red", "Cream", "Yellow", "White"),
         "Glass": ("Slate",), "Row": ("Red", "Pale", "Brown"), "Ribbon": ("Raw", "Pale"), "Home": ("White", "Cream", "Ochre", "Yellow", "White", "Brown")}


def turned(cx, cy, yaw, w, d):
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return Polygon([(cx + u * c - v * s, cy + u * s + v * c) for u, v in ((-w / 2, -d / 2), (w / 2, -d / 2), (w / 2, d / 2), (-w / 2, d / 2))])


class Taken:
    """What stands where, in squares, so that asking is cheap."""

    def __init__(self, cell=6000.0):
        self.cell, self.squares = cell, {}

    def keys(self, g):
        x0, y0, x1, y1 = g.bounds
        for i in range(math.floor(x0 / self.cell), math.floor(x1 / self.cell) + 1):
            for j in range(math.floor(y0 / self.cell), math.floor(y1 / self.cell) + 1):
                yield i, j

    def add(self, g):
        for k in self.keys(g):
            self.squares.setdefault(k, []).append(g)

    def hits(self, g):
        return any(o.intersects(g) for k in self.keys(g) for o in self.squares.get(k, ()))


class Plan(Ground):
    """What stands there."""

    def __init__(self, *args):
        super().__init__(*args)
        self.rng = random.Random(self.town)
        self.buildings = []     # mesh, coat, x, y, z, yaw, stretch, zone
        self.walls = []         # coat, x, y, sx, sy, height, yaw
        self.lots = []          # x, y, yaw, w, d
        self.trees = []         # kind, x, y, z, scale
        self.lamps = []         # x, y, yaw, lit
        self.names = []         # road name, x, y, yaw
        self.robots = []        # x, y, yaw, offset, first pair or second
        self.stops = []         # x, y, yaw
        self.ends = []          # x, y, way out x, y, half, kind
        self.marks = []         # colour, quad
        self.water = None
        self.shops = []         # kind, name, x, y, yaw
        self.homes = []         # what is for sale: name, price, rent, x, y, yaw, how far out he lands
        self.taken = Taken()
        self.wet = prep(self.tar)

    # --- roads ---
    def back(self, road, node):
        """From the middle of a junction to the stop line of that road. The same sum as FRANDRoads::Back."""
        w1 = road.out(node)
        best = 0.0
        for o in self.meet[node]:
            if o is road:
                continue
            w2 = o.out(node)
            along, over = w1[0] * w2[0] + w1[1] * w2[1], abs(w1[0] * w2[1] - w1[1] * w2[0])
            if over > 0.3 and along > -0.9:         # what goes straight on is not in the way
                best = max(best, (o.half + road.half * along) / over)
        return min(max(best, 300.0) + 120.0, 2600.0, 0.42 * road.long)

    def frame(self, road, u, off):
        """A point beside a road; the way there is taken over a car's length, as traffic does."""
        (x, y), way = road.at(u)
        (ax, ay), _ = road.at(u - 190.0)
        (bx, by), _ = road.at(u + 190.0)
        m = math.hypot(bx - ax, by - ay)
        if m > 1.0:
            way = ((bx - ax) / m, (by - ay) / m)
        return (x - way[1] * off, y + way[0] * off), way        # to the right of the way it runs

    def beside(self, road, node, far, off):
        """So far from a junction down one of its roads, and so far to the left of whoever comes from there."""
        if road.a == node:
            return self.frame(road, far, off)[0]                    # he drives against the line: his left is to the right of it
        return self.frame(road, road.long - far, -off)[0]

    def ribbon(self, colour, road, off0, off1, u0, u1):
        """Paint between two distances from the middle, along a stretch, round its bends."""
        cuts = [u0]
        u = 0.0
        for a, b in zip(road.line, road.line[1:]):
            u += math.dist(a, b)
            if u0 + 60 < u < u1 - 60:
                cuts += [u - 45, u + 45] if u - 45 > cuts[-1] + 20 else [u + 45]
        cuts.append(u1)
        last = None
        for u in cuts:
            now = (self.frame(road, u, off0)[0], self.frame(road, u, off1)[0])
            if last:
                self.marks.append((colour, (last[0], last[1], now[1], now[0])))
            last = now

    def paint(self):
        """Lines as they are here: white in the middle, yellow along the edge, a stop line and a zebra where there are robots."""
        for r in self.roads + self.high:
            town_road = r in self.roads
            a, b = (self.back(r, r.a), self.back(r, r.b)) if town_road else (0.0, 0.0)
            # The kerb of the street across lies 120 short of where back() is; then the zebra, then the line. Cars wait just behind it (BehindTheLine in RANDTraffic.cpp).
            meets = lambda n: town_road and len(self.meet[n]) > 2
            u0, u1 = a + (360.0 if meets(r.a) else 60.0), r.long - b - (360.0 if meets(r.b) else 60.0)
            if u1 - u0 < 700.0:
                continue
            dash = lambda off, on=300.0, gap=600.0: [self.ribbon("white", r, off - 6, off + 6, u, min(u + on, u1)) for u in [u0 + 200 + k * (on + gap) for k in range(int(max(0, (u1 - u0 - 300)) // (on + gap)) + 1)] if u + 120 < u1]
            if r.kind == HIGHWAY:
                for s in (-1, 1):
                    dash(s * 470.0, 450, 900)
                    dash(s * 840.0, 450, 900)
                    self.ribbon("white", r, s * 100.0, s * 114.0, u0, u1)
                    self.ribbon("yellow", r, s * 1210.0, s * 1224.0, u0, u1)
                continue
            if r.kind == AVENUE:
                for s in (-1, 1):
                    dash(s * 420.0)
                    self.ribbon("white", r, s * 26.0, s * 38.0, u0, u1)
                    self.ribbon("yellow", r, s * 780.0, s * 791.0, u0, u1)
            else:
                dash(0.0)
            if r.kind == STREET:
                for s in (-1, 1):
                    self.ribbon("yellow", r, s * (r.half - 60.0), s * (r.half - 49.0), u0, u1)
            for node, u, sign in ((r.a, a, -1), (r.b, r.long - b, 1)):          # sign: which way whoever stops here is going
                if not town_road or len(self.meet[node]) < 3:
                    continue
                if r.oneway and sign < 0:
                    pass
                else:
                    lo, hi = (30.0, r.half - 70.0) if not r.oneway else (-r.half + 70.0, r.half - 70.0)
                    lo, hi = (-hi, -lo) if sign > 0 and not r.oneway else (lo, hi)      # keep left: his left is on the other side of the line
                    self.ribbon("white", r, lo, hi, *((u - 340.0, u - 300.0) if sign > 0 else (u + 300.0, u + 340.0)))
                if self.lit(node):
                    n = int((2 * r.half - 160.0) // 100.0)
                    for k in range(n):
                        off = -n * 50.0 + k * 100.0
                        v0, v1 = (u - 200.0, u + 80.0) if sign > 0 else (u - 80.0, u + 200.0)
                        if min(v0, r.long - v1) > 20:
                            self.ribbon("white", r, off + 22, off + 78, v0, v1)

    def lit(self, node):
        """Robots where two streets worth the name meet. As in FRANDRoads."""
        some = self.meet[node]
        more = 1 if node in self.joined else 0
        return len(some) + more > 2 and sum(r.kind >= STREET for r in some) + more > 1

    def clear(self, x, y, room=0.0):
        """Not on the tar."""
        return not self.wet.intersects(Point(x, y).buffer(room) if room else Point(x, y))

    def corners(self):
        """Robots, stop signs and names at every junction, and what closes the streets that leave the map."""
        for node, some in self.meet.items():
            x, y = self.nodes[node]
            widest = max(some, key=lambda r: r.half)
            w = widest.out(node)
            turn = (math.degrees(math.atan2(w[1], w[0])) + 360.0) % 90.0
            offset = ((x + y) / 31200.0) % 1.0
            # Which street has green together: the widest way in and what lies straight across (FRANDRoads::IsFirstPair).
            cos_ = lambda r: w[0] * r.out(node)[0] + w[1] * r.out(node)[1]
            across = min((r for r in some if r is not widest), key=cos_, default=None)
            pair = (widest, across) if across is not None and cos_(across) < -0.75 else (widest,)
            lit = self.lit(node)
            if len(some) == 1:
                if node in self.leaves:
                    r = some[0]
                    o = r.out(node)
                    self.ends.append((x, y, -o[0], -o[1], r.half, r.kind))
                continue
            for r in some:
                o = r.out(node)
                if r.oneway and r.a == node:
                    continue                            # nobody comes from there
                u = self.back(r, node)
                go = (-o[0], -o[1])                     # the way he drives who comes down it
                left = (go[1], -go[0])
                yaw = math.degrees(math.atan2(go[1], go[0]))
                first = any(r is q for q in pair)
                near = self.beside(r, node, u + 40.0, r.half + 85.0)
                ahead = max(self.back(q, node) for q in some if q is not r)
                if lit:
                    for px, py in (near, (x - o[0] * (ahead - 60) + left[0] * (r.half + 85), y - o[1] * (ahead - 60) + left[1] * (r.half + 85))):
                        for k in range(16):             # off the tar, if it is not already
                            if self.clear(px, py, 30.0):
                                self.robots.append((px, py, yaw, offset, 1.0 if first else 0.0))
                                break
                            px, py = px + left[0] * 90, py + left[1] * 90
                elif len(some) > 2 and r.kind <= min(q.kind for q in some) and self.clear(*near, 25.0):
                    self.stops.append((*near, yaw + 90.0))
            told = set()
            for r in sorted(some, key=lambda r: -r.half):
                if r.name in told or r.name.startswith("Unnamed") or len(told) == 2 or len({q.name for q in some}) < 2:
                    continue
                o = r.out(node)
                for side in (1, -1):
                    px, py = self.beside(r, node, self.back(r, node) + 150.0, side * (r.half + 60.0))
                    if self.clear(px, py, 25.0):
                        told.add(r.name)
                        self.names.append((r.name, px, py, math.degrees(math.atan2(o[1], o[0]))))
                        break

    def runs(self, road):
        """The kerbs of a street as straight stretches: start, way along, way out to the road, turn, length. The street is on the way out."""
        a, b = self.back(road, road.a) + 250.0, road.long - self.back(road, road.b) - 250.0
        out = []
        for side in (1, -1):
            u = a
            while u < b - 900.0:
                v, step = u, 600.0
                p0 = self.frame(road, u, side * road.half)[0]
                while v + step <= b:
                    p1 = self.frame(road, v + step, side * road.half)[0]
                    m = math.dist(p0, p1)
                    w = ((p1[0] - p0[0]) / m, (p1[1] - p0[1]) / m)
                    if any(abs((q[0] - p0[0]) * w[1] - (q[1] - p0[1]) * w[0]) > 22.0 for q in (self.frame(road, u + (v + step - u) * k / 6.0, side * road.half)[0] for k in range(1, 6))):
                        break
                    v += step
                if v - u < 900.0:
                    u += step
                    continue
                p1 = self.frame(road, v, side * road.half)[0]
                if side < 0:
                    p0, p1 = p1, p0         # so that the road is always on the left hand of the way along: out = (along.y, -along.x)
                m = math.dist(p0, p1)
                w = ((p1[0] - p0[0]) / m, (p1[1] - p0[1]) / m)
                o = (w[1], -w[0])
                out.append((p0, w, o, math.degrees(math.atan2(w[1], w[0])), m))
                u = v
        return out

    def dress(self, street):
        """Lamps and trees along every street, and the furniture between them."""
        import street_plan
        for r in self.roads:
            mid = r.at(r.long / 2)[0]
            z = zone(self.town, *mid)
            every = {SMALL: 4200.0, STREET: 3400.0, AVENUE: 3400.0}[r.kind]
            posts, k = [], 0
            u = self.back(r, r.a) + 500.0
            while u < r.long - self.back(r, r.b) - 300.0:
                for side in ((1, -1) if r.kind == AVENUE else ((1,) if k % 2 else (-1,)) if r.kind == STREET else (1,)):
                    (x, y), way = self.frame(r, u, side * (r.half + 62.0))
                    if self.clear(x, y, 30.0):
                        self.lamps.append((x, y, math.degrees(math.atan2(way[1], way[0])) + (0.0 if side > 0 else 180.0), (k + (side > 0)) % 2 == 0))
                        posts.append((x, y))
                k += 1
                u += every
            trunks = []
            kind, gap = {"core": (("Plane", "Palm"), 1700.0), "office": (("Plane", "Jacaranda", "WildFig"), 1500.0), "home": (("Jacaranda", "Jacaranda", "Plane"), 1300.0)}[z]
            for side in (1, -1):
                u = self.back(r, r.a) + 900.0
                while u < r.long - self.back(r, r.b) - 700.0:
                    (x, y), _ = self.frame(r, u, side * (r.half + self.rng.uniform(150.0, 200.0)))
                    if self.rng.random() < 0.72 and self.clear(x, y, 60.0) and all(math.dist(q, (x, y)) > 330.0 for q in posts):
                        self.trees.append((self.rng.choice(kind), x, y, KERB, self.rng.uniform(0.5, 0.72)))
                        trunks.append((x, y))
                    u += gap * self.rng.uniform(0.8, 1.4)
            keep = [(x, y, 260.0) for x, y in self.gates if math.dist((x, y), mid) < r.long]
            street_plan.pavement(street, self.runs(r), "Parktown" if z == "home" else self.town, posts, trunks, 0.9 if z == "core" else 0.55, keep)
        for kind, some in street.things.items():        # nothing out on the tar, such as where two streets run close together
            some[:] = [t for t in some if min(r.shape.distance(Point(t[0], t[1])) - r.half for r in self.roads) > -5.0]
        for x, y, yaw, offset, first in self.robots:
            street.put("RobotOne", x, y, yaw, KERB, 1.0, (offset, first))
        for x, y, yaw in self.stops:
            street.put("Stop", x, y, yaw)
        for x, y, yaw, k in self.rails:
            street.put("Viaduct", x, y, yaw, KERB, (k, 1.0, 1.0))
        for x, y, yaw in self.piers:
            street.put("Pier", x, y, yaw)
        for name, x, y, yaw in self.names:
            street.put("TownName", x, y, yaw, KERB, 1.0, (float(NAMES.index(name)),))
        x0, y0, x1, y1 = self.box.bounds
        for ax, ay, bx, by, yaw in ((x0, y0, x1, y0, 0.0), (x0, y1, x1, y1, 0.0), (x0, y0, x0, y1, 90.0), (x1, y0, x1, y1, 90.0)):
            n = int(math.dist((ax, ay), (bx, by)) // 300.0)
            for k in range(n):
                x, y = ax + (bx - ax) * (k + 0.5) / n, ay + (by - ay) * (k + 0.5) / n
                if all(h.shape.distance(Point(x, y)) > h.half + 330.0 for h in self.high) and self.clear(x, y, 100.0):
                    street.put("Palisade", x, y, yaw)
        for x, y, ox, oy, half, kind in self.ends:
            yaw = math.degrees(math.atan2(oy, ox)) + 90.0       # its front looks back into town
            c, s = -oy, ox                                      # along the closing line
            px, py = x + ox * 420.0, y + oy * 420.0
            if kind == SMALL:                                   # an enclosed suburb: a boom, a hut, and a man with a clipboard
                for k in (-1, 1):
                    street.put("Boom", px - c * k * (half + 20), py - s * k * (half + 20), yaw + (0 if k > 0 else 180), 1.0)
                street.put("Hut", px + c * (half + 190) , py + s * (half + 190), yaw)
                street.spots.append(("Guard", px + c * (half + 60) - ox * 130, py + s * (half + 60) - oy * 130, KERB, yaw - 90))
            else:                                               # the big roads are being dug up, as they always are
                n = int(half // 95)
                for k in range(-n, n + 1):
                    street.put("Barrier", px + c * k * 185 * 0.5, py + s * k * 185 * 0.5, yaw, 1.0)
                for k in (-1, 0, 1):
                    street.put("Works", px + c * k * half * 0.7 - ox * 160, py + s * k * half * 0.7 - oy * 160, yaw, 1.0)
                for k in range(-n // 2, n // 2 + 1):
                    street.put("Cone", px + c * k * 260 - ox * 330, py + s * k * 260 - oy * 330, yaw, 1.0)

    # --- blocks ---
    def put(self, name, x, y, yaw, stretch=1.0, z=KERB, where="office"):
        kind = name.rstrip("0123456789")
        w, d, _ = SIZE[name]
        self.taken.add(turned(x, y, yaw, w * stretch + 160, d + 160))
        self.buildings.append((name, self.rng.choice(COATS[kind]), x, y, z, yaw, stretch, where))

    def special(self):
        """What people know each of them for: the mall with its tower, and in Centurion the lake."""
        mx, my = MIDDLE[self.town]
        at = lambda u, v: (mx + u * 100.0, my + v * 100.0)
        if self.town == "Sandton":
            yaw, (x, y) = 28.0, at(-255, 145)
            tower = "Curtain22"
        else:
            yaw, (x, y) = 39.4, at(-215, 22)
            tower = None
            cx, cy = at(-118, -108)
            c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            shore = []
            for k in range(72):
                a = 2 * math.pi * k / 72
                r = 1.0 + 0.10 * math.sin(3 * a + 1.0) + 0.06 * math.sin(5 * a)
                u, v = 21500.0 * math.cos(a) * r, 6200.0 * math.sin(a) * r
                shore.append((cx + u * c - v * s, cy + u * s + v * c))
            self.water = Polygon(shore).intersection(self.box.difference(self.tar.buffer(2500.0)))
            self.taken.add(self.water.buffer(700.0))
        c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        for i in (-0.5, 0.5):
            for j in ((-0.5, 0.5) if self.town == "Sandton" else (0.0,)):
                u, v = i * 7600.0, j * 5200.0
                self.put("Mall2", x + u * c - v * s, y + u * s + v * c, yaw, where="mall")
        for u, v in ((-10300.0, 0.0), (10300.0, 0.0)):
            self.put("Mall1", x + u * c - v * s, y + u * s + v * c, yaw, where="mall")
        if tower:
            self.buildings.append((tower, "Slate", x, y, KERB + 1240.0, yaw, 1.0, "mall"))
        for i in range(-3, 4):          # and somewhere to leave the car
            for v in (-1, 1):
                lx, ly = x + i * 3100.0 * c - v * (9100.0 if self.town == "Sandton" else 6200.0) * -s * -1, y + i * 3100.0 * s + v * (9100.0 if self.town == "Sandton" else 6200.0) * c
                spot = turned(lx, ly, yaw, 3000.0, 2400.0)
                if not self.taken.hits(spot) and self.wet and not self.wet.intersects(spot.buffer(500.0)):
                    self.lots.append((lx, ly, yaw + (180.0 if v < 0 else 0.0), 3000.0, 2400.0))
                    self.taken.add(spot)

    def railway(self):
        """The trains run on a viaduct beside West Avenue, over every street that crosses it."""
        mx, my = MIDDLE[self.town]
        near = lambda u, v: min(self.meet, key=lambda n: math.dist(self.nodes[n], (mx + u * 100.0, my + v * 100.0)))
        at, end, line, used = near(-84, -705), near(368, -187), [], set()
        while at != end:
            r = min((r for r in self.meet[at] if r.name == "West Avenue" and id(r) not in used), key=lambda r: math.dist(self.nodes[r.b if r.a == at else r.a], self.nodes[end]))
            used.add(id(r))
            line += r.line if r.a == at else r.line[::-1]
            at = r.b if r.a == at else r.a
        line = [p for k, p in enumerate(line) if k == 0 or math.dist(p, line[k - 1]) > 50.0]
        track = max((LineString(line).offset_curve(s * 2050.0) for s in (1, -1)), key=lambda g: math.dist(g.interpolate(0.5, normalized=True).coords[0], (mx - 13000.0, my - 12000.0)))
        # It comes from one edge of the map and goes on to the other, the way it runs along the avenue.
        edge = self.box.buffer(-700.0, join_style="mitre")

        def on(a, b):
            m, far = math.dist(a, b), 0.0
            while edge.contains(Point(b[0] + (b[0] - a[0]) / m * (far + 500.0), b[1] + (b[1] - a[1]) / m * (far + 500.0))):
                far += 500.0
            return b[0] + (b[0] - a[0]) / m * far, b[1] + (b[1] - a[1]) / m * far
        at = lambda u: track.interpolate(u if u >= 0 else track.length + u).coords[0]
        inner = [q for q in track.simplify(120.0).coords if 6000.0 < track.project(Point(q)) < track.length - 6000.0]
        track = LineString([on(at(16000.0), at(6000.0)), at(6000.0)] + inner + [at(-6000.0), on(at(-16000.0), at(-6000.0))])
        n = round(track.length / 3000.0)
        joints = [track.interpolate(track.length * k / n) for k in range(n + 1)]
        self.rails, self.piers = [], []
        for a, b in zip(joints, joints[1:]):
            m = math.dist((a.x, a.y), (b.x, b.y))
            self.rails.append(((a.x + b.x) / 2, (a.y + b.y) / 2, math.degrees(math.atan2(b.y - a.y, b.x - a.x)), m / 3000.0 + 0.004))
        for k, q in enumerate(joints):
            if self.clear(q.x, q.y, 260.0):
                self.piers.append((q.x, q.y, self.rails[min(k, len(self.rails) - 1)][2]))
        self.taken.add(track.buffer(900.0))

    def corner_shops(self):
        """The ones he can walk into, on the nearest good spot to where they ought to be."""
        mx, my = MIDDLE[self.town]
        spots = []
        for block in self.blocks:
            land = prep(block.buffer(-(PAVE + 30.0)))
            for piece in polygons(block.buffer(-(PAVE + 40.0), quad_segs=2)):
                piece = shapely.geometry.polygon.orient(piece, 1.0)
                for ring in [piece.exterior] + list(piece.interiors):
                    line = LineString(ring.coords)
                    for k in range(int(line.length // 700.0)):
                        p, q = line.interpolate(k * 700.0), line.interpolate(k * 700.0 + 200.0)
                        m = math.dist((p.x, p.y), (q.x, q.y))
                        if m < 150.0 or self.outer(p.x, p.y, PAVE + 40.0) or min((h.shape.distance(p) for h in self.high), default=1e9) < 3000.0:
                            continue
                        t = ((q.x - p.x) / m, (q.y - p.y) / m)
                        n = (-t[1], t[0])
                        spots.append((p.x, p.y, n, math.degrees(math.atan2(-n[0], n[1])), land))
        for kind, name, u, v in SHOPS[self.town]:
            at = (mx + u * 100.0, my + v * 100.0)
            for px, py, n, yaw, land in sorted(spots, key=lambda s: math.dist(s[:2], at)):
                x, y = px + n[0] * 1230.0, py + n[1] * 1230.0
                spot = turned(x, y, yaw, 2260.0, 2260.0)
                if land.contains(spot) and not self.taken.hits(spot):
                    self.taken.add(spot.buffer(150.0))
                    self.shops.append((kind, name, x, y, yaw))
                    self.gates.append((x + math.sin(math.radians(yaw)) * 1400.0, y - math.cos(math.radians(yaw)) * 1400.0))
                    break
            else:
                raise RuntimeError("no room for " + name)
        for name, u, v in TOWERS[self.town]:        # the ones people steer by
            at, (w, d, _) = (mx + u * 100.0, my + v * 100.0), SIZE[name]
            for px, py, n, yaw, land in sorted(spots, key=lambda s: math.dist(s[:2], at)):
                x, y = px + n[0] * (d / 2 + 500.0), py + n[1] * (d / 2 + 500.0)
                spot = turned(x, y, yaw, w + 200.0, d + 200.0)
                if land.contains(spot) and not self.taken.hits(spot):
                    self.put(name, x, y, yaw, where="core")
                    break
            else:
                raise RuntimeError("no room for " + name)

    def to_kerb(self, b):
        """From the front door of a building to the nearest tar."""
        d, s, c = SIZE[b[0]][1] / 2 + 22.0, math.sin(math.radians(b[5])), math.cos(math.radians(b[5]))
        door = Point(b[2] + s * d, b[3] - c * d)
        return min(r.shape.distance(door) - r.half for r in self.roads)

    def for_sale(self):
        """Two doors that are his for money: the nearest building of the right kind to where it ought to be."""
        mx, my = MIDDLE[self.town]
        for name, price, rent, kinds, u, v in HOMES[self.town]:
            at = (mx + u * 100.0, my + v * 100.0)
            n, coat, x, y, z, yaw, k, where = min((b for b in self.buildings if b[0].startswith(kinds) and b[4] < 100.0 and self.to_kerb(b) < 1600.0), key=lambda b: math.dist(b[2:4], at))
            d = SIZE[n][1] / 2 + 22.0
            s, c = math.sin(math.radians(yaw)), math.cos(math.radians(yaw))
            self.homes.append((name, price, rent, x + s * d, y - c * d, yaw))
            self.gates.append((x + s * (d + 300.0), y - c * (d + 300.0)))

    def fill(self):
        """Along every street a row of whatever that part of town has, front to the street."""
        self.gates, self.rails, self.piers = [], [], []
        self.special()
        if self.town == "Centurion":
            self.railway()
        self.corner_shops()
        for block in self.blocks:
            land = prep(block.buffer(-(PAVE + 30.0)))
            for depth, inset in enumerate((PAVE + 40.0, PAVE + 6400.0, PAVE + 12600.0)):
                for piece in polygons(block.buffer(-inset, quad_segs=2)):
                    piece = shapely.geometry.polygon.orient(piece, 1.0)
                    for ring in [piece.exterior] + list(piece.interiors):
                        self.row(land, LineString(ring.coords), inset, depth)

    def outer(self, x, y, inset):
        """Nearer to the edge of the map than to any street."""
        x0, y0, x1, y1 = self.box.bounds
        return min(x - x0, x1 - x, y - y0, y1 - y) < inset + 60.0

    def row(self, land, ring, inset, depth):
        rng, u = self.rng, 0.0
        while u < ring.length - 600.0:
            p, q = ring.interpolate(u), ring.interpolate(min(u + 120.0, ring.length))
            m = math.dist((p.x, p.y), (q.x, q.y))
            if m < 1.0:
                u += 100.0
                continue
            tx, ty = (q.x - p.x) / m, (q.y - p.y) / m
            nx, ny = -ty, tx            # the ring runs with the block on this side of it
            if self.outer(p.x, p.y, inset) or any(h.shape.distance(p) < h.half + inset + 400.0 for h in self.high):           # the outer edge of the map, or the highway: not a street to live on
                u += 1500.0
                continue
            where = zone(self.town, p.x, p.y)
            yaw = math.degrees(math.atan2(-nx, ny))          # its front looks out: (sin yaw, -cos yaw) = -n
            if where == "home":
                used = self.plot(land, p.x, p.y, tx, ty, nx, ny, yaw) if depth == 0 else 0.0
                u += used or 700.0
                continue
            if depth and rng.random() < 0.35:
                u += rng.uniform(1500.0, 4000.0)
                continue
            table = PALETTE[(self.town, where)]
            names = [n for n, w in table for _ in range(w)]
            rng.shuffle(names)
            used = 0.0
            for name in list(dict.fromkeys(names))[:5]:
                w, d = (3000.0, 2400.0) if name == "Lot" else SIZE[name][:2]
                k = 1.0 if name == "Lot" or name.startswith("Curtain") else rng.uniform(0.92, 1.10)
                deep = {"core": rng.choice((250.0, 450.0, 700.0)), "office": rng.choice((500.0, 900.0, 1300.0))}[where] if name != "Lot" else 60.0
                cx, cy = p.x + tx * w * k / 2 + nx * (d / 2 + deep), p.y + ty * w * k / 2 + ny * (d / 2 + deep)
                spot = turned(cx, cy, yaw, w * k, d)
                if not land.contains(spot) or self.taken.hits(spot):
                    continue
                if name == "Lot":
                    self.lots.append((cx, cy, yaw, w, d))
                    self.taken.add(spot.buffer(80.0))
                else:
                    self.put(name, cx, cy, yaw, k, where=where)
                used = w * k + rng.uniform(260.0, 900.0 if where == "core" else 1600.0)
                break
            u += used or 450.0

    def plot(self, land, px, py, tx, ty, nx, ny, yaw):
        """A house behind its wall: gate, drive, lawn, a tree or two."""
        rng = self.rng
        w, d = rng.uniform(2300.0, 3100.0), 2900.0
        if rng.random() < 0.12:
            name = rng.choice(("Flats3", "Flats4"))
            fw, fd = SIZE[name][:2]
            cx, cy = px + tx * (fw / 2 + 150) + nx * (fd / 2 + 800), py + ty * (fw / 2 + 150) + ny * (fd / 2 + 800)
            spot = turned(cx, cy, yaw, fw, fd)
            if land.contains(spot) and not self.taken.hits(spot):
                self.put(name, cx, cy, yaw, where="home")
                return fw + 700.0
        cx, cy = px + tx * w / 2 + nx * (d / 2 + 20), py + ty * w / 2 + ny * (d / 2 + 20)
        spot = turned(cx, cy, yaw, w - 40.0, d)
        if not land.contains(spot) or self.taken.hits(spot):
            return 0.0
        self.taken.add(spot)
        at = lambda u, v: (px + tx * u + nx * v, py + ty * u + ny * v)
        coat = rng.choice(("White", "Cream", "White", "Ochre", "Brown", "Pink"))
        name = rng.choice(("Home1", "Home2", "Home3", "Home4"))
        hw, hd = SIZE[name][:2]
        x, y = at(w * rng.uniform(0.46, 0.58), 1050.0 + hd / 2)
        self.buildings.append((name, rng.choice(COATS["Home"]), x, y, KERB, yaw, 1.0, "home"))
        side = rng.random() < 0.5
        gate = 420.0 if side else w - 420.0
        high = rng.choice((185.0, 185.0, 210.0))
        for a, b in ((0.0, gate - 190.0), (gate + 190.0, w)):
            if b - a > 60.0:
                x, y = at((a + b) / 2, 34.0)
                self.walls.append((coat, x, y, b - a, 24.0, high, yaw))
        x, y = at(gate, 34.0)
        self.walls.append(("Gate", x, y, 380.0, 8.0, high - 12.0, yaw))
        self.gates.append(at(gate, -PAVE))
        for u in ((0.0,) if rng.random() < 0.5 else (0.0, w)):
            x, y = at(u, d / 2 + 30)
            self.walls.append((coat, x, y, 22.0, d - 20.0, 185.0, yaw))
        x, y = at(w / 2, d + 10)
        self.walls.append((coat, x, y, w, 22.0, 185.0, yaw))
        for _ in range(rng.randint(1, 3)):
            u, v = rng.uniform(250.0, w - 250.0), rng.choice((rng.uniform(250.0, 700.0), rng.uniform(d - 480.0, d - 250.0)))
            if abs(u - gate) > 420.0:
                x, y = at(u, v)
                self.trees.append((rng.choice(("Jacaranda", "Plane", "Palm", "WildFig", "Jacaranda")), x, y, KERB, rng.uniform(0.45, 0.8)))
        return w + rng.uniform(0.0, 260.0)

    def greens(self):
        """Trees where nothing was built."""
        x0, y0, x1, y1 = self.box.bounds
        free = prep(self.box.difference(self.tar.buffer(900.0)))
        n = 0
        for _ in range(9000):
            x, y = self.rng.uniform(x0, x1), self.rng.uniform(y0, y1)
            p = Point(x, y)
            if n > 1500 or not free.contains(p) or self.taken.hits(p.buffer(260.0)):
                continue
            z = zone(self.town, x, y)
            if z == "core" and self.rng.random() < 0.6:
                continue
            self.trees.append((self.rng.choice({"home": ("Gum", "Jacaranda", "WildFig", "Plane"), "office": ("Plane", "Jacaranda", "WildFig"), "core": ("Palm", "Plane")}[z]), x, y, KERB, self.rng.uniform(0.6, 1.1)))
            self.taken.add(p.buffer(380.0))
            n += 1


class Sheet:
    """One square of ground: corners, normals and triangles for each thing it is made of."""

    def __init__(self, i, j):
        self.i, self.j, self.x, self.y, self.parts = i, j, (i + 0.5) * TILE, (j + 0.5) * TILE, {}

    def part(self, name):
        return self.parts.setdefault(name, {"v": [], "n": [], "c": [], "t": [], "at": {}})

    def corner(self, m, x, y, z, n=(0, 0, 1), c=None):
        key = (round(x, 1), round(y, 1), round(z, 1), n, c)
        if key not in m["at"]:
            m["at"][key] = len(m["v"]) // 3
            m["v"] += [round(x - self.x, 1), round(y - self.y, 1), round(z, 1)]
            m["n"] += [round(q, 3) for q in n]
            if c is not None:
                m["c"].append(c)
        return m["at"][key]

    def flat(self, name, pts, z, c=None):
        """A convex piece that looks up, wound as Unreal wants it: clockwise as seen from above with y to the south."""
        m = self.part(name)
        (x0, y0), (x1, y1), (x2, y2) = pts[:3]
        if (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0) > 0:
            pts = pts[::-1]
        k = [self.corner(m, x, y, z, (0, 0, 1), c) for x, y in pts]
        for a in range(1, len(k) - 1):
            if len({k[0], k[a], k[a + 1]}) == 3:
                m["t"] += [k[0], k[a], k[a + 1]]

    def upright(self, name, a, b, z0, z1, n):
        m = self.part(name)
        q = [(a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1)]
        e1, e2 = [q[1][k] - q[0][k] for k in range(3)], [q[2][k] - q[0][k] for k in range(3)]
        turn = (e1[1] * e2[2] - e1[2] * e2[1]) * n[0] + (e1[2] * e2[0] - e1[0] * e2[2]) * n[1]
        k = [self.corner(m, *p, (n[0], n[1], 0.0)) for p in q]
        m["t"] += [k[0], k[2], k[1], k[0], k[3], k[2]] if turn > 0 else [k[0], k[1], k[2], k[0], k[2], k[3]]


def tiles(flats, rims, marks):
    """flats: name, height, shape. rims: name, z0, z1, shape whose edge it is, seen from inside that shape. marks: colour and four corners each."""
    sheets = {}
    sheet = lambda i, j: sheets.setdefault((i, j), Sheet(i, j))
    where = lambda x, y: sheet(math.floor(x / TILE), math.floor(y / TILE))

    def cut(name, z, poly, i0, i1, j0, j1):
        if i1 - i0 == 1 and j1 - j0 == 1:
            for piece in polygons(shapely.make_valid(poly)):
                for tri in shapely.constrained_delaunay_triangles(piece).geoms:
                    if tri.area > 4.0:
                        sheet(i0, j0).flat(name, list(tri.exterior.coords)[:3], z)
            return
        im, jm = (i0 + i1) // 2, (j0 + j1) // 2
        halves = ((i0, im, j0, j1), (im, i1, j0, j1)) if i1 - i0 >= j1 - j0 else ((i0, i1, j0, jm), (i0, i1, jm, j1))
        for a, b, c, d in halves:
            for bit in polygons(shapely.clip_by_rect(poly, a * TILE, c * TILE, b * TILE, d * TILE)):
                cut(name, z, bit, a, b, c, d)
    for name, z, shape in flats:
        for poly in polygons(shape):
            x0, y0, x1, y1 = poly.bounds
            cut(name, z, poly, math.floor(x0 / TILE), math.floor(x1 / TILE) + 1, math.floor(y0 / TILE), math.floor(y1 / TILE) + 1)
    for name, z0, z1, shape, skip in rims:
        for poly in polygons(shape):
            poly = shapely.geometry.polygon.orient(poly, 1.0)
            for ring in [poly.exterior] + list(poly.interiors):
                pts = list(ring.coords)
                for a, b in zip(pts, pts[1:]):
                    m = math.dist(a, b)
                    mid = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
                    if m < 0.5 or (skip is not None and skip(mid)):
                        continue
                    where(*mid).upright(name, a, b, z0, z1, (-(b[1] - a[1]) / m, (b[0] - a[0]) / m))
    for colour, quad in marks:
        mid = (sum(q[0] for q in quad) / 4, sum(q[1] for q in quad) / 4)
        where(*mid).flat("paint", list(quad), 2.1, {"white": 0, "yellow": 1}[colour])
    out = []
    for (i, j), s in sorted(sheets.items()):
        out.append({"i": i, "j": j, "x": s.x, "y": s.y, "parts": {n: {"v": m["v"], "n": m["n"], "c": m["c"], "t": m["t"]} for n, m in s.parts.items() if m["t"]}})
    return out


def town(name, nodes, roads, high):
    import street_plan
    p = Plan(name, nodes, roads, high)
    p.paint()
    p.corners()
    p.fill()
    p.for_sale()
    street = street_plan.Street()
    street.rng = random.Random(name)
    p.dress(street)
    p.greens()
    near = lambda d: p.tar.buffer(d, quad_segs=4)
    land = p.box.difference(p.tar)
    if p.water is not None:
        land = land.difference(p.water)
    zones = zone_shapes(name)
    core, office = zones["core"], zones["office"]
    home = p.box.difference(core.union(office))
    ring, inner = land.intersection(near(PAVE)).difference(near(16.0)), land.difference(near(PAVE))
    verge = home.intersection(land)
    flats = [("tar", 1.0, p.tar), ("kerb", KERB + 1, land.intersection(near(16.0))),
             ("pave", KERB, unary_union([ring.difference(home), verge.intersection(near(300.0)).difference(near(150.0))])),
             ("grass", KERB, unary_union([verge.intersection(near(150.0)).difference(near(16.0)), verge.difference(near(300.0)), office.intersection(inner)])),
             ("plaza", KERB, core.intersection(inner).intersection(near(PAVE + 1600.0))), ("yard", KERB, core.intersection(inner).difference(near(PAVE + 1600.0)))]
    x0, y0, x1, y1 = p.box.bounds
    at_edge = lambda q: min(q[0] - x0, x1 - q[0], q[1] - y0, y1 - q[1]) < 3.0
    rims = [("kerb", -1.0, KERB + 1, p.tar, at_edge)]
    if p.water is not None:
        flats.append(("water", 5.0, p.water))
        rims.append(("kerb", -1.0, KERB, p.water, None))
    # The ways in and out through the fence round it.
    gaps = []
    for h in p.high:
        cut = h.shape.intersection(p.box.exterior)
        gaps += [(q.x, q.y, h.half + 500.0) for q in (cut.geoms if hasattr(cut, "geoms") else [cut]) if not q.is_empty]
    return p, street, {"town": name, "box": p.box.bounds, "gaps": gaps, "tiles": tiles(flats, rims, p.marks), "buildings": p.buildings, "walls": p.walls, "lots": p.lots, "trees": p.trees, "lamps": p.lamps,
                       "names": p.names, "ends": p.ends, "shops": p.shops, "homes": p.homes, "things": street.things, "cards": {str(k): v for k, v in street.cards.items()}, "spots": street.spots}


def highway(towns, high):
    """The road between them: tar and lines, a barrier down the middle, rails, lamps and boards."""
    boxes = unary_union([box(MIDDLE[t][0] - REACH[t][0], MIDDLE[t][1] - REACH[t][1], MIDDLE[t][0] + REACH[t][0], MIDDLE[t][1] + REACH[t][1]) for t in MIDDLE])
    old = box(-46800.0, -46800.0, 46800.0, 48000.0)
    p = Plan.__new__(Plan)
    p.town, p.roads, p.high, p.marks, p.meet, p.nodes = "Highway", [], high, [], {}, []
    p.paint()
    tar = unary_union([h.shape.buffer(h.half, quad_segs=8, cap_style="flat") for h in high]).buffer(300.0).buffer(-300.0).difference(old)
    inside = prep(boxes.union(old))
    things, rails = {}, []
    put = lambda kind, x, y, yaw: things.setdefault(kind, []).append((x, y, 0.0, yaw, 1.0, ()))
    for h in high:
        if h.kind != HIGHWAY:           # the way up to it from the last crossing of the old town
            for side in (-1, 1):
                for k in range(int((h.long - 2100.0) // 400.0) + 1):
                    (x, y), w = p.frame(h, 2300.0 + 400.0 * k, side * (h.half + 40.0))
                    put("Rail", x, y, math.degrees(math.atan2(w[1], w[0])) + (0.0 if side > 0 else 180.0))
            continue
        u = 1800.0
        while u < h.long - 2600.0:
            (x, y), w = p.frame(h, u, 0.0)
            if (u - 1800.0) % 25000.0 < 22600.0:      # every quarter of a kilometre a place to turn round
                put("Median", x, y, math.degrees(math.atan2(w[1], w[0])))
            u += 400.0
        u = 3000.0
        while u < h.long - 3000.0:
            (x, y), w = p.frame(h, u, 0.0)
            put("LampTwo", x, y, math.degrees(math.atan2(w[1], w[0])))
            u += 4400.0
        for side in (-1, 1):
            u = 200.0
            while u < h.long - 200.0:
                (x, y), w = p.frame(h, u, side * (h.half + 40.0))
                # Only where it enters and leaves a town: everywhere else one may drive off into the veld.
                if min(u, h.long - u) < 9000.0 and not inside.contains(Point(x, y)):
                    put("Rail", x, y, math.degrees(math.atan2(w[1], w[0])) + (0.0 if side > 0 else 180.0))
                u += 400.0
    boards = []
    m1, n1 = [h for h in high if h.kind == HIGHWAY]
    for h, u, up, text in ((m1, 9000, True, ("M1 North", "Sandton  Pretoria")), (m1, m1.long - 60000, True, ("Sandton", "Katherine St   500 m")), (m1, m1.long - 30000, False, ("M1 South", "Johannesburg")), (m1, 60000, False, ("Johannesburg", "City centre   500 m")),
                           (n1, 9000, True, ("N1 North", "Centurion  Pretoria")), (n1, n1.long - 60000, True, ("Centurion", "West Ave   500 m")), (n1, n1.long - 30000, False, ("N1 South", "Sandton")), (n1, 60000, False, ("Sandton", "Rivonia Rd   500 m"))):
        s = -1 if up else 1                 # on the left of whoever reads it
        (x, y), w = p.frame(h, u, s * (h.half + 420.0))
        go = w if up else (-w[0], -w[1])
        yaw = math.degrees(math.atan2(go[0], -go[1])) + 180.0          # the face looks at him: (sin yaw, -cos yaw) = -go
        put("Gantry", x, y, yaw)
        boards.append((x, y, yaw, *text))
    pts = [[round(c) for c in h.at(u)[0]] for h in high for u in range(0, int(h.long) + 1, 1500)]
    return p, {"town": "Highway", "tiles": tiles([("tar", 1.0, tar.difference(boxes))], [], [m for m in p.marks if not old.contains(Point(m[1][0]))]), "things": things, "boards": boards, "line": pts}


def draw(p, name):
    from PIL import Image, ImageDraw
    x0, y0, x1, y1 = p.box.bounds
    k = 2000.0 / (y1 - y0)
    im = Image.new("RGB", (int((x1 - x0) * k), 2000), (96, 120, 70))
    d = ImageDraw.Draw(im)
    px = lambda q: ((q[0] - x0) * k, (q[1] - y0) * k)
    for z, c in (("office", (120, 140, 96)), ("core", (150, 140, 130))):
        for g in polygons(zone_shapes(name)[z]):
            d.polygon([px(q) for q in g.exterior.coords], fill=c)
    for g in polygons(p.tar.buffer(PAVE)):
        d.polygon([px(q) for q in g.exterior.coords], fill=(170, 165, 155))
        for h in g.interiors:
            q = Polygon(h).representative_point()
            d.polygon([px(q) for q in h.coords], fill={"home": (96, 120, 70), "office": (120, 140, 96), "core": (150, 140, 130)}[zone(name, q.x, q.y)])
    for g in polygons(p.tar):
        d.polygon([px(q) for q in g.exterior.coords], fill=(60, 60, 64))
        for h in g.interiors:
            hole = Polygon(h)
            d.polygon([px(q) for q in h.coords], fill=(170, 165, 155))
            for i in polygons(hole.buffer(-PAVE)):
                q = i.representative_point()
                d.polygon([px(q) for q in i.exterior.coords], fill={"home": (96, 120, 70), "office": (120, 140, 96), "core": (150, 140, 130)}[zone(name, q.x, q.y)])
                for h2 in i.interiors:
                    d.polygon([px(q) for q in h2.coords], fill=(170, 165, 155))
    if p.water is not None:
        for g in polygons(p.water):
            d.polygon([px(q) for q in g.exterior.coords], fill=(70, 110, 150))
    for colour, q in p.marks:
        d.polygon([px(c) for c in q], fill=(235, 235, 235) if colour == "white" else (230, 200, 60))
    for x, y, yaw, w, dd in p.lots:
        d.polygon([px(q) for q in turned(x, y, yaw, w, dd).exterior.coords], fill=(110, 110, 112), outline=(200, 200, 200))
    for n, coat, x, y, z, yaw, s, where in p.buildings:
        w, dd, high = SIZE[n]
        c = min(255, 90 + high // 90)
        g = turned(x, y, yaw, w * s, dd)
        d.polygon([px(q) for q in g.exterior.coords], fill={"home": (190, 90, 60), "mall": (200, 170, 60)}.get(where, (c // 3, c // 2, c)), outline=(20, 20, 20))
        a, b = list(g.exterior.coords)[:2]      # the front
        d.line([px(a), px(b)], fill=(255, 255, 255), width=2)
    for coat, x, y, sx, sy, h, yaw in p.walls:
        d.polygon([px(q) for q in turned(x, y, yaw, max(sx, 60), max(sy, 60)).exterior.coords], fill=(240, 240, 235) if coat != "Gate" else (30, 30, 30))
    for kind, x, y, z, s in p.trees:
        q = px((x, y))
        d.ellipse([q[0] - 3, q[1] - 3, q[0] + 3, q[1] + 3], fill=(120, 80, 160) if kind == "Jacaranda" else (30, 90, 30))
    for x, y, yaw, lit in p.lamps:
        q = px((x, y))
        d.ellipse([q[0] - 1.5, q[1] - 1.5, q[0] + 1.5, q[1] + 1.5], fill=(255, 220, 80))
    for x, y, yaw, k in p.rails:
        d.polygon([px(q) for q in turned(x, y, yaw, 3000.0 * k, 860.0).exterior.coords], fill=(205, 200, 190), outline=(120, 120, 120))
    for x, y, yaw in p.piers:
        d.polygon([px(q) for q in turned(x, y, yaw, 300.0, 500.0).exterior.coords], fill=(60, 60, 60))
    for x, y, *_ in p.robots:
        q = px((x, y))
        d.ellipse([q[0] - 3, q[1] - 3, q[0] + 3, q[1] + 3], fill=(255, 0, 0))
    im.save(os.path.join(OUT, name + ".png"))


if __name__ == "__main__":
    import time
    os.makedirs(OUT, exist_ok=True)
    towns, high = read()
    boards(os.path.join(ROOT, "SourceArt", "Textures", "T_TownNames_D.png"))
    for name in sys.argv[1:] or list(MIDDLE) + ["Highway"]:
        t0 = time.time()
        if name == "Highway":
            p, out = highway(towns, high)
        else:
            p, street, out = town(name, *towns[name], high)
            draw(p, name)
        path = os.path.join(OUT, name + ".json")
        json.dump(out, open(path, "w", encoding="utf-8"), separators=(",", ":"))
        n = sum(len(m["t"]) // 3 for s in out["tiles"] for m in s["parts"].values())
        print("PLAN", name, "%.0f s," % (time.time() - t0), len(out["tiles"]), "tiles,", n, "triangles,", {k: len(v) for k, v in out.items() if isinstance(v, list) and k not in ("tiles", "box", "line")}, "things", {k: len(v) for k, v in out["things"].items()}, "%.1f MB" % (os.path.getsize(path) / 1e6))
