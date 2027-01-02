# Builds /Game/Maps/L_Marshalltown: the playable Marshalltown district. The buildings and
# street surfaces come from make_city_assets.py (run that first); the rest is engine
# primitives. All of it is made by code, so it needs no downloaded assets.
#
#   UnrealEditor-Cmd.exe C:\RAND\RAND.uproject -RenderOffscreen -ExecCmds="py C:/RAND/Scripts/make_marshalltown.py"
#
# Needs the full editor (not -run=pythonscript, which cannot spawn meshes). It
# waits for the navigation mesh, saves, and closes the editor itself.
# Scripts/build_and_package.ps1 does all of this. Units are centimetres.
import math
import os
import random
import sys
import unreal

ROOT_DIR = os.path.abspath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).replace(os.sep, "/")
sys.path.insert(0, ROOT_DIR + "/Scripts")
sys.modules.pop("city_blocks", None)
sys.modules.pop("street_plan", None)
sys.modules.pop("street_kit", None)
import city_blocks
import street_kit
import street_plan

random.seed(2026)
MAP = "/Game/Maps/L_Marshalltown"
MATS = "/Game/RAND/Materials"

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
V, C = unreal.Vector, unreal.LinearColor
SHAPES = {n: unreal.load_asset("/Engine/BasicShapes/" + n) for n in ("Cube", "Cylinder", "Sphere", "Cone", "Plane")}


# Crash deformation reads the car body's vertices; packaged games strip them unless told not to.
for part in ("SM_SportsCar", "SM_SportsCar_Glass"):
    body = unreal.load_asset("/Game/Vehicles/SportsCar/" + part)
    if body and not body.get_editor_property("allow_cpu_access"):
        body.set_editor_property("allow_cpu_access", True)
        print("CITY cpu access", part, EAL.save_loaded_asset(body))


# --- materials ---------------------------------------------------------------
def fresh(name, cls, factory):
    path = MATS + "/" + name
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)
    return tools.create_asset(name, MATS, cls, factory)


def vec_param(mat, name, value, y):
    p = MEL.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -900, y)
    p.set_editor_property("parameter_name", name)
    p.set_editor_property("default_value", value)
    return p


def scalar_param(mat, name, value, y):
    p = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, y)
    p.set_editor_property("parameter_name", name)
    p.set_editor_property("default_value", value)
    return p


def custom(mat, code, inputs, y, out):
    node = MEL.create_material_expression(mat, unreal.MaterialExpressionCustom, -450, y)
    node.set_editor_property("code", code)
    node.set_editor_property("output_type", out)
    slots = []
    for key, _, _ in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", key)
        slots.append(ci)
    node.set_editor_property("inputs", slots)
    for key, src, pin in inputs:
        MEL.connect_material_expressions(src, pin, node, key)
    return node


F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3
P = unreal.MaterialProperty

# What URANDSkyComponent turns: how dark it is, whether the power is on, the weather. make_sky.py makes
# it. Never write it here: every material knows each number by an identity that a rewrite would change.
city = unreal.load_asset(MATS + "/MPC_City")
missing = {"Night", "Power", "Cloud", "Wet", "Rain"} - {str(s.get_editor_property("parameter_name")) for s in city.get_editor_property("scalar_parameters")}
if missing:
    raise RuntimeError("MPC_City lacks %s: run make_sky.py and the material scripts again" % sorted(missing))


def city_param(mat, name, y):
    e_ = MEL.create_material_expression(mat, unreal.MaterialExpressionCollectionParameter, -900, y)
    e_.set_editor_property("collection", city)
    e_.set_editor_property("parameter_name", name)
    return e_


flat = fresh("M_Flat", unreal.Material, unreal.MaterialFactoryNew())
col = vec_param(flat, "Color", C(0.3, 0.3, 0.3, 1), 0)
MEL.connect_material_property(col, "", P.MP_BASE_COLOR)
MEL.connect_material_property(scalar_param(flat, "Roughness", 0.85, 200), "", P.MP_ROUGHNESS)
glow = scalar_param(flat, "Glow", 0.0, 300)
mul = MEL.create_material_expression(flat, unreal.MaterialExpressionMultiply, -450, 300)
MEL.connect_material_expressions(col, "RGB", mul, "A")
MEL.connect_material_expressions(glow, "", mul, "B")
MEL.connect_material_property(mul, "", P.MP_EMISSIVE_COLOR)
flat.set_editor_property("used_with_instanced_static_meshes", True)
MEL.recompile_material(flat)

# Ponte, seen only from afar: a window grid drawn from world position.
bld = fresh("M_Building", unreal.Material, unreal.MaterialFactoryNew())
wp = MEL.create_material_expression(bld, unreal.MaterialExpressionWorldPosition, -900, 0)
nrm = MEL.create_material_expression(bld, unreal.MaterialExpressionVertexNormalWS, -900, 100)
wall = vec_param(bld, "Wall", C(0.3, 0.25, 0.2, 1), 200)
shop = vec_param(bld, "Shop", C(0.4, 0.1, 0.05, 1), 400)
bay = scalar_param(bld, "Bay", 300.0, 600)
PRE = """
float h = abs(N.x) > 0.5 ? WP.y : WP.x;
float side = 1.0 - step(0.5, abs(N.z));
float floorH = 340.0;
float up = WP.z - 460.0;
float2 cell = float2(floor(h / Bay), floor(up / floorH));
float2 f = float2(frac(h / Bay), frac(up / floorH));
float win = side * step(0.0, up) * step(0.16, f.x) * step(f.x, 0.84) * step(0.26, f.y) * step(f.y, 0.80);
float rnd = frac(sin(dot(cell, float2(41.3, 289.1)) + N.x * 7.0 + N.y * 13.0) * 43758.5453);
float glassS = side * step(WP.z, 300.0) * step(0.06, frac(h / 420.0)) * step(40.0, WP.z);
float band = side * step(300.0, WP.z) * step(WP.z, 400.0);
"""
ins = [("WP", wp, ""), ("N", nrm, ""), ("Bay", bay, ""), ("Wall", wall, "RGB"), ("Shop", shop, "RGB")]
b = custom(bld, PRE + """
float grime = 0.82 + 0.18 * frac(sin(dot(floor(float2(h, WP.z) / 90.0), float2(12.9898, 78.233))) * 43758.5453);
float3 c = Wall * grime * (side > 0.5 ? 1.0 : 0.55);
c = lerp(c, float3(0.035, 0.050, 0.065) * (0.6 + rnd), win);
c = lerp(c, float3(0.03, 0.035, 0.04), glassS);
return lerp(c, Shop, band);
""", ins, 0, F3)
MEL.connect_material_property(b, "", P.MP_BASE_COLOR)
r = custom(bld, PRE + "return lerp(0.88, 0.22, saturate(win + glassS));", ins[:3], 300, F1)
MEL.connect_material_property(r, "", P.MP_ROUGHNESS)
lit = [("Night", city_param(bld, "Night", 700), ""), ("Power", city_param(bld, "Power", 800), "")]
e = custom(bld, PRE + """
float3 bulb = lerp(float3(1.0, 0.72, 0.38), float3(0.75, 0.85, 1.0), step(0.7, frac(rnd * 7.0)));
float on = win * step(lerp(0.88, 0.60, Night), rnd) * lerp(0.55, 0.30, Night) * (0.4 + frac(rnd * 13.0));
return Power * (on * bulb + glassS * lerp(0.10, 0.22, Night) * float3(1.0, 0.8, 0.5) + band * Night * Shop * 0.7);
""", ins[:3] + [ins[4]] + lit, 500, F3)
MEL.connect_material_property(e, "", P.MP_EMISSIVE_COLOR)
MEL.recompile_material(bld)

bulb = fresh("M_Lamp", unreal.Material, unreal.MaterialFactoryNew())
e = custom(bulb, "return float3(1.0, 0.62, 0.28) * Night * Power * 14.0;", [("Night", city_param(bulb, "Night", 0), ""), ("Power", city_param(bulb, "Power", 100), "")], 0, F3)
MEL.connect_material_property(e, "", P.MP_EMISSIVE_COLOR)
MEL.connect_material_property(vec_param(bulb, "Color", C(0.6, 0.58, 0.52, 1), 300), "", P.MP_BASE_COLOR)
MEL.recompile_material(bulb)


def instance(name, parent, vectors=None, scalars=None):
    mi = fresh(name, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, parent)
    for k, v in (vectors or {}).items():
        MEL.set_material_instance_vector_parameter_value(mi, k, C(v[0], v[1], v[2], 1))
    for k, v in (scalars or {}).items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, v)
    return mi


M = {
    "white": instance("MI_White", flat, {"Color": (0.72, 0.70, 0.66)}, {"Roughness": 0.4}),
    "dark": instance("MI_Dark", flat, {"Color": (0.022, 0.022, 0.024)}, {"Roughness": 0.5}),
    "yellow": instance("MI_Yellow", flat, {"Color": (0.72, 0.42, 0.03)}, {"Roughness": 0.5}),
    "red": instance("MI_Red", flat, {"Color": (0.45, 0.035, 0.025)}, {"Roughness": 0.5}),
    "trunk": instance("MI_Trunk", flat, {"Color": (0.075, 0.048, 0.030)}),
    "jacaranda": instance("MI_Jacaranda", flat, {"Color": (0.20, 0.11, 0.33)}),
    "leaf": instance("MI_Leaf", flat, {"Color": (0.065, 0.13, 0.030)}),
    "mine": instance("MI_MineDump", flat, {"Color": (0.52, 0.38, 0.15)}),
    "concrete": instance("MI_Concrete", flat, {"Color": (0.30, 0.285, 0.26)}),
    "coal": instance("MI_Coals", flat, {"Color": (1.0, 0.18, 0.02)}, {"Glow": 6.0}),
}
CITY = "/Game/RAND/City"
for key, asset in {"ground": "MI_Veld", "asphalt": "MI_Junction", "pave": "MI_Paving", "plaza": "MI_PlazaBrick", "grass": "MI_ParkGrass", "road": "MI_Road", "kerb": "MI_Kerb"}.items():
    M[key] = unreal.load_asset("%s/Materials/%s" % (CITY, asset))
# Which paint suits which kind of building.
PAINT = {"Deco": ["Cream", "White", "Ochre", "Mint", "Pink", "Blue"], "Brick": ["Red", "Brown", "Yellow"], "Grid": ["Pale", "Raw", "White", "Blue"],
         "Ribbon": ["Raw", "Pale", "Brown", "Ochre"], "Glass": ["Slate"], "Office": ["Pale"], "Home": ["White", "Cream", "Ochre", "Yellow", "Brown", "Red"], "Shed": ["Raw", "Pale", "Blue", "Slate"]}
KIND = {"Row1": "Deco", "Row2": "Brick", "Row3": "Deco", "Row4": "Brick", "Row7": "Deco", "Row9": "Brick", "Row5": "Brick", "Row15": "Grid", "Row12": "Ribbon", "Row19": "Glass", "Row24": "Grid"}

# --- level -------------------------------------------------------------------
# A blank map saved over the old one: the editor may already have MAP open.
unreal.EditorLoadingAndSavingUtils.new_blank_map(False)


def spawn(cls, loc, yaw=0.0, label=None):
    a = actors.spawn_actor_from_class(cls, V(*loc), unreal.Rotator(roll=0, pitch=0, yaw=yaw))
    if label:
        a.set_actor_label(label)
    return a


def shape(kind, loc, size, mat, yaw=0.0, label=None, collide=True, shadow=True, roll=0.0, pitch=0.0):
    """Engine primitive (100 cm unit) at its centre, sized in cm."""
    a = actors.spawn_actor_from_object(SHAPES[kind], V(*loc), unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw))
    a.set_actor_scale3d(V(size[0] / 100.0, size[1] / 100.0, size[2] / 100.0))
    c = a.static_mesh_component
    c.set_material(0, mat)
    if not collide:
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    if not shadow:
        c.set_editor_property("cast_shadow", False)
    if label:
        a.set_actor_label(label)
    return a


def box(x, y, z0, sx, sy, sz, mat, **kw):
    """Cube standing on height z0."""
    return shape("Cube", (x, y, z0 + sz / 2.0), (sx, sy, sz), mat, **kw)


def sign(text, loc, yaw, size, color=(240, 225, 190)):
    a = spawn(unreal.TextRenderActor, loc, yaw, "Sign_" + text[:18])
    t = a.text_render
    t.set_text(text)
    t.set_world_size(size)
    t.set_text_render_color(unreal.Color(r=color[0], g=color[1], b=color[2], a=255))
    t.set_horizontal_alignment(unreal.HorizTextAligment.EHTA_CENTER)
    t.set_vertical_alignment(unreal.VerticalTextAligment.EVRTA_TEXT_CENTER)
    return a


def place(tag, loc, yaw=0.0):
    marks.append((loc[0], loc[1], 330.0))
    a = spawn(unreal.TargetPoint, loc, yaw, tag)
    a.set_editor_property("tags", [tag])
    return a


PITCH, ROAD = 7200.0, 1600.0
BLOCK = PITCH - ROAD
CENTRES = [-PITCH, 0.0, PITCH]
LINES = [-1.5 * PITCH, -0.5 * PITCH, 0.5 * PITCH, 1.5 * PITCH]
EDGE = 1.5 * PITCH + ROAD / 2.0
KERB = 14.0

# The streets, from the one place that knows where they are (Source/RAND/RANDCity).
SX, SY = [float(v) for v in unreal.RANDCity.lines_x()], [float(v) for v in unreal.RANDCity.lines_y()]
BLOCKS = [(b.x, b.y, b.z, b.w) for b in unreal.RANDCity.blocks()]
WEST, EAST_, TOP, BOTTOM = SX[0] - ROAD / 2, SX[-1] + ROAD / 2, SY[0] - ROAD / 2, SY[-1] + ROAD / 2
shape("Plane", (0, 0, 0), (2400000, 2400000, 100), M["ground"], label="Ground")      # to where the haze takes over
for across in (True, False):
    for i in range(len(SX)):
        for j in range(len(SY)):
            if not unreal.RANDCity.has_piece(across, i, j):
                continue
            a, b = (SX[i], SX[i + 1]) if across else (SY[j], SY[j + 1])
            long_ = b - a - ROAD
            tar = unreal.load_asset("%s/Materials/MI_Road%d" % (CITY, round((b - a) / 100)))
            assert tar, ("no road surface for", b - a)
            at = ((a + b) / 2, SY[j], 1.0) if across else (SX[i], (a + b) / 2, 1.0)
            shape("Plane", at, (long_, ROAD, 100), tar, yaw=0 if across else 90, label="Road_%s_%d_%d" % ("EW" if across else "NS", i, j), collide=False)
for i, x in enumerate(SX):
    for j, y in enumerate(SY):
        if unreal.RANDCity.has_crossing(i, j):
            shape("Plane", (x, y, 1.0), (ROAD, ROAD, 100), M["asphalt"], label="Crossing", collide=False)


posts, trunks, marks = [], [], []      # lamps, trees and places that must stay open: the street furniture goes round them
planted, fallen = {}, []     # everything that grows, by kind (tree_kit.py), and the blossom under it: put down together, further on
grow = random.Random(1652)
KINDS_OF = {"Jacaranda": ("Jacaranda1", "Jacaranda2", "Jacaranda2", "JacarandaGreen"), "WildFig": ("Fig1",), "Plane": ("Plane1", "Plane2"), "Gum": ("Gum1",), "Palm": ("Palm1",)}


def plant(kind, x, y, z, k, yaw=None):
    """One tree or shrub. Under a jacaranda the ground is mauve."""
    name = grow.choice(KINDS_OF[kind]) if kind in KINDS_OF else kind
    yaw = grow.uniform(0, 360) if yaw is None else yaw
    if kind in KINDS_OF:
        trunks.append((x, y))
    planted.setdefault(name, []).append(unreal.Transform(location=V(x, y, z), rotation=unreal.Rotator(roll=0, pitch=0, yaw=yaw), scale=V(k, k, k)))
    if kind == "Jacaranda" and z < 60:
        r = k * grow.uniform(5.6, 7.4)
        fallen.append(unreal.Transform(location=V(x, y, z + 1.6 + 0.02 * (len(fallen) % 20)), rotation=unreal.Rotator(roll=0, pitch=0, yaw=grow.uniform(0, 360)), scale=V(r, r, 1)))


def tree(x, y, mat="jacaranda"):
    plant({"jacaranda": "Jacaranda", "leaf": "Plane"}[mat], x, y, KERB, random.uniform(0.62, 0.80))


def lamp(x, y, lit):
    """A post a car can knock over, taking its lamp with it. Every third one casts real light."""
    posts.append((x, y))
    post = shape("Cylinder", (x, y, KERB + 350), (16, 16, 700), M["dark"], label="LampPost")
    post.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    post.static_mesh_component.set_editor_property("component_tags", ["Lamp"])
    post.static_mesh_component.set_editor_property("ld_max_draw_distance", 15000.0)
    head = box(x, y, KERB + 690, 120, 34, 14, bulb, collide=False, shadow=False)
    head.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    head.static_mesh_component.set_editor_property("ld_max_draw_distance", 24000.0)
    keep = unreal.AttachmentRule.KEEP_WORLD
    head.attach_to_actor(post, "", keep, keep, keep, False)
    if lit:
        light = spawn(unreal.PointLight, (x, y, KERB + 640), 0, "LampLight")
        lc = light.light_component
        lc.set_mobility(unreal.ComponentMobility.MOVABLE)
        lc.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
        lc.set_intensity(170.0)
        lc.set_editor_property("attenuation_radius", 2300.0)
        lc.set_light_color(C(1.0, 0.66, 0.34, 1))
        lc.set_editor_property("cast_shadows", False)
        lc.set_editor_property("max_draw_distance", 9000.0)
        lc.set_editor_property("max_distance_fade_range", 1500.0)
        light.attach_to_actor(post, "", keep, keep, keep, False)


last_paint = {}


def building(name, x, y, z, yaw, label="Building", scale=(1, 1, 1), collide=True, shadow=True):
    """One of make_city_assets.py's buildings. Its shops face south and east before turning."""
    a = actors.spawn_actor_from_object(unreal.load_asset("%s/Meshes/SM_%s" % (CITY, name)), V(x, y, z), unreal.Rotator(roll=0, pitch=0, yaw=yaw))
    a.set_actor_scale3d(V(*scale))
    a.set_actor_label(label)
    kind = KIND.get(name) or name.rstrip("0123456789")
    coat = random.choice([p_ for p_ in PAINT[kind] if p_ != last_paint.get(kind)] or PAINT[kind])
    last_paint[kind] = coat
    c = a.static_mesh_component
    c.set_material(0, unreal.load_asset("%s/Materials/MI_Wall_%s" % (CITY, coat)))
    if not collide:
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    if not shadow:
        c.set_editor_property("cast_shadow", False)
    return a


CORNERS = {(1, -1): 0, (1, 1): 90, (-1, 1): 180, (-1, -1): 270}  # turn each one's shops to the two streets it stands on
deck = []


SPECIAL = {(1, 1): "office", (0, 2): "rank", (2, 0): "park"}
for ix, cx in enumerate(CENTRES):
    for iy, cy in enumerate(CENTRES):
        kind = SPECIAL.get((ix, iy))
        surface = {"park": "grass", "office": "plaza"}.get(kind, "pave")
        box(cx, cy, 0, BLOCK, BLOCK, KERB, M["pave"], label="Pavement_%d%d" % (ix, iy))
        if surface != "pave":
            box(cx, cy, KERB - 6, BLOCK - 700, BLOCK - 700, 10, M[surface])
        half = BLOCK / 2.0
        for s_ in (-1, 1):
            box(cx, cy + s_ * (half - 13), 0, BLOCK + 4, 30, KERB + 1, M["kerb"], collide=False)
            box(cx + s_ * (half - 13), cy, 0, 30, BLOCK - 56, KERB + 1, M["kerb"], collide=False)
            lamp(cx + s_ * (half - 90), cy, True)
        for k in (-0.62, 0.0, 0.62):
            lamp(cx + k * half, cy - half + 90, k == 0.0)
            lamp(cx + k * half, cy + half - 90, k == 0.0)
        for k in (-0.35, 0.35):
            tree(cx - half + 170, cy + k * BLOCK)
            tree(cx + half - 170, cy + k * BLOCK)
        if kind is None:
            for qx in (-1, 1):
                for qy in (-1, 1):
                    if not deck:
                        deck = ["Deco4", "Deco6", "Deco10", "Brick5", "Brick8", "Grid8", "Grid13", "Ribbon6", "Ribbon10", "Glass16", "Brick5", "Deco6"]
                        random.shuffle(deck)
                    building(deck.pop(), cx + qx * 1140, cy + qy * 1140, KERB, CORNERS[(qx, qy)])

# The municipal office (mission 1, 2 and 7), facing south onto the street.
building("Office", 0, 900, KERB, 0, "MunicipalOffice")
box(0, -130, KERB + 430, 1500, 420, 50, M["concrete"])
for x in (-650, 650):
    shape("Cylinder", (x, -280, KERB + 215), (70, 70, 430), M["concrete"])
sign("CITY OF TSHWANE  -  SUPPLY CHAIN", (0, -345, KERB + 457), -90, 62, (250, 215, 130))
for x in (-1500, 1500):
    shape("Cylinder", (x, -1300, KERB + 450), (14, 14, 900), M["white"])
    box(x + 95, -1300, KERB + 780, 190, 6, 110, M["red" if x < 0 else "yellow"], collide=False)
place("Place_Office", (260, -900, 120), -90)
m = spawn(unreal.RANDMission_Consultation, (0, -900, 120), 0, "Mission_Consultation")
m.set_editor_property("thandi_spawn_offset", V(260, 0, 0))
m.set_editor_property("desk_spawn_offset", V(-320, 60, -66))
m.set_editor_property("office_trigger_radius", 900.0)

# Park Station taxi rank.
rx, ry = CENTRES[0], CENTRES[2]
box(rx, ry, KERB + 430, 4300, 1700, 40, unreal.load_asset(CITY + "/Materials/MI_RankRoof"), label="RankRoof")
for x in range(-2, 3):
    for y in (-700, 700):
        shape("Cylinder", (rx + x * 950, ry + y, KERB + 215), (45, 45, 430), M["concrete"])
sign("PARK STATION  TAXI RANK", (rx, ry - 860, KERB + 450), -90, 95, (255, 235, 200))


def taxi(x, y, yaw):
    a = spawn(unreal.RANDTaxi, (x, y, KERB + 82), yaw, "Taxi")
    a.set_editor_property("tags", ["Parked"])


for i in range(5):
    taxi(rx - 1700 + i * 850, ry + (260 if i % 2 else 200), 90 + random.uniform(-5, 5))
place("Place_ParkStation", (rx + 300, ry - 1250, 120), -90)

# The yard behind it, which the other rank holds with guns. Everything in it is something to stand behind.
YX, YY = rx, ry + 1850
for x0, x1 in ((-2150, -420), (420, 2150)):                      # a sheet-iron fence, with a gap to walk through
    box(rx + (x0 + x1) / 2, ry + 1080, KERB, x1 - x0, 8, 210, M["concrete"], label="YardFence")
    for x in range(int(x0), int(x1) + 1, 346):
        box(rx + x, ry + 1088, KERB, 10, 10, 224, M["dark"], collide=False)


def container(x, y, yaw, mat):
    box(x, y, KERB + 8, 606, 244, 251, M[mat], yaw=yaw, label="Container")
    c_, s_ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    for u in range(-280, 281, 40):                               # the ribs down its sides
        for side in (-1, 1):
            box(x + u * c_ - side * 123 * s_, y + u * s_ + side * 123 * c_, KERB + 16, 16, 6, 234, M[mat], yaw=yaw, collide=False, shadow=False)
    for u in (-301, 301):
        box(x + u * c_, y + u * s_, KERB, 10, 250, 262, M["dark"], yaw=yaw, collide=False)


container(YX - 1500, YY + 330, 8, "red")
container(YX + 1420, YY + 120, 97, "yellow")
for x, y, yaw in ((-560, -330, 12), (470, -360, -9), (640, 520, 64), (-300, 640, -20)):   # road barriers
    box(YX + x, YY + y, KERB, 230, 46, 34, M["concrete"], yaw=yaw, label="Barrier")
    box(YX + x, YY + y, KERB + 34, 230, 24, 78, M["concrete"], yaw=yaw, label="Barrier")
for x, y, high in ((-960, -420, 5), (-900, -350, 3), (980, -480, 6), (150, 560, 4), (860, 640, 5)):   # old taxi tyres
    for k in range(high):
        shape("Cylinder", (YX + x + 4 * (k % 2), YY + y - 3 * (k % 3), KERB + 11 + 22 * k), (68, 68, 21), M["dark"], label="Tyre")
for x, y in ((-690, 210), (-760, 260), (900, -180)):
    shape("Cylinder", (YX + x, YY + y, KERB + 45), (58, 58, 90), M["mine"], label="Drum")
box(YX, YY, KERB + 72, 170, 80, 5, M["trunk"], label="CountingTable")
for x in (-75, 75):
    for y in (-32, 32):
        box(YX + x, YY + y, KERB, 6, 6, 72, M["dark"], collide=False)
sign("HIGHVELD LONG DISTANCE\nMEMBERS ONLY", (YX - 1483, YY + 204, KERB + 150), -82, 44, (250, 240, 215))
turf = spawn(unreal.RANDTurf, (YX + 18, YY, KERB + 91), 0, "Turf_RankYard")

# The park, and Sipho's braai.
gx, gy = CENTRES[2], CENTRES[0]
for _ in range(16):
    tx, ty = gx + random.uniform(-2300, 2300), gy + random.uniform(-2300, 2300)
    if math.hypot(tx - gx, ty - gy) > 900:
        tree(tx, ty, random.choice(["jacaranda", "leaf", "leaf"]))
shape("Cylinder", (gx, gy, KERB + 45), (150, 150, 80), M["dark"])
shape("Cylinder", (gx, gy, KERB + 86), (130, 130, 6), M["coal"], collide=False)
for a in range(4):
    ang = math.radians(45 + a * 90)
    box(gx + 380 * math.cos(ang), gy + 380 * math.sin(ang), KERB, 230, 60, 48, M["trunk"], yaw=45 + a * 90 + 90)
place("Place_Braai", (gx - 60, gy + 260, 120), 90)

# Where the missions and side jobs send him.
for tag, px, py, yaw_ in [("Place_CityDeep", -22400, 27440, -90),                   # in the north gate of the depot
                          ("Place_Court", 8340, -11860, 90), ("Place_Revenue", 1140, -11860, 90),      # Braamfontein
                          ("Place_Drop1", -22740, 4660, -90),                                     # Fordsburg: the print shop
                          ("Place_Drop2", 20460, 11860, -90),                                     # Maboneng
                          ("Place_Ponte", 26260, 300, 180), ("Place_Kiosk", -7900, 5700, -90), ("Place_TenderBox", 500, 4650, -90)]:
    place(tag, (px, py, 120), yaw_)
# Over the shopfronts' own boards: x and y of the front, the way it looks, and what it says.
for x, y, yaw_, text in ((615, 4994, -90, "MUNICIPAL TENDERS  -  CLOSING 16:00"), (8340, -12194, 90, "ADV. P. NAIDOO SC  CHAMBERS"), (1140, -12194, 90, "REVENUE SERVICE  TAX CLEARANCE"),
                         (-22740, 4994, -90, "FORDSBURG PRINT & STAMP"), (20460, 12194, -90, "MOKGATLE & SONS  COMMISSIONER OF OATHS")):
    out_ = 1 if yaw_ == 90 else -1
    box(x, y, KERB + 328, 1040, 12, 92, M["dark"], collide=False)
    sign(text, (x, y + 8 * out_, KERB + 373), yaw_, 46, (240, 225, 190))
for x in (-23050, -21750):                                      # and a board over the depot's gate
    box(x, 27560, KERB, 26, 26, 520, M["dark"], label="GatePost")
box(-22400, 27560, KERB + 430, 1300, 16, 100, M["dark"], collide=False)
sign("CITY DEEP  BONDED STORE  GATE 2", (-22400, 27548, KERB + 480), -90, 56, (240, 225, 190))

# The Commission of Inquiry sits in a hall of its own, where nobody walks in by accident: under the ground.
HALL = -3000
wood, plaster, cloth = (unreal.load_asset(CITY + "/Materials/MI_House_" + n) for n in ("Timber", "Inside", "Rug"))
for x, y, z, sx, sy, sz, m_ in (
        (0, 0, -20, 1900, 1240, 20, cloth), (0, 0, 420, 1900, 1240, 20, plaster),                     # floor, ceiling
        (-940, 0, 0, 20, 1240, 420, wood), (940, 0, 0, 20, 1240, 420, plaster), (0, -610, 0, 1860, 20, 420, plaster), (0, 610, 0, 1860, 20, 420, plaster),
        (-760, 0, 0, 340, 900, 40, wood), (-625, 0, 40, 46, 860, 92, wood), (-650, 0, 132, 100, 880, 6, wood),      # the bench, a step up
        (-800, 0, 40, 60, 74, 130, M["dark"]),                                                        # the chair behind it
        (-110, 0, 0, 74, 190, 72, wood), (-110, 0, 72, 90, 210, 5, wood),                             # the witness table
        (-430, -330, 0, 56, 66, 104, wood),                                                          # the evidence leader's lectern
        (-430, 330, 0, 60, 170, 74, wood),                                                           # the registrar
        (-932, 0, 262, 6, 240, 96, M["dark"])):
    box(x, y, HALL + z, sx, sy, sz, m_, label="Hall")
for row in range(3):                                            # benches for whoever came to listen
    for y in (-300, 300):
        box(260 + 160 * row, y, HALL, 54, 430, 44, wood, label="HallBench")
        box(284 + 160 * row, y, HALL + 44, 8, 430, 44, wood, label="HallBench")
for y in (-40, 40):                                             # two microphones on his table
    shape("Cylinder", (-128, y, HALL + 96), (2.4, 2.4, 40), M["dark"], collide=False)
    shape("Sphere", (-128, y, HALL + 118), (6, 6, 9), M["dark"], collide=False)
sign("COMMISSION OF INQUIRY\nINTO PUBLIC PROCUREMENT", (-926, 0, HALL + 310), 0, 30, (240, 225, 190))
for x in (-520, 180, 640):
    for y in (-300, 300):
        box(x, y, HALL + 414, 220, 60, 6, M["white"], collide=False)
        light_ = spawn(unreal.RectLight, (x, y, HALL + 404), 0, "HallLight")
        light_.set_actor_rotation(unreal.Rotator(roll=0, pitch=-90, yaw=0), False)
        lc_ = light_.rect_light_component
        lc_.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
        lc_.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
        lc_.set_editor_property("intensity", 34.0)
        lc_.set_editor_property("source_width", 200.0)
        lc_.set_editor_property("source_height", 50.0)
        lc_.set_editor_property("attenuation_radius", 1100.0)
        lc_.set_editor_property("light_color", unreal.Color(255, 236, 208, 255))
        lc_.set_editor_property("cast_shadows", False)
        lc_.set_editor_property("max_draw_distance", 3000.0)
place("Place_Witness", (0, 0, HALL + 100), 180)
place("Place_Hearing", (-430, -430, HALL + 100), 42)

# Billboards.
for x, y, yaw, text in [(-2500, -3900, -90, "SIYAKHA CIVILS\nBuilding tomorrow.\nInvoicing today."),
                        (4700, 2500, 0, "VOTE EXPERIENCE\nHe knows where\neverything is.")]:
    c_, s_ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    y_ = y + (1150 if yaw == -90 else 0)
    x_ = x - (0 if yaw == -90 else 1900)
    shape("Cylinder", (x_, y_, 300), (40, 40, 600), M["dark"])
    box(x_, y_, 580, 30, 900, 420, M["white"], yaw=yaw)
    sign(text, (x_ + 18 * c_, y_ + 18 * s_, 790), yaw, 88, (30, 28, 26))

# City beyond the ring road: closes the district off and gives it a skyline.
def area_of(x, y):
    return unreal.RANDCity.area_name(unreal.RANDCity.area_at(unreal.Vector2D(x, y))).replace(" Estate", "").replace(" ", "")


plan = city_blocks.make(BLOCKS, area_of)
print("CITY plan", {k: len(v) for k, v in vars(plan).items() if isinstance(v, list)})
# North of Marshall Street, in the middle, a gap in the row lets the drive of the estate through.
HX, HY, HOUSE = SX[6], 19000.0, "Highveld House"
T_ = unreal.Transform


def many(label, mesh, skin, where, cull=0.0, solid=False, shadow=True):
    """One mesh many times. Kept in neighbourhoods, so that far ones can be left out as a whole."""
    parts = {}
    for one in where:
        at = one.translation
        parts.setdefault((math.floor(at.x / 24000.0), math.floor(at.y / 24000.0)), []).append(one)
    for key, some in parts.items():
        s_ = spawn(unreal.RANDScatter, (0, 0, 0), 0, "%s_%d_%d" % (label, key[0], key[1]))
        s_.fill(mesh, skin, some, cull, solid, shadow)


def numbered(label, mesh, where, cull, solid, shadow, loose):
    """Like many(), and each with its own numbers for the material."""
    parts = {}
    for at, numbers in where:
        parts.setdefault((math.floor(at.translation.x / 24000.0), math.floor(at.translation.y / 24000.0)), []).append((at, numbers))
    for key, some in parts.items():
        s_ = spawn(unreal.RANDScatter, (0, 0, 0), 0, "%s_%d_%d" % (label, key[0], key[1]))
        s_.fill_numbered(mesh, [q[0] for q in some], [float(n) for q in some for n in q[1]], cull, solid, shadow, loose)


def cube(x, y, z0, sx, sy, sz, yaw=0.0):
    return T_(location=V(x, y, z0 + sz / 2.0), rotation=unreal.Rotator(roll=0, pitch=0, yaw=yaw), scale=V(sx / 100.0, sy / 100.0, sz / 100.0))


for x0, y0, x1, y1 in plan.pavements:
    box((x0 + x1) / 2, (y0 + y1) / 2, 0, x1 - x0, y1 - y0, KERB, M["pave"], label="Pavement")
SURFACE = {"grass": M["grass"], "pave": M["pave"], "plaza": M["plaza"], "concrete": unreal.load_asset(CITY + "/Materials/MI_Garden_Yard")}
for skin, x0, y0, x1, y1, thick in plan.floors:
    box((x0 + x1) / 2, (y0 + y1) / 2, KERB - 6, x1 - x0, y1 - y0, 6 + thick, SURFACE[skin], label="Floor", shadow=False)
many("Kerbs", SHAPES["Cube"], M["kerb"], [cube(x, y, 0, sx, sy, KERB + 1) for x, y, sx, sy in plan.kerbs], 12000.0, shadow=False)
for paint in sorted({w[0] for w in plan.walls}):
    many("Walls_" + paint, SHAPES["Cube"], unreal.load_asset(CITY + "/Materials/MI_Garden_" + paint), [cube(x, y, KERB - 4, sx, sy, h + 4) for p_, x, y, sx, sy, h in plan.walls if p_ == paint], 22000.0, solid=True)
for kind, x, y, k, yaw in plan.trees:
    plant(kind, x, y, KERB, k, yaw)
for kind, x, y, k in plan.shrubs:
    plant(kind, x, y, KERB, k, 0.0 if kind.startswith("Hedge") else None)      # a hedge follows its wall
for n_ in range(1, 5):
    many("Containers%d" % n_, unreal.load_asset(CITY + "/Meshes/SM_Container%d" % n_), None,
         [T_(location=V(x, y, z), rotation=unreal.Rotator(roll=0, pitch=0, yaw=yaw)) for c_, x, y, z, yaw in plan.containers if c_ == n_], 30000.0, solid=True)
for x, y, lit in plan.lamps:
    lamp(x, y, lit)
street = street_plan.Street()
for name, x, y, z, yaw, k, area in plan.buildings:
    building(name, x, y, z, yaw, "%s_%s" % (area, name), k)
    if not name.startswith("Home"):
        across_, deep_ = city_blocks.SHEDS.get(name) or ((2700, 1900) if name.startswith("Row") else (2100, 2100))
        floors_ = {"Row4": 3}.get(name) or int("".join(c_ for c_ in name if c_.isdigit()))
        street_plan.building(street, name, x, y, yaw, across_ * k[0], deep_, 620 if name.startswith("Shed") else 460 + 340 * floors_, area, None)
for x, y, yaw, w, d, area in plan.lots:
    high = street_plan.lot(street, x, y, yaw, w, d, area)
    c_, s_ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    box(x, y, KERB - 4, w + 20, d + 20, 7, SURFACE["concrete"], yaw=yaw, label="Lot", shadow=False)
    box(x - s_ * (d / 2 - 30), y + c_ * (d / 2 - 30), KERB, w + 24, 60, high, unreal.load_asset(CITY + "/Materials/MI_Garden_" + random.choice(("White", "Cream", "Ochre", "Raw"))), yaw=yaw, label="LotWall")
if plan.lake:
    x, y, sx, sy = plan.lake
    water = unreal.load_asset(CITY + "/Materials/M_Pool")
    for u, v, w, d in ((0, 0, sx, sy * 0.62), (0, 0, sx * 0.68, sy), (0, 0, sx * 0.88, sy * 0.86)):
        box(x + u, y + v, KERB - 4, w + 90, d + 90, 9, M["pave"], label="LakeEdge", shadow=False)
    for i_, (w, d) in enumerate(((sx, sy * 0.62), (sx * 0.68, sy), (sx * 0.88, sy * 0.86))):
        shape("Plane", (x, y, KERB + 6.0 + i_ * 0.2), (w, d, 100), water, label="Lake", collide=False, shadow=False)

# Marshall Street on the estate's side: rows of shops against the garden walls, either side of the drive.
for x, name, k in ((-1725, "Row3", 0.76), (325, "Row2", 0.76), (5847, "Row5", 1.013), (8582, "Row4", 1.013)):
    building(name, x, 13100, KERB, 0, "Marshall_" + name, (k, 1, 1))
for x0, x1 in ((-2800, HX - 550), (HX + 550, 10000)):
    box((x0 + x1) / 2, 13000, 0, x1 - x0, 2800, KERB, M["pave"], label="Pavement")
    box((x0 + x1) / 2, 11613, 0, x1 - x0, 30, KERB + 1, M["kerb"], collide=False)
for x in (-1900, 700, 5400, 7600, 9400):
    lamp(x, 11690, x in (700, 7600))
for x0, y0, x1, y1 in ((-2800, 14400, -2380, 25600), (9580, 14400, 10000, 25600), (-2800, 24980, 10000, 25600)):   # and the pavements round the other three
    box((x0 + x1) / 2, (y0 + y1) / 2, 0, x1 - x0, y1 - y0, KERB, M["pave"], label="Pavement")
for x, y in ((-2700, 16500), (-2700, 21000), (9900, 16500), (9900, 21000), (0, 25510), (6500, 25510)):
    lamp(x, y, True)

# Ponte on its own block at the end of the line, and the Hillbrow tower on a corner of the next.
shape("Cylinder", (29800, 0, KERB + 8650), (5400, 5400, 17300), instance("MI_Ponte", bld, {"Wall": (0.30, 0.27, 0.23), "Shop": (0.2, 0.2, 0.2)}, {"Bay": 420}), label="Ponte")
shape("Cylinder", (29800, 0, 17500), (5480, 5480, 900), M["red"], collide=False, shadow=False)
HTX, HTY = 26000 + 1660, -17200 + 1660
shape("Cylinder", (HTX, HTY, 11500), (1100, 1100, 23000), M["concrete"], label="HillbrowTower")
shape("Cylinder", (HTX, HTY, 19800), (2600, 2600, 2200), M["concrete"], collide=False)
shape("Cylinder", (HTX, HTY, 25000), (160, 160, 5000), M["red"], collide=False, shadow=False)

# Outside the last streets: a pavement, veld, a fence, the mine dumps, and a skyline nobody gets to. At one crossing in the
# north the M1 leaves for Sandton and Centurion (place_towns.py).
import json
ROUTE = json.load(open(ROOT_DIR + "/Saved/Towns/Highway.json", encoding="utf-8"))["line"]
OUTX, OUTW = SX[7], 700.0


def on_route(x, y, room):
    """Too near the highway to stand there."""
    return any(abs(x - a) < room and abs(y - b) < room for a, b in ROUTE)


for x, y, sx, sy in (((WEST - 1200 + OUTX - OUTW) / 2, TOP - 600, OUTX - OUTW - WEST + 1200, 1200), ((EAST_ + 1200 + OUTX + OUTW) / 2, TOP - 600, EAST_ + 1200 - OUTX - OUTW, 1200), (0, BOTTOM + 600, EAST_ - WEST + 2400, 1200), (WEST - 600, (TOP + BOTTOM) / 2, 1200, BOTTOM - TOP), (EAST_ + 600, (TOP + BOTTOM) / 2, 1200, BOTTOM - TOP)):
    box(x, y, 0, sx, sy, KERB, M["pave"], label="Pavement", shadow=False)
random.seed(77)
wild = []
for _ in range(520):
    x, y = random.uniform(WEST - 26000, EAST_ + 26000), random.uniform(TOP - 26000, BOTTOM + 26000)
    if WEST - 1900 < x < EAST_ + 1900 and TOP - 1900 < y < BOTTOM + 1900 or on_route(x, y, 3200) or y < -62000:
        continue
    plant(random.choice(("Gum", "Gum", "Fig1", "Plane")), x, y, 0, random.uniform(0.7, 1.3))
# Grass where nobody mows: thick along the edge of town, thinner further out.
for _ in range(2600):
    side, along, out = random.randrange(4), random.random(), 1250 + abs(random.gauss(0, 1900))
    x, y = [(WEST + (EAST_ - WEST) * along, TOP - out), (EAST_ + out, TOP + (BOTTOM - TOP) * along), (WEST + (EAST_ - WEST) * along, BOTTOM + out), (WEST - out, TOP + (BOTTOM - TOP) * along)][side]
    if not on_route(x, y, 1600):
        plant(random.choice(("Veld1", "Veld1", "Veld2")), x, y, 0, random.uniform(0.7, 1.5))
for x, y, s in [(-88000, -40000, 21000), (-80000, 30000, 17000), (-30000, 88000, 24000), (42000, 92000, 19000)]:      # beyond the last fence
    shape("Cone", (x, y, 900), (s, s * 0.7, 4600), M["mine"], label="MineDump", collide=False, shadow=False)
for i in range(70):
    ang = random.uniform(0, 2 * math.pi)
    d = random.uniform(80000, 118000)
    k = random.uniform(1.0, 1.7)
    fx_, fy_ = d * math.cos(ang), d * math.sin(ang)
    if fy_ < -55000 and fx_ > -72000 or abs(fx_) < 72000 and abs(fy_) < 72000:      # that is open country now (place_veld.py)
        continue
    far = building(random.choice(["Row9", "Row12", "Row15", "Row15", "Row19", "Row24"]), d * math.cos(ang), d * math.sin(ang), 0,
                   random.choice([0, 90, 180, 270]), "FarSkyline", (k, k, random.uniform(1.0, 1.9)), collide=False, shadow=False)
    far.static_mesh_component.set_editor_property("forced_lod_model", 3)   # nobody gets close

GAP = 550.0
# And on top of the garden walls of the estate: the gate is the way in.
for u0, u1, v0, v1 in [(-6000, 6000, 6000, 6000), (-6000, -6000, -4300, 6000), (6000, 6000, -4300, 6000), (-6000, -GAP, -4300, -4300), (GAP, 6000, -4300, -4300),
                       (-GAP, -GAP, -6880, -4300), (GAP, GAP, -6880, -4300)]:
    wall_ = box(HX + (u0 + u1) / 2, HY + (v0 + v1) / 2, 240, max(u1 - u0, 20), max(v1 - v0, 20), 2760, M["dark"], label="Boundary", shadow=False)
    wall_.set_actor_hidden_in_game(True)

# --- gameplay ----------------------------------------------------------------
spawn(unreal.PlayerStart, (LINES[0] + 2300, LINES[1] - ROAD / 2 - 260, KERB + 110), 0, "PlayerStart")
marks += [(LINES[0] + 2300, LINES[1] - ROAD / 2 - 260, 420.0), (LINES[0] + 2900, LINES[1] - 690, 420.0)]


def car(x, y, yaw, name, owned, paint, model=0):
    a = spawn(unreal.RANDVehicle, (x, y, 60), yaw, "Car_" + name)
    a.set_editor_property("model", model)
    a.set_editor_property("display_name", name)
    a.set_editor_property("owned", owned)
    a.set_editor_property("paint_color", C(paint[0], paint[1], paint[2], 1))
    return a


car(LINES[0] + 2900, LINES[1] - 690, 0, "your coupe", True, (0.012, 0.012, 0.016))
car(1500, LINES[1] + 690, 180, "red coupe", False, (0.42, 0.03, 0.02))
car(LINES[2] + 690, -5200, 90, "white coupe", False, (0.65, 0.63, 0.60))
car(LINES[1] - 690, 6000, -90, "blue coupe", False, (0.03, 0.10, 0.32))
# And something of every kind at the kerbs of the rest of the city.
for x, y, yaw, name, model, paint in [
        (-20000, -10800 + 690, 180, "old classic", 3, (0.42, 0.36, 0.22)), (12500, 3600 - 690, 0, "hatchback", 1, (0.30, 0.02, 0.02)), (20000, -3600 + 690, 180, "sedan", 2, (0.34, 0.35, 0.36)),
        (-12600, 18600 - 690, 0, "bakkie", 4, (0.62, 0.62, 0.60)), (-14400, -25200 + 690, 180, "SUV", 6, (0.025, 0.025, 0.03)), (-20500, -18000 - 690, 0, "supercar", 10, (0.60, 0.16, 0.0)),
        (14000, 18600 + 690, 180, "off-roader", 7, (0.12, 0.17, 0.07)), (21500, 10800 - 690, 0, "double cab", 5, (0.12, 0.13, 0.14)), (-27000, 18600 + 690, 180, "panel van", 9, (0.62, 0.62, 0.60)),
        (-3600 + 690, -21000, 90, "minibus", 8, (0.70, 0.69, 0.65)), (30000, -10800 - 690, 0, "sedan", 2, (0.02, 0.06, 0.20)), (-29500, -3600 - 690, 0, "bakkie", 4, (0.36, 0.31, 0.21))]:
    car(x, y, yaw, name, False, paint, model)
car(HX - 1720, HY + 420, -90, "green coupe", False, (0.008, 0.055, 0.030)).set_editor_property("tags", [HOUSE])   # comes with the house


traffic = spawn(unreal.RANDTraffic, (0, 0, 0), 0, "Traffic")
traffic.set_editor_property("cars", 26)


def people(name, x, y, district, civ, cop, crook, radius):
    s = spawn(unreal.RANDNPCSpawner, (x, y, KERB + 100), 0, name)
    s.set_editor_property("district", district)
    s.set_editor_property("civilian_count", civ)
    s.set_editor_property("police_count", cop)
    s.set_editor_property("criminal_count", crook)
    s.set_editor_property("spawn_radius", radius)


D = unreal.District
people("People_Marshalltown", 0, -1900, D.MARSHALL_TOWN, 7, 1, 0, 3600.0)
people("People_Start", LINES[0] + 2600, LINES[1] - ROAD / 2 - 200, D.MARSHALL_TOWN, 5, 0, 1, 2600.0)
people("People_ParkStation", rx, ry - 1500, D.PARK_STATION, 7, 1, 1, 3000.0)


def prop(name, kind, price, rent, x, y):
    a = spawn(unreal.RANDProperty, (x, y, KERB + 120), 0, "Property_" + name)
    a.set_editor_property("property_name", name)
    a.set_editor_property("property_type", kind)
    a.set_editor_property("purchase_price", price)
    a.set_editor_property("rent_per_hour", rent)
    a.set_actor_scale3d(V(1.3, 0.25, 2.4))  # a doorway you can walk up to
    return a


T = unreal.RANDPropertyType
prop("Marshalltown walk-up", T.RESIDENTIAL, 180000.0, 2200.0, LINES[0] + 3248, LINES[1] - ROAD / 2 - 619)  # in a shuttered bay
prop("Rank kiosk", T.COMMERCIAL, 95000.0, 1400.0, rx - 1200, ry - 1500)
spawn(unreal.RANDAmmoCrate, (rx + 1500, ry - 1200, KERB + 25), 20, "AmmoCrate")

# The man at the rank who sells hardware: a table under a gazebo, everything on it to be had for cash.
GUNS = [unreal.RANDGun.PISTOL, unreal.RANDGun.SMG, unreal.RANDGun.SHOTGUN, unreal.RANDGun.RIFLE]


def gun(kind, loc, yaw, pitch, house=""):
    a = spawn(unreal.RANDGunDisplay, loc, 0, "Gun")
    a.set_actor_rotation(unreal.Rotator(roll=0, pitch=pitch, yaw=yaw), False)
    a.set_editor_property("gun", kind)
    a.set_editor_property("house_name", house)


tx, ty = rx + 2060, ry - 1200
box(tx, ty, KERB, 340, 115, 84, M["dark"], label="GunTable")
box(tx, ty, KERB + 84, 350, 122, 4, M["concrete"])
for dx in (-210, 210):
    for dy in (-130, 130):
        shape("Cylinder", (tx + dx, ty + dy, KERB + 125), (7, 7, 250), M["white"])
box(tx, ty, KERB + 250, 450, 290, 8, M["red"], label="GunGazebo", collide=False)
box(tx, ty - 146, KERB + 222, 450, 3, 36, M["red"], collide=False)
sign("HARDWARE   CASH ONLY", (tx, ty - 149, KERB + 240), -90, 26, (250, 235, 205))
for i, kind in enumerate(GUNS):
    gun(kind, (tx - 120 + i * 80, ty, KERB + 91), 14, 90)

# The estate. Local metres in house_kit.py are from the middle of the front door wall.
HMATS = CITY + "/Materials/MI_House_"
for part in ("SM_House", "SM_HouseInside", "SM_Estate", "SM_Garage", "SM_UpBays", "SM_UpWorkshop", "SM_UpSolar", "SM_UpArmoury", "SM_UpGym", "SM_UpGarden"):
    a = actors.spawn_actor_from_object(unreal.load_asset(CITY + "/House/" + part), V(HX, HY, 0), unreal.Rotator(roll=0, pitch=0, yaw=0))
    a.set_actor_label(part)
    a.set_editor_property("tags", ["Home_" + part[3:]])       # URANDHomeComponent shows what he has paid for, and paints the walls
    if part.startswith("SM_Up"):
        a.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        a.static_mesh_component.set_editor_property("can_ever_affect_navigation", False)
    if part == "SM_HouseInside":
        a.static_mesh_component.set_editor_property("ld_max_draw_distance", 9000.0)
box(HX, HY + 850, 0, 12000, 10300, 4, M["grass"], label="EstateLawn", shadow=False)
box(HX, HY - 5050, 0, 1076, 4700, 8, M["pave"], label="EstateDrive", shadow=False)
box(HX - 400, HY - 1500, 0, 4000, 3000, 7, M["pave"], label="EstateForecourt", shadow=False)
box(HX - 3550, HY - 2500, 0, 2300, 2400, 7, M["pave"], label="GarageApron", shadow=False)
box(HX - 3550, HY - 500, 0, 2300, 1600, 6, M["pave"], label="GarageApron", shadow=False)
box(HX + 2150, HY - 700, 0, 1100, 1600, 6, M["pave"], shadow=False)
state_ = random.getstate()
for tx, ty, kind in [(-780, -3950, "jacaranda"), (780, -3950, "jacaranda"), (-1050, -2950, "jacaranda"), (1050, -2950, "jacaranda"), (0, -1700, "jacaranda"),
                     (-2000, -3700, "leaf"), (-3500, 1000, "leaf"), (-5000, 2500, "leaf"), (-3200, 3900, "jacaranda"), (-1500, 4900, "leaf"),
                     (900, 5000, "jacaranda"), (2300, 4300, "leaf"), (3400, -2300, "leaf"), (5000, -3400, "jacaranda"), (4500, -1100, "leaf")]:
    plant("Jacaranda" if kind == "jacaranda" else random.choice(("WildFig", "Plane", "Palm")), HX + tx, HY + ty, 4, random.uniform(0.72, 0.95))
for kind, n_ in (("Shrub1", 26), ("Shrub2", 18), ("Aloe1", 12)):      # against the garden walls
    for _ in range(n_):
        side = random.randrange(3)
        x, y = [(HX - 5860, HY + random.uniform(500, 5800)), (HX + random.uniform(-5800, 5800), HY + 5860), (HX + random.uniform(-2300, -700) * random.choice((1, -1)), HY - 4170)][side]
        if side == 1 and 3000 < x - HX < 4800:      # not on the shooting range
            continue
        plant(kind, x, y, 4, random.uniform(0.6, 1.0))
random.setstate(state_)
# The other towns and the road there.
exec(compile(open(ROOT_DIR + "/Scripts/place_towns.py", encoding="utf-8").read(), "place_towns.py", "exec"), globals())
exec(compile(open(ROOT_DIR + "/Scripts/place_veld.py", encoding="utf-8").read(), "place_veld.py", "exec"), globals())
# Everything that grows, in one go, so that a kind is one mesh and one draw.
for name, where in sorted(planted.items()):
    tall_ = name in ("Jacaranda1", "Jacaranda2", "JacarandaGreen", "Plane1", "Plane2", "Fig1", "Gum1", "Palm1")
    many("Grows_" + name, unreal.load_asset(CITY + "/Trees/SM_" + name), None, where, 42000.0 if tall_ else 5200.0, solid=tall_, shadow=tall_)
many("Petals", SHAPES["Plane"], unreal.load_asset(CITY + "/Materials/M_Petals"), fallen, 6500.0, shadow=False)
print("CITY grows", {k: len(v) for k, v in planted.items()}, "petals", len(fallen))
sign("HIGHVELD HOUSE", (HX - GAP, HY - 4300 - 47, 200), -90, 11, (250, 225, 170))
for i, kind in enumerate(GUNS):
    gun(kind, (HX + 1705 + i * 250, HY + 1048, 210), 90, 0, HOUSE)
for i, metres in enumerate((10, 22, 38)):
    for s_, turn in ((-1, 0), (1, 180)):
        sign("%d m" % metres, (HX + 3900 + s_ * 907, HY + 700 + metres * 100, 190), turn, 60, (245, 240, 225))
a = prop(HOUSE, T.RESIDENTIAL, 350000.0, 0.0, HX - 200, HY - 14)
a.set_actor_location(V(HX - 200, HY - 14, 150), False, False)
a.set_actor_scale3d(V(1.7, 0.06, 1.05))
a.set_editor_property("monthly_rental_income", 0.0)
a.set_editor_property("rest_offset", V(710, 1010, 300))
spawn(unreal.RANDGate, (HX, HY - 4256, 0), 0, "Gate_Estate").set_editor_property("house_name", HOUSE)
spawn(unreal.RANDHouseBook, (HX - 250, HY + 48, 118), 0, "HouseBook").set_editor_property("house_name", HOUSE)
for u, v in ((-2500, 2100), (-900, 2900), (1900, 2900), (-3100, 2100)):
    garden_ = spawn(unreal.PointLight, (HX + u, HY + v, 230), 0, "GardenLight")
    garden_.set_editor_property("tags", ["Home_UpGarden"])
    lc = garden_.light_component
    lc.set_mobility(unreal.ComponentMobility.MOVABLE)
    lc.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
    lc.set_intensity(26.0)
    lc.set_editor_property("attenuation_radius", 1300.0)
    lc.set_light_color(C(1.0, 0.74, 0.44, 1))
    lc.set_editor_property("cast_shadows", False)
    lc.set_editor_property("max_draw_distance", 9000.0)
a = spawn(unreal.RANDShootingRange, (HX + 3900, HY + 700, 12), 90, "ShootingRange")
a.set_editor_property("house_name", HOUSE)


def glow_light(loc, candela, radius, color=(1.0, 0.72, 0.44)):
    """Unshadowed, and lit with the street lamps: after dark, when there is power."""
    light = spawn(unreal.PointLight, loc, 0, "HouseLight")
    lc = light.light_component
    lc.set_mobility(unreal.ComponentMobility.MOVABLE)
    lc.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
    lc.set_intensity(candela)
    lc.set_editor_property("attenuation_radius", radius)
    lc.set_light_color(C(color[0], color[1], color[2], 1))
    lc.set_editor_property("cast_shadows", False)
    lc.set_editor_property("max_draw_distance", 9000.0)
    lc.set_editor_property("max_distance_fade_range", 1500.0)


for u, v, z, power, reach in [(-400, 600, 215, 11, 1200), (600, 850, 215, 11, 1200), (2100, 400, 205, 10, 950), (100, 600, 560, 11, 1200), (1200, 900, 560, 9, 900), (-1700, 400, 200, 12, 900),
                              (100, -160, 340, 20, 900), (3900, 700, 290, 24, 1300), (3900, 3300, 380, 60, 2400), (0, -2300, 420, 40, 1700), (500, 2400, 260, 20, 1400), (0, -4300, 420, 30, 1500)]:
    glow_light((HX + u, HY + v, z), power, reach)
# Indoors by day the sky is all there is, and it is blue: lamps that stay on, and a warmer eye.
for u, v, z, reach in [(-350, 900, 362, 900), (450, 700, 362, 950), (1080, 500, 362, 900), (2080, 620, 336, 850), (150, 500, 704, 950), (1200, 600, 704, 850)]:
    light = spawn(unreal.SpotLight, (HX + u, HY + v, z), 0, "HouseDownlight")
    light.set_actor_rotation(unreal.Rotator(roll=0, pitch=-90, yaw=0), False)
    lc = light.light_component
    lc.set_mobility(unreal.ComponentMobility.MOVABLE)
    lc.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
    lc.set_intensity(26.0)
    lc.set_editor_property("attenuation_radius", reach)
    lc.set_editor_property("inner_cone_angle", 30.0)
    lc.set_editor_property("outer_cone_angle", 78.0)
    lc.set_light_color(C(1.0, 0.76, 0.50, 1))
    lc.set_editor_property("cast_shadows", False)
    lc.set_editor_property("max_draw_distance", 5000.0)
    lc.set_editor_property("max_distance_fade_range", 1000.0)
for u0, u1, v0, v1, z0, z1 in [(-1000, 1400, 0, 1400, 0, 370), (1400, 2800, 100, 1100, 0, 340), (-1000, 1600, -300, 1400, 390, 710)]:
    inside = spawn(unreal.PostProcessVolume, (HX + (u0 + u1) / 2, HY + (v0 + v1) / 2, (z0 + z1) / 2), 0, "IndoorLight")
    _, ext = inside.get_actor_bounds(False)
    if ext.x > 1:
        inside.set_actor_scale3d(V((u1 - u0) / 2 / ext.x, (v1 - v0) / 2 / ext.y, (z1 - z0) / 2 / ext.z))
    inside.set_editor_property("blend_radius", 60.0)
    inside.set_editor_property("priority", 1.0)
    warm = inside.get_editor_property("settings")
    for key, value in {"white_temp": 8600.0, "auto_exposure_bias": 0.35}.items():
        warm.set_editor_property("override_" + key, True)
        warm.set_editor_property(key, value)
    inside.set_editor_property("settings", warm)

# The shops he can walk into.
SHOP = unreal.RANDShopKind
KINDS = {"Food": SHOP.FOOD, "Medic": SHOP.MEDIC, "Guns": SHOP.GUNS, "Clothes": SHOP.CLOTHES, "Dealer": SHOP.DEALER, "Workshop": SHOP.WORKSHOP}
for kind, name, x, y, yaw in plan.shops:
    a = spawn(unreal.RANDShop, (x, y, KERB), yaw, "Shop_" + name)
    a.set_editor_property("kind", KINDS[kind])
    a.set_editor_property("shop_name", name)
    shell = actors.spawn_actor_from_object(unreal.load_asset(CITY + "/House/SM_Shop" + kind), V(x, y, KERB), unreal.Rotator(roll=0, pitch=0, yaw=yaw))
    shell.set_actor_label("ShopShell_" + name)

# What stands on the pavements and is painted on the roads.
for kind, name, x, y, yaw in plan.shops:
    c_, s_ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    marks += [(x + 1150 * s_, y - 1150 * c_, 900.0 if kind == "Workshop" else 480.0), (x + 1150 * c_, y + 1150 * s_, 300.0)]
marks += [(HX, 11600, 700.0), (PLOT_X := city_blocks.PLOT[0], city_blocks.PLOT[1] + 2800, 800.0)]
for x0, y0, x1, y1 in BLOCKS:
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    area = area_of(cx, cy)
    box_ = (x0, y0, x1, y1)
    near = lambda some: [q for q in some if x0 - 10 < q[0] < x1 + 10 and y0 - 10 < q[1] < y1 + 10]
    if area == "Highveld":          # the garden walls are close to the kerb there: only the row of shops has a pavement to speak of
        box_, area = (x0, y0, x1, y0 + 2800), "Marshalltown"
    street_plan.block(street, box_, area, near(posts), near(trunks), 0.6 if area_of(cx, cy) == "Highveld" else 1.0, near(marks))
for paint, x, y, sx, sy, h in plan.walls:
    owner = [b for b in BLOCKS if b[0] < x < b[2] and b[1] < y < b[3]]
    out_ = None
    if owner:
        b = owner[0]
        gaps = {(0, -1): y - b[1], (0, 1): b[3] - y, (-1, 0): x - b[0], (1, 0): b[2] - x}
        way = min(gaps, key=gaps.get)
        if gaps[way] < 520 and (abs(way[1]) if sx > sy else abs(way[0])):
            out_ = way
    street_plan.wall(street, x, y, sx, sy, h, area_of(x, y), out_)
N_ = len(SX)
for i in range(N_):
    for j in range(N_):
        go = [bool(unreal.RANDCity.has_piece(True, i, j)), bool(unreal.RANDCity.has_piece(False, i, j)), i > 0 and bool(unreal.RANDCity.has_piece(True, i - 1, j)), j > 0 and bool(unreal.RANDCity.has_piece(False, i, j - 1))]
        lit = bool(unreal.RANDCity.has_robots(i, j))
        if unreal.RANDCity.has_crossing(i, j):
            street_plan.crossing(street, SX[i], SY[j], go, lit, unreal.RANDCity.signal_offset(i, j), (i, j), area_of(SX[i] + 10, SY[j] + 10))
        for across in (True, False):
            if not unreal.RANDCity.has_piece(across, i, j):
                continue
            i2, j2 = (i + 1, j) if across else (i, j + 1)
            street_plan.road(street, SX[i], SY[j], SX[i2], SY[j2], across, (sum(go) > 2, True), area_of((SX[i] + SX[i2]) / 2 + 900, (SY[j] + SY[j2]) / 2 + 900), (lit, bool(unreal.RANDCity.has_robots(i2, j2))))
for i, j0, j1 in ((3, 0, 3), (0, 3, 11), (11, 7, 11)):        # power lines down the edge of the older parts
    street_plan.poles(street, False, SX[i] + 800 + 60, SY[j0:j1 + 1])
for j, i0, i1 in ((10, 0, 11), (1, 0, 4)):
    street_plan.poles(street, True, SY[j] + 800 + 60, SX[i0:i1 + 1])


for kind, where in sorted(street.things.items()):
    _, how_, cull = street_kit.PARTS[kind]
    mesh = unreal.load_asset(CITY + "/Street/SM_" + kind)
    assert mesh, kind
    numbered("St_" + kind, mesh, [(T_(location=V(x, y, z), rotation=unreal.Rotator(roll=0, pitch=0, yaw=yaw), scale=V(*k) if isinstance(k, tuple) else V(k, k, k)), numbers) for x, y, z, yaw, k, numbers in where],
             float(cull), how_ in ("stay", "loose"), how_ != "air" or kind.startswith("Billboard"), how_ == "loose")
for cull, where in sorted(street.cards.items()):
    numbered("Cards%d" % cull, unreal.load_asset(CITY + "/Street/SM_Card"), [(T_(location=V(x, y, z), rotation=unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw), scale=V(w, h, 1)), uv) for x, y, z, yaw, pitch, roll, w, h, uv in where], float(cull), False, False, False)
SPOT = {"Fruit": unreal.RANDSpot.FRUIT, "Sweets": unreal.RANDSpot.SWEETS, "Phones": unreal.RANDSpot.PHONES, "Hair": unreal.RANDSpot.HAIR, "Mielies": unreal.RANDSpot.MIELIES, "Waiting": unreal.RANDSpot.WAITING, "Guard": unreal.RANDSpot.GUARD, "Board": unreal.RANDSpot.BOARD}
spots = spawn(unreal.RANDSpots, (0, 0, 0), 0, "Spots")
for kind, x, y, z, yaw in street.spots:
    spots.add(SPOT[kind], V(x, y, z), yaw)
print("CITY street", {k: len(v) for k, v in street.things.items()})
print("CITY cards", {k: len(v) for k, v in street.cards.items()}, "spots", len(street.spots), "lots", len(plan.lots))

# A walled plot in Parktown to build on. The block is left out of city_blocks.suburb.
PX, PY = city_blocks.PLOT
a = spawn(unreal.RANDHomePlot, (PX, PY, KERB + 2), 0, "HomePlot")
spawn(unreal.RANDGate, (PX, PY + city_blocks.PLOT_HALF - 44, KERB), 180, "Gate_Plot").set_editor_property("house_name", "Parktown plot")
a = prop("Parktown plot", T.RESIDENTIAL, 180000.0, 0.0, PX - 900, PY + city_blocks.PLOT_HALF + 40)
a.set_actor_scale3d(V(1.7, 0.06, 1.05))
a.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=180), False)
a.set_editor_property("monthly_rental_income", 0.0)
a.set_editor_property("plot", True)
a.set_editor_property("rest_offset", V(1650, -240, 0))

grounds = spawn(unreal.NavMeshBoundsVolume, (HX, 18300, 300), 0, "NavBounds_Estate")
_, ext = grounds.get_actor_bounds(False)
if ext.x > 1:
    grounds.set_actor_scale3d(V(6100 / ext.x, 6900 / ext.y, 600 / ext.z))
nav = spawn(unreal.NavMeshBoundsVolume, ((WEST + EAST_) / 2, (TOP + BOTTOM) / 2, 60), 0, "NavBounds")
_, ext = nav.get_actor_bounds(False)
print("CITY nav brush extent", ext)
if ext.x > 1:
    nav.set_actor_scale3d(V(((EAST_ - WEST) / 2 + 1200) / ext.x, ((BOTTOM - TOP) / 2 + 1200) / ext.y, 160 / ext.z))
print("CITY nav bounds now", nav.get_actor_bounds(False))
for town_, plan_ in TOWN.items():
    if "box" not in plan_:
        continue
    x0, y0, x1, y1 = plan_["box"]
    nav = spawn(unreal.NavMeshBoundsVolume, ((x0 + x1) / 2, (y0 + y1) / 2, 60), 0, "NavBounds_" + town_)
    _, ext = nav.get_actor_bounds(False)
    if ext.x > 1:
        nav.set_actor_scale3d(V((x1 - x0) / 2 / ext.x, (y1 - y0) / 2 / ext.y, 160 / ext.z))
for name, district, cx, cy in [("Marshalltown", D.MARSHALL_TOWN, 0, 0), ("ParkStation", D.PARK_STATION, rx, ry)]:
    vol = spawn(unreal.RANDDistrictVolume, (cx, cy, 1500), 0, "District_" + name)
    vol.set_editor_property("district", district)
    _, e_ = vol.get_actor_bounds(False)
    if e_.x > 1:
        vol.set_actor_scale3d(V(PITCH / 2 / e_.x, PITCH / 2 / e_.y, 2000 / e_.z))

# --- light: low Highveld sun from the north-east, everything dynamic ----------
sun = spawn(unreal.DirectionalLight, (0, 0, 5000), 0, "Sun")
sun.set_actor_rotation(unreal.Rotator(roll=0, pitch=-46, yaw=62), False)
s = sun.light_component
s.set_mobility(unreal.ComponentMobility.MOVABLE)
s.set_intensity(6.0)
s.set_editor_property("use_temperature", True)
s.set_editor_property("temperature", 4700.0)
s.set_editor_property("atmosphere_sun_light", True)
s.set_editor_property("dynamic_shadow_distance_movable_light", 9000.0)
s.set_editor_property("dynamic_shadow_cascades", 3)
spawn(unreal.SkyAtmosphere, (0, 0, 0), 0, "SkyAtmosphere")
sky = spawn(unreal.SkyLight, (0, 0, 3000), 0, "SkyLight")
sc = sky.light_component
sc.set_mobility(unreal.ComponentMobility.MOVABLE)
sc.set_editor_property("real_time_capture", True)
sc.set_intensity(2.6)
fog = spawn(unreal.ExponentialHeightFog, (0, 0, 0), 0, "Haze")
fc = fog.component
fc.set_editor_property("fog_density", 0.02)
fc.set_editor_property("fog_height_falloff", 0.12)
fc.set_editor_property("start_distance", 3000.0)

ppv = spawn(unreal.PostProcessVolume, (0, 0, 0), 0, "Grade")
ppv.set_editor_property("unbound", True)
pp = ppv.get_editor_property("settings")
for key, value in {
    "white_temp": 6900.0, "color_contrast": unreal.Vector4(1.07, 1.07, 1.07, 1.0), "bloom_intensity": 0.45,
    "vignette_intensity": 0.35, "auto_exposure_min_brightness": 0.35, "auto_exposure_max_brightness": 1.6,
    "motion_blur_amount": 0.0,
}.items():
    pp.set_editor_property("override_" + key, True)
    pp.set_editor_property(key, value)
ppv.set_editor_property("settings", pp)

cam = spawn(unreal.CameraActor, (LINES[0] + 700, LINES[1] - 330, 520), 12, "TitleCamera")
cam.set_actor_rotation(unreal.Rotator(roll=0, pitch=5, yaw=14), False)
cam.set_editor_property("tags", ["TitleCamera"])

EAL.save_directory(MATS)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
print("CITY saved", unreal.EditorLoadingAndSavingUtils.save_map(editor.get_editor_world(), MAP), "actors", len(actors.get_all_level_actors()))
levels.load_level(MAP)  # navigation only registers its bounds on load
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
unreal.SystemLibrary.execute_console_command(world, "RebuildNavigation")
state = {"t": 0.0, "next": 5.0, "asked": 0}


def finish(dt):
    """Navigation builds over several editor frames: save once it has settled."""
    # While the level is still coming in the build is locked and does nothing: ask until there is something at the office.
    state["t"] += dt
    if state["t"] < state["next"] or (unreal.NavigationSystemV1.is_navigation_being_built(world) and state["t"] < 2400.0):
        return
    if unreal.NavigationSystemV1.project_point_to_navigation(world, V(0, -1900, 50), None, None, V(300, 300, 300)) is None and state["asked"] < 40:
        state["asked"] += 1
        state["next"] = state["t"] + 15.0
        unreal.SystemLibrary.execute_console_command(world, "RebuildNavigation")
        return
    unreal.unregister_slate_post_tick_callback(state["handle"])
    hit = unreal.NavigationSystemV1.project_point_to_navigation(world, V(0, -1900, 50), None, None, V(300, 300, 300))
    print("CITY nav at office:", hit, "after %.0fs" % state["t"])
    for where, p in (("drive", V(HX, HY - 3500, 50)), ("lounge", V(HX + 600, HY + 850, 60)), ("gun room", V(HX + 2100, HY + 850, 60)), ("bedroom", V(HX + 200, HY + 600, 420)), ("firing line", V(HX + 3900, HY + 500, 50)),
                     ("garage", V(HX - 4500, HY - 2500, 50)), ("Ponte", V(26500, 2500, 50)), ("far north-west", V(SX[0] - 1100, SY[0] - 1100, 50)), ("far south-east", V(SX[-1] + 1100, SY[-1] + 1100, 50)),
                     *(("the till at " + name, V(x, y, 60)) for kind, name, x, y, yaw in plan.shops)):
        path = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, V(0, -1900, 50), p)
        print("CITY walk to", where, bool(path and path.is_valid() and not path.is_partial()), "%.0f m" % (path.get_path_length() / 100 if path else -1))
    for town_, plan_ in TOWN.items():
        doors = [(name, V(x, y, 60)) for kind, name, x, y, yaw in plan_.get("shops", ())]
        for name, p in doors[1:]:
            path = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, doors[0][1], p)
            print("CITY walk in", town_, "from", doors[0][0], "to", name, bool(path and path.is_valid() and not path.is_partial()), "%.0f m" % (path.get_path_length() / 100 if path else -1))
    print("CITY saved", levels.save_current_level(), "with navigation")
    unreal.SystemLibrary.quit_editor()


state["handle"] = unreal.register_slate_post_tick_callback(finish)
