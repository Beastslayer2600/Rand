# The suits the tailors sell: Andre's own body with other cloth. Run it twice:
#   py Scripts/make_outfits.py                      paints the pictures (needs Pillow and numpy)
#   in the editor, by run_or_quit.py                 imports them and makes a material of each
# Needs fit_people.py and make_people.py to have been run. RANDCharacter.cpp lists the same letters.
#   letter: (suit, shirt, tie) as sRGB; how bright the cloth is comes from the picture
SUITS = {"c": ((38, 52, 92), (232, 234, 238), (120, 22, 34)), "d": ((186, 164, 126), (236, 232, 222), (96, 58, 32)),
         "e": ((24, 24, 27), (30, 30, 34), (170, 128, 44)), "f": ((104, 26, 34), (26, 24, 26), (22, 20, 22))}
PART = "Business_Male_03_body"

try:
    import unreal
except ImportError:
    unreal = None

if not unreal:
    import os
    import numpy as np
    from PIL import Image, ImageFilter
    here = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "SourceArt", "People", "T_" + PART + "_D")
    px = np.asarray(Image.open(here + ".png").convert("RGB")).astype(float) / 255
    h, w = px.shape[:2]
    y, x = np.mgrid[0:h, 0:w] * (900.0 / h)
    grey = px.mean(2)
    colourful = px.max(2) - px.min(2)
    hand = (y > 740) & ((x < 228) | (x > 672)) & (px[..., 0] > px[..., 2] + 0.12)
    tie = (y > 755) & (x > 318) & (x < 548)
    shoe = (y > 768) & ~tie & (x > 195) & (x < 705)
    shirt = (grey > 0.30) & (colourful < 0.10) & (y < 740)
    suit = ~(hand | tie | shoe | shirt) & (y < 775)

    def soft(mask):
        return np.asarray(Image.fromarray((mask * 255).astype("uint8")).filter(ImageFilter.GaussianBlur(1.0))).astype(float)[..., None] / 255

    for letter, colours in SUITS.items():
        out = px.copy()
        for mask, colour in zip((suit, shirt, tie), colours):
            usual = np.median(grey[mask & (grey > 0.04)])
            cloth = np.clip((grey / usual) ** 0.8, 0, 1.45)[..., None] * np.array(colour) / 255.0
            m = soft(mask)
            out = out * (1 - m) + np.clip(cloth, 0, 1) * m
        Image.fromarray((np.clip(out, 0, 1) * 255).astype("uint8")).save(here + letter + ".png")
        print("painted", letter)
else:
    ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()).replace("\\", "/").rstrip("/")
    OUT, EAL, MEL = "/Game/RAND/People", unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    for letter in SUITS:
        name = "T_%s_D%s" % (PART, letter)
        t = unreal.AssetImportTask()
        for k, v in dict(filename="%s/SourceArt/People/%s.png" % (ROOT, name), destination_path=OUT + "/Textures", automated=True, replace_existing=True, save=False, async_=False).items():
            t.set_editor_property(k, v)
        tools.import_asset_tasks([t])
        tex = unreal.load_asset(OUT + "/Textures/" + name)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_CHARACTER)
        EAL.save_loaded_asset(tex)
        label = "MI_%s_%s" % (PART, letter)
        path = OUT + "/Materials/" + label
        mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else tools.create_asset(label, OUT + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, unreal.load_asset(OUT + "/Materials/M_Person"))
        MEL.set_material_instance_texture_parameter_value(mi, "Colour", tex)
        MEL.set_material_instance_texture_parameter_value(mi, "Normal", unreal.load_asset(OUT + "/Textures/T_" + PART + "_N"))
        MEL.set_material_instance_scalar_parameter_value(mi, "Rough", 0.75)
        MEL.update_material_instance(mi)
        EAL.save_loaded_asset(mi)
        print("OUTFIT", label)
    print("OUTFITS done")
