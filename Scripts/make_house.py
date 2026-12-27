# Turns house_kit.py's shapes into Unreal assets under /Game/RAND/City/House: the house, what
# is in it, and its grounds with the shooting range. make_marshalltown.py places them. Needs
# make_city_assets.py to have run once, for the surfaces.
#
#   UnrealEditor-Cmd.exe C:\RAND\RAND.uproject -RenderOffscreen -ExecCmds="py C:/RAND/Scripts/make_house.py"
import os
import sys
import unreal

ROOT = os.path.abspath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).replace(os.sep, "/")
sys.path.insert(0, ROOT + "/Scripts")
for name in ("building_kit", "house_kit", "shop_kit"):
    sys.modules.pop(name, None)
import house_kit as kit
import shop_kit   # adds the shops, and the furniture for a house of his own, to kit.PARTS

# The same tools that made the city, without remaking it.
T = {"CITY_ONLY": "tools", "__name__": "city"}
exec(compile(open(ROOT + "/Scripts/make_city_assets.py", encoding="utf-8").read(), "make_city_assets.py", "exec"), T)
Mat, instance, dynamic, CITY, EAL, P, F1, F3 = (T[k] for k in ("Mat", "instance", "dynamic", "CITY", "EAL", "P", "F1", "F3"))
MEL = unreal.MaterialEditingLibrary
T["import_textures"]()
SURFACE = unreal.load_asset(CITY + "/Materials/M_Surface")


def look(name, tex, tint, size, age=0.0, rough=1.0, bump=1.0, spec=0.35):
    return instance("MI_House_" + name, SURFACE, tex, {"Tint": tint}, {"Size": size, "Age": age, "Rough": rough, "Bump": bump, "Specular": spec})


def lamp():
    """Always lit, and brighter once it is dark outside: a house like this has its own inverter."""
    m = Mat("M_HouseLamp")
    m.out(m.code("return float3(1.0, 0.70, 0.38) * lerp(1.6, 7.0, Night);", F3, Night=m.city("Night")), P.MP_EMISSIVE_COLOR)
    m.out(m.vec("Color", (0.6, 0.58, 0.52)), P.MP_BASE_COLOR)
    return m.done()


def glass():
    """Real glass, for once: you can see through it, more so face on than from the side."""
    m = Mat("M_HouseGlass")
    m.m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    m.m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    n, cam = m.node(unreal.MaterialExpressionVertexNormalWS), m.node(unreal.MaterialExpressionCameraVectorWS)
    f = m.code("return pow(1.0 - saturate(abs(dot(N, V))), 4.0);", F1, N=n, V=cam)
    m.out(m.code("return lerp(float3(0.10, 0.13, 0.15), float3(0.42, 0.55, 0.70), F) * lerp(1.0, 0.05, Night);", F3, F=f, Night=m.city("Night")), P.MP_EMISSIVE_COLOR)
    m.out(m.code("return 0.10 + 0.62 * F;", F1, F=f), P.MP_OPACITY)
    return m.done()


def water():
    m = Mat("M_Pool")
    wp, t = m.node(unreal.MaterialExpressionWorldPosition), m.node(unreal.MaterialExpressionTime)
    waves = """
float2 p = WP.xy * 0.021;
float2 s = 0; float a = 1.0;
for (int i = 0; i < 5; ++i) { float2 d = float2(cos(i * 2.4 + 0.3), sin(i * 2.4 + 0.3)); float k = 1.0 + i * 0.83; s += d * a * cos(dot(p, d) * k + T * (0.7 + 0.35 * i)); a *= 0.72; }
"""
    m.out(m.code(waves + "return normalize(float3(-s * 0.055, 1.0));", F3, WP=wp, T=t), P.MP_NORMAL)
    m.out(m.code(waves + "float c = pow(saturate(1.0 - 0.32 * abs(s.x + s.y)), 6.0); return float3(0.010, 0.105, 0.135) * (1.0 + 0.8 * c);", F3, WP=wp, T=t), P.MP_BASE_COLOR)
    m.out(m.code(waves + "float c = pow(saturate(1.0 - 0.32 * abs(s.x + s.y)), 6.0); return float3(0.01, 0.30, 0.38) * (0.35 + c) * Night * Power;", F3, WP=wp, T=t, Night=m.city("Night"), Power=m.city("Power")), P.MP_EMISSIVE_COLOR)
    m.out(m.num("Roughness", 0.06), P.MP_ROUGHNESS)
    m.out(m.num("Specular", 0.6), P.MP_SPECULAR)
    return m.done()


LOOK = {
    "White": look("White", "Render", (0.86, 0.845, 0.81), 3.0, 0.18),
    "Inside": look("Inside", "Render", (0.84, 0.82, 0.78), 3.0, 0.0, 0.9, 0.5),
    "Timber": look("Timber", "Timber", (0.52, 0.27, 0.125), 2.4, 0.10, 0.85),
    "Floor": look("Floor", "Timber", (0.62, 0.43, 0.28), 2.4, 0.0, 0.62, 0.6, 0.5),
    "Stone": look("Stone", "Brick", (0.34, 0.315, 0.285), 1.15, 0.12, 1.0, 1.3),
    "Frame": look("Frame", "Render", (0.035, 0.034, 0.033), 3.0, 0.0, 0.5, 0.15, 0.5),
    "Concrete": look("Concrete", "Concrete", (0.80, 0.77, 0.71), 3.0, 0.15),
    "Leather": look("Leather", "Render", (0.125, 0.058, 0.030), 0.7, 0.0, 0.62, 0.8, 0.5),
    "Linen": look("Linen", "Render", (0.66, 0.62, 0.54), 0.6, 0.0, 1.0, 0.7, 0.2),
    "Hedge": look("Hedge", "Asphalt", (0.16, 0.30, 0.07), 1.1, 0.0, 1.0, 2.0, 0.1),
    "Earth": look("Earth", "Asphalt", (0.95, 0.62, 0.30), 2.6, 0.0, 1.0, 1.0, 0.1),
    "Brass": look("Brass", "Render", (0.62, 0.43, 0.17), 3.0, 0.0, 0.42, 0.1, 0.8),
    "Rug": look("Rug", "Render", (0.125, 0.020, 0.018), 0.8, 0.0, 1.0, 1.0, 0.1),
    "Bark": look("Bark", "Concrete", (0.17, 0.115, 0.080), 0.9, 0.0, 1.0, 1.6, 0.1),
    "Blossom": look("Blossom", "Asphalt", (0.80, 0.52, 1.0), 0.8, 0.0, 1.0, 2.2, 0.1),
    "Leaf": look("Leaf", "Asphalt", (0.30, 0.48, 0.11), 0.8, 0.0, 1.0, 2.2, 0.1),
    "Red": look("Red", "Render", (0.42, 0.030, 0.022), 3.0, 0.1, 0.6, 0.3, 0.45),
    "Green": look("Green", "Render", (0.030, 0.20, 0.070), 3.0, 0.1, 0.6, 0.3, 0.45),
    "Blue": look("Blue", "Render", (0.020, 0.060, 0.19), 3.0, 0.1, 0.45, 0.2, 0.6),
    "Yellow": look("Yellow", "Render", (0.70, 0.40, 0.025), 3.0, 0.1, 0.6, 0.3, 0.45),
    "Glass": glass(), "Water": water(), "Lamp": lamp(),
}

# Mapped by the world instead of the mesh: garden walls and the house he builds himself are cubes of every size.
GROUND = unreal.load_asset(CITY + "/Materials/M_Ground")
for name, (tex, tint, size, age) in {
        "White": ("Plaster", (0.80, 0.77, 0.70), 3.0, 0.6), "Cream": ("Plaster", (0.74, 0.63, 0.44), 3.0, 0.5), "Ochre": ("Plaster", (0.68, 0.42, 0.17), 3.0, 0.5),
        "Pink": ("Plaster", (0.70, 0.44, 0.34), 3.0, 0.5), "Brown": ("Brick", (0.42, 0.25, 0.16), 1.92, 0.3), "Raw": ("Concrete", (0.72, 0.68, 0.61), 3.0, 0.8),
        "Yard": ("Concrete", (0.46, 0.44, 0.40), 3.6, 0.4)}.items():
    instance("MI_Garden_" + name, GROUND, tex, {"Tint": tint}, {"Size": size, "Age": age})
for name, (tex, tint, size, age, rough, spec) in {
        "White": ("Render", (0.86, 0.845, 0.81), 3.0, 0.15, 1.0, 0.35), "Sand": ("Render", (0.72, 0.60, 0.42), 3.0, 0.15, 1.0, 0.35), "Charcoal": ("Render", (0.085, 0.085, 0.09), 3.0, 0.1, 1.0, 0.4),
        "Terracotta": ("Render", (0.56, 0.25, 0.13), 3.0, 0.15, 1.0, 0.35), "Sage": ("Render", (0.36, 0.42, 0.31), 3.0, 0.15, 1.0, 0.35), "Brick": ("Brick", (0.62, 0.26, 0.16), 1.92, 0.2, 1.0, 0.35),
        "Inside": ("Render", (0.84, 0.82, 0.78), 3.0, 0.0, 0.9, 0.35), "Floor": ("Timber", (0.62, 0.43, 0.28), 2.4, 0.0, 0.62, 0.5), "Deck": ("Timber", (0.52, 0.27, 0.125), 2.4, 0.1, 0.85, 0.4),
        "Dark": ("Render", (0.035, 0.034, 0.033), 3.0, 0.0, 0.5, 0.5), "Slab": ("Concrete", (0.80, 0.77, 0.71), 3.0, 0.15, 1.0, 0.35)}.items():
    instance("MI_Own_" + name, GROUND, tex, {"Tint": tint}, {"Size": size, "Age": age, "Rough": rough, "Specular": spec, "Bump": 0.7})

for name in kit.PARTS:
    shape = kit.build(name)
    used = sorted(shape.parts)
    shape.parts = {i: shape.parts[k] for i, k in enumerate(used)}   # only the slots it has
    path = CITY + "/House/" + name
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)
    opt = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opt.set_editor_property("enable_recompute_normals", False)
    opt.set_editor_property("enable_recompute_tangents", True)
    # He walks through it and cars park in it, so what you see is what you bump into. A tree only stops you at its trunk.
    if name not in kit.TREES and name not in kit.MOVES:
        opt.set_editor_property("collision_mode", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(dynamic(shape), path, opt)
    sm = unreal.load_asset(path)
    if not sm:
        raise RuntimeError("no mesh came out for " + name)
    sm.set_editor_property("generate_mesh_distance_field", False)
    slots = []
    for k in used:
        s = unreal.StaticMaterial()
        s.set_editor_property("material_interface", LOOK[kit.SLOTS[k]])
        s.set_editor_property("material_slot_name", kit.SLOTS[k])
        slots.append(s)
    sm.set_editor_property("static_materials", slots)
    if name in kit.TREES:
        post = unreal.DynamicMesh()
        unreal.GeometryScript_Primitives.append_box(post, unreal.GeometryScriptPrimitiveOptions(), unreal.Transform(), 34, 34, 260)
        how = unreal.GeometryScriptCollisionFromMeshOptions()
        how.set_editor_property("method", unreal.GeometryScriptCollisionGenerationMethod.ALIGNED_BOXES)
        unreal.GeometryScript_Collision.set_static_mesh_collision_from_mesh(post, sm, how)
    elif name != "SM_HouseInside" and shape.solids:
        # Cars crumple against simple shapes only (RANDCrashSim), so give the walls some. People still walk on the real thing.
        walls = unreal.DynamicMesh()
        for u0, u1, v0, v1, z0, z1 in shape.solids:
            at = unreal.Transform(location=unreal.Vector((u0 + u1) / 2, (v0 + v1) / 2, z0))
            unreal.GeometryScript_Primitives.append_box(walls, unreal.GeometryScriptPrimitiveOptions(), at, u1 - u0, v1 - v0, z1 - z0)
        how = unreal.GeometryScriptCollisionFromMeshOptions()
        how.set_editor_property("method", unreal.GeometryScriptCollisionGenerationMethod.ALIGNED_BOXES)
        how.set_editor_property("remove_fully_contained_shapes", False)
        unreal.GeometryScript_Collision.set_static_mesh_collision_from_mesh(walls, sm, how)
        if name not in kit.MOVES:
            sm.get_editor_property("body_setup").set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        print("HOUSE walls", name, len(shape.solids), "asked,", unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).get_simple_collision_count(sm), "made")
    if name in kit.TREES:   # hundreds of them stand about the city
        red = unreal.EditorScriptingMeshReductionOptions()
        red.set_editor_property("auto_compute_lod_screen_size", False)
        steps = []
        for keep, size in ((1.0, 1.0), (0.45, 0.28), (0.16, 0.12)):
            step = unreal.EditorScriptingMeshReductionSettings()
            step.set_editor_property("percent_triangles", keep)
            step.set_editor_property("screen_size", size)
            steps.append(step)
        red.set_editor_property("reduction_settings", steps)
        print("HOUSE lods", name, unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).set_lods(sm, red), [sm.get_num_triangles(l) for l in range(sm.get_num_lods())])
    EAL.save_loaded_asset(sm)
    print("HOUSE mesh", name, sm.get_num_triangles(0), "tris", sm.get_num_sections(0), "sections", sm.get_editor_property("body_setup").get_editor_property("collision_trace_flag"))
print("HOUSE done")
