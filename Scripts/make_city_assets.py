# Turns building_kit.py's shapes and make_textures.py's surfaces into Unreal assets under
# /Game/RAND/City: textures, materials and one mesh with three levels of detail per building.
# make_marshalltown.py places them. Run inside the full editor (see build_and_package.ps1):
#
#   UnrealEditor-Cmd.exe C:\RAND\RAND.uproject -RenderOffscreen -ExecCmds="py C:/RAND/Scripts/make_city_assets.py"
#
# Add CITY_ONLY = "materials" or "meshes" to the globals to redo just that part.
import glob
import os
import sys
import unreal

ROOT = os.path.abspath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).replace(os.sep, "/")
sys.path.insert(0, ROOT + "/Scripts")
sys.modules.pop("building_kit", None)
import building_kit as kit

CITY = "/Game/RAND/City"
ONLY = globals().get("CITY_ONLY", "")
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
P = unreal.MaterialProperty
F1, F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.CustomMaterialOutputType.CMOT_FLOAT3
C, V = unreal.LinearColor, unreal.Vector


# --- textures ----------------------------------------------------------------
def import_textures():
    jobs = []
    for png in glob.glob(ROOT + "/SourceArt/Textures/*.png") + [ROOT + "/SourceArt/T_Signs.png"]:
        made = "%s/Content/RAND/City/Textures/%s.uasset" % (ROOT, os.path.splitext(os.path.basename(png))[0])
        if os.path.exists(made) and os.path.getmtime(made) > os.path.getmtime(png):
            continue
        t = unreal.AssetImportTask()
        for k, v in dict(filename=png, destination_path=CITY + "/Textures", automated=True, replace_existing=True, save=False, async_=False).items():
            t.set_editor_property(k, v)
        jobs.append(t)
    tools.import_asset_tasks(jobs)
    for t in jobs:
        name = os.path.splitext(os.path.basename(t.get_editor_property("filename")))[0]
        tex = unreal.load_asset(CITY + "/Textures/" + name)
        if name.endswith("_N"):
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property("srgb", False)
        elif name.endswith(("_M", "_X")):
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
            tex.set_editor_property("srgb", False)
        EAL.save_loaded_asset(tex)
    print("CITY textures", len(jobs))


# --- materials ---------------------------------------------------------------
class Mat:
    """A few lines of node wiring, so the materials below read as what they do."""

    def __init__(self, name):
        path = CITY + "/Materials/" + name
        if EAL.does_asset_exist(path):   # emptied, not deleted: instances and meshes point at it
            self.m = unreal.load_asset(path)
            MEL.delete_all_material_expressions(self.m)
        else:
            self.m = tools.create_asset(name, CITY + "/Materials", unreal.Material, unreal.MaterialFactoryNew())
        self.y = 0

    def node(self, cls, x=-900, **props):
        self.y += 140
        e = MEL.create_material_expression(self.m, cls, x, self.y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def vec(self, name, v):
        return self.node(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=C(v[0], v[1], v[2], 1))

    def num(self, name, v):
        return self.node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=v)

    def city(self, name):
        return self.node(unreal.MaterialExpressionCollectionParameter, collection=unreal.load_asset("/Game/RAND/Materials/MPC_City"), parameter_name=name)

    def join(self, src, pin, to, slot):
        if not MEL.connect_material_expressions(src, pin, to, slot):
            raise RuntimeError("CITY FAILED wire %s: %s %r -> %s %s, which has %s" % (self.m.get_name(), type(src).__name__, pin, type(to).__name__, slot, list(MEL.get_material_expression_input_names(to))))

    def code(self, text, out, **ins):
        e = self.node(unreal.MaterialExpressionCustom, -350, code=text, output_type=out)
        slots = []
        for k in ins:
            s = unreal.CustomInput()
            s.set_editor_property("input_name", k)
            slots.append(s)
        e.set_editor_property("inputs", slots)
        for k, src in ins.items():
            src, pin = src if isinstance(src, tuple) else (src, "")
            self.join(src, pin, e, k)
        return e

    def tex(self, param, asset, uv, kind="colour"):
        s = {"colour": unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, "normal": unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL,
             "masks": unreal.MaterialSamplerType.SAMPLERTYPE_MASKS}[kind]
        e = self.node(unreal.MaterialExpressionTextureSampleParameter2D, -620, parameter_name=param, texture=unreal.load_asset(CITY + "/Textures/" + asset),
                      sampler_type=s, sampler_source=unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        self.join(uv, "", e, "UVs")
        return e

    def out(self, src, prop, pin=""):
        MEL.connect_material_property(src, pin, prop)

    def done(self):
        self.m.set_editor_property("used_with_instanced_static_meshes", True)      # the towns draw one building many times
        MEL.recompile_material(self.m)
        EAL.save_loaded_asset(self.m)
        return self.m


F2 = unreal.CustomMaterialOutputType.CMOT_FLOAT2


def surface(name, world):
    """Walls, trim, roofs, tar and paving: a tiling surface, tinted, aged by rain and dust so no two walls match."""
    m = Mat(name)
    m.m.set_editor_property("used_with_instanced_static_meshes", True)      # kerbs, walls, containers and his own house
    wp = m.node(unreal.MaterialExpressionWorldPosition)
    nrm = m.node(unreal.MaterialExpressionVertexNormalWS)
    seed = m.node(unreal.MaterialExpressionVertexColor)
    size = m.num("Size", 3.0)
    metres = m.code("return 0.01 * (abs(N.z) > 0.5 ? WP.xy : float2(abs(N.x) > abs(N.y) ? WP.y : WP.x, WP.z));", F2, WP=wp, N=nrm) if world else m.node(unreal.MaterialExpressionTextureCoordinate)
    uv = m.code("return UV / Size;", F2, UV=metres, Size=size)
    d = m.tex("Colour", "T_Plaster_D", uv)
    n = m.tex("Normal", "T_Plaster_N", uv, "normal")
    k = m.tex("Masks", "T_Plaster_M", uv, "masks")
    # Where on the building it is decides the ageing, so use the world: neighbours then differ.
    runs = m.tex("Grime", "T_Grime_X", m.code("return float2((abs(N.x) > abs(N.y) ? WP.y : WP.x) / 420.0, -WP.z / 2600.0);", F2, WP=wp, N=nrm), "masks")
    blot = m.tex("Blot", "T_Grime_X", m.code("return abs(N.z) > 0.5 ? WP.xy / 2300.0 : float2((WP.x + WP.y) / 2300.0, WP.z / 2900.0);", F2, WP=wp, N=nrm), "masks")
    pale = (d, "RGB")
    if world:   # a second, turned copy hides the repeat over open ground
        d2 = m.tex("Colour", "T_Plaster_D", m.code("return float2(UV.x * 0.8 - UV.y * 0.6, UV.x * 0.6 + UV.y * 0.8) / (Size * 1.53) + 0.37;", F2, UV=metres, Size=size))
        pale = m.code("return lerp(D, D2, Open * smoothstep(0.35, 0.65, B.g));", F3, D=(d, "RGB"), D2=(d2, "RGB"), B=(blot, "RGB"), Open=m.num("Open", 0.0))
    age = m.num("Age", 0.5)
    base = m.code("""
float3 paint[6] = { float3(0.10,0.22,0.12), float3(0.55,0.56,0.55), float3(0.10,0.17,0.30), float3(0.36,0.10,0.06), float3(0.58,0.52,0.38), float3(0.20,0.21,0.22) };
float3 t = lerp(Tint, paint[(int)min(Seed * 6.0, 5.0)], Vary);
float up = saturate(N.z), side = 1.0 - abs(N.z);
float3 c = D * t * lerp(0.80, 1.14, Blot.g);
float wet = side * Runs.r * lerp(0.35, 1.0, Blot.g);
float splash = side * saturate(1.0 - (WP.z - 14.0) / 130.0) * (0.35 + 0.65 * Runs.g);
c = lerp(c, c * float3(0.36, 0.33, 0.29), saturate(Age * (0.75 * wet + 0.7 * splash)));
c *= lerp(1.0, 0.72, up * Age * (1.0 - World));
return c * lerp(1.0, K.r, 0.7);
""", F3, D=pale, K=(k, "RGB"), Tint=(m.vec("Tint", (0.8, 0.76, 0.68)), "RGB"), Runs=(runs, "RGB"), Blot=(blot, "RGB"), N=nrm, WP=wp,
                  Age=age, Seed=(seed, "R"), Vary=m.num("Vary", 0.0), World=m.num("World", 1.0 if world else 0.0))
    m.out(base, P.MP_BASE_COLOR)
    dry = m.code("return saturate(K.g * Rough + 0.08 * (Blot.g - 0.5));", F1, K=(k, "RGB"), Rough=m.num("Rough", 1.0), Blot=(blot, "RGB"))
    if world:      # after rain the ground shines, most where it is low
        pool = m.code("return Wet * saturate(N.z) * smoothstep(0.42, 0.72, B.g + 0.35 * (1.0 - K.b));", F1, Wet=m.city("Wet"), N=nrm, B=(blot, "RGB"), K=(k, "RGB"))
        m.out(m.code("return lerp(lerp(Dry, 0.42, 0.75 * Wet * saturate(N.z)), 0.07, Pool);", F1, Dry=dry, Wet=m.city("Wet"), N=nrm, Pool=pool), P.MP_ROUGHNESS)
        m.out(m.code("return normalize(float3(N.xy * Bump * (1.0 - 0.9 * Pool), N.z));", F3, N=(n, "RGB"), Bump=m.num("Bump", 1.0), Pool=pool), P.MP_NORMAL)
        base = m.code("return B * lerp(1.0, 0.60, Wet * saturate(N.z));", F3, B=base, Wet=m.city("Wet"), N=nrm)
        m.out(base, P.MP_BASE_COLOR)
    else:
        m.out(dry, P.MP_ROUGHNESS)
        m.out(m.code("return normalize(float3(N.xy * Bump, N.z));", F3, N=(n, "RGB"), Bump=m.num("Bump", 1.0)), P.MP_NORMAL)
    m.out(m.num("Specular", 0.35), P.MP_SPECULAR)
    # The sky light has no lower half, so undersides of canopies go black. This stands in for light off the pavement.
    m.out(m.code("return B * saturate(-N.z) * (0.16 * (1.0 - Night) * float3(1.0, 0.94, 0.85) + 0.05 * Night * Power * float3(1.0, 0.85, 0.6));",
                 F3, B=base, N=nrm, Night=m.city("Night"), Power=m.city("Power")), P.MP_EMISSIVE_COLOR)
    return m.done()


# A room behind every pane, ray-traced against its own four walls: no geometry, and it shifts as you walk past.
ROOM = """
float3 v = mul(Parameters.TangentToWorld, Parameters.CameraVector);
float3 rd = normalize(float3(-v.x / Pane.x, -v.y / Pane.y, max(v.z, 0.08)));
float2 p0 = UV;
float r1 = frac(Seed * 91.7), r2 = frac(Seed * 233.3), r3 = frac(Seed * 577.1), r4 = frac(Seed * 1231.9);
float depth = Pane.z;
float4 wallsAt = float4(-0.12, 1.12, -0.10, lerp(1.35, 1.0, Shop));
float tx = ((rd.x > 0 ? wallsAt.y : wallsAt.x) - p0.x) / (abs(rd.x) < 1e-4 ? (rd.x > 0 ? 1e-4 : -1e-4) : rd.x);
float ty = ((rd.y > 0 ? wallsAt.w : wallsAt.z) - p0.y) / (abs(rd.y) < 1e-4 ? (rd.y > 0 ? 1e-4 : -1e-4) : rd.y);
float tz = depth / rd.z;
float t = min(tz, min(tx, ty));
float3 h = float3(p0, 0) + rd * t;
float3 pal[5] = { float3(0.62,0.58,0.50), float3(0.50,0.56,0.55), float3(0.66,0.64,0.60), float3(0.55,0.42,0.33), float3(0.42,0.50,0.40) };
float3 paint = pal[(int)min(r1 * 5.0, 4.0)];
float3 c = paint;
if (t == ty) c = rd.y > 0 ? float3(0.20, 0.13, 0.08) * (0.7 + r2) : float3(0.75, 0.74, 0.70);
else if (t == tx && Shop < 0.5) c = paint * 0.8;
else
{
    if (Shop > 0.5)
    {
        float2 g = float2((t == tx ? h.z / Pane.x : h.x) * lerp(26.0, 44.0, r3), h.y * lerp(6.0, 9.0, r1));
        float row = floor(g.y);
        float run = frac(sin(floor(g.x / 5.0) * 12.9898 + row * 78.233 + Seed * 60.0) * 43758.5453);  // a stretch of the same thing
        float one = frac(sin(floor(g.x) * 39.346 + row * 11.135 + Seed * 17.0) * 24634.6345);
        float2 f = frac(g);
        float3 trade[4] = { float3(0.42, 0.20, 0.13), float3(0.46, 0.41, 0.30), float3(0.17, 0.24, 0.32), float3(0.24, 0.30, 0.17) };
        float3 goods = lerp(trade[(int)min(run * 4.0, 3.0)], float3(0.55, 0.53, 0.48), 0.75 * step(0.55, frac(run * 9.0))) * (0.55 + 0.6 * one);
        goods *= 0.75 + 0.35 * sin(f.x * 3.1416);
        float tall = 0.30 + 0.45 * frac(run * 5.0) + 0.10 * one;
        c = f.y > 0.93 ? float3(0.34, 0.33, 0.31) : (1.0 - f.y > tall || one < 0.08 || abs(f.x - 0.5) > 0.46 ? paint * 0.22 : goods);
        if (h.y < 0.14) c = paint * 0.8;
    }
    else if (h.x > 0.12 + r2 * 0.5 && h.x < 0.34 + r2 * 0.5 && h.y > 0.18) c = float3(0.16, 0.10, 0.06);  // a door or a cupboard
    else if (r3 > 0.5 && abs(h.x - 0.75) < 0.10 && abs(h.y - 0.40) < 0.10) c = float3(0.5, 0.45, 0.3) * r4;   // a picture
}
float3 mid = float3(p0, 0) + rd * (depth * 0.55 / rd.z);   // a desk, a counter, a couch
float top = Shop > 0.5 ? 0.66 : 0.74 + 0.10 * r4;
float solid = depth * 0.55 / rd.z < t && mid.y > top && mid.x > 0.05 + 0.4 * r3 && mid.x < 0.55 + 0.5 * r3 ? 1.0 : 0.0;
c = lerp(c, float3(0.13, 0.09, 0.07) + 0.10 * paint * (mid.y < top + 0.03 ? 3.0 : 1.0), solid);
float z = solid > 0.5 ? depth * 0.55 : h.z;
float lampOn = Power * step(lerp(Shop > 0.5 ? 0.25 : 0.86, Shop > 0.5 ? 0.35 : 0.58, Night), r2);
float3 bulb = lerp(float3(1.0, 0.70, 0.40), float3(0.80, 0.92, 1.0), max(Shop * 0.6, step(0.62, r4)));
float3 day = float3(0.80, 0.90, 1.0) * (1.0 - Night) * 0.34 * exp(-z * 0.75);
float3 lamp = bulb * lampOn * lerp(0.30, 0.55, Night) * (0.55 + 0.45 * saturate(1.2 - h.y));
float3 col = c * (day + lamp);

if (t == ty && rd.y < 0 && abs(frac(h.z / depth * 2.0) - 0.5) < 0.16 && abs(h.x - 0.5) < (Shop > 0.5 ? 0.42 : 0.12)) col += bulb * lampOn * 0.9;
// Curtains, nets and blinds hang just inside the glass and take the daylight.
float2 near = p0 + rd.xy * (0.10 / rd.z);
float hang = 0.0; float3 cloth = 0;
if (Shop < 0.5)
{
    float w = r3 < 0.55 ? 0.06 + 0.40 * r4 : 0.0;
    float e = min(near.x, 1.0 - near.x);
    float pleat = 0.72 + 0.28 * sin(near.x * 70.0 + 5.0 * sin(near.x * 9.0 + Seed * 40.0));
    hang = step(e, w);
    cloth = lerp(pal[(int)min(r2 * 5.0, 4.0)], float3(0.75, 0.72, 0.66), step(0.5, r1)) * pleat;
    if (r3 > 0.80) { hang = step(near.y, 0.25 + 0.7 * r4); cloth = float3(0.62, 0.60, 0.54) * (0.70 + 0.30 * step(0.35, frac(near.y * 34.0))); }
    else if (r3 > 0.55 && r3 < 0.68) { hang = 0.72; cloth = float3(0.80, 0.80, 0.78) * pleat; }
}
col = lerp(col, cloth * ((1.0 - Night) * 0.30 * float3(0.9, 0.96, 1.0) + lampOn * bulb * 0.28), hang);
"""


def window(name, shop):
    m = Mat(name)
    uv = m.node(unreal.MaterialExpressionTextureCoordinate)
    wp = m.node(unreal.MaterialExpressionWorldPosition)
    # Where the building stands goes into the seed: two copies of one building never have the same lights on.
    seed = m.code("return frac(S + 0.137 * floor(O.x / 900.0) + 0.291 * floor(O.y / 900.0) + I);", F1, I=m.node(unreal.MaterialExpressionPerInstanceRandom), S=(m.node(unreal.MaterialExpressionVertexColor), "R"),
                  O=m.node(unreal.MaterialExpressionObjectPositionWS))
    ins = dict(UV=uv, Seed=seed, Pane=(m.vec("Pane", (4.6, 2.6, 4.5) if shop else (1.8, 2.0, 3.6)), "RGB"),
               Shop=m.num("Shop", 1.0 if shop else 0.0), Night=m.city("Night"), Power=m.city("Power"))
    grime = m.tex("Grime", "T_Grime_X", m.code("return float2((WP.x + WP.y) / 260.0, WP.z / 340.0);", F2, WP=wp), "masks")
    m.out(m.code(ROOM + "return max(col, 0.0) * (1.0 - 0.25 * Dirt.g);", F3, Dirt=(grime, "RGB"), **ins), P.MP_EMISSIVE_COLOR)
    m.out(m.code("return lerp(float3(0.012, 0.016, 0.018), float3(0.16, 0.14, 0.11), 0.22 * Dirt.r * Dirt.g);", F3, Dirt=(grime, "RGB")), P.MP_BASE_COLOR)
    m.out(m.code("return 0.05 + 0.16 * Dirt.r * Dirt.g;", F1, Dirt=(grime, "RGB")), P.MP_ROUGHNESS)
    m.out(m.num("Specular", 1.0), P.MP_SPECULAR)
    m.out(m.num("Metallic", 0.06), P.MP_METALLIC)
    # Old panes are never quite flat: each one catches a slightly different piece of sky.
    m.out(m.code("float a = frac(Seed * 77.0) - 0.5, b = frac(Seed * 191.0) - 0.5; return normalize(float3(a * 0.05 + 0.010 * sin(UV.y * 9.0 + Seed * 50.0), b * 0.05 + 0.008 * sin(UV.x * 7.0), 1.0));",
                 F3, UV=uv, Seed=ins["Seed"]), P.MP_NORMAL)
    return m.done()


def lake():
    """Open water: dark, a little wind on it, and nothing of its own to shine with at night. The pool has lamps in it, this has not."""
    m = Mat("M_Lake")
    wp, t = m.node(unreal.MaterialExpressionWorldPosition), m.node(unreal.MaterialExpressionTime)
    m.out(m.code("""
float2 p = WP.xy * 0.006; float2 s = 0; float a = 1.0;
for (int i = 0; i < 6; ++i) { float2 d = float2(cos(i * 2.4 + 0.3), sin(i * 2.4 + 0.3)); float k = 1.0 + i * 1.37; s += d * a * cos(dot(p, d) * k + T * (0.5 + 0.3 * i)); a *= 0.74; }
float gust = 0.5 + 0.5 * sin(WP.x * 0.00041 + T * 0.05) * sin(WP.y * 0.00053 - T * 0.04);
return normalize(float3(-s * lerp(0.008, 0.030, gust), 1.0));""", F3, WP=wp, T=t), P.MP_NORMAL)
    m.out(m.code("return lerp(float3(0.018, 0.040, 0.038), float3(0.040, 0.058, 0.040), 0.5 + 0.5 * sin(WP.x * 0.0006) * sin(WP.y * 0.0008));", F3, WP=wp), P.MP_BASE_COLOR)
    m.out(m.num("Roughness", 0.11), P.MP_ROUGHNESS)
    m.out(m.num("Specular", 0.5), P.MP_SPECULAR)
    return m.done()


def signs():
    m = Mat("M_Sign")
    uv = m.node(unreal.MaterialExpressionTextureCoordinate)
    t = m.tex("Colour", "T_Signs", uv)
    wp = m.node(unreal.MaterialExpressionWorldPosition)
    g = m.tex("Grime", "T_Grime_X", m.code("return float2((WP.x + WP.y) / 320.0, WP.z / 900.0);", F2, WP=wp), "masks")
    # The washing on the balconies borrows this slot: a tiny corner of the sheet means "cloth, coloured by seed".
    base = m.code("""
if (UV.x < 0.05 && UV.y < 0.015)
{
    float3 dye[6] = { float3(0.70,0.68,0.64), float3(0.45,0.08,0.07), float3(0.08,0.16,0.38), float3(0.62,0.45,0.10), float3(0.12,0.30,0.18), float3(0.35,0.35,0.38) };
    return dye[(int)min(Seed * 6.0, 5.0)];
}
return Sheet * lerp(1.0, 0.55, G.r * G.g);
""", F3, Sheet=(t, "RGB"), UV=uv, Seed=(m.node(unreal.MaterialExpressionVertexColor), "R"), G=(g, "RGB"))
    m.out(base, P.MP_BASE_COLOR)
    m.out(m.code("return UV.x < 0.05 && UV.y < 0.015 ? 0 : Sheet * Night * Power * step(0.3, Seed) * 0.9;", F3, Sheet=(t, "RGB"), UV=uv, Seed=(m.node(unreal.MaterialExpressionVertexColor), "R"),
                 Night=m.city("Night"), Power=m.city("Power")), P.MP_EMISSIVE_COLOR)
    m.out(m.num("Roughness", 0.55), P.MP_ROUGHNESS)
    m.m.set_editor_property("two_sided", True)
    return m.done()


def road():
    m = Mat("M_Tar")
    wp = m.node(unreal.MaterialExpressionWorldPosition)
    uv = m.node(unreal.MaterialExpressionTextureCoordinate)
    t = m.code("return WP.xy / 300.0;", F2, WP=wp)
    d, n, k = m.tex("Colour", "T_Asphalt_D", t), m.tex("Normal", "T_Asphalt_N", t, "normal"), m.tex("Masks", "T_Asphalt_M", t, "masks")
    t2 = m.code("return float2(WP.x * 0.8 - WP.y * 0.6, WP.x * 0.6 + WP.y * 0.8) / 437.0 + 0.37;", F2, WP=wp)
    d2 = m.tex("Colour2", "T_Asphalt_D", t2)
    b = m.tex("Blot", "T_Grime_X", m.code("return float2(WP.x * 0.87 - WP.y * 0.5, WP.x * 0.5 + WP.y * 0.87) / 5300.0;", F2, WP=wp), "masks")
    b2 = m.tex("Blot2", "T_Grime_X", m.code("return float2(WP.x * 0.6 + WP.y * 0.8, WP.y * 0.6 - WP.x * 0.8) / 1370.0;", F2, WP=wp), "masks")
    ln, lines = m.num("Length", 23200.0), m.num("Lines", 1.0)
    base = m.code("""
float along = UV.x * Len, v = UV.y * 1600.0;
float worn = saturate(1.25 * K.b + 0.9 * B.g - 0.55);
float dash = step(abs(v - 800.0), 7.0) * step(frac(along / 700.0), 0.45);
float edge = step(abs(abs(v - 800.0) - 578.0), 5.0);                 // beyond it people park
float3 c = lerp(D, D2, smoothstep(0.35, 0.65, B2.g)) * lerp(0.47, 0.60, saturate(0.65 * B.g + 0.35 * B2.g)) * float3(0.97, 1.0, 1.04);
float lane = abs(abs(v - 800.0) - 380.0);                          // oil down the middle of each lane, polish where wheels run
c *= 1.0 - Lines * 0.22 * exp(-lane * lane / 3200.0) * (0.5 + 0.5 * B.g);
c *= 1.0 + Lines * 0.12 * exp(-pow((lane - 85.0) / 30.0, 2.0));
float gutter = saturate((abs(v - 800.0) - 735.0) / 60.0);
c = lerp(c, c * float3(0.75, 0.66, 0.54) + float3(0.02, 0.016, 0.01), Lines * gutter);
return lerp(c, float3(0.56, 0.55, 0.50), Lines * saturate(dash + edge) * worn * 0.85) * lerp(1.0, 0.52, Wet);
""", F3, UV=uv, Len=ln, Lines=lines, D=(d, "RGB"), D2=(d2, "RGB"), B2=(b2, "RGB"), K=(k, "RGB"), B=(b, "RGB"), Wet=m.city("Wet"))
    m.out(base, P.MP_BASE_COLOR)
    # Water stands in the gutters and wherever the tar has sunk, and rings where the rain hits it.
    pool = m.code("float v = UV.y * 1600.0; return Wet * smoothstep(0.50, 0.74, 0.62 * B.g + 0.38 * B2.g + 0.30 * Lines * saturate((abs(v - 800.0) - 560.0) / 240.0));", F1, UV=uv, B=(b, "RGB"), B2=(b2, "RGB"), Wet=m.city("Wet"), Lines=lines)
    m.out(m.code("return lerp(lerp(saturate(K.g - 0.10 * B.r), 0.36, 0.8 * Wet), 0.045, Pool);", F1, K=(k, "RGB"), B=(b, "RGB"), Wet=m.city("Wet"), Pool=pool), P.MP_ROUGHNESS)
    m.out(m.code("""
float2 q = WP.xy / 46.0, cell = floor(q), s = 0;
for (int i = 0; i < 4; ++i)
{
    float2 c = cell + float2(i & 1, i >> 1);
    float h = frac(sin(dot(c, float2(127.1, 311.7))) * 43758.5453);
    float2 at = c + 0.25 + 0.5 * float2(frac(h * 57.0), frac(h * 131.0)) - 0.5;
    float life = frac(Now * 1.35 + h), r = length(q - at);
    s += normalize(q - at + 1e-4) * sin((r - life * 0.62) * 34.0) * exp(-pow((r - life * 0.62) * 9.0, 2.0)) * (1.0 - life);
}
return normalize(float3(N.xy * (1.0 - 0.92 * Pool) + s * Rain * (0.10 + 0.30 * Pool), N.z));
""", F3, N=(n, "RGB"), WP=wp, Now=m.node(unreal.MaterialExpressionTime), Rain=m.city("Rain"), Pool=pool), P.MP_NORMAL)
    m.out(m.num("Specular", 0.4), P.MP_SPECULAR)
    return m.done()


def veld():
    """Highveld grass in January: straw and green over red earth, no two hundred metres alike."""
    m = Mat("M_Veld")
    wp = m.node(unreal.MaterialExpressionWorldPosition)
    near = m.code("return WP.xy / 260.0;", F2, WP=wp)
    d, n = m.tex("Colour", "T_Asphalt_D", near), m.tex("Normal", "T_Asphalt_N", near, "normal")
    at = lambda name, size, c, s: (m.tex(name, "T_Grime_X", m.code("return float2(WP.x * %.3f - WP.y * %.3f, WP.x * %.3f + WP.y * %.3f) / %.1f;" % (c, s, s, c, size), F2, WP=wp), "masks"), "RGB")
    a, b, c, e = at("Blot", 47000.0, 0.87, 0.5), at("Blot2", 9100.0, 0.6, 0.8), at("Blot3", 1730.0, 0.97, 0.26), at("Blot4", 310.0, 0.42, 0.91)
    m.out(m.code("""
float big = A.g, mid = B.g, small = C.g, fine = E.g;
float blade = saturate(dot(D, 1.0) * 1.9);
float3 straw = float3(0.36, 0.27, 0.105), green = float3(0.135, 0.165, 0.042), soil = float3(0.215, 0.105, 0.050);
float lush = smoothstep(0.30, 0.70, 0.45 * big + 0.35 * mid + 0.20 * small + Green - 0.5);
float bare = smoothstep(0.62, 0.80, 0.25 * mid + 0.50 * small + 0.25 * fine + Earth);
float3 c3 = lerp(lerp(straw, green, lush), soil, saturate(bare));
return c3 * lerp(0.55, 1.35, blade) * lerp(0.80, 1.20, fine) * lerp(1.0, 0.62, Wet);
""", F3, A=a, B=b, C=c, E=e, D=(d, "RGB"), Green=m.num("Green", 0.5), Earth=m.num("Earth", 0.0), Wet=m.city("Wet")), P.MP_BASE_COLOR)
    m.out(m.code("return lerp(0.95, 0.55, Wet);", F1, Wet=m.city("Wet")), P.MP_ROUGHNESS)
    m.out((n), P.MP_NORMAL, "RGB")
    m.out(m.num("Specular", 0.12), P.MP_SPECULAR)
    return m.done()


def instance(name, parent, tex=None, vecs=None, nums=None):
    path = CITY + "/Materials/" + name
    mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else tools.create_asset(name, CITY + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.clear_all_material_instance_parameters(mi)
    MEL.set_material_instance_parent(mi, parent)
    if tex:
        for param, suffix in (("Colour", "D"), ("Normal", "N"), ("Masks", "M")):
            MEL.set_material_instance_texture_parameter_value(mi, param, unreal.load_asset("%s/Textures/T_%s_%s" % (CITY, tex, suffix)))
    for k, v in (vecs or {}).items():
        MEL.set_material_instance_vector_parameter_value(mi, k, C(v[0], v[1], v[2], 1))
    for k, v in (nums or {}).items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, v)
    MEL.update_material_instance(mi)
    EAL.save_loaded_asset(mi)
    return mi


SIZE = {"Plaster": 3.0, "Brick": 1.92, "Concrete": 3.0, "Asphalt": 3.0, "Paving": 2.4, "Shutter": 1.2}
# Johannesburg's own colours: highveld creams and ochres, red and brown face brick, raw concrete.
WALLS = {
    "Cream": ("Plaster", (0.74, 0.63, 0.44), 0.55), "White": ("Plaster", (0.80, 0.77, 0.70), 0.70), "Ochre": ("Plaster", (0.68, 0.42, 0.17), 0.55),
    "Mint": ("Plaster", (0.46, 0.58, 0.47), 0.65), "Pink": ("Plaster", (0.70, 0.44, 0.34), 0.60), "Blue": ("Plaster", (0.34, 0.44, 0.52), 0.60),
    "Red": ("Brick", (0.62, 0.26, 0.16), 0.35), "Brown": ("Brick", (0.42, 0.25, 0.16), 0.35), "Yellow": ("Brick", (0.72, 0.52, 0.30), 0.40),
    "Raw": ("Concrete", (0.72, 0.68, 0.61), 0.85), "Pale": ("Concrete", (0.92, 0.87, 0.77), 0.70), "Slate": ("Concrete", (0.30, 0.32, 0.34), 0.50),
}


def make_materials():
    s, g = surface("M_Surface", False), surface("M_Ground", True)
    for name, (tex, tint, age) in WALLS.items():
        instance("MI_Wall_" + name, s, tex, {"Tint": tint}, {"Size": SIZE[tex], "Age": age})
    instance("MI_Trim", s, "Concrete", {"Tint": (0.86, 0.81, 0.72)}, {"Size": 3.0, "Age": 0.7})
    instance("MI_TrimDark", s, "Concrete", {"Tint": (0.38, 0.36, 0.33)}, {"Size": 3.0, "Age": 0.5})
    instance("MI_Roof", s, "Asphalt", {"Tint": (0.9, 0.84, 0.74)}, {"Size": 3.0, "Age": 0.6})
    instance("MI_Shutter", s, "Shutter", {"Tint": (0.5, 0.5, 0.5)}, {"Size": 1.2, "Vary": 1.0, "Age": 0.5, "Specular": 0.5})
    instance("MI_Frame", s, "Plaster", {"Tint": (0.13, 0.115, 0.10)}, {"Size": 3.0, "Age": 0.2, "Rough": 0.55, "Bump": 0.2, "Specular": 0.5})
    instance("MI_FrameWhite", s, "Plaster", {"Tint": (0.70, 0.69, 0.66)}, {"Size": 3.0, "Age": 0.6, "Rough": 0.6, "Bump": 0.3, "Specular": 0.5})
    instance("MI_Paving", g, "Paving", {"Tint": (0.50, 0.47, 0.425)}, {"Size": 2.4, "Age": 0.4})
    instance("MI_Kerb", g, "Concrete", {"Tint": (0.92, 0.88, 0.80)}, {"Size": 3.0, "Age": 0.0})
    instance("MI_PlazaBrick", g, "Brick", {"Tint": (0.52, 0.30, 0.21)}, {"Size": 1.92, "Age": 0.4})
    instance("MI_RankRoof", g, "Shutter", {"Tint": (0.42, 0.085, 0.06)}, {"Size": 1.2, "Age": 0.6, "Specular": 0.5})
    instance("MI_ParkGrass", g, "Asphalt", {"Tint": (0.50, 0.72, 0.20)}, {"Size": 2.2, "Open": 1.0, "Bump": 0.6, "Age": 0.2, "Specular": 0.1})
    v = veld()
    instance("MI_Veld", v)
    instance("MI_Dirt", v, nums={"Earth": 0.9})
    window("M_Window", False)
    window("M_ShopWindow", True)
    signs()
    lake()
    r = road()
    instance("MI_Road", r)
    for metres in (72, 78, 92, 116):   # one for every distance between crossings, so the dashes keep their length
        instance("MI_Road%d" % metres, r, nums={"Length": metres * 100.0})
    instance("MI_Junction", r, nums={"Lines": 0.0})
    print("CITY materials done")


# --- meshes ------------------------------------------------------------------
# name: style, width, depth, storeys, seed, street sides (-Y, +X, +Y, -X), lobby, window frames
CORNER, FRONT = (True, True, False, False), (True, False, False, False)
BUILDINGS = {
    "SM_Deco4": ("deco", 2100, 2100, 4, 11, CORNER, False, "FrameWhite"), "SM_Deco6": ("deco", 2100, 2100, 6, 12, CORNER, False, "Frame"),
    "SM_Deco10": ("deco", 2100, 2100, 10, 13, CORNER, False, "Frame"), "SM_Brick5": ("brick", 2100, 2100, 5, 14, CORNER, False, "FrameWhite"),
    "SM_Brick8": ("brick", 2100, 2100, 8, 15, CORNER, False, "Frame"), "SM_Grid8": ("grid", 2100, 2100, 8, 16, CORNER, False, "Frame"),
    "SM_Grid13": ("grid", 2100, 2100, 13, 17, CORNER, False, "Frame"), "SM_Ribbon6": ("ribbon", 2100, 2100, 6, 18, CORNER, False, "Frame"),
    "SM_Ribbon10": ("ribbon", 2100, 2100, 10, 19, CORNER, False, "Frame"), "SM_Glass16": ("glass", 2100, 2100, 16, 20, CORNER, True, "Frame"),
    "SM_Office": ("grid", 3800, 1900, 7, 21, (True, True, False, True), True, "Frame"),
    "SM_Row7": ("deco", 2700, 1900, 7, 31, FRONT, False, "Frame"), "SM_Row9": ("brick", 2700, 1900, 9, 32, FRONT, False, "FrameWhite"),
    "SM_Row5": ("brick", 2700, 1900, 5, 33, FRONT, False, "Frame"), "SM_Row15": ("grid", 2700, 1900, 15, 34, FRONT, False, "Frame"),
    "SM_Row12": ("ribbon", 2700, 1900, 12, 35, FRONT, False, "Frame"), "SM_Row19": ("glass", 2700, 1900, 19, 36, FRONT, True, "Frame"),
    "SM_Row24": ("grid", 2700, 1900, 24, 37, FRONT, False, "Frame"),
    # Low town: shops with a floor or two of rooms over them.
    "SM_Deco1": ("deco", 2100, 2100, 1, 51, CORNER, False, "FrameWhite"), "SM_Deco2": ("deco", 2100, 2100, 2, 52, CORNER, False, "Frame"),
    "SM_Brick1": ("brick", 2100, 2100, 1, 53, CORNER, False, "Frame"), "SM_Brick3": ("brick", 2100, 2100, 3, 54, CORNER, False, "FrameWhite"),
    "SM_Row1": ("deco", 2700, 1900, 1, 55, FRONT, False, "Frame"), "SM_Row2": ("brick", 2700, 1900, 2, 56, FRONT, False, "FrameWhite"),
    "SM_Row3": ("deco", 2700, 1900, 3, 57, FRONT, False, "Frame"), "SM_Row4": ("grid", 2700, 1900, 3, 58, FRONT, False, "Frame"),
    # Sandton and Centurion: glass, white fins and deep floors, with a lobby and not a shop at the street.
    "SM_Curtain14": ("curtain", 3000, 2800, 14, 81, FRONT, True, "Frame"), "SM_Curtain22": ("curtain", 3200, 2800, 22, 82, FRONT, True, "Frame"),
    "SM_Curtain32": ("curtain", 3000, 3000, 32, 83, FRONT, True, "Frame"), "SM_Curtain46": ("curtain", 3400, 3000, 46, 84, FRONT, True, "Frame"),
    "SM_Fin6": ("fin", 3800, 2200, 6, 85, FRONT, True, "Frame"), "SM_Fin12": ("fin", 3200, 2400, 12, 86, FRONT, True, "Frame"),
    "SM_Slab3": ("slab", 4800, 2200, 3, 87, FRONT, True, "Frame"), "SM_Slab5": ("slab", 4200, 2200, 5, 88, FRONT, True, "Frame"), "SM_Slab9": ("slab", 3400, 2400, 9, 89, FRONT, True, "FrameWhite"),
    "SM_Mall2": ("mall", 7600, 5200, 2, 90, (True, True, True, True), False, "Frame"), "SM_Mall1": ("mall", 5200, 3600, 1, 91, (True, True, False, True), False, "Frame"),
    "SM_Flats3": ("brick", 3000, 1300, 3, 92, None, False, "FrameWhite"), "SM_Flats4": ("brick", 2600, 1500, 4, 93, None, False, "Frame"),
    # And what has no shops at all.
    "SM_Home1": ("house", 1500, 1250, 1, 61, None, False, "FrameWhite"), "SM_Home2": ("house", 1850, 1350, 1, 62, None, False, "Frame"),
    "SM_Home3": ("house", 1450, 1300, 2, 63, None, False, "FrameWhite"), "SM_Home4": ("house", 2050, 1200, 1, 64, None, False, "FrameWhite"),
    "SM_Shed1": ("shed", 2700, 1900, 1, 71, None, False, "Frame"), "SM_Shed2": ("shed", 4200, 2400, 1, 72, None, False, "Frame"),
    "SM_Shed3": ("shed", 2000, 2000, 1, 73, None, False, "Frame"),
    "SM_Container1": ("container", 606, 244, 1, 0, None, False, "Frame"), "SM_Container2": ("container", 606, 244, 1, 2, None, False, "Frame"),
    "SM_Container3": ("container", 606, 244, 1, 3, None, False, "Frame"), "SM_Container4": ("container", 606, 244, 1, 1, None, False, "Frame"),
}
LOW = ("house", "shed", "container")
WALL_OF = {"house": "Cream", "shed": "Brown", "container": "Raw", "deco": "Cream", "brick": "Red", "grid": "Pale", "ribbon": "Raw", "glass": "Slate", "curtain": "Slate", "fin": "White", "slab": "White", "mall": "Pale"}


def slot_materials(style, frame):
    M = lambda n: unreal.load_asset(CITY + "/Materials/" + n)
    return [M("MI_Wall_" + WALL_OF[style]), M("MI_TrimDark" if style in ("glass", "curtain", "fin") else "MI_Trim"), M("M_Window"), M("MI_" + frame), M("M_ShopWindow"),
            M("MI_Roof"), M("MI_Shutter"), M("M_Sign")]


def dynamic(shape):
    dm = unreal.DynamicMesh()
    for mat, (v, n, uv, seed, tris) in shape.parts.items():
        b = unreal.GeometryScriptSimpleMeshBuffers()
        b.set_editor_property("vertices", [V(*p) for p in v])
        b.set_editor_property("normals", [V(*p) for p in n])
        b.set_editor_property("uv0", [unreal.Vector2D(*p) for p in uv])
        b.set_editor_property("vertex_colors", [C(s, s, s, 1) for s in seed])
        b.set_editor_property("triangles", [unreal.IntVector(*t) for t in tris])
        unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(dm, b, mat, True)
    return dm


def make_meshes():
    sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    only = [n for n in BUILDINGS if ONLY in ("", "meshes") or n in ONLY]
    with unreal.ScopedSlowTask(len(only), "Building Marshalltown") as task:
        for name in only:
            task.enter_progress_frame(1)
            style, w, d, floors, seed, street, lobby, frame = BUILDINGS[name]
            path = CITY + "/Meshes/" + name
            shapes = [kit.low(style, w, d, seed, l, floors) if style in LOW else kit.building(style, w, d, floors, seed, l, street or (False,) * 4, lobby) for l in range(3)]
            used = sorted(shapes[0].parts)
            for shape in shapes:   # a shed has no shop windows: only the slots it uses
                shape.parts = {i: shape.parts[k] for i, k in enumerate(used) if k in shape.parts}
            lods = [dynamic(shape) for shape in shapes]
            if EAL.does_asset_exist(path):
                EAL.delete_asset(path)
            opt = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
            opt.set_editor_property("enable_recompute_normals", False)
            opt.set_editor_property("enable_recompute_tangents", True)
            made = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(lods[0], path, opt)
            sm = unreal.load_asset(path)
            if not sm:
                raise RuntimeError("no mesh came out for %s: %s" % (name, made))
            sm.set_editor_property("generate_mesh_distance_field", False)   # nothing here uses them, and they are most of the build time
            how = unreal.GeometryScriptCopyMeshToAssetOptions()
            how.set_editor_property("enable_recompute_tangents", True)
            for l in (1, 2):
                to = unreal.GeometryScriptMeshWriteLOD()
                to.set_editor_property("lod_index", l)
                unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(lods[l], sm, how, to, False)
            slots = []
            for i, m in enumerate(slot_materials(style, frame)):
                if i not in used:
                    continue
                s = unreal.StaticMaterial()
                s.set_editor_property("material_interface", m)
                s.set_editor_property("material_slot_name", kit.SLOTS[i])
                slots.append(s)
            sm.set_editor_property("static_materials", slots)
            sub.set_lod_screen_sizes(sm, [1.0, 0.62, 0.26])
            # Solid as a plain block, so canopies, sills and balconies never trip a car or a pedestrian.
            top = kit.GROUND + floors * kit.FLOOR + 100
            x0, x1, y0, y1, top = kit.solid(style, w, d, floors) if style in LOW else (-w / 2, w / 2, -d / 2, d / 2, top)
            box = unreal.DynamicMesh()
            unreal.GeometryScript_Primitives.append_box(box, unreal.GeometryScriptPrimitiveOptions(), unreal.Transform(location=V((x0 + x1) / 2, (y0 + y1) / 2, 0)), x1 - x0, y1 - y0, top)
            how = unreal.GeometryScriptCollisionFromMeshOptions()
            how.set_editor_property("method", unreal.GeometryScriptCollisionGenerationMethod.ALIGNED_BOXES)
            unreal.GeometryScript_Collision.set_static_mesh_collision_from_mesh(box, sm, how)
            EAL.save_loaded_asset(sm)
            print("CITY mesh", name, [sm.get_num_triangles(l) for l in range(sm.get_num_lods())], "sections", sm.get_num_sections(0),
                  "solid", sub.get_simple_collision_count(sm), sm.get_bounding_box().max)


if ONLY in ("", "materials"):
    import_textures()
    make_materials()
if ONLY != "materials":
    make_meshes()
print("CITY assets done")
