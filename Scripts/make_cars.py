# Turns car_kit.py's shapes into /Game/RAND/City/Cars: a mesh per model and the paint, glass and
# trim they share. Needs make_city_assets.py to have run once (for its tools and MPC_City).
#
#   UnrealEditor-Cmd.exe C:\RAND\RAND.uproject -RenderOffscreen -ExecCmds="py C:/RAND/Scripts/make_cars.py"
import os
import sys
import unreal

ROOT = os.path.abspath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).replace(os.sep, "/")
sys.path.insert(0, ROOT + "/Scripts")
sys.modules.pop("car_kit", None)
import car_kit as kit

T = {"CITY_ONLY": "tools", "__name__": "city"}
exec(compile(open(ROOT + "/Scripts/make_city_assets.py", encoding="utf-8").read(), "make_city_assets.py", "exec"), T)
Mat, dynamic, CITY, EAL, P, F1, F3 = (T[k] for k in ("Mat", "dynamic", "CITY", "EAL", "P", "F1", "F3"))
OUT = CITY + "/Cars/"


def paint():
    """The parameter has the coupe's name for it, so one line of C++ paints them all."""
    m = Mat("M_CarPaint")
    # Two stripes from nose to tail, on whatever looks up, if a garage has painted them.
    band = m.code("return Stripe * smoothstep(0.30, 0.45, N.z) * step(7.0, abs(At.y)) * step(abs(At.y), 27.0);", F1, Stripe=m.num("Stripe", 0.0),
                  At=m.node(unreal.MaterialExpressionLocalPosition), N=m.node(unreal.MaterialExpressionVertexNormalWS))
    m.out(m.code("return lerp(Paint, Second, Band);", F3, Paint=(m.vec("Paint Tint", (0.3, 0.3, 0.3)), "RGB"), Second=(m.vec("Stripe Tint", (0.7, 0.7, 0.7)), "RGB"), Band=band), P.MP_BASE_COLOR)
    m.out(m.num("Metal", 0.35), P.MP_METALLIC)
    m.out(m.num("Roughness", 0.24), P.MP_ROUGHNESS)
    m.out(m.num("Specular", 0.6), P.MP_SPECULAR)
    return m.done()


def plain(name, colour, rough, metal=0.0, day=0.0, night=0.0, spec=0.5):
    m = Mat("M_Car" + name)
    c = m.vec("Color", colour)
    m.out(c, P.MP_BASE_COLOR, "RGB")
    m.out(m.num("Roughness", rough), P.MP_ROUGHNESS)
    m.out(m.num("Metal", metal), P.MP_METALLIC)
    m.out(m.num("Specular", spec), P.MP_SPECULAR)
    if night:
        m.out(m.code("return C * lerp(%f, %f, Night);" % (day, night), F3, C=(c, "RGB"), Night=m.city("Night")), P.MP_EMISSIVE_COLOR)
    return m.done()


def strobe():
    """Blue plastic. While Lit is 1: two quick flashes on the left, two on the right."""
    m = Mat("M_CarStrobe")
    m.out(m.vec("Color", (0.010, 0.040, 0.220)), P.MP_BASE_COLOR, "RGB")
    m.out(m.num("Roughness", 0.12), P.MP_ROUGHNESS)
    m.out(m.code("""
float p = frac(Now * 1.9 + (UV.y > 1.555 ? 0.5 : 0.0));
float on = step(p, 0.09) + step(abs(p - 0.20), 0.045);
return float3(0.03, 0.16, 1.0) * (Lit * on * lerp(45.0, 80.0, Night) + 0.02);
""", F3, Now=m.node(unreal.MaterialExpressionTime), UV=m.node(unreal.MaterialExpressionTextureCoordinate), Lit=m.num("Lit", 0.0), Night=m.city("Night")), P.MP_EMISSIVE_COLOR)
    return m.done()


LOOK = [paint(), plain("Glass", (0.012, 0.016, 0.020), 0.05, 0.0, spec=0.9), plain("Dark", (0.018, 0.018, 0.019), 0.62), plain("Chrome", (0.62, 0.62, 0.64), 0.18, 1.0),
        plain("Light", (0.80, 0.78, 0.70), 0.12, 0.0, 0.05, 3.0), plain("Tail", (0.42, 0.012, 0.010), 0.16, 0.0, 0.05, 2.0), plain("Plate", (0.72, 0.68, 0.42), 0.45),
        plain("Accent", (0.78, 0.50, 0.03), 0.4), strobe(), plain("Blue", (0.012, 0.050, 0.260), 0.35),
        plain("Gold", (0.80, 0.48, 0.12), 0.20, 1.0)]
sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
def make(name, path, shapes):
    used = sorted(shapes[0].parts)
    for shape in shapes:
        shape.parts = {i: shape.parts[k] for i, k in enumerate(used) if k in shape.parts}
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)
    opt = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opt.set_editor_property("enable_recompute_normals", False)
    opt.set_editor_property("enable_recompute_tangents", True)
    lods = [dynamic(s) for s in shapes]
    unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(lods[0], path, opt)
    sm = unreal.load_asset(path)
    if not sm:
        raise RuntimeError("no mesh came out for " + name)
    sm.set_editor_property("generate_mesh_distance_field", False)
    sm.set_editor_property("allow_cpu_access", True)      # crashing reads its vertices
    slots = []
    for k in used:
        s = unreal.StaticMaterial()
        s.set_editor_property("material_interface", LOOK[k])
        s.set_editor_property("material_slot_name", kit.SLOTS[k])
        slots.append(s)
    sm.set_editor_property("static_materials", slots)
    how = unreal.GeometryScriptCopyMeshToAssetOptions()
    how.set_editor_property("enable_recompute_normals", False)
    how.set_editor_property("enable_recompute_tangents", True)
    how.set_editor_property("replace_materials", False)
    for l in range(1, len(lods)):
        where = unreal.GeometryScriptMeshWriteLOD()
        where.set_editor_property("lod_index", l)
        unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(lods[l], sm, how, where, False)
    if len(lods) > 1:
        sub.set_lod_screen_sizes(sm, [1.0, 0.22, 0.07])
    EAL.save_loaded_asset(sm)
    print("CARS mesh", name, [sm.get_num_triangles(l) for l in range(sm.get_num_lods())], "sections", sm.get_num_sections(0), sm.get_bounding_box().min, sm.get_bounding_box().max)


for name in kit.MODELS:
    make(name, OUT + "SM_Car_" + name, [kit.build(name, l) for l in range(3)])
for name in ["Coupe"] + list(kit.MODELS):
    for part in kit.EXTRAS:
        shape = kit.extra(name, part)
        if shape:
            make(name + " " + part, "%sSM_Part_%s_%s" % (OUT, name, part), [shape])
print("CARS done")
