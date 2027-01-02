# What lies between the towns, and the edge of the world. Run by make_marshalltown.py after place_towns.py, with the
# helpers of both at hand; the plan is veld_plan.py's (Saved/Towns/Veld.json).
VELD = json.load(open(ROOT_DIR + "/Saved/Towns/Veld.json", encoding="utf-8"))
bulk = {}
for kind, x, y, yaw, k, *high_ in VELD["parts"]:
    bulk.setdefault(kind, []).append((at_(x, y, high_[0] if high_ else 0, yaw, k), ()))
for kind, where in sorted(bulk.items()):
    _, how_, cull = street_kit.PARTS[kind]
    mesh = unreal.load_asset(CITY + "/Street/SM_" + kind)
    assert mesh, kind
    numbered("Veld_" + kind, mesh, where, float(cull), how_ in ("stay", "loose"), how_ != "air", how_ == "loose")
bulk = {}
for mesh, coat, x, y, yaw, k in VELD["buildings"]:
    bulk.setdefault((mesh, coat), []).append(at_(x, y, 0, yaw, (k, 1, 1)))
for (mesh, coat), where in sorted(bulk.items()):
    body = unreal.load_asset("%s/Meshes/SM_%s" % (CITY, mesh))
    skin = unreal.load_asset("%s/Materials/MI_Wall_%s" % (CITY, coat))
    assert body and skin, (mesh, coat)
    many("Veld_%s_%s" % (mesh, coat), body, skin, where, 110000.0, solid=True)
bulk = {}
for coat, x, y, sx, sy, h, yaw in VELD["walls"]:
    bulk.setdefault(coat, []).append(slab_(x, y, -4, sx, sy, h + 4, yaw))
for coat, where in sorted(bulk.items()):
    many("Veld_Walls_" + coat, SHAPES["Cube"], unreal.load_asset(CITY + "/Materials/MI_Garden_" + coat), where, 26000.0, solid=True)
GROUNDS = {"tar": M["asphalt"], "dirt": unreal.load_asset(CITY + "/Materials/MI_Dirt"), "grass": M["grass"], "white": M["white"]}
bulk = {}
for mat, x, y, long_, wide_, yaw, top in VELD["strips"]:
    if mat == "water":
        shape("Plane", (x, y, top), (long_ + 500, wide_, 100), unreal.load_asset(CITY + "/Materials/M_Lake"), yaw=yaw, label="River", collide=False, shadow=False)
    else:
        bulk.setdefault(mat, []).append(slab_(x, y, top - 8, long_, wide_, 8, yaw))
for mat, where in sorted(bulk.items()):
    whole("Veld_Ground_" + mat, SHAPES["Cube"], GROUNDS[mat], where, 150000, solid=False, shadow=False)
for mat, x, y, w, d, h in VELD["cones"]:
    shape("Cone", (x, y, h / 2.0 - 20), (w, d, h), M[mat], label="MineDump" if mat == "mine" else "Koppie", shadow=False)
for kind, x, y, k in VELD["plants"]:
    plant(kind, x, y, 0, k)
for text, x, y, z, yaw, size in VELD["signs"]:
    sign(text, (x, y, z), yaw, size, (235, 225, 200))
poles_ = []
for x, y, yaw, top, line in VELD["boards"]:
    c_, s__ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    for u in (-380, 380):
        poles_.append(slab_(x + u * c_, y + u * s__, 0, 28, 28, 520, yaw))
    box(x, y, 480, 1200, 30, 480, M["dark"], yaw=yaw, label="Board", shadow=False)
    for text, z, size in ((top, 770, min(150, 1500 // len(top))), (line, 600, min(90, 1700 // len(line)))):
        sign(text, (x + 19 * s__, y - 19 * c_, z), yaw - 90, size, (250, 205, 90) if z > 700 else (235, 235, 235))
many("BoardPoles", SHAPES["Cube"], M["concrete"], poles_, 60000.0, solid=True, shadow=False)
for name_, x, y, z, yaw in VELD["stations"]:
    a = spawn(unreal.RANDStation, (x, y, z), yaw, "Station_" + name_)
    a.set_editor_property("station_name", name_)
grass_ = spawn(unreal.RANDVeldGrass, (0, 0, 0), 0, "VeldGrass")
grass_.set_ground(VELD["ground"]["bits"], VELD["ground"]["across"], unreal.Vector2D(*VELD["ground"]["corner"]), VELD["ground"]["side"])
# The edge of the world: a farm fence, and a wall nobody sees.
edge_ = []
for ax, ay, bx, by in VELD["edge"]:
    wall_unseen(min(ax, bx), min(ay, by), max(ax, bx), max(ay, by))
    flat_, long_ = ay == by, abs(bx - ax) + abs(by - ay)
    for k in range(int(long_ // 1000)):
        x, y = (min(ax, bx) + 500 + k * 1000, ay) if flat_ else (ax, min(ay, by) + 500 + k * 1000)
        edge_.append(cube(x, y, 0, 12, 12, 190))
        for z in (55, 110, 165):
            edge_.append(cube(x, y, z, 1000 if flat_ else 4, 4 if flat_ else 1000, 4))
many("VeldFence", SHAPES["Cube"], M["dark"], edge_, 14000.0, shadow=False)
print("CITY veld", {k: len(v) for k, v in VELD.items()})
