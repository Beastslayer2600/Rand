# Imports the people fit_people.py made onto the mannequin's skeleton: textures, one material
# per part, meshes with three levels of detail and the mannequin's ragdoll. Run in the full editor:
#
#   UnrealEditor-Cmd.exe C:\RAND\RAND.uproject -RenderOffscreen -RemakingPeople -ExecCmds="py C:/RAND/Scripts/run_or_quit.py C:/RAND/Scripts/make_people.py, QUIT_EDITOR"
#
# The environment variable PEOPLE_STEP=skeleton only writes out the mannequin's skeleton for
# fit_people.py. PEOPLE_ONLY="NAME NAME" redoes just those people.
import glob
import json
import os
import unreal

ROOT = os.path.abspath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).replace(os.sep, "/")
ART, OUT = ROOT + "/SourceArt/People", "/Game/RAND/People"
MANNY = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"
EAL, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
P = unreal.MaterialProperty


def write_rest_pose():
    """The mannequin's skeleton, for fit_people.py. It is Epic's, so it is read from your own copy and not kept in git."""
    mod = unreal.SkeletonModifier()
    mod.set_skeletal_mesh(unreal.load_asset(MANNY))
    rows = []
    for b in mod.get_all_bone_names():
        t = mod.get_bone_transform(b, False)
        p, q = t.translation, t.rotation
        rows.append([str(b), str(mod.get_parent_name(b)), [p.x, p.y, p.z], [q.x, q.y, q.z, q.w], [1, 1, 1]])
    json.dump(rows, open(ROOT + "/SourceArt/manny.json", "w"))


def import_textures():
    jobs = []
    for png in glob.glob(ART + "/T_*.png"):
        name = os.path.splitext(os.path.basename(png))[0]
        made = "%s/Content/RAND/People/Textures/%s.uasset" % (ROOT, name)
        if os.path.exists(made) and os.path.getmtime(made) > os.path.getmtime(png):
            continue
        t = unreal.AssetImportTask()
        for k, v in dict(filename=png, destination_path=OUT + "/Textures", automated=True, replace_existing=True, save=False, async_=False).items():
            t.set_editor_property(k, v)
        jobs.append((name, t))
    tools.import_asset_tasks([t for _, t in jobs])
    for name, _ in jobs:
        tex = unreal.load_asset(OUT + "/Textures/" + name)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_CHARACTER)
        if name.endswith("_N"):
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property("srgb", False)
        EAL.save_loaded_asset(tex)
    print("PEOPLE textures", len(jobs))


def master(name, hair):
    """Skin and cloth, or hair cards cut out by the picture's alpha."""
    path = OUT + "/Materials/" + name
    if EAL.does_asset_exist(path):
        m = unreal.load_asset(path)
        MEL.delete_all_material_expressions(m)
    else:
        m = tools.create_asset(name, OUT + "/Materials", unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("used_with_skeletal_mesh", True)
    node = lambda c, y: MEL.create_material_expression(m, c, -700, y)
    colour = node(unreal.MaterialExpressionTextureSampleParameter2D, 0)
    colour.set_editor_property("parameter_name", "Colour")
    colour.set_editor_property("texture", unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture"))
    MEL.connect_material_property(colour, "RGB", P.MP_BASE_COLOR)
    if hair:
        m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        m.set_editor_property("two_sided", True)
        m.set_editor_property("opacity_mask_clip_value", 0.35)
        MEL.connect_material_property(colour, "A", P.MP_OPACITY_MASK)
    else:
        n = node(unreal.MaterialExpressionTextureSampleParameter2D, 450)
        n.set_editor_property("parameter_name", "Normal")
        n.set_editor_property("texture", unreal.load_asset("/Engine/EngineMaterials/DefaultNormal"))
        n.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        MEL.connect_material_property(n, "RGB", P.MP_NORMAL)
    # Black hair and black cloth are matte: with skin's shine they would only show the sky.
    for prop, name_, value, matte, y in ((P.MP_ROUGHNESS, "Rough", 0.62, 0.95, 700), (P.MP_SPECULAR, "Specular", 0.35, 0.06, 800)):
        shine = node(unreal.MaterialExpressionScalarParameter, y)
        shine.set_editor_property("parameter_name", name_)
        shine.set_editor_property("default_value", value)
        code = MEL.create_material_expression(m, unreal.MaterialExpressionCustom, -300, y)
        code.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
        ins = [unreal.CustomInput() for _ in range(2)]
        ins[0].set_editor_property("input_name", "Pic")
        ins[1].set_editor_property("input_name", "Shine")
        code.set_editor_property("inputs", ins)
        code.set_editor_property("code", "return lerp(%s, Shine, saturate((dot(Pic, float3(0.21, 0.72, 0.07)) - 0.015) / 0.035));" % matte)
        MEL.connect_material_expressions(colour, "RGB", code, "Pic")
        MEL.connect_material_expressions(shine, "", code, "Shine")
        MEL.connect_material_property(code, "", prop)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)
    return m


def import_mesh(name, manny):
    p = unreal.InterchangeGenericAssetsPipeline()
    common = p.get_editor_property("common_skeletal_meshes_and_animations_properties")
    common.set_editor_property("skeleton", manny.get_editor_property("skeleton"))
    p.get_editor_property("common_meshes_properties").set_editor_property("recompute_normals", False)
    mesh = p.get_editor_property("mesh_pipeline")
    mesh.set_editor_property("create_physics_asset", False)
    mesh.set_editor_property("import_static_meshes", False)
    p.get_editor_property("animation_pipeline").set_editor_property("import_animations", False)
    p.get_editor_property("material_pipeline").set_editor_property("import_materials", False)
    p.get_editor_property("material_pipeline").get_editor_property("texture_pipeline").set_editor_property("import_textures", False)
    stack = unreal.InterchangePipelineStackOverride()
    stack.add_pipeline(p)
    t = unreal.AssetImportTask()
    for k, v in dict(filename="%s/%s.glb" % (ART, name), destination_path=OUT + "/Meshes", destination_name="SK_" + name, automated=True, replace_existing=True, save=False, async_=False, options=stack).items():
        t.set_editor_property(k, v)
    tools.import_asset_tasks([t])
    got = [o for o in t.get_objects() if isinstance(o, unreal.SkeletalMesh)]
    if not got:
        raise RuntimeError("no mesh came out for " + name)
    return got[0]


def instance(name, part, look, parent):
    label = "MI_%s_%s%s" % (name, part, "_" + look if look else "")
    path = OUT + "/Materials/" + label
    mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else tools.create_asset(label, OUT + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, parent)
    for param, kind in (("Colour", "D" + look), ("Normal", "N")):
        tex = "%s/Textures/T_%s_%s_%s" % (OUT, name, part, kind)
        if EAL.does_asset_exist(tex):
            MEL.set_material_instance_texture_parameter_value(mi, param, unreal.load_asset(tex))
        elif param == "Colour":
            raise RuntimeError("no picture for " + label)
    MEL.set_material_instance_scalar_parameter_value(mi, "Rough", {"opacity": 0.9}.get(part, 0.75))
    MEL.update_material_instance(mi)
    EAL.save_loaded_asset(mi)
    return mi


def detail():
    """When to swap to a lighter body, by how much of the screen's height it fills: a face to talk to keeps every triangle."""
    path = OUT + "/Meshes/LOD_People"
    s = unreal.load_asset(path) if EAL.does_asset_exist(path) else tools.create_asset("LOD_People", OUT + "/Meshes", unreal.SkeletalMeshLODSettings, unreal.DataAssetFactory())
    groups = []
    for screen, keep in ((1.0, 1.0), (0.2, 0.55), (0.08, 0.25)):
        g = unreal.SkeletalMeshLODGroupSettings()
        g.set_editor_property("screen_size", unreal.PerPlatformFloat(screen))
        r = g.get_editor_property("reduction_settings")
        r.set_editor_property("num_of_triangles_percentage", keep)
        g.set_editor_property("reduction_settings", r)
        groups.append(g)
    s.set_editor_property("lod_groups", groups)
    EAL.save_loaded_asset(s)
    return s


def make_people(names):
    manny = unreal.load_asset(MANNY)
    skin, hair = master("M_Person", False), master("M_PersonHair", True)
    sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
    lods = detail()
    for name in names:
        sk = import_mesh(name, manny)
        slots = []
        looks = sorted({f[:-4].split("_D")[-1] for f in glob.glob(ART + "/T_%s_*_D*.png" % name)})   # "", then "b" and so on
        for s in sk.materials:
            part = str(s.material_slot_name)
            for look in reversed(looks):
                mi = instance(name, part, look, hair if part == "opacity" else skin)
            s.set_editor_property("material_interface", mi)   # the plain look
            slots.append(s)
        sk.set_editor_property("materials", slots)
        sk.set_editor_property("physics_asset", manny.get_editor_property("physics_asset"))
        sk.set_editor_property("lod_settings", lods)
        ok = sub.regenerate_lod(sk, 3, False, False)
        EAL.save_loaded_asset(sk)
        print("PEOPLE", name, "slots", [str(s.material_slot_name) for s in sk.materials], "lods", ok, [sub.get_num_verts(sk, l) for l in range(sub.get_lod_count(sk))],
              sk.get_editor_property("skeleton").get_name(), sk.get_bounds().box_extent, sk.get_bounds().origin)


if os.environ.get("PEOPLE_STEP") == "skeleton":
    write_rest_pose()
else:
    import_textures()
    make_people(os.environ.get("PEOPLE_ONLY", "").split() or [os.path.splitext(os.path.basename(f))[0] for f in sorted(glob.glob(ART + "/*.glb"))])
    print("PEOPLE done")
