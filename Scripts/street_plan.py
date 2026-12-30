# Where the street furniture stands. Pure Python, no Unreal calls: city_blocks.py and
# make_marshalltown.py hand it every block and every stretch of road, and get back lists of
# things with a place, a turn and, for pictures, a size. Units are centimetres, north is -Y,
# and cars keep left. The front of a thing is -Y before it is turned.
import math
import random

import street_kit

KERB = 14.0
NEWS_HIGH = 118.0      # the bottom of a headline board on its lamp post


class Street:
    def __init__(self):
        self.things = {}       # kind: [(x, y, z, yaw, scale, numbers)]
        self.cards = {}        # how far they are drawn: [(x, y, z, yaw, pitch, roll, w, h, (u0, v0, u1, v1))]
        self.spots = []        # kind, x, y, z, yaw: somebody stands here
        self.rng = random.Random(1994)

    def put(self, kind, x, y, yaw=0.0, z=KERB, scale=1.0, numbers=()):
        self.things.setdefault(kind, []).append((x, y, z, yaw, scale, numbers))

    def lay(self, cell, x, y, yaw=0.0, z=KERB + 0.8, scale=1.0, cull=6000):
        """On the ground, its top pointing to -Y before it is turned."""
        w, h, uv = street_kit.picture(cell)
        self.cards.setdefault(cull, []).append((x, y, z + 0.02 * self.rng.randrange(20), yaw, 0.0, 0.0, w * scale, h * scale, uv))

    def hang(self, cell, x, y, z, yaw, scale=1.0, cull=4500):
        """On a wall that looks to -Y before it is turned: x, y, z is the middle of the picture's foot."""
        w, h, uv = street_kit.picture(cell)
        # The card lies on its back with its top to -Y. Rolled over and turned about it stands and looks along -Y; its middle is half its height up.
        self.cards.setdefault(cull, []).append((x, y, z + h * scale * 50.0, yaw + 180.0, 0.0, 90.0, w * scale, h * scale, uv))


# How busy a stretch of pavement is, by part of town: chances for each side of a block.
MIX = {
    #               stalls  bins  bench  box   shelter wheelie trolley skip  works  litter posters
    "Marshalltown": (1.5, 1.2, 0.35, 0.30, 0.30, 0.10, 0.25, 0.05, 0.10, 2.0, 1.5),
    "Braamfontein": (1.1, 1.0, 0.45, 0.30, 0.35, 0.15, 0.15, 0.05, 0.10, 1.4, 1.6),
    "Hillbrow": (1.9, 0.6, 0.10, 0.30, 0.25, 0.60, 0.40, 0.20, 0.15, 3.6, 1.8),
    "Maboneng": (1.0, 0.8, 0.55, 0.25, 0.20, 0.30, 0.20, 0.10, 0.10, 1.2, 1.4),
    "Fordsburg": (1.4, 0.7, 0.15, 0.30, 0.25, 0.50, 0.30, 0.10, 0.10, 2.2, 1.4),
    "Parktown": (0.05, 0.10, 0.05, 0.30, 0.12, 0.80, 0.10, 0.10, 0.08, 0.3, 0.2),
    "CityDeep": (0.35, 0.25, 0.0, 0.35, 0.12, 0.25, 0.55, 0.45, 0.15, 2.4, 0.4),
    "Sandton": (0.22, 1.3, 0.60, 0.30, 0.30, 0.05, 0.12, 0.03, 0.14, 0.4, 0.6),
    "Centurion": (0.35, 0.9, 0.35, 0.30, 0.30, 0.15, 0.15, 0.05, 0.12, 0.8, 0.8),
}
STALLS = {
    "Marshalltown": ("Fruit", "Fruit", "Sweets", "Sweets", "Phones", "Mielies", "Hair"), "Braamfontein": ("Sweets", "Fruit", "Phones", "Phones"), "Hillbrow": ("Fruit", "Sweets", "Phones", "Hair", "Mielies", "Mielies"),
    "Maboneng": ("Fruit", "Phones", "Sweets"), "Fordsburg": ("Fruit", "Fruit", "Phones", "Sweets"), "Parktown": ("Fruit",), "Sandton": ("Phones", "Fruit"), "Centurion": ("Fruit", "Sweets", "Phones"), "CityDeep": ("Sweets", "Mielies", "Fruit"),
}
LONG = {"StallFruit": 300, "StallSweets": 220, "StallPhones": 200, "StallHair": 320, "StallMielies": 200, "Bench": 190, "Substation": 170, "Shelter1": 440, "Shelter2": 440, "Shelter3": 440, "Bin": 70, "Wheelie": 80, "WheelieBlack": 80,
        "Trolley": 170, "Skip": 380, "Digging": 330, "Postbox": 60, "RankSign": 40, "Sixty": 40, "NoStopping": 40}


def block(p, box, area, posts=(), trees=(), busy=1.0, keep=()):
    """The pavement round one block. posts and trees: x, y of what is there already. keep: x, y, radius of what must stay open (a shop door)."""
    x0, y0, x1, y1 = box
    pavement(p, [((x0, y0), (1, 0), (0, -1), 0.0, x1 - x0), ((x1, y0), (0, 1), (1, 0), 90.0, y1 - y0), ((x1, y1), (-1, 0), (0, 1), 180.0, x1 - x0), ((x0, y1), (0, -1), (-1, 0), 270.0, y1 - y0)],
             area, posts, trees, busy, keep)


def pavement(p, sides, area, posts=(), trees=(), busy=1.0, keep=()):
    """Stretches of pavement: where each starts at the kerb, the way along it, the way out to the road, the turn that makes a front look at the road, how long it is."""
    r = p.rng
    mix = MIX.get(area, MIX["Braamfontein"])
    for (sx, sy), (ax, ay), (ox, oy), yaw, long_ in sides:
        def at(u, inset):
            return sx + ax * u - ox * inset, sy + ay * u - oy * inset
        taken = []
        for x, y in list(posts) + list(trees):
            u, inset = (x - sx) * ax + (y - sy) * ay, -((x - sx) * ox + (y - sy) * oy)
            if -50 < inset < 320 and 0 < u < long_:
                taken.append((u - 65, u + 65))
        for x, y, rad in keep:
            u, inset = (x - sx) * ax + (y - sy) * ay, -((x - sx) * ox + (y - sy) * oy)
            if inset < 900 and -rad < u < long_ + rad:
                taken.append((u - rad, u + rad))

        def room(wide, lo=560.0):
            for _ in range(24):
                u = r.uniform(lo, long_ - lo)
                if all(u + wide / 2 < a or u - wide / 2 > b for a, b in taken):
                    taken.append((u - wide / 2 - 40, u + wide / 2 + 40))
                    return u
            return None

        def some(chance):
            chance *= busy * long_ / 5600.0
            return int(chance) + (r.random() < chance % 1)

        for _ in range(1 if r.random() < mix[4] * busy else 0):
            kind = r.choice(("Shelter1", "Shelter2", "Shelter3"))
            u = room(LONG[kind], 900)
            if u is not None:
                p.put(kind, *at(u, 125), yaw)
                for k in range(r.randint(1, 2)):
                    p.spots.append(("Waiting", *at(u - 110 + 130 * k, 88 - 26 * k), KERB, yaw - 90 + r.uniform(-60, 60)))
        for _ in range(some(mix[0])):
            what = r.choice(STALLS[area if area in STALLS else "Braamfontein"])
            kind = "Stall" + what
            u = room(LONG[kind])
            if u is None:
                continue
            # The table looks at the pavement, and whoever sells stands with their back to the traffic. The salon looks at the road.
            if what == "Hair":
                p.put(kind, *at(u, 172), yaw)
                p.spots.append(("Hair", *at(u - 8, 205), KERB, yaw - 90))
            else:
                p.put(kind, *at(u, 150), yaw + 180)
                p.spots.append((what, *at(u + (0 if what != "Fruit" else 46), 82), KERB, yaw + 90))
            if r.random() < 0.7:
                p.lay(r.choice(("litter1", "litter2")), *at(u + r.uniform(-160, 160), r.uniform(40, 230)), r.uniform(0, 360), scale=r.uniform(0.7, 1.1), cull=3800)
        for chance, kinds, inset, turn in ((mix[1], ("Bin",), 78, 0), (mix[2], ("Bench",), 120, 180), (mix[3], ("Substation",), 128, 180), (mix[5], ("Wheelie", "Wheelie", "WheelieBlack"), 96, 0),
                                           (mix[6], ("Trolley",), 130, 90), (0.10, ("Postbox",), 90, 0), (0.10, ("Sixty",), 60, 90), (0.16, ("NoStopping",), 60, 90)):
            for _ in range(some(chance)):
                kind = r.choice(kinds)
                u = room(LONG[kind])
                if u is not None:
                    p.put(kind, *at(u, inset), yaw + turn + (r.uniform(-8, 8) if turn != 180 else 0))
        if r.random() < mix[8] * busy:
            u = room(420)
            if u is not None:
                p.put("Digging", *at(u, 150), yaw)
                for k in (-1, 1):
                    p.put("Barrier", *at(u + 165 * k, 150), yaw + 90)
                for k in range(3):
                    p.put("Cone", *at(u - 130 + 130 * k, 34), yaw)
                p.put("Works", *at(u + 230, 90), yaw + 90)
        if area == "Parktown" and r.random() < 0.22:        # somebody is paid to sit here and lift a hand at every car
            u = room(420, 700)
            if u is not None:
                p.put("Hut", *at(u, 170), yaw)
                p.spots.append(("Guard", *at(u + 130, 150), KERB, yaw - 90))
        for _ in range(some(mix[9])):
            u = r.uniform(200, long_ - 200)
            p.lay(r.choice(("litter1", "litter2", "leaves", "leaves")), *at(u, r.uniform(30, 420)), r.uniform(0, 360), scale=r.uniform(0.6, 1.25), cull=3800)
        if r.random() < 0.10 * busy and area in ("Marshalltown", "Hillbrow", "Fordsburg"):
            p.lay("chalk", *at(r.uniform(900, long_ - 900), 380), yaw, cull=3000)
        for k in range(int(long_ // 1900)):         # drains in the gutter
            p.lay("drain", *at((k + 0.5) * long_ / int(long_ // 1900), -36), yaw, z=2.4, cull=4000)
        # Paper on the lamp posts: a headline on the side people come from, and whoever else has something to sell.
        for x, y in posts:
            u, inset = (x - sx) * ax + (y - sy) * ay, -((x - sx) * ox + (y - sy) * oy)
            if not (40 < inset < 140 and 150 < u < long_ - 150):
                continue
            n = r.random()
            if n < 0.30 * mix[10]:
                for s in ((1, -1) if r.random() < 0.4 else (r.choice((1, -1)),)):       # looks along the pavement
                    bx, by = x + ax * 11.0 * s, y + ay * 11.0 * s
                    face = math.degrees(math.atan2(ay * s, ax * s))                     # the way it looks
                    p.put("Newsboard", bx, by, face + 90, KERB + NEWS_HIGH)
                    p.spots.append(("Board", bx + ax * s * 1.0, by + ay * s * 1.0, KERB + NEWS_HIGH + 31, face))
            elif n < 0.62 * mix[10]:
                s = r.choice((1, -1))
                face = math.degrees(math.atan2(ay * s, ax * s))
                p.hang(r.choice(("party1", "party2", "healer1", "healer2", "gig", "missing")), x + ax * 10.0 * s, y + ay * 10.0 * s, KERB + r.uniform(110, 165), face + 90, cull=3600)


def crossing(p, x, y, ways, robots, offset, rows, area):
    """One junction. ways: which of east, south, west, north there are. rows: the numbers of the two streets."""
    r = p.rng
    for k, (sx, sy, yaw) in enumerate(((1, -1, 90.0), (1, 1, 180.0), (-1, 1, 270.0), (-1, -1, 0.0))):       # NE, SE, SW, NW: near head to -X before it is turned
        near = {0: 3, 1: 0, 2: 1, 3: 2}[k]           # the street whose traffic stops at this corner
        far = {0: 2, 1: 3, 2: 0, 3: 1}[k]
        px, py = x + sx * 872, y + sy * 872
        if robots and (ways[near] or ways[far]):
            p.put("Robot", px, py, yaw, KERB, 1.0, (offset,))
        elif not robots and sum(ways) >= 3 and ways[near]:
            # A stop sign looks at whoever is coming.
            p.put("Stop", px, py, {3: 0.0, 0: 90.0, 1: 180.0, 2: 270.0}[near])
        if k == 1 or (k == 3 and r.random() < 0.4):
            p.put("StreetName", x + sx * 935, y + sy * 935, 0.0, KERB, 1.0, (float(rows[0]), float(rows[1])))
        if area in ("Marshalltown", "Braamfontein", "Maboneng") and r.random() < 0.55:
            for t in (330, 480, 630):
                p.put("Bollard", x + sx * (800 + t), y + sy * 838, 0.0)
                p.put("Bollard", x + sx * 838, y + sy * (800 + t), 0.0)
    if r.random() < 0.5:
        p.lay("manhole", x + r.uniform(-300, 300), y + r.uniform(-300, 300), r.uniform(0, 360), z=2.2, cull=4500)


def road(p, x0, y0, x1, y1, across, crossed, area, robots):
    """One stretch between two junctions: zebras and stop lines at its ends, bays along its sides, and what years of weather did. crossed: is there a junction at the start, at the end."""
    r = p.rng
    long_ = (x1 - x0) if across else (y1 - y0)

    def at(u, side):          # along it, and to the right of the way it runs (south of a street that runs east)
        return (x0 + u, y0 + side) if across else (x0 - side, y0 + u)
    lie = 90.0 if across else 0.0           # turns a picture whose top is north so that its top lies along the street
    for end, there in ((0, crossed[0]), (1, crossed[1])):
        if not there:
            continue
        u = 800 + 235 if end == 0 else long_ - 800 - 235
        for side in (-390, 390):
            p.lay("zebra", *at(u, side), lie, z=2.0, cull=9000)
        # Traffic arrives at this end keeping left: going up the stretch on its left, coming down on the other.
        s = 1 if end == 0 else -1
        u = 800 + 500 if end == 0 else long_ - 800 - 500
        p.lay("stopline", *at(u, 290 * s), lie, z=2.0, cull=8000)
        if robots[end] and r.random() < 0.7:
            u = 800 + 1000 if end == 0 else long_ - 800 - 1000
            p.lay(r.choice(("ahead", "ahead", "left", "right")), *at(u, 330 * s), {(True, 0): -90.0, (True, 1): 90.0, (False, 0): 0.0, (False, 1): 180.0}[(across, end)], z=2.0, cull=7000)
    k = 0
    while 1750 + 640 * k - 320 < long_ - 1700:       # parking bays, where ARANDTraffic stands its parked cars
        u = 1750 + 640 * k - 320
        for s in (-1, 1):
            if area != "Parktown":
                p.lay("bay", *at(u, 690 * s), (-90.0 if across else 0.0) if s > 0 else (90.0 if across else 180.0), z=2.0, cull=4800)
        k += 1
    rough = {"CityDeep": 2.4, "Hillbrow": 1.8, "Fordsburg": 1.6, "Parktown": 0.7}.get(area, 1.1)
    for cell, chance, cull in (("patch", 0.9, 7000), ("cracks", 1.2, 5500), ("oil", 1.6, 4500), ("hole", 0.55 * rough, 6000), ("manhole", 0.8, 4500)):
        n = chance * long_ / 7200.0 * (rough if cell in ("patch", "cracks") else 1)
        for _ in range(int(n) + (r.random() < n % 1)):
            p.lay(cell, *at(r.uniform(1500, long_ - 1500), r.choice((-1, 1)) * r.uniform(60, 470)), r.uniform(0, 360) if cell != "patch" else lie, z=2.0, scale=r.uniform(0.7, 1.25) if cell != "manhole" else 1.0, cull=cull)


def wall(p, x, y, sx, sy, high, area, outside):
    """A garden or factory wall from its middle and size: wire on top, notices on the side people see. outside: the way out to the street."""
    r = p.rng
    along = (1, 0) if sx > sy else (0, 1)
    long_ = max(sx, sy)
    n = int(long_ // 200)
    if n and r.random() < {"Parktown": 0.45, "CityDeep": 0.95}.get(area, 0.5):
        for k in range(n):
            u = -long_ / 2 + long_ * (k + 0.5) / n
            p.put("Razor", x + along[0] * u, y + along[1] * u, 0.0 if along[0] else 90.0, KERB + high, 1.0)
    if outside and long_ > 260:
        ox, oy = outside
        t = min(sx, sy) / 2 + 1.0
        yaw = math.degrees(math.atan2(oy, ox)) + 90
        for cell, chance in (("armed", 0.6 if area == "Parktown" else 0.15), ("camera", 0.2), ("forsale", 0.10 if area == "Parktown" else 0.0), ("paste", 0.0 if area == "Parktown" else 0.5), ("tag%d" % r.randint(1, 4), 0.05 if area == "Parktown" else 0.4)):
            w, h, _ = street_kit.picture(cell)
            if r.random() < chance and long_ > w * 100 + 60 and high > h * 100 + 10:
                u = r.uniform(-long_ / 2 + w * 50 + 20, long_ / 2 - w * 50 - 20)
                p.hang(cell, x + along[0] * u + ox * t, y + along[1] * u + oy * t, KERB + r.uniform(8, max(9, min(90, high - h * 100 - 6))), yaw, cull=6000 if w > 1.5 else 3600)


def poles(p, across, line, crossings):
    """A power line along the edge of a street that runs east (across) or south, from the first of these crossings to
    the last: a pole at every corner and about every 24 metres in between, and the wires over the side streets."""
    at = []
    for a, b in zip(crossings, crossings[1:]):
        a, b = a + 1010.0, b - 1010.0
        n = max(1, round((b - a) / 2400.0))
        at += [a + (b - a) * k / n for k in range(n + 1)]
    yaw = 0.0 if across else 90.0
    for k, u in enumerate(at):
        x, y = (u, line) if across else (line, u)
        p.put("PoleBox" if k % 5 == 2 else "Pole", x, y, yaw + 90)
        if k + 1 < len(at):
            p.put("Wires", x, y, yaw, scale=((at[k + 1] - u) / 2400.0, 1.0, 1.0))


def building(p, name, x, y, yaw, w, d, top, area, sides):
    """Boards on roofs, murals and tags on blank walls. sides: which local sides look at a street."""
    r = p.rng
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))

    def turn(u, v):
        return x + u * c - v * s, y + u * s + v * c
    shed = name.startswith("Shed")
    if not shed and top > 1500 and r.random() < 0.16 and w > 1500:
        px, py = turn(0, -d / 2 + 260)
        p.put("Billboard%d" % r.randint(1, 4), px, py, yaw, top + 4)
    # What shows no windows to anybody gets painted: the ends of a shed, the back of a shop.
    for u, v, turned, wide in ((0, d / 2 + 2, 180.0, w), (-w / 2 - (16 if shed else 2), 0, 270.0, d)) + (((w / 2 + 16, 0, 90.0, d),) if shed else ()):
        px, py = turn(u, v)
        if shed and u and r.random() < 0.45:
            p.hang("mural%d" % r.randint(1, 4), px, py, KERB + 30, yaw + turned, scale=0.55, cull=20000)
        elif area in ("Hillbrow", "Fordsburg", "Maboneng", "Braamfontein", "CityDeep") and r.random() < 0.55:
            q = r.uniform(-wide / 2 + 260, wide / 2 - 260)
            px, py = turn(u + (q if v else 0), v + (q if u else 0))
            p.hang(r.choice(("tag1", "tag2", "tag3", "tag4", "paste")), px, py, KERB + r.uniform(20, 100), yaw + turned, scale=r.uniform(0.7, 1.2), cull=6000)


def lot(p, x, y, yaw, w, d, area):
    """A gap in the row where a building was: somebody charges for parking, and the wall at the back belongs to the painters."""
    r = p.rng
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))

    def turn(u, v):
        return x + u * c - v * s, y + u * s + v * c
    high = 560.0
    big = min(w - 160, 1000) / 1000.0
    p.hang("mural%d" % r.randint(1, 4), *turn(0, d / 2 - 62), KERB + 6, yaw, scale=min(big, 0.54), cull=22000)
    for k in range(2):
        p.hang("tag%d" % r.randint(1, 4), *turn((-1, 1)[k] * w * 0.36, d / 2 - 61), KERB + 40, yaw, scale=0.8, cull=9000)
    for k in range(int(w // 520)):
        p.lay("bay", *turn(-w / 2 + 260 + 520 * k, d / 2 - 560), yaw, z=KERB + 3.4, cull=4800)
    for _ in range(3):
        p.lay(r.choice(("oil", "litter1", "litter2", "cracks", "leaves")), *turn(r.uniform(-w * 0.4, w * 0.4), r.uniform(-d * 0.35, d * 0.3)), r.uniform(0, 360), z=KERB + 3.2)
    if r.random() < 0.5:
        p.put("Skip", *turn(w * 0.30, d * 0.22), yaw + 90)
    else:
        p.put("Trolley", *turn(-w * 0.34, d * 0.26), yaw + 30)
    p.put("Hut", *turn(-w / 2 + 150, -d / 2 + 150), yaw)
    p.spots.append(("Guard", *turn(-w / 2 + 290, -d / 2 + 110), KERB + 3, yaw - 90))
    p.put("Boom", *turn(-w / 2 + 330, -d / 2 + 60), yaw)
    return high
