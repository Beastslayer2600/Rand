# The estate north of town: a two-storey Highveld house you can walk through, its grounds,
# and a shooting range. Pure Python shapes on building_kit's Mesh; make_house.py turns them
# into Unreal assets and make_marshalltown.py puts them on the map.
#
# Local centimetres: u to the east, v to the north, the middle of the front door wall at
# (0, 0). The house faces south, down its own drive.
import math
import random
from building_kit import Mesh

(WHITE, TIMBER, STONE, FRAME, FLOOR, GLASS, CONCRETE, LEATHER, LINEN, HEDGE, WATER, LAMP, EARTH, BRASS, RUG, INSIDE, BARK, BLOSSOM, LEAF,
 RED, GREEN, BLUE, YELLOW) = range(23)
SLOTS = ["White", "Timber", "Stone", "Frame", "Floor", "Glass", "Concrete", "Leather", "Linen", "Hedge", "Water", "Lamp", "Earth", "Brass", "Rug", "Inside", "Bark", "Blossom", "Leaf",
         "Red", "Green", "Blue", "Yellow"]

G, C1 = 30, 366          # ground floor and its ceiling
F2, C2 = 390, 708        # upstairs


class Shape(Mesh):
    solids = None   # boxes a car can run into: (u0, u1, v0, v1, z0, z1)

    def box(self, mat, u0, u1, v0, v1, z0, z1):
        if u1 - u0 > 0.1 and v1 - v0 > 0.1 and z1 - z0 > 0.1:
            self.block(mat, u0, u1, v0, v1, z0, z1)
            if self.solids is not None and z0 < 90 and z1 > 45 and not self.thin:
                self.solids.append((u0, u1, v0, v1, z0, z1))

    def run(self, mat, along, a0, a1, b0, b1, z0, z1):
        """A box that runs along u or v."""
        self.box(mat, *((a0, a1, b0, b1) if along == "u" else (b0, b1, a0, a1)), z0, z1)

    def wall(self, mat, along, a0, a1, b0, b1, z0, z1, holes=()):
        """holes: (from, to, bottom, top) along the wall."""
        at = a0
        for h0, h1, k0, k1 in sorted(holes):
            self.run(mat, along, at, h0, b0, b1, z0, z1)
            self.run(mat, along, h0, h1, b0, b1, z0, k0)
            self.run(mat, along, h0, h1, b0, b1, k1, z1)
            at = h1
        self.run(mat, along, at, a1, b0, b1, z0, z1)

    def glazing(self, along, a0, a1, b, z0, z1, panes, solid=True):
        """Floor-to-ceiling glass in thin dark frames, centred on b."""
        self.run(GLASS, along, a0, a1, b - 1, b + 1, z0, z1)
        self.run(FRAME, along, a0, a1, b - 5, b + 5, z0, z0 + 6)
        self.run(FRAME, along, a0, a1, b - 5, b + 5, z1 - 8, z1)
        for k in range(panes + 1):
            c = min(max(a0 + (a1 - a0) * k / panes, a0 + 3), a1 - 3)
            self.run(FRAME, along, c - 3, c + 3, b - 5, b + 5, z0, z1)

    def slats(self, mat, along, a0, a1, b0, b1, z0, z1, every=14.0, wide=6.0):
        n = int((a1 - a0) // every)
        self.thin = True   # too many to be worth a crash each
        for k in range(n + 1):
            self.run(mat, along, a0 + k * every, a0 + k * every + wide, b0, b1, z0, z1)
        self.thin = False

    def slope(self, mat, a, b, c, d):
        """One quad from four corners in order; the normal is worked out and points up."""
        e, f = [b[k] - a[k] for k in range(3)], [d[k] - a[k] for k in range(3)]
        n = [e[1] * f[2] - e[2] * f[1], e[2] * f[0] - e[0] * f[2], e[0] * f[1] - e[1] * f[0]]
        s = math.sqrt(sum(q * q for q in n)) * (1 if n[2] >= 0 else -1)
        self.quad(mat, [a, b, c, d], tuple(q / s for q in n), [(p[0] / 100, p[1] / 100) for p in (a, b, c, d)])


# --- the house ---------------------------------------------------------------
def house(m):
    # Garage: two cars, open to the forecourt.
    m.box(CONCRETE, -2400, -1000, 0, 1000, 0, 10)
    m.box(WHITE, -2400, -2375, 0, 1000, 10, 300)
    m.box(WHITE, -2375, -1000, 975, 1000, 10, 300)
    m.box(STONE, -1025, -1000, 0, 975, 10, 300)
    m.box(WHITE, -2375, -2300, 0, 25, 10, 300)
    m.box(WHITE, -1100, -1025, 0, 25, 10, 300)
    m.box(TIMBER, -2300, -1100, 2, 22, 262, 300)
    m.box(WHITE, -2460, -1000, -60, 1040, 300, 330)
    m.box(FRAME, -2464, -1000, -64, -60, 298, 334)
    m.box(FRAME, -2464, -2460, -60, 1044, 298, 334)

    # Ground floor slab, two broad steps up to the door.
    m.box(FLOOR, -1000, 1400, 0, 1400, 0, G)
    m.box(FLOOR, 1400, 2800, 100, 1100, 0, G)
    m.box(CONCRETE, -150, 350, -150, 0, 0, 20)

    # Great room. Stone beside the door outside, white inside, glass to both views.
    m.wall(INSIDE, "u", -1000, 1400, 0, 25, G, C1 + 4, [(0, 200, G, 300), (300, 1340, G, 330)])
    m.box(STONE, -1003, -4, -6, 0, 0, C1 + 4)
    m.box(TIMBER, 204, 296, -5, 0, 0, C1 + 4)
    m.box(TIMBER, -4, 204, -5, 0, 300, C1 + 4)
    m.glazing("u", 300, 1340, 12, G, 330, 6)
    m.box(TIMBER, 6, 14, 25, 200, G, 298)                      # the front door, standing open
    m.box(BRASS, 14, 18, 176, 182, 90, 210)
    m.box(FRAME, 0, 5, -2, 27, G, 300)
    m.box(FRAME, 195, 200, -2, 27, G, 300)
    m.box(FRAME, 0, 200, -2, 27, 296, 301)
    m.wall(INSIDE, "u", -1000, 1400, 1375, 1400, G, C1 + 4, [(-560, 1340, G, 330)])
    m.glazing("u", -560, 180, 1388, G, 330, 4)
    m.glazing("u", 560, 1340, 1388, G, 330, 4)
    m.run(FRAME, "u", 180, 560, 1383, 1393, 322, 330)           # slid open to the terrace
    m.box(INSIDE, -1000, -975, 25, 1375, G, C1 + 4)
    m.wall(INSIDE, "v", 25, 1375, 1375, 1400, G, C1 + 4, [(850, 1010, G, 270)])
    for v in (850, 1004):
        m.box(FRAME, 1372, 1403, v, v + 6, G, 270)
    m.box(FRAME, 1372, 1403, 850, 1010, 264, 271)

    # The slab between the floors: a hole for the stairs, and it stands three metres out over the door.
    hole = (-975, -795, 170, 840)
    for u0, u1, v0, v1 in ((-1000, 1600, -300, hole[2]), (-1000, 1600, hole[3], 1400), (-1000, hole[0], hole[2], hole[3]), (hole[1], 1600, hole[2], hole[3])):
        m.box(WHITE, u0, u1, v0, v1, C1 + 4, F2 - 1)
        m.box(FLOOR, u0 + 20, u1 - 20, max(v0, -280), min(v1, 1380), F2 - 1, F2)
    m.box(TIMBER, -996, 1596, -296, -6, C1, C1 + 4)             # soffit over the door
    for v in range(-250, -20, 110):
        for u in (-700, -200, 300, 800, 1300):
            m.box(LAMP, u, u + 14, v, v + 14, C1 - 1, C1)

    # Stairs: twenty steps up the west wall behind a screen of slats.
    for k in range(20):
        m.box(FLOOR, -975, -800, 200 + k * 31.5, 200 + (k + 1) * 31.5 + (4 if k < 19 else 0), G, G + (k + 1) * 18)
    m.slats(TIMBER, "v", 200, 830, -800, -794, G, C1 + 4)

    # Upstairs.
    m.box(WHITE, -1000, -975, -300, 1400, F2, C2 + 2)
    m.wall(WHITE, "v", -300, 1400, 1575, 1600, F2, C2 + 2, [(200, 900, 560, 640)])
    m.glazing("v", 200, 900, 1588, 560, 640, 3)
    m.wall(WHITE, "u", -975, 1575, 1375, 1400, F2, C2 + 2, [(-900, -640, 480, 660), (-480, 80, 420, 660)])
    m.glazing("u", -900, -640, 1388, 480, 660, 2)
    m.glazing("u", -480, 80, 1388, 420, 660, 3)
    m.wall(WHITE, "u", -975, 1575, -300, -275, F2, C2 + 2, [(-940, 1540, F2, 690)])
    m.glazing("u", -940, 1540, -288, F2, 690, 9)
    m.wall(INSIDE, "v", -275, 1375, -600, -585, F2, C2, [(940, 1080, F2, 640)])
    m.wall(INSIDE, "v", -275, 1375, 820, 835, F2, C2, [(-160, 100, F2, 640)])   # the study is through here
    m.glazing("v", 170, 840, -792, F2, 490, 5)                  # glass round the stairwell
    m.glazing("u", -975, -795, 168, F2, 490, 1)
    m.box(WHITE, -1070, 1670, -380, 1470, C2 + 2, C2 + 40)      # a flat roof with a deep edge
    m.box(FRAME, -1074, 1674, -384, 1474, C2 + 36, C2 + 46)
    m.box(INSIDE, -975, 1575, -275, 1375, C2, C2 + 2)
    m.box(TIMBER, -1066, 1666, -376, -304, C2 - 2, C2 + 2)

    # Gun room.
    m.wall(WHITE, "u", 1400, 2800, 100, 125, G, 340, [(1650, 2550, 190, 290)])
    m.glazing("u", 1650, 2550, 112, 190, 290, 4)
    m.box(WHITE, 1400, 2800, 1075, 1100, G, 340)
    m.wall(WHITE, "v", 125, 1075, 2775, 2800, G, 340, [(480, 680, G, 270)])
    for v in (480, 674):
        m.box(FRAME, 2772, 2803, v, v + 6, G, 270)
    m.box(FRAME, 2772, 2803, 480, 680, 264, 271)
    m.box(WHITE, 1400, 2950, 0, 1200, 340, 366)
    m.box(FRAME, 1600, 2954, -4, 0, 336, 370)
    m.box(FRAME, 2950, 2954, 0, 1204, 336, 370)
    m.box(TIMBER, 1604, 2946, 4, 100, 337, 340)
    m.box(TIMBER, 1400, 2775, 1066, 1075, G, 340)               # panelled wall behind the guns
    m.box(LINEN, 1580, 2580, 1062, 1066, 110, 250)          # pale, so the guns stand out
    m.box(BRASS, 1576, 2584, 1061, 1067, 250, 253)
    m.box(BRASS, 1576, 2584, 1061, 1067, 107, 110)
    m.box(LAMP, 1580, 2580, 1040, 1046, 322, 326)
    m.box(FRAME, 1580, 2580, 1036, 1050, 326, 340)
    m.slats(TIMBER, "u", 1404, 1640, 125, 131, G, 340, 18, 8)
    m.slats(TIMBER, "u", 2560, 2770, 125, 131, G, 340, 18, 8)

    # Terrace.
    m.box(TIMBER, -700, 1500, 1400, 2150, 0, G - 2)
    m.box(TIMBER, -700, 1500, 2150, 2190, 0, 14)


# --- what is in it -----------------------------------------------------------
def sofa(m, mat, u, v, long_, face):
    """face: which way you look sitting down, (du, dv). Seat 45 up, 95 deep; centred on (u, v)."""
    deep, h = 95, long_ / 2

    def b(mt, a0, a1, d0, d1, z0, z1):   # a along the sofa, d from back to front
        if face[0]:
            s = face[0]
            m.box(mt, *sorted((u + s * d0, u + s * d1)), v + a0, v + a1, z0, z1)
        else:
            s = face[1]
            m.box(mt, u + a0, u + a1, *sorted((v + s * d0, v + s * d1)), z0, z1)
    z = m.z
    b(FRAME, -h + 6, h - 6, -deep / 2 + 6, deep / 2 - 6, z, z + 12)
    b(mat, -h, h, -deep / 2, deep / 2, z + 12, z + 30)
    b(mat, -h, h, -deep / 2, -deep / 2 + 22, z + 30, z + 82)
    b(mat, -h, -h + 18, -deep / 2 + 22, deep / 2, z + 30, z + 60)
    b(mat, h - 18, h, -deep / 2 + 22, deep / 2, z + 30, z + 60)
    n = max(1, round((long_ - 36) / 80))
    w = (long_ - 36) / n
    for k in range(n):
        b(mat, -h + 18 + k * w + 1, -h + 18 + (k + 1) * w - 1, -deep / 2 + 22, deep / 2 + 2, z + 31, z + 46)
        b(mat, -h + 18 + k * w + 3, -h + 18 + (k + 1) * w - 3, -deep / 2 + 22, -deep / 2 + 38, z + 46, z + 86)


def table(m, mat, u0, u1, v0, v1, h, leg=6, top=5):
    z = m.z
    m.box(mat, u0, u1, v0, v1, z + h - top, z + h)
    for u in (u0 + 4, u1 - 4 - leg):
        for v in (v0 + 4, v1 - 4 - leg):
            m.box(FRAME, u, u + leg, v, v + leg, z, z + h - top)


def chair(m, u, v, dv):
    z = m.z
    m.box(LEATHER, u - 23, u + 23, v - 23, v + 23, z + 42, z + 48)
    m.box(LEATHER, u - 23, u + 23, *sorted((v - dv * 23, v - dv * 18)), z + 48, z + 92)
    for a in (-21, 18):
        for b in (-21, 18):
            m.box(FRAME, u + a, u + a + 3, v + b, v + b + 3, z, z + 42)


def plant(m, u, v, h=150):
    z = m.z
    m.cylinder(CONCRETE, u, v, 24, z, z + 48, 14)
    for k in range(18):
        a, r = k * 2.4, 14 + (k % 5) * 9
        c, s = math.cos(a), math.sin(a)
        top = z + 60 + h * (0.55 + 0.45 * ((k * 7) % 10) / 10)
        for side in (1, -1):   # both faces of one leaf
            pts = [(u + c * 3, v + s * 3, z + 46), (u + c * r * 0.6 - s * 9, v + s * r * 0.6 + c * 9, z + 46 + (top - z - 46) * 0.6),
                   (u + c * r * 1.6, v + s * r * 1.6, top), (u + c * r * 0.6 + s * 9, v + s * r * 0.6 - c * 9, z + 46 + (top - z - 46) * 0.6)]
            m.quad(HEDGE, pts, (c * 0.3 * side, s * 0.3 * side, 0.95 * side), [(p[0] / 100, p[2] / 100) for p in pts])


def picture(m, mat, along, a, b, z, w, h, out):
    """Framed, on a wall: a is the middle along it, b the wall's face, out the way it looks."""
    m.run(FRAME, along, a - w / 2, a + w / 2, *sorted((b, b + out * 4)), z - h / 2, z + h / 2)
    m.run(LINEN, along, a - w / 2 + 3, a + w / 2 - 3, *sorted((b + out * 4, b + out * 4.6)), z - h / 2 + 3, z + h / 2 - 3)
    for paint, x0, x1, y0, y1 in ((mat, -0.36, 0.10, -0.30, 0.34), (BRASS, 0.02, 0.34, -0.10, 0.12), (FRAME, -0.20, 0.26, -0.36, -0.24)):
        m.run(paint, along, a + w * x0, a + w * x1, *sorted((b + out * 4.6, b + out * (5.0 if paint == mat else 5.2 if paint == BRASS else 5.35))), z + h * y0, z + h * y1)


def furniture(m):
    m.z = G
    # Lounge, facing a stone hearth with the television over it.
    m.box(STONE, 1345, 1375, 220, 720, G, C1)
    m.box(FRAME, 1339, 1345, 290, 650, 60, 105)
    m.box(LAMP, 1337, 1339, 300, 640, 64, 72)
    m.box(FRAME, 1336, 1345, 330, 610, 140, 300)
    m.box(TIMBER, 1300, 1345, 220, 720, G, 52)
    m.box(RUG, 760, 1240, 230, 710, G, G + 1.5)
    sofa(m, LINEN, 800, 470, 300, (1, 0))
    sofa(m, LEATHER, 1010, 210, 200, (0, 1))
    table(m, TIMBER, 960, 1090, 390, 550, 38)
    m.box(LEATHER, 990, 1030, 430, 460, G + 38, G + 42)
    plant(m, 1290, 130, 190)
    # Kitchen in the north-west corner.
    m.box(TIMBER, -975, -912, 900, 1375, G, G + 86)
    m.box(STONE, -975, -908, 898, 1375, G + 86, G + 91)
    m.box(STONE, -975, -971, 900, 1375, G + 91, G + 140)
    m.box(TIMBER, -975, -938, 900, 1160, G + 140, G + 220)
    m.box(FRAME, -975, -915, 1240, 1300, G + 140, G + 200)
    m.box(TIMBER, -912, -600, 1312, 1375, G, G + 215)
    for k in range(5):
        m.box(FRAME, -912 + k * 62.4, -911 + k * 62.4, 1310, 1312, G + 4, G + 215)
    m.box(FRAME, -760, -700, 1309, 1312, G + 80, G + 130)
    m.box(TIMBER, -740, -650, 930, 1210, G, G + 86)
    m.box(STONE, -746, -620, 924, 1216, G + 86, G + 92)
    for v in (985, 1070, 1155):
        m.cylinder(LEATHER, -590, v, 18, G + 62, G + 68, 12)
        m.cylinder(FRAME, -590, v, 3, G, G + 62, 8)
        m.cylinder(FRAME, -590, v, 17, G, G + 2, 12)
        m.box(FRAME, -686, -684, v - 1, v + 1, G + 230, C1 + 4)
        m.cylinder(BRASS, -685, v, 12, G + 212, G + 232, 12)
        m.cylinder(LAMP, -685, v, 9, G + 210, G + 212, 12)
    # Dining table under a long lamp.
    table(m, TIMBER, -260, 60, 1010, 1110, 75, 8, 6)
    for u in (-205, -100, 5):
        chair(m, u, 975, 1)
        chair(m, u, 1145, -1)
    m.box(FRAME, -230, 30, 1056, 1064, 225, 231)
    m.box(LAMP, -228, 28, 1057, 1063, 223, 225)
    for u in (-200, 0):
        m.box(FRAME, u, u + 1, 1059.5, 1060.5, 231, C1 + 4)
    picture(m, RUG, "u", -420, 25, 185, 180, 120, 1)
    picture(m, HEDGE, "v", 100, -975, 185, 110, 140, 1)
    plant(m, 260, 80, 150)
    m.box(TIMBER, -330, -170, 28, 68, G + 40, G + 80)
    for k in range(7):                                         # lamps in the ceiling
        for v in (330, 760, 1200):
            m.box(LAMP, -640 + k * 300, -628 + k * 300, v, v + 12, C1 + 2.5, C1 + 3.8)

    # Gun room: a bench, two leather chairs, a shelf of cups.
    m.box(RUG, 1800, 2400, 330, 760, G, G + 1.5)
    m.box(TIMBER, 1880, 2320, 500, 620, G, G + 84)
    m.box(LEATHER, 1870, 2330, 490, 630, G + 84, G + 90)
    for u, w in ((1910, 34), (1956, 26), (2230, 40)):
        m.box(HEDGE, u, u + w, 530, 555, G + 90, G + 106)
        m.box(BRASS, u + w / 2 - 4, u + w / 2 + 4, 529, 530, G + 97, G + 101)
    sofa(m, LEATHER, 1760, 250, 100, (0, 1))
    sofa(m, LEATHER, 2440, 250, 100, (0, 1))
    table(m, TIMBER, 1880, 1930, 220, 270, 48, 4, 4)
    m.box(TIMBER, 1412, 1446, 300, 760, G, G + 90)
    for z in (150, 200, 250):
        m.box(TIMBER, 1404, 1432, 300, 760, G + z - 30, G + z - 27)
        for k in range(5):
            m.cylinder(BRASS, 1419, 350 + k * 88 + z % 40, 5 + (k + z) % 4, G + z - 27, G + z - 12 + (k * 5) % 9, 10)
    picture(m, LEATHER, "v", 850, 2775, 190, 120, 90, -1)
    for u in (1700, 2080, 2460):
        for v in (300, 700):
            m.box(LAMP, u, u + 12, v, v + 12, 338.6, 339.9)

    # Upstairs: the bed looks down the drive and over the city.
    m.z = F2
    m.box(TIMBER, 160, 860, 1366, 1375, F2, F2 + 150)
    m.box(TIMBER, 385, 635, 1130, 1366, F2 + 12, F2 + 32)
    m.box(LINEN, 395, 625, 1136, 1360, F2 + 32, F2 + 56)
    m.box(LEATHER, 392, 628, 1130, 1255, F2 + 34, F2 + 59)
    for u in (408, 518):
        m.box(LINEN, u, u + 94, 1306, 1352, F2 + 56, F2 + 72)
    for u in (300, 660):
        m.box(TIMBER, u, u + 60, 1316, 1362, F2 + 18, F2 + 50)
        m.cylinder(BRASS, u + 30, 1340, 3, F2 + 50, F2 + 74, 8)
        m.cylinder(LAMP, u + 30, 1340, 12, F2 + 74, F2 + 96, 12)
    m.box(RUG, 260, 760, 880, 1290, F2, F2 + 1.5)
    m.box(LEATHER, 420, 600, 1060, 1105, F2 + 1.5, F2 + 42)
    m.box(TIMBER, -585, -525, -200, 760, F2, F2 + 240)
    for k in range(1, 8):
        m.box(FRAME, -525, -524, -200 + k * 120, -199 + k * 120, F2 + 4, F2 + 240)
    m.box(CONCRETE, 560, 640, 240, 420, F2, F2 + 58)             # a bath with a view
    m.box(WATER, 570, 630, 250, 410, F2 + 58, F2 + 58.6)
    m.box(BRASS, 598, 602, 430, 434, F2, F2 + 90)
    m.box(BRASS, 598, 602, 395, 434, F2 + 86, F2 + 90)
    picture(m, HEDGE, "v", 620, 820, F2 + 160, 170, 110, -1)
    picture(m, RUG, "v", 1230, -585, F2 + 160, 120, 90, 1)
    # Study: a desk with its back to the books, looking out over the drive.
    m.box(RUG, 980, 1440, 240, 720, F2, F2 + 1.5)
    m.box(TIMBER, 1090, 1330, 420, 510, F2 + 70, F2 + 76)
    m.box(TIMBER, 1094, 1140, 424, 506, F2 + 1.5, F2 + 70)
    m.box(FRAME, 1322, 1328, 424, 506, F2 + 1.5, F2 + 70)
    m.box(FRAME, 1180, 1250, 480, 484, F2 + 84, F2 + 124)
    m.box(FRAME, 1205, 1225, 474, 490, F2 + 76, F2 + 84)
    m.box(LINEN, 1190, 1222, 430, 452, F2 + 76, F2 + 78)
    chair(m, 1215, 560, -1)
    for z in range(0, 260, 36):
        m.box(TIMBER, 860, 1575, 1335, 1375, F2 + z, F2 + z + 4)
        if z < 250:
            u, k = 868.0, z
            while u < 1555:
                k = (k * 73 + 41) % 997
                w, h = 3 + k % 5, 20 + k % 11
                if k % 13:
                    m.box((LEATHER, RUG, HEDGE, LINEN, FRAME, LEATHER, STONE)[k % 7], u, u + w - 0.4, 1343, 1366, F2 + z + 4, F2 + z + 4 + h)
                u += w if k % 13 else 26
    for u in (860, 1003, 1146, 1289, 1432, 1571):
        m.box(TIMBER, u, u + 4, 1335, 1375, F2, F2 + 256)
    sofa(m, LEATHER, 1500, 300, 200, (-1, 0))
    sofa(m, LINEN, -200, -90, 110, (0, -1))
    sofa(m, LINEN, 60, -90, 110, (0, -1))
    table(m, TIMBER, -100, -50, -130, -80, 45, 4, 4)
    picture(m, STONE, "v", 1200, 1575, F2 + 150, 130, 100, -1)
    plant(m, 740, 1290, 160)
    plant(m, 1500, -200, 170)
    plant(m, -540, 1310, 130)
    plant(m, -880, 1250, 140)
    for u in range(-400, 1600, 400):
        for v in (0, 500, 1000):
            m.box(LAMP, u, u + 12, v, v + 12, C2 - 1.3, C2)

    # Garage: a bench and tools at the back.
    m.z = 10
    m.box(TIMBER, -2300, -1500, 915, 975, 90, 98)
    m.box(FRAME, -2290, -1510, 925, 975, 10, 90)
    m.box(FRAME, -2250, -1600, 971, 975, 130, 220)
    for k in range(9):
        m.box(BRASS if k % 3 else LINEN, -2220 + k * 68, -2212 + k * 68, 967, 971, 150, 176 + (k * 13) % 34)
    for u in (-2050, -1360):
        m.box(LAMP, u, u + 10, 200, 800, 297, 299.5)


# --- the grounds -------------------------------------------------------------
def fence(m, along, a0, a1, b, gap=()):
    """A garden wall with a cap, and the electric fence every house up here has."""
    m.run(WHITE, along, a0, a1, b - 14, b + 14, 0, 250)
    m.run(FRAME, along, a0 - 4, a1 + 4, b - 18, b + 18, 250, 257)
    n = max(1, round((a1 - a0) / 420))
    for k in range(n + 1):
        a = a0 + (a1 - a0) * k / n
        m.run(FRAME, along, a - 2, a + 2, b - 2, b + 2, 257, 325)
    for z in (272, 288, 304, 320):
        m.run(FRAME, along, a0, a1, b - 0.7, b + 0.7, z, z + 1.4)


# Range, seen from the firing line: the stand is at (3900, 700) and it shoots north.
RANGE = (3900.0, 700.0)
EAST, WEST, NORTH, SOUTH, GATE = 6000, -6000, 6000, -4300, 550


def grounds(m):
    fence(m, "u", WEST, EAST, NORTH)
    fence(m, "v", SOUTH, NORTH, WEST)
    fence(m, "v", SOUTH, NORTH, EAST)
    fence(m, "u", WEST, -GATE, SOUTH)
    fence(m, "u", GATE, EAST, SOUTH)
    # From the street up to the gate, between the neighbours.
    for s in (-1, 1):
        fence(m, "v", -6880, SOUTH, s * GATE)
        m.box(STONE, s * GATE - 45, s * GATE + 45, SOUTH - 45, SOUTH + 45, 0, 340)
        m.box(LAMP, s * GATE - 20, s * GATE + 20, SOUTH - 20, SOUTH + 20, 340, 366)
        m.box(FRAME, s * GATE - 48, s * GATE + 48, SOUTH - 48, SOUTH + 48, 366, 374)
        m.box(STONE, s * GATE - 40, s * GATE + 40, -6920, -6840, 0, 300)
    fence(m, "u", -2250, -GATE, -6880)
    fence(m, "u", GATE, 880, -6880)
    # A guard hut, and the rail the gate runs on (ARANDGate moves the gate itself).
    m.box(FRAME, -GATE, 1700, SOUTH + 41, SOUTH + 47, 0, 3)
    m.box(WHITE, -960, -640, SOUTH + 40, SOUTH + 340, 0, 270)
    m.box(WHITE, -1000, -590, SOUTH + 10, SOUTH + 380, 270, 290)
    m.box(FRAME, -640, -634, SOUTH + 80, SOUTH + 180, 10, 215)
    m.box(GLASS, -640, -632, SOUTH + 200, SOUTH + 320, 100, 200)
    # Hedges and bollards up the drive.
    for s in (-1, 1):
        m.box(HEDGE, *sorted((s * 640, s * 740)), -3650, -2800, 0, 95)
        for v in range(-6600, -2700, 480):
            u = s * (520 if v < SOUTH else 580)
            if abs(v - SOUTH) > 80:
                m.box(FRAME, u - 6, u + 6, v - 6, v + 6, 0, 62)
                m.box(LAMP, u - 6.5, u + 6.5, v - 6.5, v + 6.5, 50, 57)
    # A round bed in the middle of the forecourt.
    m.cylinder(STONE, 0, -1700, 330, 0, 48, 36)
    m.cylinder(HEDGE, 0, -1700, 300, 48, 62, 36)
    for a, b in ((325, 95), (270, 185), (185, 270), (95, 325)):
        m.solids.append((-a, a, -1700 - b, -1700 + b, 0, 48))
    # Pool, with the terrace steps running down to it.
    m.box(CONCRETE, -520, 1520, 2190, 2300, 0, 14)
    m.box(CONCRETE, -520, 1520, 3300, 3420, 0, 14)
    m.box(CONCRETE, -520, -400, 2300, 3300, 0, 14)
    m.box(CONCRETE, 1400, 1520, 2300, 3300, 0, 14)
    m.quad(WATER, [(-400, 2300, 9), (1400, 2300, 9), (1400, 3300, 9), (-400, 3300, 9)], (0, 0, 1), [(0, 0), (18, 0), (18, 10), (0, 10)])
    m.z = 14
    for u in (-300, 0, 900, 1200):                             # loungers
        m.box(TIMBER, u, u + 66, 3440, 3630, 26, 32)
        m.box(LINEN, u + 2, u + 64, 3442, 3575, 32, 40)
        m.slope(LINEN, (u + 2, 3575, 40), (u + 64, 3575, 40), (u + 64, 3630, 84), (u + 2, 3630, 84))
        m.box(TIMBER, u + 2, u + 64, 3626, 3632, 26, 84)
        for leg in (3450, 3610):
            m.box(FRAME, u + 4, u + 62, leg, leg + 5, 4, 26)
    # Clipped hedges round the lawn.
    m.box(HEDGE, -5900, 2700, 5860, 5960, 0, 190)
    m.box(HEDGE, -5960, -5860, -4200, 5960, 0, 190)
    m.box(HEDGE, 5860, 5960, -4200, 5960, 0, 190)

    # Shooting range: a roof over the line, sleepers down the sides, and a bank of earth at the end.
    u0, u1 = 3000, 4800
    m.box(CONCRETE, 2800, u1 + 50, 100, 1100, 0, 12)
    m.box(TIMBER, 2960, u1 + 50, 60, 1130, 318, 334)
    m.box(FRAME, 2954, u1 + 56, 54, 60, 314, 338)
    m.box(FRAME, 2954, u1 + 56, 1130, 1136, 314, 338)
    for u in (u0 - 24, u1 + 12):
        m.box(FRAME, u, u + 12, 1090, 1102, 0, 318)
        m.box(FRAME, u, u + 12, 80, 92, 0, 318)
    for k in range(6):
        m.box(FRAME, u0 + k * 350, u0 + 10 + k * 350, 60, 1130, 300, 318)
        m.box(LAMP, u0 + 60 + k * 330, u0 + 70 + k * 330, 420, 900, 315, 317.8)
    m.box(TIMBER, u0 - 10, u1 + 10, 790, 850, 88, 96)            # the counter
    for k in range(5):
        u = RANGE[0] - 680 + k * 340
        m.box(FRAME, u - 3, u + 3, 780, 850, 12, 112)
    m.box(EARTH, u0 - 10, u1 + 10, 1100, 5000, 0, 5)
    for u in (u0 - 34, u1 + 10):
        m.box(TIMBER, u, u + 24, 1100, 5500, 0, 300)
        m.box(FRAME, u - 3, u + 27, 1100, 5500, 300, 306)
        for v in range(1500, 5500, 400):   # clear of the distance marks
            m.box(FRAME, u - 5, u + 29, v, v + 14, 0, 300)
    h = 420
    m.slope(EARTH, (u0 - 10, 5040, 0), (u1 + 10, 5040, 0),   # too steep to run up and over the wall
            (u1 + 10, 5380, h), (u0 - 10, 5380, h))
    m.slope(EARTH, (u0 - 10, 5380, h), (u1 + 10, 5380, h), (u1 + 10, 5800, 0), (u0 - 10, 5800, 0))
    for u, n in ((u0 - 10, -1), (u1 + 10, 1)):
        m.quad(EARTH, [(u, 5040, 0), (u, 5380, h), (u, 5800, 0), (u, 5350, 0)], (n, 0, 0), [(50.4, 0), (53.8, -4.2), (58, 0), (53.5, 0)])


def limb(m, mat, a, b, r0, r1, sides=7):
    """A tapering branch from a to b."""
    d = [b[k] - a[k] for k in range(3)]
    l = math.sqrt(sum(q * q for q in d))
    d = [q / l for q in d]
    s = (0.0, 0.0, 1.0) if abs(d[2]) < 0.9 else (1.0, 0.0, 0.0)
    x = [d[1] * s[2] - d[2] * s[1], d[2] * s[0] - d[0] * s[2], d[0] * s[1] - d[1] * s[0]]
    n = math.sqrt(sum(q * q for q in x))
    x = [q / n for q in x]
    y = [d[1] * x[2] - d[2] * x[1], d[2] * x[0] - d[0] * x[2], d[0] * x[1] - d[1] * x[0]]
    for i in range(sides):
        t0, t1, t = 2 * math.pi * i / sides, 2 * math.pi * (i + 1) / sides, 2 * math.pi * (i + 0.5) / sides
        at = lambda c, r, w: tuple(c[k] + r * (math.cos(w) * x[k] + math.sin(w) * y[k]) for k in range(3))
        m.quad(mat, [at(a, r0, t0), at(a, r0, t1), at(b, r1, t1), at(b, r1, t0)], tuple(math.cos(t) * x[k] + math.sin(t) * y[k] for k in range(3)),
               [(t0 * r0 / 100, 0), (t1 * r0 / 100, 0), (t1 * r0 / 100, l / 100), (t0 * r0 / 100, l / 100)])


def clump(m, mat, c, r, rng, crown):
    """A ragged handful of leaves: loose quads on a ball, lit as part of the whole crown so it reads soft."""
    for _ in range(26):
        z, w = rng.uniform(-0.75, 1.0), rng.uniform(0, 2 * math.pi)
        s = math.sqrt(1 - z * z)
        n = (s * math.cos(w), s * math.sin(w), z)
        p = [c[k] + n[k] * r * rng.uniform(0.55, 1.05) * (0.7 if k == 2 else 1.0) for k in range(3)]
        t = [rng.uniform(-1, 1) for _ in range(3)]
        x = [n[1] * t[2] - n[2] * t[1], n[2] * t[0] - n[0] * t[2], n[0] * t[1] - n[1] * t[0]]
        l = math.sqrt(sum(q * q for q in x)) or 1
        x = [q / l for q in x]
        y = [n[1] * x[2] - n[2] * x[1], n[2] * x[0] - n[0] * x[2], n[0] * x[1] - n[1] * x[0]]
        a, b = r * rng.uniform(0.20, 0.34), r * rng.uniform(0.13, 0.24)
        soft = [p[k] - crown[k] for k in range(3)]
        l = math.sqrt(sum(q * q for q in soft)) or 1
        soft = [0.65 * soft[k] / l + 0.35 * n[k] + (0.25 if k == 2 else 0) for k in range(3)]
        l = math.sqrt(sum(q * q for q in soft))
        soft = tuple(q / l for q in soft)
        pts = [tuple(p[k] + i * a * x[k] + j * b * y[k] for k in range(3)) for i, j in ((-1, -0.25), (0.1, -1), (1, 0.2), (-0.15, 1))]
        for q in (pts, pts[::-1]):   # both faces of a leaf, lit alike
            i = len(m.parts.get(mat, ([],))[0])
            m.quad(mat, q, soft, [(e[0] / 100 + e[2] / 160, e[1] / 100) for e in q])
            if q is not pts:         # quad() winds by the normal, so turn the second one round by hand
                tris = m.parts[mat][4]
                tris[-2:] = [(u, w_, v) for u, v, w_ in tris[-2:]]


def garden_tree(mat, seed, high, wide):
    def make(m):
        rng = random.Random(seed)
        fork = high * 0.36
        limb(m, BARK, (0, 0, -10), (6, -4, fork), 22, 15, 9)
        crown = (0, 0, high * 0.62)
        for k in range(6):
            a = 2 * math.pi * k / 6 + rng.uniform(-0.3, 0.3)
            out, up = wide * rng.uniform(0.42, 0.62), high * rng.uniform(0.62, 0.80)
            mid = (out * 0.45 * math.cos(a), out * 0.45 * math.sin(a), fork + (up - fork) * 0.55)
            end = (out * math.cos(a), out * math.sin(a), up)
            limb(m, BARK, (6, -4, fork - 8), mid, 11, 7)
            limb(m, BARK, mid, end, 7, 3)
            for _ in range(5):
                c = (end[0] + rng.uniform(-0.30, 0.30) * wide, end[1] + rng.uniform(-0.30, 0.30) * wide, end[2] + rng.uniform(-0.05, 0.17) * high)
                clump(m, mat, c, wide * rng.uniform(0.17, 0.26), rng, crown)
        for _ in range(7):
            c = (rng.uniform(-0.3, 0.3) * wide, rng.uniform(-0.3, 0.3) * wide, high * rng.uniform(0.80, 0.98))
            clump(m, mat, c, wide * rng.uniform(0.18, 0.26), rng, crown)
    return make


# --- the garage in the grounds, and what money adds --------------------------
def gate(m):
    """One leaf across the drive, its middle at the origin. RANDGate slides it along +u."""
    m.thin = True
    m.box(FRAME, -555, 555, -4, 4, 10, 24)
    m.box(FRAME, -555, 555, -4, 4, 226, 238)
    for u in (-555, 545):
        m.box(FRAME, u, u + 10, -4, 4, 24, 226)
    m.slats(TIMBER, "u", -543, 538, -3, 3, 24, 226, 16, 11)


BAY = 400.0
BAYS_U = (-5500.0, -4700.0)      # back wall and open front
BAYS_V, MORE_V = (-3700.0, -1300.0), (-1300.0, 300.0)


def carport(m, v0, v1, north, south):
    """A row of bays under one roof, open to the east."""
    u0, u1 = BAYS_U
    m.box(CONCRETE, u0, u1, v0, v1, 0, 7)
    m.box(WHITE, u0, u0 + 25, v0, v1, 7, 300)
    if south:
        m.box(WHITE, u0 + 25, u1, v0, v0 + 25, 7, 300)
    if north:
        m.box(WHITE, u0 + 25, u1, v1 - 25, v1, 7, 300)
    m.box(WHITE, u0 - 30, u1 + 90, v0 - (30 if south else 0), v1 + (30 if north else 0), 300, 330)
    m.box(FRAME, u1 + 90, u1 + 94, v0 - (30 if south else 0), v1 + (30 if north else 0), 296, 336)
    m.box(TIMBER, u0 + 25, u1 + 86, v0 + (25 if south else 0), v1 - (25 if north else 0), 297, 300)
    n = round((v1 - v0) / BAY)
    for k in range(n + 1):
        v = v0 + k * BAY
        if 0 < k < n:
            m.box(LINEN, u0 + 60, u1 - 20, v - 5, v + 5, 7, 7.6)          # the lines between the bays
        if 0 < k < n and k % 2 == 0:
            m.box(FRAME, u1 - 20, u1 - 6, v - 7, v + 7, 7, 300)
        if k < n:
            m.box(LAMP, u0 + 120, u0 + 520, v + BAY / 2 - 5, v + BAY / 2 + 5, 294, 297)
            m.box(FRAME, u0 + 25, u0 + 29, v + 120, v + 280, 150, 200)
            m.box((BRASS, RED, GREEN, BLUE, LINEN, YELLOW)[k % 6], u0 + 29, u0 + 31, v + 130, v + 270, 158, 192)
            m.box(EARTH, u0 + 70, u0 + 90, v + 110, v + 290, 7, 18)       # a stop for the wheels


def garage(m):
    carport(m, *BAYS_V, north=True, south=True)


def more_bays(m):
    carport(m, *MORE_V, north=True, south=False)


def tyre_stack(m, u, v, n, z=0):
    for k in range(n):
        m.cylinder(FRAME, u + 3 * (k % 2), v - 2 * (k % 3), 33, z + k * 21, z + k * 21 + 20, 16)


def workbench(m, u0, u1, v0, v1, z):
    """A bench against a wall, tools over it."""
    m.box(TIMBER, u0, u1, v0, v1, z + 84, z + 92)
    m.box(FRAME, u0 + 6, u1 - 6, v0 + 6, v1, z, z + 84)


def up_workshop(m):
    """A lean-to beside the garage: a bench, a press, a red chest on wheels and a compressor."""
    u0, u1, v0, v1 = -5500, -4750, -4180, -3760
    m.box(CONCRETE, u0, u1, v0, v1, 0, 7)
    for u in (u0 + 10, u1 - 22):
        for v in (v0 + 10, v1 - 22):
            m.box(FRAME, u, u + 12, v, v + 12, 7, 270)
    m.box(FRAME, u0 - 30, u1 + 40, v0 - 30, v1 + 20, 270, 282)
    workbench(m, u0 + 40, u0 + 420, v0 + 20, v0 + 90, 7)
    m.box(RED, u0 + 470, u0 + 570, v0 + 24, v0 + 80, 20, 118)
    for z in range(34, 112, 14):
        m.box(FRAME, u0 + 474, u0 + 566, v0 + 80, v0 + 82, z, z + 2)
    m.cylinder(BLUE, u1 - 90, v0 + 70, 30, 7, 122, 18)
    m.box(FRAME, u0 + 160, u0 + 200, v0 + 30, v0 + 60, 99, 150)
    m.box(LAMP, u0 + 200, u0 + 560, v0 + 200, v0 + 208, 262, 268)
    tyre_stack(m, u1 - 60, v1 - 70, 5, 7)
    tyre_stack(m, u1 - 135, v1 - 65, 3, 7)


def up_solar(m):
    """Three rows of panels on the roof, tilted to the north."""
    z = C2 + 46
    for row in range(3):
        v = 20 + row * 420
        for k in range(9):
            u = -880 + k * 262
            m.slope(BLUE, (u, v, z + 78), (u + 250, v, z + 78), (u + 250, v + 170, z + 16), (u, v + 170, z + 16))
            m.quad(FRAME, [(u, v, z + 76), (u, v, z), (u + 250, v, z), (u + 250, v, z + 76)], (0, -1, 0), [(0, 0), (0, 1), (2.5, 1), (2.5, 0)])
            for w in (62, 124, 186):
                m.slope(LINEN, (u + w, v, z + 79), (u + w + 2, v, z + 79), (u + w + 2, v + 170, z + 17), (u + w, v + 170, z + 17))
    m.box(LINEN, -1140 - 1200, -1140 - 1080, 940, 974, 110, 230)      # the batteries, in the house's garage
    m.box(GREEN, -2300, -2280, 938, 940, 205, 212)


def up_armoury(m):
    """A cabinet of body armour and ammunition by the gun room's garden door."""
    m.box(FRAME, 2690, 2775, 150, 440, G, G + 8)
    m.box(FRAME, 2765, 2775, 150, 440, G + 8, G + 225)
    m.box(FRAME, 2690, 2775, 150, 156, G + 8, G + 225)
    m.box(FRAME, 2690, 2775, 434, 440, G + 8, G + 225)
    m.box(FRAME, 2690, 2775, 150, 440, G + 225, G + 232)
    m.box(LAMP, 2700, 2706, 160, 430, G + 221, G + 225)
    for k in range(3):
        v = 176 + k * 88
        m.box(HEDGE, 2726, 2748, v, v + 62, G + 128, G + 196)         # vests
        m.box(LEATHER, 2720, 2726, v + 10, v + 52, G + 140, G + 172)
        for z in (G + 8, G + 42, G + 76):
            m.box((GREEN, EARTH, GREEN)[k], 2705, 2760, v - 8, v + 66, z, z + 30)
            m.box(BRASS, 2703, 2705, v + 18, v + 40, z + 10, z + 20)
    m.box(FRAME, 2696, 2770, 160, 430, G + 112, G + 116)


def up_gym(m):
    """An open pavilion on the west lawn."""
    u0, u1, v0, v1 = -4950, -4050, 3150, 3850
    m.box(TIMBER, u0, u1, v0, v1, 0, 16)
    for u in (u0 + 10, u1 - 30):
        for v in (v0 + 10, v1 - 30):
            m.box(FRAME, u, u + 20, v, v + 20, 16, 290)
    m.box(TIMBER, u0 - 50, u1 + 50, v0 - 50, v1 + 50, 290, 306)
    m.box(FRAME, u0 - 56, u1 + 56, v0 - 56, v1 + 56, 300, 312)
    m.box(LAMP, u0 + 150, u1 - 150, v0 + 340, v0 + 350, 286, 290)
    m.box(RUG, u0 + 80, u1 - 80, v0 + 80, v1 - 80, 16, 18)
    for u in (u0 + 180, u0 + 420):                                    # benches with a bar over each
        m.box(LEATHER, u, u + 44, v0 + 200, v0 + 330, 58, 68)
        m.box(FRAME, u + 8, u + 36, v0 + 210, v0 + 320, 18, 58)
        for s in (-14, 52):
            m.box(FRAME, u + s, u + s + 6, v0 + 190, v0 + 196, 18, 118)
        m.box(FRAME, u - 70, u + 114, v0 + 191, v0 + 195, 112, 116)
        for s in (-62, 98):
            m.box(FRAME, u + s, u + s + 8, v0 + 170, v0 + 216, 91, 137)
    m.box(FRAME, u1 - 210, u1 - 204, v0 + 330, v0 + 336, 270, 290)
    m.cylinder(LEATHER, u1 - 207, v0 + 333, 19, 110, 235, 14)          # the heavy bag
    m.box(FRAME, u1 - 208, u1 - 206, v0 + 332, v0 + 334, 235, 290)
    m.box(FRAME, u0 + 100, u0 + 420, v1 - 110, v1 - 60, 40, 48)
    m.box(FRAME, u0 + 100, u0 + 420, v1 - 110, v1 - 60, 76, 84)
    for k in range(8):
        for z in (48, 84):
            u = u0 + 112 + k * 38
            m.box(FRAME, u, u + 9, v1 - 104, v1 - 66, z, z + 14)
            m.box(FRAME, u + 18, u + 27, v1 - 104, v1 - 66, z, z + 14)
            m.box(BRASS, u + 9, u + 18, v1 - 88, v1 - 82, z + 5, z + 9)


def up_garden(m):
    """A fountain on the west lawn, and lanterns along the paths."""
    u, v = -2500, 2100
    for r0, z0, z1, mat in ((330, 0, 46, STONE), (300, 46, 47, WATER), (60, 46, 120, STONE), (165, 120, 138, STONE), (150, 138, 139, WATER), (34, 138, 200, STONE), (78, 200, 212, STONE), (68, 212, 213, WATER), (12, 212, 250, BRASS)):
        m.cylinder(mat, u, v, r0, z0, z1, 32)
    for a, b in ((325, 95), (230, 230), (95, 325)):
        m.solids.append((u - a, u + a, v - b, v + b, 0, 46))
    for a, b in ((-900, 2500), (-900, 3300), (-1900, 1300), (-1900, 2900), (-3100, 1300), (-3100, 2900), (1900, 2500), (1900, 3300), (2300, 1500), (-3700, 2100)):
        m.thin = True
        m.box(FRAME, a - 5, a + 5, b - 5, b + 5, 0, 96)
        m.box(LAMP, a - 13, a + 13, b - 13, b + 13, 96, 128)
        m.box(FRAME, a - 17, a + 17, b - 17, b + 17, 128, 134)
        m.thin = False
    for k in range(10):                                               # roses along the drive's inside edge
        for s in (-1, 1):
            m.box((RED, LINEN, YELLOW)[k % 3], s * 690 - 34, s * 690 + 34, -3620 + k * 82, -3576 + k * 82, 95, 108)


PARTS = {"SM_House": house, "SM_HouseInside": furniture, "SM_Estate": grounds,
         "SM_Jacaranda": garden_tree(BLOSSOM, 3, 720, 430), "SM_WildFig": garden_tree(LEAF, 5, 640, 470),
         "SM_Gate": gate, "SM_Garage": garage, "SM_UpBays": more_bays, "SM_UpWorkshop": up_workshop, "SM_UpSolar": up_solar,
         "SM_UpArmoury": up_armoury, "SM_UpGym": up_gym, "SM_UpGarden": up_garden}
MOVES = ("SM_Gate",)                     # slides: no walking on its triangles, plain boxes instead
TREES = ("SM_Jacaranda", "SM_WildFig")


def build(name):
    m = Shape(1)
    m.z, m.solids, m.thin = 0, [], False
    PARTS[name](m)
    return m


if __name__ == "__main__":
    for name in PARTS:
        s = build(name)
        print(name, s.triangles(), "triangles", len(s.solids), "solids", sorted(SLOTS[k] for k in s.parts))
