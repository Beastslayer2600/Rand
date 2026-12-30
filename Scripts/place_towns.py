# Puts Sandton, Centurion and the highway on the map. Run by make_marshalltown.py, with its helpers at hand;
# the plan is town_plan.py's (Saved/Towns), the ground make_towns.py's.
import json

TOWN = {name: json.load(open("%s/Saved/Towns/%s.json" % (ROOT_DIR, name), encoding="utf-8")) for name in ("Sandton", "Centurion", "Highway")}
HOUSES = eval("{" + open(ROOT_DIR + "/Scripts/make_city_assets.py", encoding="utf-8").read().split("BUILDINGS = {", 1)[1].split("\n}\n", 1)[0].replace("CORNER", "1").replace("FRONT", "2") + "}")
FLOORS = {name[3:]: v[3] for name, v in HOUSES.items()}


def at_(x, y, z, yaw=0.0, k=1.0):
    return T_(location=V(x, y, z), rotation=unreal.Rotator(roll=0, pitch=0, yaw=yaw), scale=V(*k) if isinstance(k, (tuple, list)) else V(k, k, k))


def slab_(x, y, z0, sx, sy, sz, yaw):
    return T_(location=V(x, y, z0 + sz / 2.0), rotation=unreal.Rotator(roll=0, pitch=0, yaw=yaw), scale=V(sx / 100.0, sy / 100.0, sz / 100.0))


def whole(label, mesh, skin, where, cull, solid=True, shadow=True):
    """One mesh many times all over town, as one thing to draw."""
    if where:
        s_ = spawn(unreal.RANDScatter, (0, 0, 0), 0, label)
        s_.fill(mesh, skin, where, float(cull), solid, shadow)


def wall_unseen(x0, y0, x1, y1):
    w_ = box((x0 + x1) / 2, (y0 + y1) / 2, 0, max(60.0, x1 - x0), max(60.0, y1 - y0), 3000, M["dark"], label="Boundary", shadow=False)
    w_.set_actor_hidden_in_game(True)


SHOP_KINDS = {"Food": unreal.RANDShopKind.FOOD, "Medic": unreal.RANDShopKind.MEDIC, "Guns": unreal.RANDShopKind.GUNS, "Clothes": unreal.RANDShopKind.CLOTHES, "Dealer": unreal.RANDShopKind.DEALER, "Workshop": unreal.RANDShopKind.WORKSHOP}
lights_ = []
for name_, plan_ in TOWN.items():
    for tile in plan_["tiles"]:
        mesh = unreal.load_asset(("%s/Towns/SM_%s_%d_%d" % (CITY, name_, tile["i"], tile["j"])).replace("-", "m"))
        assert mesh, ("no ground for", name_, tile["i"], tile["j"])
        a = actors.spawn_actor_from_object(mesh, V(tile["x"], tile["y"], 0))
        a.set_actor_label("Ground_%s" % name_)
        c = a.static_mesh_component
        c.set_editor_property("cast_shadow", False)
        c.set_editor_property("ld_max_draw_distance", 130000.0)
        if not set(tile["parts"]) - {"tar", "paint", "water"}:
            c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    things = plan_["things"]
    for kind, where in sorted(things.items()):
        _, how_, cull = street_kit.PARTS[kind]
        mesh = unreal.load_asset(CITY + "/Street/SM_" + kind)
        assert mesh, kind
        numbered("%s_%s" % (name_, kind), mesh, [(at_(x, y, z, yaw, k), numbers) for x, y, z, yaw, k, numbers in where], float(cull), how_ in ("stay", "loose"), how_ != "air", how_ == "loose")
        if kind == "LampTwo":
            for x, y, z, yaw, k, _ in where:
                c_, s__ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
                lights_ += [(x + 245 * s__, y - 245 * c_, 890.0), (x - 245 * s__, y + 245 * c_, 890.0)]
    if name_ == "Highway":
        # What grows beside it, and the yellow hills that the gold came out of.
        wild_ = random.Random(1886)
        for (ax, ay), (bx, by) in zip(plan_["line"], plan_["line"][1:]):
            m_ = math.dist((ax, ay), (bx, by))
            if not 100 < m_ < 2500 or by > -50000:
                continue
            ux, uy = (bx - ax) / m_, (by - ay) / m_
            for kind, many_, near_, far_, lo_, hi_ in (("Veld1", 4, 1700, 5200, 0.8, 1.6), ("Veld2", 3, 1700, 5200, 0.8, 1.6), ("Gum", 0.5, 2600, 9000, 0.8, 1.4), ("WildFig", 0.2, 2600, 9000, 0.7, 1.1)):
                for _ in range(int(many_) + (wild_.random() < many_ % 1)):
                    s_, u_ = wild_.choice((-1, 1)) * wild_.uniform(near_, far_), wild_.uniform(0, m_)
                    gx, gy = ax + ux * u_ - uy * s_, ay + uy * u_ + ux * s_
                    if not on_route(gx, gy, 1650) and not any(p["box"][0] - 500 < gx < p["box"][2] + 500 and p["box"][1] - 500 < gy < p["box"][3] + 500 for p in TOWN.values() if "box" in p):
                        plant(kind, gx, gy, 0, wild_.uniform(lo_, hi_))
        for x, y, s_ in ((-34000, -128000, 26000), (92000, -92000, 22000), (178000, -300000, 24000), (20000, -420000, 26000), (246000, -420000, 22000)):
            shape("Cone", (x, y, 1200), (s_, s_ * 0.72, 5200), M["mine"], label="MineDump", collide=False, shadow=False)
        for x, y, yaw, top, line in plan_["boards"]:
            c_, s__ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            for text, z, size in ((top, 505, 100), (line, 385, 52)):
                sign(text, (x + 6 * s__, y - 6 * c_, z), yaw - 90, size, (235, 235, 235))
        continue
    bulk = {}
    for mesh, coat, x, y, z, yaw, k, where_ in plan_["buildings"]:
        bulk.setdefault((mesh, coat), []).append(at_(x, y, z, yaw, (k, 1, 1)))
    for (mesh, coat), where in sorted(bulk.items()):
        body = unreal.load_asset("%s/Meshes/SM_%s" % (CITY, mesh))
        assert body, mesh
        whole("%s_%s_%s" % (name_, mesh, coat), body, unreal.load_asset("%s/Materials/MI_Wall_%s" % (CITY, coat)), where, 260000 if FLOORS[mesh] > 11 else 110000)
    coats = {}
    for coat, x, y, sx, sy, h, yaw in plan_["walls"]:
        coats.setdefault(coat, []).append(slab_(x, y, KERB - 4, sx, sy, h + 4, yaw))
    for coat, where in sorted(coats.items()):
        many("%s_Walls_%s" % (name_, coat), SHAPES["Cube"], M["dark"] if coat == "Gate" else unreal.load_asset(CITY + "/Materials/MI_Garden_" + coat), where, 26000.0, solid=True)
    many(name_ + "_Lots", SHAPES["Cube"], SURFACE["concrete"], [slab_(x, y, KERB - 4, w, d, 7, yaw) for x, y, yaw, w, d in plan_["lots"]], 60000.0, solid=True, shadow=False)
    for kind, x, y, z, k in plan_["trees"]:
        plant(kind, x, y, z, k)
    numbered(name_ + "_LampTall", unreal.load_asset(CITY + "/Street/SM_LampTall"), [(at_(x, y, KERB, yaw), ()) for x, y, yaw, lit in plan_["lamps"]], float(street_kit.PARTS["LampTall"][2]), True, True, False)
    for x, y, yaw, lit in plan_["lamps"]:
        c_, s__ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        lights_.append((x + 245 * s__, y - 245 * c_, KERB + 890.0))
    for cull, where in sorted(plan_["cards"].items()):
        numbered("%s_Cards%s" % (name_, cull), unreal.load_asset(CITY + "/Street/SM_Card"), [(T_(location=V(x, y, z), rotation=unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw), scale=V(w, h, 1)), uv) for x, y, z, yaw, pitch, roll, w, h, uv in where], float(cull), False, False, False)
    for kind, shop_, x, y, yaw in plan_["shops"]:
        a = spawn(unreal.RANDShop, (x, y, KERB), yaw, "Shop_" + shop_)
        a.set_editor_property("kind", SHOP_KINDS[kind])
        a.set_editor_property("shop_name", shop_)
        shell = actors.spawn_actor_from_object(unreal.load_asset(CITY + "/House/SM_Shop" + kind), V(x, y, KERB), unreal.Rotator(roll=0, pitch=0, yaw=yaw))
        shell.set_actor_label("ShopShell_" + shop_)
        tag_ = {"The Corner Kitchen": "Place_Sandton", "Lakeside Pharmacy": "Place_Centurion", "South Street Tyre & Exhaust": "Place_SouthStreet"}.get(shop_)
        if tag_:                    # where side jobs begin and end: on the pavement by the door
            place(tag_, (x + 1500 * math.sin(math.radians(yaw)), y - 1500 * math.cos(math.radians(yaw)), KERB + 100))
    for what, price, rent, x, y, yaw in plan_["homes"]:
        a = prop(what, unreal.RANDPropertyType.RESIDENTIAL, price, rent, x, y)
        a.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=yaw), False)
    for kind, x, y, z, yaw in plan_["spots"]:
        street.spots.append((kind, x, y, z, yaw))
    # Round the edge a fence, and a wall nobody sees; the highway goes through.
    x0, y0, x1, y1 = plan_["box"]
    for ax, ay, bx, by in ((x0, y0, x1, y0), (x0, y1, x1, y1), (x0, y0, x0, y1), (x1, y0, x1, y1)):
        flat_ = ay == by
        cuts = [(ax if flat_ else ay, 0.0)] + sorted((gx if flat_ else gy, r) for gx, gy, r in plan_["gaps"] if (abs(gy - ay) < 5 if flat_ else abs(gx - ax) < 5)) + [(bx if flat_ else by, 0.0)]
        for (u, r), (v, q) in zip(cuts, cuts[1:]):
            lo, hi = u + r, v - q
            if hi - lo > 100:
                wall_unseen(*((lo, ay, hi, ay) if flat_ else (ax, lo, ax, hi)))
# Where the light of a street lamp comes from: a few real lights go along with whoever is near (ARANDLampLights).
lamps_ = spawn(unreal.RANDLampLights, (0, 0, 0), 0, "LampLights")
lamps_.set_heads([V(*p) for p in lights_])
print("CITY towns", {n: (len(p["tiles"]), len(p.get("buildings", ()))) for n, p in TOWN.items()}, "lamps", len(lights_))
