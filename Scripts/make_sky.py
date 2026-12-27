# The sky over the city: clouds on a dome, curtains of rain round the camera, and the numbers
# every material listens to (MPC_City): how dark it is, whether there is power, how much cloud,
# how wet the streets are, and where the sun stands. URANDSkyComponent turns them.
# make_textures.py paints the clouds and the rain first.
#
#   UnrealEditor-Cmd.exe C:\RAND\RAND.uproject -RenderOffscreen -ExecCmds="py C:/RAND/Scripts/make_sky.py"
import os
import sys
import unreal

ROOT = os.path.abspath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).replace(os.sep, "/")
sys.path.insert(0, ROOT + "/Scripts")
EAL = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()

# New numbers go behind the old ones: materials know each by an identity that is made with it.
path = "/Game/RAND/Materials/MPC_City"
mpc = unreal.load_asset(path) if EAL.does_asset_exist(path) else tools.create_asset("MPC_City", "/Game/RAND/Materials", unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
for prop, cls, wanted in (("scalar_parameters", unreal.CollectionScalarParameter, (("Night", 0.0), ("Power", 1.0), ("Cloud", 0.35), ("Wet", 0.0), ("Rain", 0.0))),
                          ("vector_parameters", unreal.CollectionVectorParameter, (("Sun", unreal.LinearColor(0.4, -0.4, 0.8, 0)), ("SunTint", unreal.LinearColor(1.0, 0.92, 0.8, 0)), ("SkyTint", unreal.LinearColor(0.32, 0.45, 0.7, 0))))):
    slots = list(mpc.get_editor_property(prop))
    have = {str(s.get_editor_property("parameter_name")) for s in slots}
    for key, value in wanted:
        if key not in have:
            s = cls()
            s.set_editor_property("parameter_name", key)
            s.set_editor_property("default_value", value)
            slots.append(s)
    mpc.set_editor_property(prop, slots)
EAL.save_loaded_asset(mpc)
print("SKY numbers", [str(s.get_editor_property("parameter_name")) for p in ("scalar_parameters", "vector_parameters") for s in mpc.get_editor_property(p)])

T = {"CITY_ONLY": "tools", "__name__": "city"}
exec(compile(open(ROOT + "/Scripts/make_city_assets.py", encoding="utf-8").read(), "make_city_assets.py", "exec"), T)
Mat, CITY, P, F1, F2, F3 = (T[k] for k in ("Mat", "CITY", "P", "F1", "F2", "F3"))
T["import_textures"]()


def see_through(name):
    m = Mat(name)
    m.m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    m.m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.m.set_editor_property("two_sided", True)
    m.m.set_editor_property("use_translucency_vertex_fog", False)       # it is the haze: haze must not hide it
    return m


def clouds():
    """Two sheets of noise seen from below. A second look a little towards the sun tells which side of a cloud is lit."""
    m = see_through("M_Clouds")
    wp, cam, now = m.node(unreal.MaterialExpressionWorldPosition), m.node(unreal.MaterialExpressionCameraPositionWS), m.node(unreal.MaterialExpressionTime)
    sun, tint, sky = m.city("Sun"), m.city("SunTint"), m.city("SkyTint")
    d = m.code("return normalize(WP - Cam);", F3, WP=wp, Cam=cam)
    at = m.code("return D.xy / (max(D.z, 0.0) + 0.16) * 0.145 + float2(0.0011, 0.0006) * Now;", F2, D=d, Now=now)
    a = m.tex("Billow", "T_Clouds_X", at, "masks")
    b = m.tex("Billow2", "T_Clouds_X", m.code("return At * 2.9 + float2(0.0017, -0.0009) * Now + 0.31;", F2, At=at, Now=now), "masks")
    c = m.tex("Billow3", "T_Clouds_X", m.code("return At + Sun.xy * 0.017;", F2, At=at, Sun=(sun, "")), "masks")
    ins = dict(D=d, A=(a, "RGB"), B=(b, "RGB"), C=(c, "RGB"), Cloud=m.city("Cloud"), Night=m.city("Night"))
    PRE = """
float body = A.r * 0.70 + B.g * 0.30;
float lid = lerp(0.70, 0.22, Cloud);
float deck = smoothstep(0.55, 0.92, Cloud);                                                  // no blue left at all
float dens = lerp(smoothstep(lid, lid + lerp(0.22, 0.34, Cloud), body), 1.0, deck);
float wisp = A.b * B.b * (1.0 - dens) * 0.55;
float low = smoothstep(0.015, 0.17, D.z);
"""
    m.out(m.code(PRE + "return saturate(dens * 0.97 + wisp) * low;", F1, **ins), P.MP_OPACITY)
    m.out(m.code(PRE + """
float to = C.r * 0.70 + B.g * 0.30;
float lit = saturate((body - to) * 5.0 + 0.62 - 0.45 * dens * Cloud);
float facing = saturate(dot(D, normalize(Sun.xyz + 1e-4)));
float rim = pow(facing, 18.0) * (1.0 - dens) * 2.2 + pow(facing, 4.0) * 0.25;
float3 dark = SkyTint.rgb * lerp(1.15, 0.42, Cloud);
float3 white = SunTint.rgb * 1.9 + SkyTint.rgb * 0.55;
float3 c = lerp(dark, white, lit) + SunTint.rgb * rim;
c = lerp(c, lerp(SkyTint.rgb * 0.42, SkyTint.rgb * 1.25 + SunTint.rgb * 0.55, saturate((body - 0.28) * 2.1)), deck);
c = lerp(SkyTint.rgb * 1.2 + SunTint.rgb * 0.35, c, smoothstep(0.03, 0.30, D.z));      // the far ones sink into the haze
return c * lerp(1.0, 0.030, Night) + Night * float3(0.030, 0.018, 0.010) * dens;         // and the city lights them from below
""", F3, Sun=(sun, ""), SunTint=(tint, ""), SkyTint=(sky, ""), **ins), P.MP_EMISSIVE_COLOR)
    return m.done()


def rain():
    """Three curtains of streaks round the camera, the near one long and quick."""
    m = see_through("M_Rain")
    wp, cam, now = m.node(unreal.MaterialExpressionWorldPosition), m.node(unreal.MaterialExpressionCameraPositionWS), m.node(unreal.MaterialExpressionTime)
    d = m.code("return normalize(WP - Cam);", F3, WP=wp, Cam=cam)
    round_ = m.code("return float2(atan2(D.y, D.x) / 6.28318, D.z / max(length(D.xy), 0.12));", F2, D=d)
    t = [m.tex("Streaks%d" % i, "T_Rain_X", m.code("return float2(R.x * %f, -R.y * %f - Now * %f + %f);" % q, F2, R=round_, Now=now), "masks") for i, q in enumerate(((7.0, 0.36, 2.3, 0.0), (13.0, 0.62, 2.9, 0.37), (22.0, 0.95, 3.3, 0.71)))]
    fall = m.code("return saturate(A.r * 1.0 + B.g * 0.8 + C.b * 0.65) * saturate(1.25 - abs(D.z) * 1.35);", F1, A=(t[0], "RGB"), B=(t[1], "RGB"), C=(t[2], "RGB"), D=d)
    m.out(m.code("return F * Rain * 0.34;", F1, F=fall, Rain=m.city("Rain")), P.MP_OPACITY)
    m.out(m.code("return (SkyTint.rgb * 0.9 + 0.10) * lerp(1.0, 0.20, Night);", F3, SkyTint=(m.city("SkyTint"), ""), Night=m.city("Night")), P.MP_EMISSIVE_COLOR)
    return m.done()


clouds()
rain()
print("SKY done")
