# The guns Epic's templates do not have (a submachine gun and a pump shotgun), and the walk
# blueprint Andre uses with a gun out. Shapes are drawn here from side-on outlines, cut like a
# sheet of steel and bevelled. Barrel along +Y, up is +Z, the grip at the origin: the same way
# round as the template's own rifle, so one hand socket fits them all.
#
#   UnrealEditor-Cmd.exe C:\RAND\RAND.uproject -RenderOffscreen -ExecCmds="py C:/RAND/Scripts/make_weapons.py"
#
# The results go in Content/RAND/Weapons, which is not in git: the blueprint is a copy of Epic's.
import math
import unreal

OUT = "/Game/RAND/Weapons"
MATS = "/Game/RAND/Materials"
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
V = unreal.Vector


def paint(name, color, rough, metal):
    """A plain painted or bare metal surface, with enough grain that light does not slide off it like glass."""
    path = OUT + "/" + name
    m = unreal.load_asset(path) if EAL.does_asset_exist(path) else tools.create_asset(name, OUT, unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(m)

    def const(v, y, prop):
        e = MEL.create_material_expression(m, unreal.MaterialExpressionConstant, -400, y)
        e.set_editor_property("r", v)
        MEL.connect_material_property(e, "", prop)
    p = MEL.create_material_expression(m, unreal.MaterialExpressionLocalPosition, -900, 0)
    c = MEL.create_material_expression(m, unreal.MaterialExpressionCustom, -400, 0)
    c.set_editor_property("code", "float g = frac(sin(dot(floor(P * 9.0), float3(12.9898, 78.233, 37.719))) * 43758.5453); return float3(%f, %f, %f) * (0.86 + 0.28 * g);" % color)
    c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    i = unreal.CustomInput()
    i.set_editor_property("input_name", "P")
    c.set_editor_property("inputs", [i])
    MEL.connect_material_expressions(p, "", c, "P")
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_BASE_COLOR)
    const(rough, 200, unreal.MaterialProperty.MP_ROUGHNESS)
    const(metal, 300, unreal.MaterialProperty.MP_METALLIC)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)
    return m


STEEL, BLACK, WOOD = range(3)
BUF = lambda v, n, t: (v, n, t)


class Solid:
    """Flat-shaded polygons per material."""

    def __init__(self):
        self.parts = {}

    def poly(self, mat, pts):
        v, n, t = self.parts.setdefault(mat, ([], [], []))
        a, b, c = pts[0], pts[1], pts[2]
        e, f = [b[k] - a[k] for k in range(3)], [c[k] - a[k] for k in range(3)]
        cr = (e[1] * f[2] - e[2] * f[1], e[2] * f[0] - e[0] * f[2], e[0] * f[1] - e[1] * f[0])
        l = math.sqrt(sum(q * q for q in cr)) or 1.0
        nn, i = tuple(q / l for q in cr), len(v)
        v.extend(pts)
        n.extend([nn] * len(pts))
        for k in range(1, len(pts) - 1):
            t.append((i, i + k + 1, i + k))   # Unreal winds the other way

    def plate(self, mat, outline, wide, bevel=0.35, x=0.0):
        """A convex side-on outline [(y, z)...], as thick as `wide`, with its edges taken off."""
        area = sum(p[0] * q[1] - q[0] * p[1] for p, q in zip(outline, outline[1:] + outline[:1]))
        ring = outline if area > 0 else outline[::-1]
        cy, cz = sum(p[0] for p in ring) / len(ring), sum(p[1] for p in ring) / len(ring)

        def inset(p):
            d = math.hypot(p[0] - cy, p[1] - cz) or 1.0
            k = max(0.0, 1.0 - bevel * 1.4 / d)
            return (cy + (p[0] - cy) * k, cz + (p[1] - cz) * k)
        small, h = [inset(p) for p in ring], wide / 2.0
        self.poly(mat, [(x + h, p[0], p[1]) for p in small])
        self.poly(mat, [(x - h, p[0], p[1]) for p in small[::-1]])
        for i in range(len(ring)):
            j = (i + 1) % len(ring)
            a, b, sa, sb = ring[i], ring[j], small[i], small[j]
            self.poly(mat, [(x + h - bevel, a[0], a[1]), (x + h - bevel, b[0], b[1]), (x + h, sb[0], sb[1]), (x + h, sa[0], sa[1])])
            self.poly(mat, [(x - h, sa[0], sa[1]), (x - h, sb[0], sb[1]), (x - h + bevel, b[0], b[1]), (x - h + bevel, a[0], a[1])])
            self.poly(mat, [(x - h + bevel, a[0], a[1]), (x - h + bevel, b[0], b[1]), (x + h - bevel, b[0], b[1]), (x + h - bevel, a[0], a[1])])

    def tube(self, mat, y0, y1, z, r, sides=14, x=0.0, r1=None, bore=0.0):
        r1 = r if r1 is None else r1
        at = lambda k, y, rr: (x + rr * math.cos(2 * math.pi * k / sides), y, z + rr * math.sin(2 * math.pi * k / sides))
        for k in range(sides):
            self.poly(mat, [at(k + 1, y0, r), at(k, y0, r), at(k, y1, r1), at(k + 1, y1, r1)])
        self.poly(mat, [at(k, y0, r) for k in range(sides)])
        if bore:
            for k in range(sides):
                self.poly(mat, [at(k + 1, y1, r1), at(k, y1, r1), at(k, y1, bore), at(k + 1, y1, bore)])
            self.poly(BLACK, [at(-k, y1 - 0.4, bore) for k in range(sides)])
        else:
            self.poly(mat, [at(-k, y1, r1) for k in range(sides)])

    def dynamic(self):
        dm = unreal.DynamicMesh()
        for mat, (v, n, t) in self.parts.items():
            b = unreal.GeometryScriptSimpleMeshBuffers()
            b.set_editor_property("vertices", [V(*p) for p in v])
            b.set_editor_property("normals", [V(*p) for p in n])
            b.set_editor_property("uv0", [unreal.Vector2D(p[1] * 0.1, p[2] * 0.1) for p in v])
            b.set_editor_property("triangles", [unreal.IntVector(*q) for q in t])
            unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(dm, b, mat, True)
        return dm


def smg():
    """Compact machine pistol: square receiver, magazine ahead of the trigger, folding wire stock, short shrouded barrel."""
    s = Solid()
    s.plate(BLACK, [(-3.2, 3.4), (2.4, 3.4), (1.6, -8.0), (-0.4, -9.6), (-5.6, -9.2)], 2.9, 0.6)              # grip
    s.plate(STEEL, [(-9.0, 4.0), (19.0, 4.0), (19.0, 9.4), (-8.2, 9.4), (-9.0, 8.4)], 3.6, 0.5)              # receiver
    s.plate(BLACK, [(-3.0, 3.0), (13.0, 3.0), (13.0, 4.6), (-3.0, 4.6)], 3.0, 0.3)
    s.plate(STEEL, [(7.8, -15.0), (11.8, -14.2), (12.6, 4.0), (8.2, 4.0)], 2.2, 0.35)                        # magazine
    s.plate(BLACK, [(7.0, 0.4), (13.2, 0.4), (13.2, 4.4), (7.0, 4.4)], 3.2, 0.4)                             # its well
    s.plate(BLACK, [(19.0, 4.6), (27.0, 5.0), (27.0, 8.4), (19.0, 8.9)], 3.3, 0.5)                           # fore-end
    for y in (20.4, 22.6, 24.8):
        s.plate(STEEL, [(y, 5.6), (y + 1.1, 5.6), (y + 1.1, 7.9), (y, 7.9)], 3.5, 0.1)
    s.tube(STEEL, 27.0, 31.5, 6.6, 0.95, bore=0.5)
    s.tube(BLACK, 30.0, 32.0, 6.6, 1.25, bore=0.55)
    s.plate(STEEL, [(2.2, -0.9), (7.4, -0.9), (7.4, -0.4), (2.2, -0.4)], 1.0, 0.1)                           # trigger guard
    s.plate(BLACK, [(3.9, 2.9), (4.7, 2.9), (4.2, 0.4), (3.6, 0.6)], 0.7, 0.1)
    s.plate(BLACK, [(-7.6, 9.4), (-5.6, 9.4), (-5.8, 11.2), (-7.4, 11.2)], 1.4, 0.2)                         # sights
    s.plate(BLACK, [(17.0, 9.4), (18.4, 9.4), (18.0, 11.3), (17.4, 11.3)], 0.6, 0.1)
    s.plate(BLACK, [(5.0, 9.2), (8.2, 9.2), (8.0, 10.6), (5.2, 10.6)], 1.6, 0.3)                             # cocking knob
    for x in (-1.5, 1.5):
        s.plate(STEEL, [(-26.0, 7.4), (-8.6, 7.4), (-8.6, 8.2), (-26.0, 8.2)], 0.7, 0.15, x)                 # stock
    s.plate(BLACK, [(-27.4, -2.0), (-26.0, -2.0), (-25.6, 9.4), (-27.0, 9.4)], 3.8, 0.4)
    return s


def shotgun():
    """Pump gun: walnut stock and fore-end, one long barrel over a tube."""
    s = Solid()
    s.plate(WOOD, [(-5.0, 3.0), (3.6, 3.2), (3.4, 7.6), (-4.0, 7.4), (-7.0, 6.2)], 3.4, 0.8)                  # wrist
    s.plate(WOOD, [(-6.0, 2.6), (-3.4, 6.9), (-8.0, 6.6), (-34.0, 4.8), (-34.6, -6.6), (-30.0, -6.2)], 3.6, 0.9)
    s.plate(BLACK, [(-35.6, -6.8), (-34.2, -6.6), (-33.8, 4.8), (-35.2, 4.8)], 3.8, 0.4)                     # butt pad
    s.plate(BLACK, [(-3.4, 3.8), (1.6, 3.8), (-0.6, -4.6), (-3.8, -6.6), (-6.6, -5.0)], 3.0, 0.8)              # hand grip
    s.plate(STEEL, [(2.0, 2.6), (22.0, 2.6), (23.0, 4.0), (23.0, 9.0), (4.6, 9.2), (2.0, 7.6)], 3.9, 0.6)      # receiver
    s.plate(BLACK, [(10.0, 5.6), (17.0, 5.6), (17.0, 7.9), (10.0, 7.9)], 4.0, 0.1)                           # ejection port
    s.tube(STEEL, 22.6, 60.0, 7.4, 1.15, 16, bore=0.9)
    s.tube(STEEL, 22.6, 52.0, 4.6, 1.2, 16)
    s.tube(BLACK, 52.0, 53.2, 4.6, 1.35, 16)
    s.plate(WOOD, [(28.0, 2.6), (43.0, 2.6), (44.0, 3.6), (44.0, 6.2), (27.0, 6.2), (27.0, 3.6)], 4.4, 1.0)     # pump
    for k in range(6):
        y = 29.4 + k * 2.3
        s.plate(BLACK, [(y, 2.9), (y + 0.7, 2.9), (y + 0.7, 5.6), (y, 5.6)], 4.5, 0.05)
    s.plate(STEEL, [(0.6, -1.2), (9.8, -1.2), (9.8, -0.6), (0.6, -0.6)], 1.1, 0.1)                           # trigger guard
    s.plate(STEEL, [(9.2, -1.2), (9.8, -1.2), (10.6, 2.7), (10.0, 2.7)], 1.1, 0.1)
    s.plate(BLACK, [(5.6, 2.7), (6.5, 2.7), (5.9, 0.0), (5.2, 0.2)], 0.7, 0.1)
    s.plate(STEEL, [(58.6, 8.4), (59.4, 8.4), (59.2, 9.3), (58.8, 9.3)], 0.5, 0.1)                           # bead
    return s


def asset(name, solid, mats):
    path = OUT + "/" + name
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)
    opt = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opt.set_editor_property("enable_recompute_normals", False)
    opt.set_editor_property("enable_recompute_tangents", True)
    unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(solid.dynamic(), path, opt)
    sm = unreal.load_asset(path)
    if not sm:
        raise RuntimeError("no mesh came out for " + name)
    sm.set_editor_property("generate_mesh_distance_field", False)
    slots = []
    for i, m in enumerate(mats):
        slot = unreal.StaticMaterial()
        slot.set_editor_property("material_interface", m)
        slot.set_editor_property("material_slot_name", ("Steel", "Black", "Wood")[i])
        slots.append(slot)
    sm.set_editor_property("static_materials", slots)
    EAL.save_loaded_asset(sm)
    b = sm.get_bounding_box()
    print("GUNS mesh", name, sm.get_num_triangles(0), "tris", b.min, b.max)


mats = [paint("M_GunSteel", (0.055, 0.057, 0.062), 0.38, 0.85), paint("M_GunBlack", (0.016, 0.016, 0.017), 0.62, 0.0), paint("M_GunWood", (0.115, 0.045, 0.018), 0.45, 0.0)]


def textured(name, base, normal, tint):
    """The template rifle comes in white plastic; this is the same picture in gunmetal."""
    path = OUT + "/" + name
    m = unreal.load_asset(path) if EAL.does_asset_exist(path) else tools.create_asset(name, OUT, unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(m)
    b = MEL.create_material_expression(m, unreal.MaterialExpressionTextureSample, -900, 0)
    b.set_editor_property("texture", unreal.load_asset(base))
    n = MEL.create_material_expression(m, unreal.MaterialExpressionTextureSample, -900, 400)
    n.set_editor_property("texture", unreal.load_asset(normal))
    n.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    for code, out, prop, y in (("return pow(saturate(T), 1.6) * float3(%f, %f, %f);" % tint, unreal.CustomMaterialOutputType.CMOT_FLOAT3, unreal.MaterialProperty.MP_BASE_COLOR, 0),
                               ("return lerp(0.62, 0.38, saturate(T.g));", unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.MaterialProperty.MP_ROUGHNESS, 200)):
        c = MEL.create_material_expression(m, unreal.MaterialExpressionCustom, -400, y)
        c.set_editor_property("code", code)
        c.set_editor_property("output_type", out)
        i = unreal.CustomInput()
        i.set_editor_property("input_name", "T")
        c.set_editor_property("inputs", [i])
        MEL.connect_material_expressions(b, "RGB", c, "T")
        MEL.connect_material_property(c, "", prop)
    metal = MEL.create_material_expression(m, unreal.MaterialExpressionConstant, -400, 300)
    metal.set_editor_property("r", 0.45)
    MEL.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
    MEL.connect_material_property(n, "RGB", unreal.MaterialProperty.MP_NORMAL)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)
    return m


def repaint(name, source, mat):
    """The template's own model in our paint, as a copy: its file stays as it came."""
    path = OUT + "/" + name
    if not EAL.does_asset_exist(path):
        EAL.duplicate_asset(source, path)
    sm = unreal.load_asset(path)
    for i in range(len(sm.get_editor_property("static_materials"))):
        sm.set_material(i, mat)
    print("GUNS mesh", name, EAL.save_loaded_asset(sm))


W = "/Game/Weapons/"
repaint("SM_Rifle", W + "Rifle/Meshes/SM_Rifle", textured("M_GunRifle", W + "Rifle/Textures/T_Rifle_BC", W + "Rifle/Textures/T_Rifle_N", (0.085, 0.088, 0.095)))
repaint("SM_Pistol", W + "Pistol/Meshes/SM_Pistol", textured("M_GunPistol", W + "Pistol/Textures/T_Pistol_D", W + "Pistol/Textures/T_Pistol_N", (0.10, 0.10, 0.105)))
asset("SM_SMG", smg(), mats)
asset("SM_Shotgun", shotgun(), mats)

# The template's walk graph, with URANDGunAnim underneath to hold the gun.
made = OUT + "/ABP_Gunman"
if not EAL.does_asset_exist(made):
    EAL.duplicate_asset("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed", made)
bp = unreal.load_asset(made)
unreal.BlueprintEditorLibrary.reparent_blueprint(bp, unreal.RANDGunAnim)
unreal.BlueprintEditorLibrary.compile_blueprint(bp)
print("GUNS blueprint", EAL.save_loaded_asset(bp, False), unreal.get_default_object(bp.generated_class()))
