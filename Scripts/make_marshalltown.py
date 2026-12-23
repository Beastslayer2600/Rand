# Builds /Game/Maps/L_Marshalltown: the playable Marshalltown district, from engine
# primitives and two code-made materials, so it needs no downloaded assets.
#
#   UnrealEditor-Cmd.exe C:\RAND\RAND.uproject -RenderOffscreen -ExecCmds="py C:/RAND/Scripts/make_marshalltown.py"
#
# Needs the full editor (not -run=pythonscript, which cannot spawn meshes). It
# waits for the navigation mesh, saves, and closes the editor itself.
# Scripts/build_and_package.ps1 does all of this. Units are centimetres.
import math
import random
import unreal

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

# What URANDSkyComponent turns: how dark it is, and whether the power is on.
city = tools.create_asset("MPC_City", MATS, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew()) \
    if not EAL.does_asset_exist(MATS + "/MPC_City") else unreal.load_asset(MATS + "/MPC_City")
if len(city.get_editor_property("scalar_parameters")) != 2:
    slots = []
    for key, value in (("Night", 0.0), ("Power", 1.0)):
        slot = unreal.CollectionScalarParameter()
        slot.set_editor_property("parameter_name", key)
        slot.set_editor_property("default_value", value)
        slots.append(slot)
    city.set_editor_property("scalar_parameters", slots)
    EAL.save_loaded_asset(city)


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
MEL.recompile_material(flat)

# Asphalt with a dashed centre line and solid edges, from the plane's own UVs.
road = fresh("M_Road", unreal.Material, unreal.MaterialFactoryNew())
uv = MEL.create_material_expression(road, unreal.MaterialExpressionTextureCoordinate, -900, 0)
wp = MEL.create_material_expression(road, unreal.MaterialExpressionWorldPosition, -900, 200)
ln = scalar_param(road, "Length", 23200.0, 400)
base = custom(road, """
float along = UV.x * Len, v = UV.y;
float n = frac(sin(dot(floor(WP.xy / 12.0), float2(12.9898, 78.233))) * 43758.5453);
float3 c = lerp(float3(0.030, 0.030, 0.032), float3(0.050, 0.049, 0.048), n);
float dash = step(abs(v - 0.5), 0.0055) * step(frac(along / 700.0), 0.5);
float edge = step(abs(abs(v - 0.5) - 0.455), 0.004);
return lerp(c, float3(0.62, 0.60, 0.52), saturate(dash + edge) * 0.8);
""", [("UV", uv, ""), ("WP", wp, ""), ("Len", ln, "")], 0, F3)
MEL.connect_material_property(base, "", P.MP_BASE_COLOR)
MEL.connect_material_property(scalar_param(road, "Roughness", 0.9, 500), "", P.MP_ROUGHNESS)
MEL.recompile_material(road)

# Facades: window grid, shopfront band and the odd lit office, all from world position.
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
    "ground": instance("MI_Ground", flat, {"Color": (0.17, 0.125, 0.065)}),
    "asphalt": instance("MI_Asphalt", flat, {"Color": (0.040, 0.040, 0.041)}),
    "pave": instance("MI_Pavement", flat, {"Color": (0.235, 0.215, 0.185)}),
    "plaza": instance("MI_Plaza", flat, {"Color": (0.27, 0.17, 0.115)}),
    "grass": instance("MI_Grass", flat, {"Color": (0.085, 0.115, 0.035)}),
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
    "road": instance("MI_Road", road),
}
FACADES = [instance("MI_Facade%d" % i, bld, {"Wall": w, "Shop": s}, {"Bay": b}) for i, (w, s, b) in enumerate([
    ((0.33, 0.23, 0.15), (0.42, 0.05, 0.03), 300), ((0.42, 0.37, 0.29), (0.03, 0.14, 0.30), 260),
    ((0.19, 0.20, 0.21), (0.48, 0.28, 0.02), 340), ((0.36, 0.15, 0.10), (0.04, 0.20, 0.09), 280),
    ((0.48, 0.44, 0.36), (0.25, 0.04, 0.20), 380), ((0.13, 0.16, 0.19), (0.05, 0.05, 0.05), 240),
    ((0.40, 0.30, 0.16), (0.40, 0.12, 0.02), 320)])]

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
    a = spawn(unreal.TargetPoint, loc, yaw, tag)
    a.set_editor_property("tags", [tag])
    return a


PITCH, ROAD = 7200.0, 1600.0
BLOCK = PITCH - ROAD
CENTRES = [-PITCH, 0.0, PITCH]
LINES = [-1.5 * PITCH, -0.5 * PITCH, 0.5 * PITCH, 1.5 * PITCH]
EDGE = 1.5 * PITCH + ROAD / 2.0
KERB = 14.0

shape("Plane", (0, 0, 0), (160000, 160000, 100), M["ground"], label="Ground")
for i, line in enumerate(LINES):
    shape("Plane", (0, line, 1.0), (2 * EDGE, ROAD, 100), M["road"], label="Road_EW_%d" % i, collide=False)
    shape("Plane", (line, 0, 2.0), (2 * EDGE, ROAD, 100), M["road"], yaw=90, label="Road_NS_%d" % i, collide=False)
for x in LINES:
    for y in LINES:
        shape("Plane", (x, y, 3.0), (ROAD, ROAD, 100), M["asphalt"], collide=False)


def tree(x, y, mat="jacaranda"):
    h = random.uniform(330, 430)
    shape("Cylinder", (x, y, KERB + h / 2), (30, 30, h), M["trunk"])
    for _ in range(3):
        s = random.uniform(300, 420)
        shape("Sphere", (x + random.uniform(-110, 110), y + random.uniform(-110, 110), KERB + h + random.uniform(20, 130)),
              (s, s, s * 0.72), M[mat], collide=False)


def lamp(x, y, lit):
    """A post a car can knock over, taking its lamp with it. Every third one casts real light."""
    post = shape("Cylinder", (x, y, KERB + 350), (16, 16, 700), M["dark"], label="LampPost")
    post.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    post.static_mesh_component.set_editor_property("component_tags", ["Lamp"])
    head = box(x, y, KERB + 690, 120, 34, 14, bulb, collide=False, shadow=False)
    head.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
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


def tower(x, y, sx, sy, h, mat=None):
    box(x, y, KERB, sx, sy, h, mat or random.choice(FACADES), label="Building")
    if h > 1500:
        box(x + random.uniform(-0.2, 0.2) * sx, y + random.uniform(-0.2, 0.2) * sy, KERB + h, sx * 0.3, sy * 0.3, 280, M["concrete"], collide=False)


SPECIAL = {(1, 1): "office", (0, 2): "rank", (2, 0): "park"}
for ix, cx in enumerate(CENTRES):
    for iy, cy in enumerate(CENTRES):
        kind = SPECIAL.get((ix, iy))
        surface = {"park": "grass", "office": "plaza"}.get(kind, "pave")
        box(cx, cy, 0, BLOCK, BLOCK, KERB, M["pave"], label="Pavement_%d%d" % (ix, iy))
        if surface != "pave":
            box(cx, cy, KERB - 6, BLOCK - 700, BLOCK - 700, 10, M[surface])
        half = BLOCK / 2.0
        for k in (-0.62, 0.0, 0.62):
            lamp(cx + k * half, cy - half + 90, k == 0.0)
            lamp(cx + k * half, cy + half - 90, k == 0.0)
        for k in (-0.35, 0.35):
            tree(cx - half + 170, cy + k * BLOCK)
            tree(cx + half - 170, cy + k * BLOCK)
        if kind is None:
            for qx in (-1, 1):
                for qy in (-1, 1):
                    sx, sy = random.uniform(1700, 2150), random.uniform(1700, 2150)
                    storeys = random.choice([4, 5, 6, 8, 10, 13, 16])
                    tower(cx + qx * 1140, cy + qy * 1140, sx, sy, 460 + storeys * 340)

# The municipal office (mission 1, 2 and 7), facing south onto the street.
box(0, 900, KERB, 3800, 1900, 460 + 7 * 340, FACADES[4], label="MunicipalOffice")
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
box(rx, ry, KERB + 430, 4300, 1700, 40, M["red"], label="RankRoof")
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
for tag, px, py in [("Place_CityDeep", 7700, 4650), ("Place_Court", 500, 4650), ("Place_Drop1", -6600, 2550),
                    ("Place_Drop2", 6700, -2550), ("Place_Ponte", 9750, 500), ("Place_Kiosk", -7900, 5700)]:
    place(tag, (px, py, 120), -90)
sign("CITY DEEP  BONDED STORE", (7700, 4965, KERB + 250), -90, 60, (230, 220, 200))
sign("ADV. NAIDOO SC  CHAMBERS", (500, 4965, KERB + 250), -90, 50, (240, 225, 190))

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
OUT = EDGE + 1500
n = 9
for side in range(4):
    for i in range(n):
        t = -OUT + (i + 0.5) * (2 * OUT / n)
        h = 460 + random.choice([5, 7, 9, 12, 15, 19, 24]) * 340
        w = 2 * OUT / n - random.uniform(120, 420)
        x, y = [(t, -OUT), (t, OUT), (-OUT, t), (OUT, t)][side]
        box(x, y, 0, w if side < 2 else 1900, 1900 if side < 2 else w, h, random.choice(FACADES), label="Skyline")
for i in range(46):
    ang = random.uniform(0, 2 * math.pi)
    d = random.uniform(21000, 42000)
    s = random.uniform(1800, 3400)
    box(d * math.cos(ang), d * math.sin(ang), 0, s, s, random.uniform(2500, 13500), random.choice(FACADES), label="FarSkyline", collide=False, shadow=False)
# Ponte, the Hillbrow tower, and the mine dumps.
shape("Cylinder", (27000, 7600, 8650), (5400, 5400, 17300), instance("MI_Ponte", bld, {"Wall": (0.30, 0.27, 0.23), "Shop": (0.2, 0.2, 0.2)}, {"Bay": 420}), label="Ponte", collide=False, shadow=False)
shape("Cylinder", (27000, 7600, 17500), (5480, 5480, 900), M["red"], collide=False, shadow=False)
shape("Cylinder", (30500, -3000, 11500), (1100, 1100, 23000), M["concrete"], label="HillbrowTower", collide=False, shadow=False)
shape("Cylinder", (30500, -3000, 19800), (2600, 2600, 2200), M["concrete"], collide=False, shadow=False)
shape("Cylinder", (30500, -3000, 25000), (160, 160, 5000), M["red"], collide=False, shadow=False)
for x, y, s in [(-52000, -30000, 15000), (-46000, 12000, 12000), (-20000, -56000, 17000)]:
    shape("Cone", (x, y, 900), (s, s * 0.7, 3600), M["mine"], label="MineDump", collide=False, shadow=False)

# Invisible walls along the ring road, in case of a gap between buildings.
for x, y, sx, sy in [(0, -EDGE - 520, 2 * EDGE + 1400, 60), (0, EDGE + 520, 2 * EDGE + 1400, 60),
                     (-EDGE - 520, 0, 60, 2 * EDGE + 1400), (EDGE + 520, 0, 60, 2 * EDGE + 1400)]:
    wall_ = box(x, y, 0, sx, sy, 3000, M["dark"], label="Boundary", shadow=False)
    wall_.set_actor_hidden_in_game(True)

# --- gameplay ----------------------------------------------------------------
spawn(unreal.PlayerStart, (LINES[0] + 2300, LINES[1] - ROAD / 2 - 260, KERB + 110), 0, "PlayerStart")


def car(x, y, yaw, name, owned, paint):
    a = spawn(unreal.RANDVehicle, (x, y, 60), yaw, "Car_" + name)
    a.set_editor_property("display_name", name)
    a.set_editor_property("owned", owned)
    a.set_editor_property("paint_color", C(paint[0], paint[1], paint[2], 1))


car(LINES[0] + 2900, LINES[1] - 690, 0, "your coupe", True, (0.012, 0.012, 0.016))
car(1500, LINES[1] + 690, 180, "red coupe", False, (0.42, 0.03, 0.02))
car(LINES[2] + 690, -5200, 90, "white coupe", False, (0.65, 0.63, 0.60))
car(LINES[1] - 690, 6000, -90, "blue coupe", False, (0.03, 0.10, 0.32))


traffic = spawn(unreal.RANDTraffic, (0, 0, 0), 0, "Traffic")
traffic.set_editor_property("streets", LINES)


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
    a = spawn(unreal.RANDProperty, (x, y, KERB + 150), 0, "Property_" + name)
    a.set_editor_property("property_name", name)
    a.set_editor_property("property_type", kind)
    a.set_editor_property("purchase_price", price)
    a.set_editor_property("rent_per_hour", rent)
    a.set_actor_scale3d(V(1.3, 0.25, 2.4))  # a doorway you can walk up to


T = unreal.RANDPropertyType
prop("Marshalltown walk-up", T.RESIDENTIAL, 180000.0, 2200.0, LINES[0] + 1100, LINES[1] - ROAD / 2 - 420)
prop("Rank kiosk", T.COMMERCIAL, 95000.0, 1400.0, rx - 1200, ry - 1500)
spawn(unreal.RANDAmmoCrate, (rx + 1500, ry - 1200, KERB + 25), 20, "AmmoCrate")

nav = spawn(unreal.NavMeshBoundsVolume, (0, 0, 200), 0, "NavBounds")
_, ext = nav.get_actor_bounds(False)
print("CITY nav brush extent", ext)
if ext.x > 1:
    nav.set_actor_scale3d(V((EDGE + 300) / ext.x, (EDGE + 300) / ext.y, 500 / ext.z))
print("CITY nav bounds now", nav.get_actor_bounds(False))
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
state = {"t": 0.0}


def finish(dt):
    """Navigation builds over several editor frames: save once it has settled."""
    state["t"] += dt
    if state["t"] < 5.0 or (unreal.NavigationSystemV1.is_navigation_being_built(world) and state["t"] < 90.0):
        return
    unreal.unregister_slate_post_tick_callback(state["handle"])
    hit = unreal.NavigationSystemV1.project_point_to_navigation(world, V(0, -1900, 50), None, None, V(300, 300, 300))
    print("CITY nav at office:", hit, "after %.0fs" % state["t"])
    print("CITY saved", levels.save_current_level(), "with navigation")
    unreal.SystemLibrary.quit_editor()


state["handle"] = unreal.register_slate_post_tick_callback(finish)
