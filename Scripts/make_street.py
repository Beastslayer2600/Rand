# Turns street_kit.py's furniture into Unreal assets under /Game/RAND/City/Street, with the
# three materials they share. make_street_art.py paints the sheet first; make_marshalltown.py
# puts everything in its place.
#
#   UnrealEditor-Cmd.exe C:\RAND\RAND.uproject -RenderOffscreen -ExecCmds="py C:/RAND/Scripts/make_street.py"
import os
import sys
import unreal

ROOT = os.path.abspath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).replace(os.sep, "/")
sys.path.insert(0, ROOT + "/Scripts")
for name in ("building_kit", "tree_kit", "make_street_art", "street_kit"):
    sys.modules.pop(name, None)
import street_kit as kit      # needs Pillow and numpy only to paint, which happens outside

T = {"CITY_ONLY": "tools", "__name__": "city"}
exec(compile(open(ROOT + "/Scripts/make_city_assets.py", encoding="utf-8").read(), "make_city_assets.py", "exec"), T)
Mat, CITY, EAL, MEL, P, F1, F2, F3 = (T[k] for k in ("Mat", "CITY", "EAL", "MEL", "P", "F1", "F2", "F3"))
C, V = unreal.LinearColor, unreal.Vector
T["import_textures"]()
tex = unreal.load_asset(CITY + "/Textures/T_Street_D")
tex.set_editor_property("do_scale_mips_for_alpha_coverage", True)
tex.set_editor_property("alpha_coverage_thresholds", unreal.Vector4(0.0, 0.0, 0.0, 0.45))
EAL.save_loaded_asset(tex)


def number(m, index, default=0.0):
    """What the instance brought with it, carried from the corners to the pixels."""
    d = m.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=unreal.UInt32(index) if hasattr(unreal, "UInt32") else index, const_default_value=default)
    i = m.node(unreal.MaterialExpressionVertexInterpolator)
    m.join(d, "", i, "VS")
    return i


def painted():
    """Colour from the corners of the mesh, dust and handling from the world."""
    m = Mat("M_Street")
    m.m.set_editor_property("used_with_instanced_static_meshes", True)
    paint, wp = m.node(unreal.MaterialExpressionVertexColor), m.node(unreal.MaterialExpressionWorldPosition)
    n = m.node(unreal.MaterialExpressionVertexNormalWS)
    g = m.tex("Grime", "T_Grime_X", m.code("return abs(N.z) > 0.6 ? WP.xy / 210.0 : float2((WP.x + WP.y) / 210.0, WP.z / 260.0);", F2, WP=wp, N=n), "masks")
    m.out(m.code("""
float3 c = pow(max(Paint, 0.0), 2.2);
c *= lerp(0.62, 1.12, G.g) * lerp(1.0, 0.80, G.r);
return lerp(c, float3(0.20, 0.155, 0.11), 0.22 * saturate(1.0 - (WP.z - 14.0) / 60.0) * G.b);
""", F3, Paint=paint, G=(g, "RGB"), WP=wp), P.MP_BASE_COLOR)
    m.out(m.code("return lerp(0.92, 0.22, Gloss) + 0.12 * (G.g - 0.5);", F1, Gloss=(paint, "A"), G=(g, "RGB")), P.MP_ROUGHNESS)
    m.out(m.code("return lerp(0.25, 0.5, Gloss);", F1, Gloss=(paint, "A")), P.MP_SPECULAR)
    return m.done()


def pictures(name, cards):
    """The sheet. cards: which part of it comes with the instance; otherwise only street names look at theirs."""
    m = Mat(name)
    m.m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    m.m.set_editor_property("opacity_mask_clip_value", 0.45)
    m.m.set_editor_property("used_with_instanced_static_meshes", True)
    uv = m.node(unreal.MaterialExpressionTextureCoordinate)
    paint = m.node(unreal.MaterialExpressionVertexColor)
    if cards:
        at = m.code("return float2(lerp(A, C, UV.x), lerp(B, D, UV.y));", F2, UV=uv, A=number(m, 0), B=number(m, 1), C=number(m, 2, 1.0), D=number(m, 3, 1.0))
    else:
        step = kit.CELLS["names"][3] / 12.0 / kit.SHEET
        at = m.code("return UV + float2(0.0, Solid < 0.1 ? floor((Second > 0.5 ? Across : Down) + 0.5) * %f : 0.0);" % step, F2, UV=uv, Solid=(paint, "A"), Second=(paint, "G"), Down=number(m, 0), Across=number(m, 1))
    t = m.tex("Colour", "T_Street_D", at)
    m.out(m.code("return S * 0.88;", F3, S=(t, "RGB")), P.MP_BASE_COLOR)
    m.out(t, P.MP_OPACITY_MASK, "A")
    m.out(m.num("Roughness", 0.82), P.MP_ROUGHNESS)
    m.out(m.num("Specular", 0.25), P.MP_SPECULAR)
    if not cards:      # bus shelters and billboards are lit after dark
        m.out(m.code("return S * Night * Power * (Solid > 0.1 ? 0.55 : 0.10);", F3, S=(t, "RGB"), Night=m.city("Night"), Power=m.city("Power"), Solid=(paint, "A")), P.MP_EMISSIVE_COLOR)
    return m.done()


def robots():
    """Red, amber, green, on the same clock as URANDCity::Signal. No power, no lights. In the old town the lamps know by the way they look whose turn it
    is; where the streets run crooked it comes with the instance: 1 for the first pair of streets, 0 for the other (FRANDRoads::Signal)."""
    m = Mat("M_Robot")
    m.m.set_editor_property("used_with_instanced_static_meshes", True)
    paint = m.node(unreal.MaterialExpressionVertexColor)
    lit = m.code("""
float p = frac(Now / %f + Off + (Turn > -0.5 ? 0.5 * Turn : abs(N.x) > abs(N.y) ? 0.5 : 0.0));
int on = p < %f ? 2 : p < %f ? 1 : 0;
int me = (int)(pow(max(Lamp, 0.0), 2.2) * 3.0);
float3 c = me == 0 ? float3(1.0, 0.035, 0.02) : me == 1 ? float3(1.0, 0.38, 0.02) : float3(0.05, 1.0, 0.22);
return c * (me == on ? Power : 0.0);
""" % (unreal.RANDCity.signal_seconds(), unreal.RANDCity.signal_green(), unreal.RANDCity.signal_green() + 0.07), F3, Now=m.node(unreal.MaterialExpressionTime), Off=number(m, 0), Turn=number(m, 1, -1.0), N=m.node(unreal.MaterialExpressionVertexNormalWS),
                 Lamp=(paint, "R"), Power=m.city("Power"))
    m.out(m.code("return C * lerp(9.0, 16.0, Night);", F3, C=lit, Night=m.city("Night")), P.MP_EMISSIVE_COLOR)
    m.out(m.code("return 0.02 + 0.10 * C;", F3, C=lit), P.MP_BASE_COLOR)
    m.out(m.num("Roughness", 0.25), P.MP_ROUGHNESS)
    return m.done()


def town_names():
    """The name boards of Sandton and Centurion: two columns of 32 on a sheet of their own (town_plan.py paints it). Which one comes with the instance."""
    m = Mat("M_TownNames")
    m.m.set_editor_property("used_with_instanced_static_meshes", True)
    uv = m.node(unreal.MaterialExpressionTextureCoordinate)
    at = m.code("float k = floor(Which + 0.5); return float2((UV.x + floor(k / 32.0)) / 2.0, (UV.y + fmod(k, 32.0)) / 32.0);", F2, UV=uv, Which=number(m, 0))
    t = m.tex("Colour", "T_TownNames_D", at)
    m.out(m.code("return S * 0.9;", F3, S=(t, "RGB")), P.MP_BASE_COLOR)
    m.out(m.num("Roughness", 0.55), P.MP_ROUGHNESS)
    m.out(m.code("return S * Night * Power * 0.05;", F3, S=(t, "RGB"), Night=m.city("Night"), Power=m.city("Power")), P.MP_EMISSIVE_COLOR)
    return m.done()


def lamp_glass():
    """What burns in a street lamp."""
    m = Mat("M_TownLamp")
    m.m.set_editor_property("used_with_instanced_static_meshes", True)
    m.out(m.code("return float3(1.0, 0.68, 0.36) * Night * Power * 22.0;", F3, Night=m.city("Night"), Power=m.city("Power")), P.MP_EMISSIVE_COLOR)
    m.out(m.vec("Color", (0.6, 0.58, 0.52)), P.MP_BASE_COLOR)
    return m.done()


SKIN = [painted(), pictures("M_StreetArt", False), robots(), town_names(), lamp_glass()]
CARDS = pictures("M_Cards", True)


def dynamic(shape, used):
    dm = unreal.DynamicMesh()
    for mat, (v, n, uv, c, tris) in shape.parts.items():
        b = unreal.GeometryScriptSimpleMeshBuffers()
        b.set_editor_property("vertices", [V(*p) for p in v])
        b.set_editor_property("normals", [V(*p) for p in n])
        b.set_editor_property("uv0", [unreal.Vector2D(*p) for p in uv])
        b.set_editor_property("vertex_colors", [C(q[0], q[1], q[2], q[3]) for q in c])
        b.set_editor_property("triangles", [unreal.IntVector(*t) for t in tris])
        unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(dm, b, used.index(mat), True)
    return dm


sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
for name, (_, how_, cull) in kit.PARTS.items():
    shape = kit.build(name)
    used = sorted(shape.parts)
    path = CITY + "/Street/SM_" + name
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)
    opt = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opt.set_editor_property("enable_recompute_normals", False)
    opt.set_editor_property("enable_recompute_tangents", True)
    unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(dynamic(shape, used), path, opt)
    sm = unreal.load_asset(path)
    if not sm:
        raise RuntimeError("no mesh came out for " + name)
    sm.set_editor_property("generate_mesh_distance_field", False)
    slots = []
    for k in used:
        s = unreal.StaticMaterial()
        s.set_editor_property("material_interface", CARDS if name == "Card" else SKIN[k])
        s.set_editor_property("material_slot_name", kit.SLOTS[k])
        slots.append(s)
    sm.set_editor_property("static_materials", slots)
    if shape.solid:
        hard = unreal.DynamicMesh()
        for x0, x1, y0, y1, z0, z1 in shape.solid:
            unreal.GeometryScript_Primitives.append_box(hard, unreal.GeometryScriptPrimitiveOptions(), unreal.Transform(location=V((x0 + x1) / 2, (y0 + y1) / 2, z0)), x1 - x0, y1 - y0, z1 - z0)
        how = unreal.GeometryScriptCollisionFromMeshOptions()
        how.set_editor_property("method", unreal.GeometryScriptCollisionGenerationMethod.ALIGNED_BOXES)
        how.set_editor_property("remove_fully_contained_shapes", False)
        unreal.GeometryScript_Collision.set_static_mesh_collision_from_mesh(hard, sm, how)
    EAL.save_loaded_asset(sm)
    print("STREET mesh", name, sm.get_num_triangles(0), "sections", sm.get_num_sections(0), "solid", sub.get_simple_collision_count(sm), "of", len(shape.solid))
print("STREET done")
