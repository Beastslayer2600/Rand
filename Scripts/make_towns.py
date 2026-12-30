# The ground of Sandton, Centurion and the highway as Unreal meshes under /Game/RAND/City/Towns: one for
# every 150 metres, from the plan that town_plan.py writes to Saved/Towns. make_marshalltown.py puts them down.
#
#   UnrealEditor-Cmd.exe C:\RAND\RAND.uproject -RenderOffscreen -ExecCmds="py C:/RAND/Scripts/make_towns.py"
import json
import os
import unreal

ROOT = os.path.abspath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).replace(os.sep, "/")
CITY = "/Game/RAND/City"
EAL = unreal.EditorAssetLibrary
V, C = unreal.Vector, unreal.LinearColor
SKIN = {"tar": "MI_Junction", "kerb": "MI_Kerb", "pave": "MI_Paving", "grass": "MI_ParkGrass", "plaza": "MI_PlazaBrick", "yard": "MI_Garden_Yard", "water": "M_Lake", "paint": "M_Street"}
SKIN = {k: unreal.load_asset(CITY + "/Materials/" + v) for k, v in SKIN.items()}
assert all(SKIN.values()), SKIN
SOFT = ("tar", "paint", "water")         # what stands on the flat ground anyway needs no floor of its own
PAINT = {0: (0.60, 0.59, 0.55), 1: (0.62, 0.36, 0.025)}         # white and yellow, as M_Street reads its colours
sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
made = 0
for town in ("Sandton", "Centurion", "Highway"):
    plan = json.load(open("%s/Saved/Towns/%s.json" % (ROOT, town), encoding="utf-8"))
    keep = set()
    for tile in plan["tiles"]:
        name = "SM_%s_%d_%d" % (town, tile["i"], tile["j"])
        name = name.replace("-", "m")
        keep.add(name)
        path = CITY + "/Towns/" + name
        used = [k for k in SKIN if k in tile["parts"]]
        dm = unreal.DynamicMesh()
        for slot, k in enumerate(used):
            m = tile["parts"][k]
            v, n, c = m["v"], m["n"], m["c"]
            count = len(v) // 3
            b = unreal.GeometryScriptSimpleMeshBuffers()
            b.set_editor_property("vertices", [V(v[3 * q], v[3 * q + 1], v[3 * q + 2]) for q in range(count)])
            b.set_editor_property("normals", [V(n[3 * q], n[3 * q + 1], n[3 * q + 2]) for q in range(count)])
            b.set_editor_property("uv0", [unreal.Vector2D(v[3 * q] / 100.0, v[3 * q + 1] / 100.0) for q in range(count)])
            b.set_editor_property("vertex_colors", [C(*PAINT[c[q]], 0.25) for q in range(count)] if c else [C(0.5, 0.5, 0.5, 1.0)] * count)
            t = m["t"]
            b.set_editor_property("triangles", [unreal.IntVector(t[q], t[q + 1], t[q + 2]) for q in range(0, len(t), 3)])
            unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(dm, b, slot, True)
        if EAL.does_asset_exist(path):
            EAL.delete_asset(path)
        opt = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
        opt.set_editor_property("enable_recompute_normals", False)
        opt.set_editor_property("enable_recompute_tangents", True)
        unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(dm, path, opt)
        sm = unreal.load_asset(path)
        if not sm:
            raise RuntimeError("no mesh came out for " + name)
        sm.set_editor_property("generate_mesh_distance_field", False)
        slots = []
        for k in used:
            s = unreal.StaticMaterial()
            s.set_editor_property("material_interface", SKIN[k])
            s.set_editor_property("material_slot_name", k)
            slots.append(s)
        sm.set_editor_property("static_materials", slots)
        sm.get_editor_property("body_setup").set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        for slot, k in enumerate(used):
            sub.enable_section_collision(sm, k not in SOFT, 0, slot)
        EAL.save_loaded_asset(sm)
        made += 1
    old = [a for a in EAL.list_assets(CITY + "/Towns", False) if "/SM_%s_" % town in a and a.split(".")[-1] not in keep]
    for a in old:
        EAL.delete_asset(a)
    print("TOWNS", town, len(keep), "tiles", "old ones gone", len(old))
print("TOWNS done", made)
