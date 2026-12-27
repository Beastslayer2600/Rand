# The shops he can walk into, one shell for each kind, and the furniture for a house of his
# own. Pure Python shapes on house_kit's Shape; make_house.py bakes them with the house.
#
# A shop is 2100 square, its middle at (0, 0). The door is in the front, which faces -v, and
# there are windows to the east; make_marshalltown.py turns it to its corner. ARANDShop puts
# up the name, the stock that is a model of its own (guns, cars) and the person at the till.
import house_kit as kit
from house_kit import (WHITE, TIMBER, STONE, FRAME, FLOOR, GLASS, CONCRETE, LEATHER, LINEN, HEDGE, LAMP, EARTH, BRASS, RUG, INSIDE,
                       RED, GREEN, BLUE, YELLOW, tyre_stack, workbench, sofa, table, chair, plant)

H, TOP, F = 1050, 400, 12          # half the width, the ceiling, the floor
BOARD = {"Food": YELLOW, "Medic": GREEN, "Guns": FRAME, "Clothes": RUG, "Dealer": BLUE, "Workshop": RED}
GOODS = (RED, YELLOW, GREEN, BLUE, LINEN, EARTH, BRASS)


def shell(m, kind):
    garage = kind == "Workshop"
    outside = {"Food": WHITE, "Medic": WHITE, "Guns": STONE, "Clothes": TIMBER, "Dealer": FRAME, "Workshop": STONE}[kind]
    m.box(CONCRETE if garage else FLOOR, -H, H, -H, H, 0, F)
    m.box(outside, -H, H, H - 25, H, F, TOP + 120)
    m.box(outside, -H, -H + 25, -H, H - 25, F, TOP + 120)
    m.box(INSIDE, -H + 25, H - 25, H - 28, H - 25, F, TOP)
    m.box(INSIDE, -H + 25, -H + 28, -H + 25, H - 28, F, TOP)
    # Front: a door in the middle and glass on both sides of it, or for the workshop one wide opening.
    if garage:
        doors, panes = [(-900, 300, F, 345)], [(480, 900)]
    else:
        doors, panes = [(-140, 140, F, 290)], [(-960, -190), (190, 960)]
    m.wall(outside, "u", -H + 25, H, -H, -H + 25, F, TOP + 120, doors + [(a, b, 62, 300) for a, b in panes])
    for a, b in panes:
        m.glazing("u", a, b, -H + 12, 62, 300, max(1, round((b - a) / 260)))
    m.wall(outside, "v", -H + 25, H - 25, H - 25, H, F, TOP + 120, [(-900, -60, 62, 300)])
    m.glazing("v", -900, -60, H - 12, 62, 300, 3)
    for a, b, _, top in doors:
        m.box(FRAME, a - 8, a, -H - 3, -H + 28, F, top)
        m.box(FRAME, b, b + 8, -H - 3, -H + 28, F, top)
        m.box(FRAME, a - 8, b + 8, -H - 3, -H + 28, top, top + 8)
    # The board the name goes on, over both street sides, and an awning.
    m.box(BOARD[kind], -H - 14, H + 14, -H - 14, -H, 322, 402)
    m.box(BOARD[kind], H, H + 14, -H, 200, 322, 402)
    m.box(LAMP, -H + 60, H - 60, -H - 40, -H - 34, 412, 418)
    m.box(FRAME, -H + 40, H - 40, -H - 44, -H, 418, 424)
    if not garage:
        m.slope(BOARD[kind], (-980, -H - 14, 320), (980, -H - 14, 320), (980, -H - 150, 286), (-980, -H - 150, 286))
        m.quad(BOARD[kind], [(-980, -H - 14, 319), (980, -H - 14, 319), (980, -H - 150, 285), (-980, -H - 150, 285)], (0, -0.24, -0.97), [(0, 0), (19, 0), (19, 1.4), (0, 1.4)])
    m.box(INSIDE, -H + 25, H - 25, -H + 25, H - 25, TOP, TOP + 20)
    m.box(CONCRETE, -H, H, -H, H, TOP + 20, TOP + 30)
    m.box(FRAME, -H - 6, H + 6, -H - 6, H + 6, TOP + 120, TOP + 128)
    for u in (-620, 0, 620):
        for v in (-560, 100, 700):
            m.box(LAMP, u - 90, u + 90, v - 9, v + 9, TOP - 5, TOP)
    for u, v in ((-500, 300), (300, 500)):                 # air conditioners on the roof
        m.box(LINEN, u, u + 120, v, v + 90, TOP + 30, TOP + 110)


def counter(m, u0, u1, mat=TIMBER, top=STONE):
    m.box(mat, u0, u1, 330, 392, F, F + 92)
    m.box(top, u0 - 8, u1 + 8, 322, 400, F + 92, F + 98)
    u = (u0 + u1) / 2 + 90
    m.box(FRAME, u, u + 42, 346, 376, F + 98, F + 124)        # the till
    m.box(BLUE, u + 5, u + 37, 344, 346, F + 104, F + 120)


def shelf(m, u0, u1, v0, v1, seed, high=5, goods=GOODS, back=None):
    """Shelving along u or v, stocked on both sides unless it has a wall behind it."""
    along_u = u1 - u0 > v1 - v0
    m.box(FRAME, u0, u1, v0, v1, F, F + 14)
    k = seed
    for s in range(high):
        z = F + 14 + s * 36
        m.box(LINEN, u0, u1, v0, v1, z, z + 3)
        a, end = (u0 + 4, u1 - 4) if along_u else (v0 + 4, v1 - 4)
        while a < end - 10:
            k = (k * 73 + 41) % 997
            w, h = 10 + k % 17, 14 + k % 15
            w = min(w, end - a)
            mat = goods[k % len(goods)]
            if k % 11:
                m.thin = True
                if along_u:
                    m.box(mat, a, a + w - 1.5, v0 + 5, v1 - 5, z + 3, z + 3 + h)
                else:
                    m.box(mat, u0 + 5, u1 - 5, a, a + w - 1.5, z + 3, z + 3 + h)
                m.thin = False
            a += w
    if along_u:
        for u in (u0 - 3, u1):
            m.box(FRAME, u, u + 3, v0, v1, F, F + 14 + high * 36)
    else:
        for v in (v0 - 3, v1):
            m.box(FRAME, u0, u1, v, v + 3, F, F + 14 + high * 36)


def food(m):
    shell(m, "Food")
    counter(m, -420, 420, RED, LINEN)
    shelf(m, -420, 420, 960, 1020, 7, 6)
    for k, u in enumerate((-760, -500, 480)):
        shelf(m, u, u + 62, -620, 60, 11 + k * 5)
    # Cold drinks along the west wall, lit from inside.
    for k in range(5):
        v = 200 + k * 150
        m.box(FRAME, -1020, -950, v, v + 146, F, F + 210)
        m.box(LAMP, -950, -948, v + 6, v + 140, F + 200, F + 206)
        m.thin = True
        for s in range(5):
            for q in range(9):
                m.box(GOODS[(k + s * 2 + q // 3) % 5], -950, -944, v + 10 + q * 14.4, v + 20 + q * 14.4, F + 16 + s * 36, F + 40 + s * 36)
        m.thin = False
        m.box(GLASS, -942, -940, v + 3, v + 143, F + 8, F + 206)
    # Two tables by the east window for whoever is staying.
    for v in (-700, -330):
        table(m, TIMBER, 800, 910, v, v + 110, 75)
        chair(m, 855, v - 40, 1)
        chair(m, 855, v + 150, -1)
    m.box(FRAME, 460, 600, 330, 392, F, F + 92)                 # hot plate and pies
    m.box(GLASS, 462, 598, 332, 390, F + 98, F + 140)
    m.box(EARTH, 470, 590, 344, 380, F + 98, F + 110)


def medic(m):
    shell(m, "Medic")
    counter(m, -500, 500, LINEN, GREEN)
    clean = (LINEN, GREEN, LINEN, BLUE, LINEN, RED)
    shelf(m, -700, 700, 960, 1020, 3, 7, clean)
    for k, u in enumerate((-800, -420, 420)):
        shelf(m, u, u + 56, -640, 40, 23 + k * 9, 4, clean)
    shelf(m, -1018, -970, -700, 800, 5, 5, clean)
    for a, b in ((8, 34), (34, 8)):                             # the cross
        m.box(GREEN, 780 - a, 780 + a, 1016, 1022, 250 - b, 250 + b)
    m.box(LINEN, 720, 840, 1020, 1024, 190, 310)
    for v in (-620, -520, -420):
        chair(m, 940, v, 1)


def guns(m):
    shell(m, "Guns")
    # A glass-topped counter with pistols under it; the rest hang behind (ARANDShop).
    m.box(TIMBER, -560, 560, 330, 400, F, F + 60)
    m.box(GLASS, -560, 560, 330, 400, F + 60, F + 96)
    m.box(FRAME, -564, 564, 326, 404, F + 96, F + 100)
    m.box(LINEN, -556, 556, 334, 396, F + 60, F + 62)
    m.box(TIMBER, -800, 800, 1010, 1022, F + 20, F + 330)
    m.slats(FRAME, "u", -790, 780, 1005, 1010, F + 60, F + 320, 60, 4)
    m.box(LAMP, -700, 700, 990, 996, F + 335, F + 341)
    shelf(m, -1018, -960, -600, 700, 31, 4, (HEDGE, EARTH, GREEN, FRAME, BRASS))
    for u in (-560, 300):
        m.box(FRAME, u, u + 260, -420, -330, F, F + 50)
        for k in range(4):
            m.box((GREEN, EARTH)[k % 2], u + 8 + k * 62, u + 62 + k * 62, -410, -340, F + 50, F + 84)
    for k in range(3):                                          # targets on the west wall
        for r_, mat in ((34, LINEN), (24, FRAME), (12, RED)):
            m.box(mat, -1022, -1020 + (40 - r_) / 10, -860 + k * 90 - r_, -860 + k * 90 + r_, 240 - r_, 240 + r_)
    for z in range(66, 300, 26):                                # burglar bars
        m.box(FRAME, 1034, 1036, -900, -60, z, z + 2)


def clothes(m):
    shell(m, "Clothes")
    counter(m, -300, 300, TIMBER, LINEN)
    m.box(RUG, -300, 300, -800, 200, F, F + 1.5)
    k = 5
    for u, v0, v1 in ((-760, -700, 100), (-480, -700, 100), (520, -700, 100)):
        m.box(FRAME, u - 1.5, u + 1.5, v0, v1, F + 160, F + 163)
        for v in (v0, v1 - 4):
            m.box(FRAME, u - 2, u + 2, v, v + 4, F, F + 160)
            m.box(FRAME, u - 30, u + 30, v - 2, v + 6, F, F + 4)
        v = v0 + 14
        m.thin = True
        while v < v1 - 20:
            k = (k * 73 + 41) % 997
            m.box((FRAME, LINEN, BLUE, RUG, LEATHER, HEDGE, EARTH, FRAME)[k % 8], u - 23, u + 23, v, v + 5, F + 62 + k % 20, F + 156)
            v += 9 + k % 4
        m.thin = False
    for z in range(5):                                          # folded shirts behind the till
        m.box(TIMBER, -700, 700, 960, 1020, F + 30 + z * 44, F + 34 + z * 44)
        for q in range(17):
            k = (k * 73 + 41) % 997
            m.box((LINEN, BLUE, LINEN, RUG, FRAME, EARTH, HEDGE)[k % 7], -690 + q * 82, -630 + q * 82, 965, 1015, F + 34 + z * 44, F + 46 + z * 44 + k % 18)
    for v in (300, 620):                                        # a glass to look in
        m.box(TIMBER, -1022, -1016, v, v + 130, F + 10, F + 230)
        m.box(GLASS, -1016, -1014, v + 8, v + 122, F + 18, F + 222)
    sofa_at(m, LEATHER, 820, -420, 200, (-1, 0))
    plant_at(m, 900, 250, 150)


def dealer(m):
    shell(m, "Dealer")
    # Two cars stand on these (ARANDShop); the desk is at the back.
    for u in (-560, 560):
        m.box(FRAME, u - 290, u + 290, -870, 130, F, F + 5)
        m.box(LAMP, u - 282, u + 282, -874, -870, F, F + 5)
    counter(m, -220, 220, FRAME, LINEN)
    for u in (-560, 560):
        m.box(TIMBER, u - 90, u + 90, 560, 640, F + 70, F + 76)
        m.box(FRAME, u - 80, u + 80, 570, 630, F, F + 70)
        chair_at(m, u, 520, 1)
        chair_at(m, u, 690, -1)
    for k, mat in enumerate((BLUE, LINEN, RED)):
        m.box(FRAME, -640 + k * 460, -280 + k * 460, 1014, 1022, 170, 350)
        m.box(mat, -630 + k * 460, -290 + k * 460, 1012, 1014, 180, 340)
    plant_at(m, -960, 900, 180)
    plant_at(m, 940, 900, 180)


def workshop(m):
    shell(m, "Workshop")
    counter(m, 520, 960, RED, CONCRETE)
    # A two-post lift he can drive on to, benches and the usual mess along the walls.
    for u in (-520, -80):
        m.box(YELLOW, u - 14, u + 14, -330, -290, F, 330)
        m.box(FRAME, u - 30, u + 30, -350, -270, F, F + 4)
    m.box(YELLOW, -534, -66, -325, -295, 330, 350)
    workbench(m, -960, -420, 940, 1020, F)
    workbench(m, -1020, -950, 100, 760, F)
    m.box(TIMBER, -960, -420, 1016, 1022, 140, 300)
    for k in range(12):
        m.box((FRAME, BRASS, RED, LINEN)[k % 4], -940 + k * 43, -930 + k * 43, 1010, 1016, 170 + (k * 13) % 30, 230 + (k * 29) % 50)
    m.box(RED, -330, -230, 960, 1020, F, F + 110)
    for z in range(16, 104, 14):
        m.box(FRAME, -326, -234, 958, 960, F + z, F + z + 2)
    for u, v, n in ((60, 960, 6), (140, 965, 5), (220, 955, 6), (300, 965, 4), (380, 960, 6), (-980, -300, 5), (-980, -380, 4)):
        tyre_stack(m, u, v, n, F)
    for u, mat in ((-980, BLUE), (-915, GREEN), (-980, RED)):
        m.cylinder(mat, u, -120 if mat != RED else -190, 29, F, F + 88, 16)
    m.box(FRAME, 40, 140, 860, 920, F, F + 10)
    m.cylinder(BLUE, 600, 940, 30, F, F + 130, 16)              # compressor
    shelf(m, 700, 1000, 960, 1015, 17, 5, (FRAME, YELLOW, BLUE, LINEN, RED))
    m.box(EARTH, -640, -300, 300, 420, F, F + 0.6)              # oil on the floor


def sofa_at(m, mat, u, v, long_, face):
    m.z = F
    sofa(m, mat, u, v, long_, face)


def chair_at(m, u, v, dv):
    m.z = F
    chair(m, u, v, dv)


def plant_at(m, u, v, h):
    m.z = F
    plant(m, u, v, h)


# --- rooms for his own house: everything within 110 of the middle, so there is a way round ---
def own_lounge(m):
    m.box(RUG, -108, 108, -100, 108, 0, 1.5)
    sofa(m, LINEN, 0, -58, 190, (0, 1))
    table(m, TIMBER, -50, 50, 30, 75, 38)
    m.box(LEATHER, -20, 15, 42, 62, 38, 42)
    m.box(FRAME, -70, 70, 98, 104, 40, 118)
    m.box(TIMBER, -85, 85, 88, 108, 0, 40)


def own_kitchen(m):
    m.box(TIMBER, -105, 105, -42, 42, 0, 86)
    m.box(STONE, -110, 110, -48, 60, 86, 92)
    m.box(FRAME, -80, -20, -34, 16, 92, 93)
    m.box(LINEN, 30, 84, -30, 14, 92, 93)
    m.box(BRASS, 56, 59, 16, 19, 93, 122)
    m.box(BRASS, 56, 59, 0, 19, 119, 122)
    for u in (-70, 0, 70):
        m.cylinder(LEATHER, u, 86, 17, 62, 68, 12)
        m.cylinder(FRAME, u, 86, 3, 0, 62, 8)
        m.cylinder(FRAME, u, 86, 16, 0, 2, 12)


def own_bedroom(m):
    m.box(RUG, -108, 108, -30, 108, 0, 1.5)
    m.box(TIMBER, -84, 84, -108, -100, 0, 110)
    m.box(TIMBER, -78, 78, -100, 104, 10, 30)
    m.box(LINEN, -74, 74, -98, 100, 30, 54)
    m.box(LEATHER, -77, 77, -20, 104, 32, 57)
    for u in (-66, 6):
        m.box(LINEN, u, u + 60, -94, -52, 54, 70)
    for u in (-108, 84):
        m.box(TIMBER, u, u + 24, -106, -76, 0, 46)
        m.cylinder(LAMP, u + 12, -91, 8, 58, 74, 10)
        m.cylinder(BRASS, u + 12, -91, 2, 46, 58, 8)


def own_study(m):
    m.box(TIMBER, -90, 90, -30, 40, 70, 76)
    m.box(TIMBER, -86, -40, -26, 36, 0, 70)
    m.box(FRAME, 80, 86, -26, 36, 0, 70)
    m.box(FRAME, -30, 40, 14, 18, 84, 124)
    m.box(FRAME, -5, 15, 8, 24, 76, 84)
    m.box(LINEN, -20, 12, -18, 4, 76, 78)
    chair(m, 5, -68, 1)
    m.box(TIMBER, -100, 100, 84, 108, 0, 5)
    k = 9
    for z in range(0, 180, 36):
        m.box(TIMBER, -100, 100, 84, 108, z, z + 4)
        u = -94.0
        while z < 170 and u < 88:
            k = (k * 73 + 41) % 997
            m.box((LEATHER, RUG, HEDGE, LINEN, BLUE, STONE)[k % 6], u, u + 3 + k % 5, 88, 104, z + 4, z + 24 + k % 9)
            u += 4 + k % 5


SHOPS = {"SM_ShopFood": food, "SM_ShopMedic": medic, "SM_ShopGuns": guns, "SM_ShopClothes": clothes, "SM_ShopDealer": dealer, "SM_ShopWorkshop": workshop}
kit.PARTS.update(SHOPS)
kit.PARTS.update({"SM_OwnLounge": own_lounge, "SM_OwnKitchen": own_kitchen, "SM_OwnBedroom": own_bedroom, "SM_OwnStudy": own_study})

if __name__ == "__main__":
    for name in list(SHOPS) + ["SM_OwnLounge", "SM_OwnKitchen", "SM_OwnBedroom", "SM_OwnStudy", "SM_Garage", "SM_UpGym", "SM_UpSolar", "SM_UpGarden", "SM_Gate"]:
        s = kit.build(name)
        print(name, s.triangles(), "triangles", len(s.solids), "solids", sorted(kit.SLOTS[k] for k in s.parts))
