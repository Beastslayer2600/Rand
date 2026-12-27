# What stands on every block outside Marshalltown: which buildings, which way they face, the
# garden walls, trees, kerbs and lamps. Pure Python, no Unreal calls, so the plan can be
# checked outside the editor (run this file). make_marshalltown.py puts it on the map; the
# streets themselves come from Source/RAND/RANDCity. Units are centimetres, north is -Y.
import math
import random

KERB = 14.0
SETBACK = 610.0        # kerb to shopfront, as in the middle of town
CORNER = 2100.0        # a corner building is this square
ROW, DEEP = 2700.0, 1900.0
TURN = {(1, -1): 0, (1, 1): 90, (-1, 1): 180, (-1, -1): 270}   # a corner building's shops face -Y and +X

# Footprints, for the check below and for spacing: width, depth, height.
HOMES = {"Home1": (1500, 1250), "Home2": (1850, 1350), "Home3": (1450, 1300), "Home4": (2050, 1200)}
SHEDS = {"Shed1": (2700, 1900), "Shed2": (4200, 2400), "Shed3": (2000, 2000)}

CORNERS_IN = {
    "Braamfontein": ["Deco6", "Brick8", "Grid8", "Ribbon6", "Ribbon10", "Glass16", "Deco10", "Grid13"],
    "Hillbrow": ["Brick8", "Grid13", "Deco10", "Ribbon10", "Brick5", "Grid8", "Brick8"],
    "Maboneng": ["Brick3", "Deco2", "Deco4", "Brick5", "Brick1", "Deco1", "Brick3"],
    "Fordsburg": ["Deco1", "Deco2", "Brick1", "Brick3", "Deco4", "Deco1"],
}
ROWS_IN = {
    "Braamfontein": ["Row7", "Row9", "Row12", "Row15", "Row5"], "Hillbrow": ["Row9", "Row12", "Row15", "Row24", "Row7", "Row9"],
    "Maboneng": ["Row2", "Row3", "Row5", "Row4"], "Fordsburg": ["Row1", "Row2", "Row3", "Row1", "Row4"],
}
# The shops he can walk into, instead of a corner building: middle of the block, corner of it, kind, name.
SHOPS = [
    ((-14400, -7200), (1, 1), "Food", "Spaza 24"), ((21600, -7200), (-1, 1), "Food", "Kasi Kitchen"), ((14400, 14700), (-1, -1), "Food", "Two Sisters Cafe"),
    ((-14400, 22500), (1, 1), "Food", "Depot Canteen"),
    ((-14400, 0), (1, -1), "Medic", "Ubuntu Pharmacy"), ((14400, -14400), (-1, 1), "Medic", "Hillbrow Day & Night Pharmacy"),
    ((-14400, 7200), (1, -1), "Guns", "Fordsburg Arms"), ((14400, 22500), (-1, 1), "Guns", "Eastside Arms"),
    ((0, -14400), (-1, 1), "Clothes", "Nkosi Tailors"), ((14400, 7200), (-1, 1), "Clothes", "Loft Thread Co"),
    ((14400, 0), (-1, -1), "Dealer", "Rissik Motors"), ((-21600, 0), (1, -1), "Dealer", "Ferreira Exotics"),
    ((-14400, 14700), (1, -1), "Workshop", "Bra Solly's Workshop"), ((0, -21600), (1, 1), "Workshop", "Smit Street Tyre & Exhaust"),
]
PLOT, PLOT_HALF = (-14400.0, -21600.0), 2350.0        # where he builds his own house: the middle, and out to the wall


class Plan:
    def __init__(self):
        self.buildings = []     # mesh, x, y, z, yaw, (sx, sy, sz), area
        self.shops = []         # kind, name, x, y, yaw
        self.pavements = []     # x0, y0, x1, y1
        self.floors = []        # surface, x0, y0, x1, y1, thickness over the pavement
        self.lamps = []         # x, y, lit
        self.trees = []         # kind, x, y, scale, yaw
        self.shrubs = []        # kind, x, y, scale
        self.walls = []         # surface, x, y, sx, sy, height (standing on the pavement)
        self.kerbs = []         # x, y, sx, sy
        self.containers = []    # number, x, y, z, yaw
        self.lots = []          # x, y, yaw, width, depth, area: a gap in a row, with a painted wall at the back
        self.lake = None


def furnish(p, rng, block, area):
    """Kerb, pavement, lamps and street trees, the same for every block."""
    x0, y0, x1, y1 = block
    cx, cy, w, h = (x0 + x1) / 2, (y0 + y1) / 2, x1 - x0, y1 - y0
    p.pavements.append(block)
    for y in (y0 + 13, y1 - 13):
        p.kerbs.append((cx, y, w + 4, 30))
    for x in (x0 + 13, x1 - 13):
        p.kerbs.append((x, cy, 30, h - 56))
    lit = rng.randrange(2)
    for a0, a1, at, along in ((x0, x1, y0 + 90, 0), (y0, y1, x1 - 90, 1), (x0, x1, y1 - 90, 0), (y0, y1, x0 + 90, 1)):
        n = max(1, round((a1 - a0) / 3000.0))
        for k in range(n):
            u = a0 + (a1 - a0) * (k + 0.5) / n
            p.lamps.append((at, u, lit % 2 == 0) if along else (u, at, lit % 2 == 0))
            lit += 1
    kind, every = {"Parktown": ("Jacaranda", 1500), "Highveld": ("Jacaranda", 1500), "CityDeep": (None, 0), "Hillbrow": ("Plane", 3000), "Braamfontein": ("Plane", 2400), "Fordsburg": ("Palm", 3600)}.get(area, ("Jacaranda", 2700))
    for _ in range(int((w + h) / 700)):       # weeds in the cracks along the kerb
        along, side = rng.random(), rng.randrange(4)
        p.shrubs.append((rng.choice(("Weeds1", "Weeds1", "Veld2")), *[(x0 + w * along, y0 + 55), (x1 - 55, y0 + h * along), (x0 + w * along, y1 - 55), (x0 + 55, y0 + h * along)][side], rng.uniform(0.4, 0.9)))
    if kind:
        for a0, a1, at, along in ((x0, x1, y0 + 200, 0), (y0, y1, x1 - 200, 1), (x0, x1, y1 - 200, 0), (y0, y1, x0 + 200, 1)):
            u = a0 + every * 0.5
            while u < a1 - 500:
                mid = min(abs(u - (a0 + (a1 - a0) * (k + 0.5) / n)) for n in [max(1, round((a1 - a0) / 3000.0))] for k in range(n))
                if mid > 190 and rng.random() < 0.85 and u > a0 + 400:   # not on top of a lamp
                    p.trees.append((kind, *((at, u) if along else (u, at)), rng.uniform(0.55, 0.72), rng.uniform(0, 360)))
                u += every * rng.uniform(0.85, 1.15)


def town(p, rng, block, area, decks, skip=()):
    """Shops on every corner and rows between them; where the gap is too small for a row it is an alley to the yard."""
    x0, y0, x1, y1 = block
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    ix, iy = (x1 - x0) / 2 - SETBACK - CORNER / 2, (y1 - y0) / 2 - SETBACK - CORNER / 2

    def deal(kind):
        table = CORNERS_IN if kind == "corner" else ROWS_IN
        deck = decks.setdefault((area, kind), [])
        if not deck:
            deck.extend(table[area])
            rng.shuffle(deck)
        return deck.pop()

    for corner, yaw in TURN.items():
        x, y = cx + corner[0] * ix, cy + corner[1] * iy
        shop = [s for s in SHOPS if abs(s[0][0] - cx) < 10 and abs(s[0][1] - cy) < 10 and s[1] == corner]
        if shop:
            p.shops.append((shop[0][2], shop[0][3], x, y, yaw))
        elif corner not in skip:
            p.buildings.append((deal("corner"), x, y, KERB, yaw, (1, 1, 1), area))
    for side in range(4):
        free = 2 * (iy if side % 2 else ix) - CORNER
        if free < 1500:
            continue
        n = max(1, round(free / ROW))
        k = (free / n - 30) / ROW
        for i in range(n):
            u = -free / 2 + free * (i + 0.5) / n
            x, y, yaw = [(cx + u, y0 + SETBACK + DEEP / 2, 0), (x1 - SETBACK - DEEP / 2, cy + u, 90), (cx + u, y1 - SETBACK - DEEP / 2, 180), (x0 + SETBACK + DEEP / 2, cy + u, 270)][side]
            if rng.random() < {"Maboneng": 0.22, "Fordsburg": 0.16, "Hillbrow": 0.08}.get(area, 0.05):
                p.lots.append((x, y, yaw, free / n - 30, DEEP, area))
                continue
            p.buildings.append((deal("row"), x, y, KERB, yaw, (k, 1, 1), area))
    # The yard inside the big blocks: somebody parks there, somebody keeps a container there.
    dx, dy = (x1 - x0) / 2 - SETBACK - CORNER, (y1 - y0) / 2 - SETBACK - CORNER
    if dx > 1200 and dy > 1200:
        for _ in range(2):
            p.containers.append((rng.randint(1, 4), cx + rng.uniform(-dx + 500, dx - 500), cy + rng.choice((-1, 1)) * (dy - 300), KERB, rng.choice((0, 180))))
        for _ in range(3):
            p.trees.append(("WildFig", cx + rng.uniform(-dx + 400, dx - 400), cy + rng.uniform(-dy * 0.4, dy * 0.4), rng.uniform(0.7, 1.0), rng.uniform(0, 360)))


def suburb(p, rng, block):
    """Bungalows behind white walls, back to back, with a tree or two each and a gap in the wall for the car."""
    x0, y0, x1, y1 = block
    line, cy, w = 430.0, (y0 + y1) / 2, x1 - x0
    a0, a1 = x0 + line, x1 - line
    n = max(2, int((a1 - a0) // 2650))
    lot = (a1 - a0) / n
    p.floors.append(("grass", x0 + line, y0 + line, x1 - line, y1 - line, 4))
    skin = lambda: rng.choice(["White", "Cream", "White", "Ochre", "Brown", "Pink"])
    for x in (a0, a1):
        p.walls.append((skin(), x, cy, 24, y1 - y0 - 2 * line, 185))
    p.walls.append((skin(), (a0 + a1) / 2, cy, a1 - a0 - 24, 24, 185))
    for s in (-1, 1):
        front = y0 + line if s < 0 else y1 - line
        for i in range(n):
            left, paint = a0 + i * lot, skin()
            if i:
                p.walls.append((paint, left, (front + cy) / 2, 20, abs(cy - front) - 24, 185))
            gate = left + (520 if rng.random() < 0.5 else lot - 520)     # the drive
            for u0, u1 in ((left, gate - 190), (gate + 190, left + lot)):
                if u1 - u0 > 60:
                    p.walls.append((paint, (u0 + u1) / 2, front, u1 - u0, 24, 185))
            p.floors.append(("pave", gate - 150, min(front, front - s * 1500), gate + 150, max(front, front - s * 1500), 8))
            name = rng.choice(list(HOMES))
            hw, hd = HOMES[name]
            side = -1 if gate > left + lot / 2 else 1
            x = left + lot / 2 + side * min(260, max(0, lot / 2 - hw / 2 - 60))
            y = front - s * (900 + hd / 2)
            if abs(y - cy) < hd / 2 + 60:
                y = cy + s * (hd / 2 + 60)
            p.buildings.append((name, x, y, KERB + 4, 0 if s < 0 else 180, (1, 1, 1), "Parktown"))
            for u0, u1 in ((left + 90, gate - 330), (gate + 330, left + lot - 90)):      # a hedge behind the garden wall, or bougainvillea over it
                u, what = u0, rng.choice(("Hedge1", "HedgeBloom", "Shrub2", None))
                while what and u < u1 - 150:
                    p.shrubs.append((what, u + 150, front - s * 70, rng.uniform(0.9, 1.15)))
                    u += 290
            for _ in range(rng.randint(2, 5)):
                p.shrubs.append((rng.choice(("Shrub1", "Shrub2", "Aloe1", "Aloe1")), left + rng.uniform(200, lot - 200), front - s * rng.uniform(180, 760), rng.uniform(0.55, 0.95)))
            for _ in range(rng.randint(1, 2)):
                tx, ty = left + rng.uniform(300, lot - 300), front - s * rng.uniform(330, 700)
                if abs(tx - gate) > 330:
                    p.trees.append((rng.choice(["Jacaranda", "WildFig", "Plane", "Palm"]), tx, ty, rng.uniform(0.70, 0.95), rng.uniform(0, 360)))
            back = abs(cy - y) - hd / 2
            if back > 700:
                p.trees.append(("WildFig", left + rng.uniform(400, lot - 400), y - s * (hd / 2 + back * 0.55), rng.uniform(0.8, 1.1), rng.uniform(0, 360)))


def plot(p, block):
    """The one he can buy and build on: lawn and a wall, with a gap to the south for the gate (RANDGate)."""
    x0, y0, x1, y1 = block
    cx, cy = PLOT
    h = PLOT_HALF
    p.floors.append(("grass", cx - h, cy - h, cx + h, cy + h, 2))
    p.floors.append(("pave", cx - 500, cy + h - 100, cx + 500, y1 - 20, 3))
    for x in (cx - h, cx + h):
        p.walls.append(("White", x, cy, 26, 2 * h + 26, 250))
    p.walls.append(("White", cx, cy - h, 2 * h - 26, 26, 250))
    for s in (-1, 1):
        p.walls.append(("White", cx + s * (h + 560) / 2, cy + h, h - 560, 26, 250))
        p.walls.append(("Raw", cx + s * 590, cy + h, 60, 60, 330))


def works(p, rng, block):
    """Sheds along the street, a concrete yard behind them with stacks of containers."""
    x0, y0, x1, y1 = block
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    p.floors.append(("concrete", x0 + 420, y0 + 420, x1 - 420, y1 - 420, 3))
    shop = [s for s in SHOPS if abs(s[0][0] - cx) < 10 and abs(s[0][1] - cy) < 10]
    for s in (-1, 1):
        edge = y0 + 700 if s < 0 else y1 - 700
        u, end = x0 + SETBACK, x1 - SETBACK
        if shop and shop[0][1][1] == s:
            corner = shop[0][1]
            x, y = cx + corner[0] * ((x1 - x0) / 2 - SETBACK - CORNER / 2), cy + corner[1] * ((y1 - y0) / 2 - SETBACK - CORNER / 2)
            p.shops.append((shop[0][2], shop[0][3], x, y, TURN[corner]))
            u, end = (u + CORNER + 300, end) if corner[0] < 0 else (u, end - CORNER - 300)
        while True:
            fits = [k for k, (w, d) in SHEDS.items() if u + w <= end and d < (y1 - y0) / 2 - 1100]
            if not fits:
                break
            name = rng.choice(fits)
            w, d = SHEDS[name]
            p.buildings.append((name, u + w / 2, edge - s * d / 2, KERB + 3, 0 if s < 0 else 180, (1, 1, 1), "CityDeep"))
            u += w + rng.uniform(420, 700)
    room = (y1 - y0) / 2 - 700 - 2400
    for _ in range(int((x1 - x0) // 1300)):
        x, y = rng.uniform(x0 + 1100, x1 - 1100), cy + rng.uniform(-1, 1) * max(0, room - 250)
        if all(abs(x - c[1]) > 720 or abs(y - c[2]) > 330 for c in p.containers):
            for level in range(rng.choice((1, 1, 2))):
                p.containers.append((rng.randint(1, 4), x, y, KERB + 3 + 260 * level, rng.choice((0, 180))))


def depot(p, rng, block):
    """The container terminal: lanes wide enough for a car between stacks three high."""
    x0, y0, x1, y1 = block
    p.floors.append(("concrete", x0 + 420, y0 + 420, x1 - 420, y1 - 420, 3))
    y = y0 + 1100
    lane = 0
    while y < y1 - 1000:
        x = x0 + 1200
        while x < x1 - 1100:
            if rng.random() < 0.84 and (lane + int(x // 650)) % 9:
                for level in range(rng.choice((1, 2, 2, 3))):
                    p.containers.append((rng.randint(1, 4), x, y, KERB + 3 + 260 * level, rng.choice((0, 180))))
            x += 625
        y += 270 if lane % 2 == 0 else 1050
        lane += 1
    for x in (x0 + 430, x1 - 430):                      # a wall round it, open to the north and the south
        p.walls.append(("Raw", x, (y0 + y1) / 2, 24, y1 - y0 - 860, 230))
    for y in (y0 + 430, y1 - 430):
        for a, b in ((x0 + 430, x0 + 3000), (x0 + 4200, x1 - 4200), (x1 - 3000, x1 - 430)):
            p.walls.append(("Raw", (a + b) / 2, y, b - a, 24, 230))


def park(p, rng, block):
    x0, y0, x1, y1 = block
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    p.floors.append(("grass", x0 + 350, y0 + 350, x1 - 350, y1 - 350, 4))
    for horizontal in (True, False):
        p.floors.append(("pave", *((x0 + 350, cy + 2900, x1 - 350, cy + 3250) if horizontal else (cx - 175, cy + 1900, cx + 175, y1 - 350)), 7))
    p.lake = (cx, cy - 900, 6200, 4600)
    for _ in range(150):
        x, y = rng.uniform(x0 + 700, x1 - 700), rng.uniform(y0 + 700, y1 - 700)
        if abs(x - cx) < 3600 and abs(y - cy + 900) < 2800 or abs(y - cy - 3075) < 450 or abs(x - cx) < 420:
            continue
        if any(math.hypot(x - t[1], y - t[2]) < 620 for t in p.trees[-150:]):
            continue
        p.trees.append((rng.choice(["Jacaranda", "Jacaranda", "WildFig", "Plane", "Plane"]), x, y, rng.uniform(0.85, 1.25), rng.uniform(0, 360)))
    for _ in range(420):
        x, y = rng.uniform(x0 + 450, x1 - 450), rng.uniform(y0 + 450, y1 - 450)
        if abs(x - cx) < 3400 and abs(y - cy + 900) < 2600 or abs(y - cy - 3075) < 260 or abs(x - cx) < 260:
            continue
        p.shrubs.append((rng.choice(("Weeds1", "Weeds1", "Weeds1", "Veld2", "Shrub1")), x, y, rng.uniform(0.6, 1.1)))


def make(blocks, area_of):
    """blocks: (west, north, east, south) kerb to kerb. area_of(x, y): a name from RANDCity, without spaces."""
    p, rng, decks = Plan(), random.Random(1886), {}
    for block in blocks:
        x0, y0, x1, y1 = block
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        if max(abs(cx), abs(cy)) < 8000:        # Marshalltown is built by hand
            continue
        area = area_of(cx, cy)
        if area == "Highveld":                  # and so is the estate
            continue
        furnish(p, rng, block, area)
        if x0 < 10800 < x1 and y0 < -25200 < y1:
            park(p, rng, block)
        elif x0 < -25200 < x1 and y1 > 26400 and area == "CityDeep":
            depot(p, rng, block)
        elif abs(cx - 29800) < 10 and abs(cy) < 10:
            p.floors.append(("plaza", x0 + 420, y0 + 420, x1 - 420, y1 - 420, 3))     # Ponte stands here
        elif abs(cx - PLOT[0]) < 10 and abs(cy - PLOT[1]) < 10:
            plot(p, block)
        elif area == "Parktown":
            suburb(p, rng, block)
        elif area == "CityDeep":
            works(p, rng, block)
        else:
            town(p, rng, block, area, decks, skip=((-1, -1),) if abs(cx - 29800) < 10 and abs(cy + 14400) < 10 else ())   # the tower's corner
    return p


def footprint(b):
    name, x, y, _, yaw, k, _ = b
    w, d = HOMES.get(name) or SHEDS.get(name) or ((ROW, DEEP) if name.startswith("Row") else (CORNER, CORNER))
    w *= k[0]
    return (x, y, d, w) if yaw % 180 else (x, y, w, d)


if __name__ == "__main__":
    X = [-46000, -34400, -25200, -18000, -10800, -3600, 3600, 10800, 18000, 25200, 34400, 46000]
    Y = [-46000, -34400, -25200, -18000, -10800, -3600, 3600, 10800, 18600, 26400, 35600, 47200]
    cells = [(X[i] + 800, Y[j] + 800, X[i + 1] - 800, Y[j + 1] - 800) for i in range(11) for j in range(11)
             if not (i in (5, 6) and j in (7, 8)) and not (i in (6, 7) and j in (1, 2)) and not (i in (1, 2) and j == 9)]
    cells += [(-2800, 11600, 10000, 25600), (4400, -33600, 17200, -18800), (-33600, 27200, -18800, 34800)]

    def area(x, y):
        if -3600 < x < 10800 and 10800 < y < 26400:
            return "Highveld"
        if x > 10800:
            return ("Parktown" if y < -34400 else "Hillbrow") if y < 3600 else "Maboneng" if y < 35600 else "CityDeep"
        if y < -25200:
            return "Parktown"
        if x >= -10800:
            return "Braamfontein" if y < -10800 else "CityDeep"
        return "Parktown" if y < -18000 else "Fordsburg" if y < 10800 else "CityDeep"

    p = make(cells, area)
    print({k: len(v) for k, v in vars(p).items() if isinstance(v, list)})
    solid = [footprint(b) for b in p.buildings] + [(s[2], s[3], CORNER, CORNER) for s in p.shops]
    bad = [(a, b) for i, a in enumerate(solid) for b in solid[i + 1:] if abs(a[0] - b[0]) < (a[2] + b[2]) / 2 - 1 and abs(a[1] - b[1]) < (a[3] + b[3]) / 2 - 1]
    assert not bad, bad[:3]
    assert len(p.shops) == len(SHOPS), (len(p.shops), len(SHOPS))
    for x, y, w, d in solid:
        assert any(b[0] < x - w / 2 and x + w / 2 < b[2] and b[1] < y - d / 2 and y + d / 2 < b[3] for b in cells), ("in the road", x, y)
    for n, x, y, z, yaw in p.containers:
        hit = [s for s in solid if abs(s[0] - x) < s[2] / 2 + 303 and abs(s[1] - y) < s[3] / 2 + 122]
        assert not hit, ("container in a building", x, y, hit[0])
    for kind, x, y, k, _ in p.trees:
        assert not [s for s in solid if abs(s[0] - x) < s[2] / 2 + 40 and abs(s[1] - y) < s[3] / 2 + 40], ("tree in a building", x, y)
    print("plan is sound")
