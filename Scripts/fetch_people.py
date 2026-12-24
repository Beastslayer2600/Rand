# Downloads the 14 Microsoft Rocketbox characters the game uses (MIT licence, 867 MB) to
# SourceArt/Rocketbox, from github.com/microsoft/Microsoft-Rocketbox. Finished files are skipped.
#
#   py C:\RAND\Scripts\fetch_people.py
import concurrent.futures
import os
import sys
import urllib.request

BASE = "https://raw.githubusercontent.com/microsoft/Microsoft-Rocketbox/0943055db6ec570bcef9f2c8b41c9e5467c808f9/Assets/Avatars/"
OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "SourceArt", "Rocketbox")
FILES = """
Adults/Female_Adult_09/Export/Female_Adult_09.fbx
Adults/Female_Adult_09/Textures/f009_body_color.tga
Adults/Female_Adult_09/Textures/f009_body_normal.tga
Adults/Female_Adult_09/Textures/f009_head_color.tga
Adults/Female_Adult_09/Textures/f009_head_normal.tga
Adults/Female_Adult_09/Textures/f009_opacity_color.tga
Adults/Female_Adult_11/Export/Female_Adult_11.fbx
Adults/Female_Adult_11/Textures/f011_body_color.tga
Adults/Female_Adult_11/Textures/f011_body_normal.tga
Adults/Female_Adult_11/Textures/f011_head_color.tga
Adults/Female_Adult_11/Textures/f011_head_normal.tga
Adults/Female_Adult_11/Textures/f011_opacity_color.tga
Adults/Female_Party_02/Export/Female_Party_02.fbx
Adults/Female_Party_02/Textures/f022_body_color.tga
Adults/Female_Party_02/Textures/f022_body_normal.tga
Adults/Female_Party_02/Textures/f022_head_color.tga
Adults/Female_Party_02/Textures/f022_head_normal.tga
Adults/Female_Party_02/Textures/f022_opacity_color.tga
Adults/Male_Adult_04/Export/Male_Adult_04.fbx
Adults/Male_Adult_04/Textures/m006_body_color.tga
Adults/Male_Adult_04/Textures/m006_body_normal.tga
Adults/Male_Adult_04/Textures/m006_head_color.tga
Adults/Male_Adult_04/Textures/m006_head_normal.tga
Adults/Male_Adult_04/Textures/m006_opacity_color.tga
Adults/Male_Adult_12/Export/Male_Adult_12.fbx
Adults/Male_Adult_12/Textures/m007_body_color.tga
Adults/Male_Adult_12/Textures/m007_body_normal.tga
Adults/Male_Adult_12/Textures/m007_head_color.tga
Adults/Male_Adult_12/Textures/m007_head_normal.tga
Adults/Male_Adult_17/Export/Male_Adult_17.fbx
Adults/Male_Adult_17/Textures/m022_body_color.tga
Adults/Male_Adult_17/Textures/m022_body_normal.tga
Adults/Male_Adult_17/Textures/m022_head_color.tga
Adults/Male_Adult_17/Textures/m022_head_normal.tga
Adults/Male_Adult_18/Export/Male_Adult_18.fbx
Adults/Male_Adult_18/Textures/m023_body_color.tga
Adults/Male_Adult_18/Textures/m023_body_normal.tga
Adults/Male_Adult_18/Textures/m023_head_color.tga
Adults/Male_Adult_18/Textures/m023_head_normal.tga
Professions/Business_Female_01/Export/Business_Female_01.fbx
Professions/Business_Female_01/Textures/f014_body_color.tga
Professions/Business_Female_01/Textures/f014_body_normal.tga
Professions/Business_Female_01/Textures/f014_head_color.tga
Professions/Business_Female_01/Textures/f014_head_normal.tga
Professions/Business_Female_01/Textures/f014_opacity_color.tga
Professions/Business_Male_03/Export/Business_Male_03.fbx
Professions/Business_Male_03/Textures/m020_body_color.tga
Professions/Business_Male_03/Textures/m020_body_normal.tga
Professions/Business_Male_03/Textures/m020_head_color.tga
Professions/Business_Male_03/Textures/m020_head_normal.tga
Professions/Business_Male_03/Textures/m020_opacity_color.tga
Professions/Business_Male_05/Export/Business_Male_05.fbx
Professions/Business_Male_05/Textures/m016_body_color.tga
Professions/Business_Male_05/Textures/m016_body_normal.tga
Professions/Business_Male_05/Textures/m016_head_color.tga
Professions/Business_Male_05/Textures/m016_head_normal.tga
Professions/Construction_Male_03/Export/Construction_Male_03.fbx
Professions/Construction_Male_03/Textures/m102_body_color.tga
Professions/Construction_Male_03/Textures/m102_body_normal.tga
Professions/Construction_Male_03/Textures/m102_head_color.tga
Professions/Construction_Male_03/Textures/m102_head_normal.tga
Professions/Construction_Male_03/Textures/m102_helmet_color.tga
Professions/Construction_Male_03/Textures/m102_helmet_normal.tga
Professions/Construction_Male_03/Textures/m102_tools_color.tga
Professions/Construction_Male_03/Textures/m102_tools_normal.tga
Professions/Construction_Male_08/Export/Construction_Male_08.fbx
Professions/Construction_Male_08/Textures/m108_body_color.tga
Professions/Construction_Male_08/Textures/m108_body_normal.tga
Professions/Construction_Male_08/Textures/m108_head_color.tga
Professions/Construction_Male_08/Textures/m108_head_normal.tga
Professions/Construction_Male_08/Textures/m108_helmet_color.tga
Professions/Construction_Male_08/Textures/m108_helmet_normal.tga
Professions/Pilot_Female_02/Export/Pilot_Female_02.fbx
Professions/Pilot_Female_02/Textures/f169_body_color.tga
Professions/Pilot_Female_02/Textures/f169_body_normal.tga
Professions/Pilot_Female_02/Textures/f169_hat_color.tga
Professions/Pilot_Female_02/Textures/f169_hat_normal.tga
Professions/Pilot_Female_02/Textures/f169_head_color.tga
Professions/Pilot_Female_02/Textures/f169_head_normal.tga
Professions/Police_Male_01/Export/Police_Male_01.fbx
Professions/Police_Male_01/Textures/m220_body_color.tga
Professions/Police_Male_01/Textures/m220_body_normal.tga
Professions/Police_Male_01/Textures/m220_equipment_color.tga
Professions/Police_Male_01/Textures/m220_equipment_normal.tga
Professions/Police_Male_01/Textures/m220_head_color.tga
Professions/Police_Male_01/Textures/m220_head_normal.tga
Professions/Police_Male_01/Textures/m220_pistol_color.tga
Professions/Police_Male_01/Textures/m220_pistol_normal.tga
""".split()
TOTAL = 866746472


def fetch(path):
    name = path.split("/")
    out = os.path.join(OUT, name[1], name[-1])
    if os.path.exists(out):   # only ever renamed into place whole
        return os.path.getsize(out)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    for attempt in range(3):
        try:
            with urllib.request.urlopen(BASE + path, timeout=60) as r:
                size = int(r.headers["Content-Length"])
                with open(out + ".part", "wb") as f:
                    while chunk := r.read(1 << 20):
                        f.write(chunk)
            if os.path.getsize(out + ".part") != size:
                raise IOError("short file")
            os.replace(out + ".part", out)
            return size
        except Exception as e:
            err = e
    print("FAILED", path, err)
    return 0


if __name__ == "__main__":
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        got = sum(pool.map(fetch, FILES))
    print(len(FILES), "files,", got, "of", TOTAL, "bytes")
    sys.exit(got != TOTAL)
