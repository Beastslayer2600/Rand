# Turns tree_kit.py's trees, shrubs and grass into Unreal assets under /Game/RAND/City/Trees:
# one mesh each with three levels of detail, and the materials that let light through the leaves
# and wind move them. make_foliage.py paints the pictures first; make_marshalltown.py plants them.
#
#   UnrealEditor-Cmd.exe C:\RAND\RAND.uproject -RenderOffscreen -ExecCmds="py C:/RAND/Scripts/make_trees.py"
import os
import sys
import unreal

ROOT = os.path.abspath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).replace(os.sep, "/")
sys.path.insert(0, ROOT + "/Scripts")
for name in ("building_kit", "tree_kit"):
    sys.modules.pop(name, None)
import tree_kit as kit

T = {"CITY_ONLY": "tools", "__name__": "city"}
exec(compile(open(ROOT + "/Scripts/make_city_assets.py", encoding="utf-8").read(), "make_city_assets.py", "exec"), T)
Mat, instance, CITY, EAL, P, F1, F3 = (T[k] for k in ("Mat", "instance", "CITY", "EAL", "P", "F1", "F3"))
C, V = unreal.LinearColor, unreal.Vector
T["import_textures"]()
for name in ("T_Foliage_D", "T_TreeFar_D"):
    tex = unreal.load_asset(CITY + "/Textures/" + name)
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
    # The holes must not grow as the picture shrinks, or a tree goes bald as you walk away from it.
    tex.set_editor_property("do_scale_mips_for_alpha_coverage", True)
    tex.set_editor_property("alpha_coverage_thresholds", unreal.Vector4(0.0, 0.0, 0.0, 0.42))
    EAL.save_loaded_asset(tex)


def leaves(name, sheet, sway):
    """Cut out of the sheet, seen from both sides, a little light coming through from behind."""
    m = Mat(name)
    m.m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    m.m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    m.m.set_editor_property("two_sided", True)
    m.m.set_editor_property("opacity_mask_clip_value", 0.42)
    m.m.set_editor_property("used_with_instanced_static_meshes", True)
    uv = m.node(unreal.MaterialExpressionTextureCoordinate)
    t = m.tex("Colour", sheet, uv)
    paint = m.node(unreal.MaterialExpressionVertexColor)
    where = m.node(unreal.MaterialExpressionObjectPositionWS)
    # Two trees of a kind are never quite the same green.
    base = m.code("""
float a = frac(sin(dot(floor(O.xy / 50.0), float2(12.9898, 78.233))) * 43758.5453), b = frac(a * 57.31);
float3 c = Sheet * Tint * lerp(0.82, 1.12, a) * lerp(float3(1.07, 1.0, 0.90), float3(0.94, 1.0, 1.06), b);
return c * lerp(0.42, 1.06, Deep);
""", F3, Sheet=(t, "RGB"), Tint=(m.vec("Tint", (1, 1, 1)), "RGB"), O=where, Deep=(paint, "B"))
    m.out(base, P.MP_BASE_COLOR)
    m.out(m.code("return Base * Through;", F3, Base=base, Through=(m.vec("Through", (0.55, 0.60, 0.28)), "RGB")), P.MP_SUBSURFACE_COLOR)
    m.out(t, P.MP_OPACITY_MASK, "A")
    m.out(m.num("Roughness", 0.78), P.MP_ROUGHNESS)
    m.out(m.num("Specular", 0.18), P.MP_SPECULAR)
    if sway:
        wind = m.code("""
float s = T * 1.15 + O.x * 0.0013 + O.y * 0.0017;
float gust = 0.55 + 0.45 * sin(s * 0.37 + 1.3) * sin(s * 0.23);
float2 lean = float2(0.8, 0.45) * (0.65 + 0.5 * sin(s)) + float2(0.35, -0.6) * 0.45 * sin(s * 1.7 + 0.8);
float2 flutter = float2(sin(T * 4.3 + Ph * 37.0 + WP.x * 0.021), cos(T * 3.7 + Ph * 53.0 + WP.y * 0.019));
return float3((lean * 9.0 + flutter * 2.6) * R * R * gust * Wind, flutter.x * 1.6 * R * gust * Wind);
""", F3, T=m.node(unreal.MaterialExpressionTime), O=where, WP=m.node(unreal.MaterialExpressionWorldPosition), R=(paint, "R"), Ph=(paint, "G"), Wind=m.num("Wind", 1.0))
        m.out(wind, P.MP_WORLD_POSITION_OFFSET)
    return m.done()


def bark():
    m = Mat("M_Bark")
    m.m.set_editor_property("used_with_instanced_static_meshes", True)
    uv = m.code("return UV * float2(1.0, 0.55);", T["F2"], UV=m.node(unreal.MaterialExpressionTextureCoordinate))
    d, n, k = m.tex("Colour", "T_Concrete_D", uv), m.tex("Normal", "T_Timber_N", uv, "normal"), m.tex("Masks", "T_Timber_M", uv, "masks")
    wp = m.node(unreal.MaterialExpressionWorldPosition)
    b = m.tex("Blot", "T_Grime_X", m.code("return float2((WP.x + WP.y) / 260.0, WP.z / 330.0);", T["F2"], WP=wp), "masks")
    m.out(m.code("return D * Tint * lerp(0.62, 1.25, B.g) * lerp(0.7, 1.0, K.r) * lerp(0.75, 1.0, saturate((WP.z - 10.0) / 90.0));", F3, D=(d, "RGB"), Tint=(m.vec("Tint", (0.235, 0.185, 0.145)), "RGB"), B=(b, "RGB"), K=(k, "RGB"), WP=wp), P.MP_BASE_COLOR)
    m.out(m.code("return normalize(float3(N.xy * 2.2, N.z));", F3, N=(n, "RGB")), P.MP_NORMAL)
    m.out(m.num("Roughness", 0.92), P.MP_ROUGHNESS)
    m.out(m.num("Specular", 0.15), P.MP_SPECULAR)
    return m.done()


LEAVES, FAR = leaves("M_Leaves", "T_Foliage_D", True), leaves("M_TreeFar", "T_TreeFar_D", False)
SKIN = [LEAVES, bark(), FAR]


def carpet():
    """Fallen blossom: a sheet a finger's breadth over the ground."""
    m = Mat("M_Petals")
    m.m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    m.m.set_editor_property("opacity_mask_clip_value", 0.35)
    m.m.set_editor_property("used_with_instanced_static_meshes", True)
    t = m.tex("Colour", "T_Foliage_D", m.code("return (UV * 0.98 + 0.01 + float2(3.0, 3.0)) / 4.0;", T["F2"], UV=m.node(unreal.MaterialExpressionTextureCoordinate)))
    m.out(m.code("return S * 0.86;", F3, S=(t, "RGB")), P.MP_BASE_COLOR)
    m.out(t, P.MP_OPACITY_MASK, "A")
    m.out(m.num("Roughness", 0.9), P.MP_ROUGHNESS)
    m.out(m.num("Specular", 0.1), P.MP_SPECULAR)
    return m.done()


carpet()


def dynamic(shape, used):
    dm = unreal.DynamicMesh()
    for mat, (v, n, uv, c, tris) in shape.parts.items():
        b = unreal.GeometryScriptSimpleMeshBuffers()
        b.set_editor_property("vertices", [V(*p) for p in v])
        b.set_editor_property("normals", [V(*p) for p in n])
        b.set_editor_property("uv0", [unreal.Vector2D(*p) for p in uv])
        b.set_editor_property("vertex_colors", [C(q[0], q[1], q[2], 1) for q in c])
        b.set_editor_property("triangles", [unreal.IntVector(*t) for t in tris])
        unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(dm, b, used.index(mat), True)
    return dm


sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
for name in kit.KINDS:
    tall = name in kit.TALL
    shapes = [kit.build(name, l) for l in range(3 if tall else 2)]
    used = sorted({m for s in shapes for m in s.parts})
    lods = [dynamic(s, used) for s in shapes]
    path = CITY + "/Trees/SM_" + name
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)
    opt = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opt.set_editor_property("enable_recompute_normals", False)
    opt.set_editor_property("enable_recompute_tangents", True)
    unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(lods[0], path, opt)
    sm = unreal.load_asset(path)
    if not sm:
        raise RuntimeError("no mesh came out for " + name)
    sm.set_editor_property("generate_mesh_distance_field", False)
    how = unreal.GeometryScriptCopyMeshToAssetOptions()
    how.set_editor_property("enable_recompute_tangents", True)
    for l in range(1, len(lods)):
        to = unreal.GeometryScriptMeshWriteLOD()
        to.set_editor_property("lod_index", l)
        unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(lods[l], sm, how, to, False)
    slots = []
    for k in used:
        s = unreal.StaticMaterial()
        s.set_editor_property("material_interface", SKIN[k])
        s.set_editor_property("material_slot_name", kit.SLOTS[k])
        slots.append(s)
    sm.set_editor_property("static_materials", slots)
    sub.set_lod_screen_sizes(sm, [1.0, 0.34, 0.13][: len(lods)] if tall else [1.0, 0.12])
    if tall:      # you walk into the trunk, not the crown
        lo, hi = kit.bounds(shapes[0])
        post = unreal.DynamicMesh()
        r = {"Palm1": 60, "Fig1": 60}.get(name, 36)
        unreal.GeometryScript_Primitives.append_box(post, unreal.GeometryScriptPrimitiveOptions(), unreal.Transform(), r, r, min(280, hi[2] * 0.4))
        how = unreal.GeometryScriptCollisionFromMeshOptions()
        how.set_editor_property("method", unreal.GeometryScriptCollisionGenerationMethod.ALIGNED_BOXES)
        unreal.GeometryScript_Collision.set_static_mesh_collision_from_mesh(post, sm, how)
    EAL.save_loaded_asset(sm)
    print("TREES mesh", name, [sm.get_num_triangles(l) for l in range(sm.get_num_lods())], "sections", [sm.get_num_sections(l) for l in range(sm.get_num_lods())], "solid", sub.get_simple_collision_count(sm))
print("TREES done")
