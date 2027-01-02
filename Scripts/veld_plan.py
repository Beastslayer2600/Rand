"""What lies between Johannesburg, Sandton and Centurion, and how far one can go. Needs town_plan.py to have run.

    py Scripts/veld_plan.py

Writes Saved/Towns/Veld.json for place_veld.py, and a picture of it. Nothing is allowed to stand in anything else, on
the highway or in a town: what does not fit is left out, and what has to be there stops the script if it does not.
"""
import json
import math
import os
import random

from shapely.geometry import LineString, Point, Polygon, box
from shapely.ops import unary_union
from shapely.prepared import prep

import town_plan as tp

rng = random.Random(1994)
# The edge of the world: round the old town, and the whole of the country to the north of it.
WORLD = unary_union([box(-66000, -66000, 66000, 66000), box(-66000, -725000, 230000, -60000)])
OLD = box(-46000, -46000, 46000, 47500)
TOWNS = [box(tp.MIDDLE[t][0] - tp.REACH[t][0], tp.MIDDLE[t][1] - tp.REACH[t][1], tp.MIDDLE[t][0] + tp.REACH[t][0], tp.MIDDLE[t][1] + tp.REACH[t][1]) for t in tp.MIDDLE]
pts = json.load(open(os.path.join(tp.OUT, "Highway.json"), encoding="utf-8"))["line"]
runs = [[pts[0]]]
for a, b in zip(pts, pts[1:]):
    if math.dist(a, b) < 2600:
        runs[-1].append(b)
    else:
        runs.append([b])
ROUTE = unary_union([LineString(r) for r in runs if len(r) > 1])
TAR = ROUTE.buffer(1500)
SHUT = prep(unary_union([t.buffer(300) for t in TOWNS] + [OLD.buffer(300), TAR.buffer(900)]))
IN = prep(WORLD.buffer(-1500))

out = {k: [] for k in ("parts", "buildings", "walls", "strips", "cones", "plants", "signs", "boards", "stations", "edge")}
taken = {}


def cells(g):
    x0, y0, x1, y1 = g.bounds
    return [(i, j) for i in range(int(x0 // 6000), int(x1 // 6000) + 1) for j in range(int(y0 // 6000), int(y1 // 6000) + 1)]


def free(g):
    return IN.contains(g) and not SHUT.intersects(g) and not any(g.intersects(o) for c in cells(g) for o in taken.get(c, ()))


def take(g, must=False):
    if not free(g):
        assert not must, ("no room at", g.centroid)
        return False
    for c in cells(g):
        taken.setdefault(c, []).append(g)
    return True


def part(kind, x, y, yaw=0.0, k=1.0, room=(0, 0), must=False):
    if room[0] and not take(tp.turned(x, y, yaw, room[0] * k, room[1] * k), must):
        return False
    out["parts"].append((kind, round(x), round(y), round(yaw, 1), round(k, 3)))
    return True


def house(mesh, coat, x, y, yaw, k=1.0, must=False, room=120.0):
    w, d, _ = tp.SIZE[mesh]
    if not take(tp.turned(x, y, yaw, w * k + room, d + room), must):
        return False
    out["buildings"].append((mesh, coat, round(x), round(y), round(yaw, 1), k))
    return True


def strip(mat, ax, ay, bx, by, width, top=5.0, clear=True):
    """A flat band along the ground from here to there; nothing else is put on it."""
    long, yaw = math.dist((ax, ay), (bx, by)), math.degrees(math.atan2(by - ay, bx - ax))
    x, y = (ax + bx) / 2, (ay + by) / 2
    out["strips"].append((mat, round(x), round(y), round(long), width, round(yaw, 2), top))
    if clear:
        g = tp.turned(x, y, yaw, long, width + 200)
        road = tp.turned(x, y, yaw, long, width)
        assert not any(road.intersects(tp.turned(b[2], b[3], b[4], *tp.SIZE[b[0]][:2])) for b in out["buildings"]), ("a building on the road", x, y)
        for c in cells(g):
            taken.setdefault(c, []).append(g)


def road_x(y, side=-1, off=2300.0):
    """Where the verge of the highway is at that height on the map."""
    hit = ROUTE.intersection(LineString([(-70000, y), (235000, y)]))
    xs = [g.x for g in (hit.geoms if hasattr(hit, "geoms") else [hit]) if not hit.is_empty]
    return (min(xs) if side < 0 else max(xs)) + side * off


def lanes(x0, x1, ys, row):
    """Parallel lanes with something along both sides, and their ends at the highway if x1 is None."""
    for y in ys:
        end = road_x(y) if x1 is None else x1
        strip("tar", x0, y, end, y, 620)
        row(y, x0, end)


# --- the fast train --------------------------------------------------------------
# Park Station is the old town's (make_marshalltown.py has its block); the others look for room beside a pavement.
def find(town, u, v):
    plan = json.load(open(os.path.join(tp.OUT, town + ".json"), encoding="utf-8"))
    mx, my = tp.MIDDLE[town][0] + u, tp.MIDDLE[town][1] + v
    near = lambda x, y: math.dist((x, y), (mx, my)) < 42000
    solid = [tp.turned(x, y, yaw, tp.SIZE[n][0] * k + 60, tp.SIZE[n][1] + 60) for n, _, x, y, _, yaw, k, _ in plan["buildings"] if near(x, y)]
    solid += [tp.turned(x, y, yaw, max(sx, 30) + 40, max(sy, 30) + 40) for _, x, y, sx, sy, h, yaw in plan["walls"] if near(x, y)]
    solid += [Point(t[1], t[2]).buffer(110) for t in plan["trees"] if near(t[1], t[2])] + [Point(l[0], l[1]).buffer(90) for l in plan["lamps"] if near(l[0], l[1])]
    solid += [Point(t[0], t[1]).buffer(140) for some in plan["things"].values() for t in some if near(t[0], t[1])]
    solid += [Point(s[2], s[3]).buffer(1500) for s in plan["shops"] if near(s[2], s[3])] + [Point(s[3], s[4]).buffer(1200) for s in plan["homes"] if near(s[3], s[4])]
    nodes, roads = TABLE[town]
    tar = unary_union([r.shape.buffer(r.half) for r in roads if r.shape.distance(Point(mx, my)) < 42000])
    solid = unary_union(solid + [tar.buffer(60)])
    best = None
    for r in roads:
        if r.half < 600 or r.shape.distance(Point(mx, my)) > 40000:
            continue
        for s in (-1, 1):
            u_ = 2500.0
            while u_ < r.long - 2500.0:
                (x, y), way = PLAN.frame(r, u_, s * (r.half + 540.0))
                d = math.dist((x, y), (mx, my))
                if best is None or d < best[0]:
                    # its -Y looks at the street
                    nx, ny = way[1] * s, -way[0] * s
                    yaw = math.degrees(math.atan2(nx, -ny))
                    c, q = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
                    foot = tp.turned(x - q * -60, y + c * -60, yaw, 620, 720).difference(tar.buffer(61))
                    if foot.area > 430000 and not solid.intersects(foot):
                        best = (d, x, y, yaw)
                u_ += 300.0
    assert best, ("no room for a station in", town)
    print("STATION", town, [round(v) for v in best])
    return best[1:]


TABLE, _high = tp.read()
PLAN = tp.Plan.__new__(tp.Plan)
out["stations"] = [("Park Station", -7200 - 2000, 7200 - 1800, tp.KERB, 0.0)]
for name, u, v in (("Sandton", 0, 0), ("Centurion", 0, 0)):
    x, y, yaw = find(name, u, v)
    out["stations"].append((name, round(x), round(y), tp.KERB, round(yaw, 2)))

# --- from the old town to Sandton --------------------------------------------------
# Factories where the M1 leaves town.
strip("tar", road_x(-69500, 1), -69500, 124000, -69500, 900)
strip("tar", 81000, -86500, 81000, -70000, 800)          # from there to Alexandra
for k in range(13):
    for s in (-1, 1):
        mesh = rng.choice(("Shed1", "Shed2", "Shed2", "Shed3"))
        house(mesh, rng.choice(("Raw", "Pale", "Blue", "Slate")), 21000 + k * 7600 + rng.uniform(-500, 500), -69500 + s * (1500 + tp.SIZE[mesh][1] / 2), 180.0 if s < 0 else 0.0)
for _ in range(60):
    x, y = rng.uniform(18000, 122000), -69500 + rng.choice((-1, 1)) * rng.uniform(5600, 7600)
    house("Container%d" % rng.randint(1, 4), "Raw", x, y, rng.choice((0, 90, rng.uniform(0, 180))), room=60)

# The stadium.
fx, fy = -30000, -86000
take(box(fx - 8200, fy - 6600, fx + 8200, fy + 6600), True)
out["strips"].append(("grass", fx, fy, 10400, 7000, 0.0, 6.0))
for k in (-1, 0, 1):
    out["parts"] += [("Stand", fx + k * 3050, fy + 4000, 0.0, 1.0), ("Stand", fx + k * 3050, fy - 4000, 180.0, 1.0)]
for k in (-1, 1):
    for s in (-1, 1):
        out["parts"].append(("Stand", fx + s * 5700, fy + k * 1525, 90.0 if s < 0 else -90.0, 1.0))
        out["parts"].append(("Flood", fx + s * 7600, fy + k * 5900, math.degrees(math.atan2(-s * 7600, k * 5900)), 1.0))
out["signs"].append(("HIGHVELD PARK", fx, fy + 5440, 1000, 90.0, 320))
strip("tar", fx + 9500, fy, road_x(fy), fy, 800)
strip("tar", fx - 8600, fy + 9000, fx + 9500, fy + 9000, 1600)
strip("tar", fx + 9500, fy - 400, fx + 9500, fy + 9800, 800)

# Old money under its trees: walls along the lanes, and the houses behind them.
WALLS = ("White", "Cream", "Ochre", "Brown", "Raw")


def villas(y, x0, x1):
    x = x0 + 1800
    while x < x1 - 3500:
        for s in (-1, 1):
            mesh = "Home%d" % rng.choice((2, 3, 3, 4, 1))
            yaw = 180.0 if s < 0 else 0.0
            hx, hy = x + rng.uniform(-150, 150), y + s * (1750 + rng.uniform(0, 260))
            if not take(box(hx - 1350, min(y + s * 640, y + s * 3100), hx + 1350, max(y + s * 640, y + s * 3100))):
                continue
            out["buildings"].append((mesh, rng.choice(("White", "Cream", "Ochre", "Yellow", "Brown", "Red")), round(hx), round(hy), yaw, 1.0))
            coat, g = rng.choice(WALLS), rng.choice((-1, 1)) * 700
            for a, b in ((-1350, g - 260), (g + 260, 1350)):
                out["walls"].append((coat, round(hx + (a + b) / 2), round(y + s * 640), round(b - a), 24, 210, 0.0))
            for _ in range(rng.choice((1, 2, 2, 3))):
                out["plants"].append((rng.choice(("Jacaranda", "Jacaranda", "Plane", "WildFig", "Palm")), round(hx + rng.uniform(-1200, 1200)), round(y + s * rng.choice((860, 3000))), rng.uniform(0.7, 1.15)))
        x += 2800


for x in (-60500, -27000):
    strip("tar", x, -195000, x, -122000, 620)
strip("tar", -60500, -122000, road_x(-122000), -122000, 800)
lanes(-60500, None, [-128000 - 7000 * k for k in range(10)], villas)

# Alexandra: corrugated iron shoulder to shoulder, the hostels, and a road of small houses round it.
ax0, ax1, ay0, ay1 = 84000, 118000, -116000, -88000
strip("dirt", ax0 - 3000, ay0 - 1500, ax1 + 3000, ay0 - 1500, 700)
strip("dirt", ax0 - 3000, ay1 + 1500, ax1 + 3000, ay1 + 1500, 700)
for x in (ax0 - 3000, (ax0 + ax1) / 2, ax1 + 3000):
    strip("dirt", x, ay0 - 1500, x, ay1 + 1500, 700)
strip("tar", road_x(-118000 + 500, 1), ay0 - 1500, ax0 - 3000, ay0 - 1500, 700)
y = ay0
while y < ay1:
    strip("dirt", ax0 - 3000, y, ax1 + 3000, y, 420, 4.0)
    for s in (-1, 1):
        x = ax0
        while x < ax1:
            if rng.random() < 0.8:
                part("Shack%d" % rng.randint(1, 4), x + rng.uniform(-60, 60), y + s * (560 + rng.uniform(0, 60)), (180 if s < 0 else 0) + rng.uniform(-6, 6), rng.uniform(0.85, 1.08), (540, 430))
            x += 760
    y += 2250
for k in range(9):
    for yy, yaw in ((ay0 - 2800, 180.0), (ay1 + 2800, 0.0)):
        house("Home1", rng.choice(WALLS), ax0 + 1200 + k * 3700, yy, yaw)
for k in range(6):
    house(rng.choice(("Flats3", "Flats4")), "Red", ax1 + 7000 + 4200 * (k // 3), ay0 + 5000 + 7000 * (k % 3), 90.0)
for _ in range(26):
    out["plants"].append((rng.choice(("Gum", "Plane")), round(rng.uniform(ax0 - 5000, ax1 + 5000)), round(rng.choice((ay0 - 4800, ay1 + 4800)) + rng.uniform(-500, 500)), rng.uniform(0.6, 1.0)))

# The power station with its cooling towers, and the lines out of it.
for x, y in ((186000, -150000), (198000, -158500), (210000, -167000)):
    part("Tower", x, y, 0, 1.0, (7800, 7800), True)
for k in range(4):
    house("Shed2", "Slate", 180000 + k * 4400, -172000, 0.0)
house("Slab9", "Raw", 200000, -180000, 0.0)
strip("tar", road_x(-176500, 1), -176500, 200000, -176500, 800)
for x, y0, n in ((165000, -72000, 13), (30000, -353000, 7)):
    for k in range(n + 1):
        part("Pylon", x, y0 - k * 20000, 0, 1.0, (700, 700), True)
        if k:
            out["parts"].append(("Span", x, y0 - k * 20000, 0.0, 1.0))

# --- from Sandton to Centurion -------------------------------------------------------
# A small airfield.
ry = -364000
strip("tar", 128000, ry, 212000, ry, 1900)
strip("tar", 150000, ry - 4200, 196000, ry - 4200, 900)
for x in (151000, 173000, 195000):
    strip("tar", x, ry - 4200, x, ry - 900, 900)
strip("tar", road_x(ry - 9000, 1), ry - 9000, 196000, ry - 9000, 700)
for k in range(28):
    out["strips"].append(("white", 130500 + k * 3000, ry, 1500, 40, 0.0, 8.0))
for x in (129000, 211000):
    for k in range(8):
        out["strips"].append(("white", x, ry - 700 + k * 200, 1600, 90, 0.0, 8.0))
for k in range(5):
    house("Shed2", ("Pale", "Slate", "Raw", "Blue", "Pale")[k], 155000 + k * 6000, ry - 6900, 180.0, must=True)
for k in range(8):
    part("PlaneBlue" if k % 3 == 1 else "Plane", 154000 + k * 4700, ry - 4900, 80 + rng.uniform(-12, 12))      # on the apron
part("Plane", 134000, ry - 200, 0.0)
out["signs"].append(("GRAND HIGHVELD AIRFIELD", 167000, ry - 5690, 560, 90.0, 210))

# Fill up, on both sides of the N1 as it leaves Sandton.
for side, x in ((-1, road_x(-362000) - 3300), (1, road_x(-362000, 1) + 3300)):
    strip("tar", x, -366500, x, -357500, 3600)
    take(box(x - 2200, -367000, x + 2200, -357000))
    out["parts"].append(("Canopy", round(x), -362000, 90.0, 1.0))
    mx = x + side * 4700
    house("Mall1", "Cream", mx, -362000, 90.0 if side < 0 else -90.0, must=True)
    for dy in (-365900, -358100):
        strip("tar", x - side * 3500, dy, x - side * 1500, dy, 1100)

# The river, from the west edge down to Sandton, with reeds.
river = [(-66000, -379000), (-48000, -374500), (-30000, -377000), (-12000, -372000), (6000, -374000), (22000, -366000), (34000, -358500), (40000, -346500)]
for (a, b), (c, d) in zip(river, river[1:]):
    strip("water", a, b, c, d, 2000, 3.0)
    n = int(math.dist((a, b), (c, d)) / 420)
    for k in range(n):
        t, s = rng.random(), rng.choice((-1, 1)) * rng.uniform(1050, 1500)
        m = math.dist((a, b), (c, d))
        out["plants"].append((rng.choice(("Veld1", "Veld2", "Veld2")), round(a + (c - a) * t - (d - b) / m * s), round(b + (d - b) * t + (c - a) / m * s), rng.uniform(1.0, 2.0)))

# A farm, its track from the N1, cattle and a windpump.
strip("dirt", road_x(-384000), -384000, 20000, -414000, 500)
strip("dirt", 20000, -414000, -14000, -432000, 500)
house("Home4", "White", -17000, -436000, 0.0, must=True)
house("Shed1", "Raw", -22500, -433000, 90.0, must=True)
house("Shed3", "Pale", -10500, -437500, 0.0, must=True)
part("Windpump", -20000, -428000, 20.0, 1.0, (1800, 900), True)
part("Windpump", -46000, -455000, -60.0, 1.0, (1800, 900), True)
for cx, cy, n in ((-24000, -421000, 12), (-40000, -450000, 14), (12000, -446000, 10)):
    for _ in range(n):
        part(rng.choice(("Cow", "Cow", "CowDark")), cx + rng.gauss(0, 2600), cy + rng.gauss(0, 2200), rng.uniform(0, 360), rng.uniform(0.85, 1.05), (420, 420))
for k in range(16):
    out["plants"].append(("Gum", -30000 + k * 1100, -441500, rng.uniform(0.9, 1.3)))

# Midrand: the mosque beside the N1, and business parks.
part("Mosque", 139000, -437000, 0.0, 1.0, (4600, 4600), True)
strip("tar", 139000, -440200, road_x(-440200), -440200, 800)
take(box(135500, -434000, 142500, -433400))


def business(y, x0, x1):
    x = x0 + 3200
    while x < x1 - 4500:
        for s in (-1, 1):
            mesh = rng.choice(("Shed2", "Slab3", "Slab3", "Slab5", "Fin6", "Shed1", "Shed2"))
            coat = rng.choice(("Raw", "Pale", "Blue", "Slate") if mesh.startswith("Shed") else ("White", "Pale", "Cream"))
            house(mesh, coat, x, y + s * (1500 + tp.SIZE[mesh][1] / 2), 180.0 if s < 0 else 0.0)
            out["plants"].append((rng.choice(("Plane", "Jacaranda", "Palm")), round(x + 2700), round(y + s * 900), rng.uniform(0.6, 0.9)))
        x += 5600


lanes(146000, None, [-462000, -473000, -484000, -495000], business)
strip("tar", 146000, -495000, 146000, -462000, 620)
part("Reservoir", 52000, -395000, 0, 1.0, (2200, 2200), True)
part("Reservoir", -52000, -100000, 0, 1.0, (2200, 2200), True)

# --- hills -----------------------------------------------------------------------------
# The yellow ones are what the gold came out of, and they can be driven up; the brown ones have rocks on top.
for x, y, w, d, h, mat in ((196000, -95000, 30000, 21000, 5600, "mine"), (192000, -225000, 32000, 24000, 6000, "mine"), (130000, -146000, 26000, 19000, 4600, "mine"), (186000, -300000, 30000, 22000, 5200, "mine"),
                           (82000, -415000, 30000, 24000, 3600, "ground"), (70000, -490000, 34000, 26000, 4200, "ground"), (-34000, -500000, 32000, 26000, 4000, "ground"), (-38000, -357000, 20000, 15000, 2600, "ground"), (8000, -485000, 24000, 18000, 3000, "ground")):
    g = Point(0, 0).buffer(1.0)
    hill = Polygon([(x + a * w / 2, y + b * d / 2) for a, b in g.exterior.coords])
    if not take(hill):
        print("HILL does not fit", x, y)
        continue
    out["cones"].append((mat, x, y, w, d, h))
    if mat == "ground":
        for k in range(9):
            t, r = rng.uniform(0, 2 * math.pi), rng.uniform(0.1, 0.75)
            out["parts"].append(("Rocks", round(x + math.cos(t) * r * w / 2), round(y + math.sin(t) * r * d / 2), round(rng.uniform(0, 360)), round(rng.uniform(0.5, 1.2), 2), round(h * (1 - r) - 60)))

# --- boards beside the road ----------------------------------------------------------------
TEXTS = [("EGOLI LAGER", "Earned underground"), ("KWIK-KOS", "Next stop, both sides"), ("BLUE CRANE BANK", "We keep the change"), ("VOTE", "You know who"), ("HIGHVELD TYRES", "Potholes love us"), ("JABU'S PANEL BEATERS", "We saw what you did"),
         ("FAST TRAIN", "Joburg - Sandton - Centurion"), ("MAUDE STREET EXOTICS", "You have arrived"), ("LENCHEN ARMS", "Centurion"), ("GRAND HIGHVELD AIRFIELD", "Learn to fly")]
spots = []
for g in ROUTE.geoms if hasattr(ROUTE, "geoms") else [ROUTE]:
    u = 14000.0
    while u < g.length - 9000:
        spots.append((g, u))
        u += 26000.0
for k, (g, u) in enumerate(spots):
    a, b, c = g.interpolate(u), g.interpolate(u - 300), g.interpolate(u + 300)
    m = math.dist((b.x, b.y), (c.x, c.y))
    way = ((c.x - b.x) / m, (c.y - b.y) / m)
    go = way if k % 2 else (-way[0], -way[1])          # on the left of whoever reads it
    x, y = a.x + go[1] * 3300, a.y - go[0] * 3300
    yaw = math.degrees(math.atan2(go[0], -go[1])) + 180.0
    if take(tp.turned(x, y, yaw, 1400, 400)):
        out["boards"].append((round(x), round(y), round(yaw, 1), *TEXTS[k % len(TEXTS)]))

# --- what grows ------------------------------------------------------------------------------
x0, y0, x1, y1 = WORLD.bounds
n = 0
while n < 1500:
    x, y = rng.uniform(x0, x1), rng.uniform(y0, y1)
    clump = rng.choice((1, 1, 2, 4, 6))
    kind = rng.choice(("Gum", "Gum", "WildFig", "Plane"))
    for _ in range(clump):
        gx, gy = x + rng.gauss(0, 700), y + rng.gauss(0, 700)
        if free(Point(gx, gy).buffer(260)):
            out["plants"].append((kind, round(gx), round(gy), rng.uniform(0.7, 1.35)))
            n += 1
n = 0
while n < 5200:
    x, y = rng.uniform(x0, x1), rng.uniform(y0, y1)
    for _ in range(7):
        gx, gy = x + rng.gauss(0, 500), y + rng.gauss(0, 500)
        if free(Point(gx, gy).buffer(90)):
            out["plants"].append((rng.choice(("Veld1", "Veld1", "Veld2")), round(gx), round(gy), rng.uniform(0.8, 1.7)))
            n += 1

# Where the long grass may stand, in squares of eight metres (ARANDVeldGrass).
import numpy as np
import shapely
SIDE = 800
busy = unary_union([g for c in taken.values() for g in c if g.area > 1e5] + TOWNS + [OLD, TAR.buffer(150)])
shapely.prepare(busy)
cols, rows = int((x1 - x0) / SIDE), int((y1 - y0) / SIDE)
gx, gy = np.meshgrid(x0 + (np.arange(cols) + 0.5) * SIDE, y0 + (np.arange(rows) + 0.5) * SIDE)
open_ = ~shapely.intersects_xy(busy.buffer(250), gx.ravel(), gy.ravel()) & shapely.contains_xy(WORLD, gx.ravel(), gy.ravel())
out["ground"] = {"bits": [int(v) for v in np.packbits(open_, bitorder="little")], "across": cols, "corner": [x0, y0], "side": SIDE}
ring = list(WORLD.exterior.coords)
out["edge"] = [(*a, *b) for a, b in zip(ring, ring[1:])]
out["world"] = [list(c) for c in ring]
json.dump(out, open(os.path.join(tp.OUT, "Veld.json"), "w", encoding="utf-8"), separators=(",", ":"))
count = {}
for q in out["parts"]:
    count[q[0]] = count.get(q[0], 0) + 1
print("VELD", {k: len(v) for k, v in out.items()}, count)

if __name__ == "__main__":
    from PIL import Image, ImageDraw
    k = 1900.0 / (y1 - y0)
    im = Image.new("RGB", (int((x1 - x0) * k), 1900), (150, 135, 80))
    d = ImageDraw.Draw(im)
    px = lambda q: ((q[0] - x0) * k, (q[1] - y0) * k)
    for g in TOWNS + [OLD]:
        d.polygon([px(q) for q in g.exterior.coords], fill=(120, 120, 120))
    for mat, x, y, w, dd, h in out["cones"]:
        a, b = px((x - w / 2, y - dd / 2)), px((x + w / 2, y + dd / 2))
        d.ellipse([*a, *b], fill=(220, 190, 70) if mat == "mine" else (110, 90, 50))
    for mat, x, y, l, w, yaw, _ in out["strips"]:
        d.polygon([px(q) for q in tp.turned(x, y, yaw, l, w).exterior.coords], fill={"tar": (50, 50, 55), "dirt": (120, 80, 50), "water": (60, 110, 170), "grass": (60, 130, 50), "white": (255, 255, 255)}[mat])
    for kind, x, y, kk in out["plants"]:
        q = px((x, y))
        d.point(q, fill=(40, 90, 30))
    for g in TAR.geoms if hasattr(TAR, "geoms") else [TAR]:
        d.polygon([px(q) for q in g.exterior.coords], fill=(30, 30, 30))
    for mesh, _, x, y, yaw, kk in out["buildings"]:
        d.polygon([px(q) for q in tp.turned(x, y, yaw, tp.SIZE[mesh][0], tp.SIZE[mesh][1]).exterior.coords], fill=(190, 80, 60))
    for q in out["parts"]:
        p = px(q[1:3])
        r = 5 if q[0] in ("Tower", "Mosque") else 1.5
        d.ellipse([p[0] - r, p[1] - r, p[0] + r, p[1] + r], fill=(255, 255, 255) if r > 2 else (30, 30, 160))
    for s in out["stations"]:
        p = px(s[1:3])
        d.ellipse([p[0] - 5, p[1] - 5, p[0] + 5, p[1] + 5], fill=(255, 210, 0))
    im.save(os.path.join(tp.OUT, "Veld.png"))
