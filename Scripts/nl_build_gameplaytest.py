# No Light After Midnight - GameplayTest level'i (level map çizimine göre yükseltili ada)
# Girdi: SourceArt/GameplayTest (Scripts/blender_gameplaytest_terrain.py üretir): GT_Height.r16, T_GT_PathMask.png, gt_layout.json
# Gece ışığı/sis/post process ve GameMode Lvl_Ada_Art'tan alınır; geri kalan her şey bu script ile kurulur.
# Her çalıştırmada level baştan kurulur (Lvl_Ada_Art'a dokunulmaz).
#
# Çalıştırma (editör kapalıyken):
#   UnrealEditor-Cmd.exe NoLightAfterMidnight.uproject -ExecutePythonScript="<tam yol>\Scripts\nl_build_gameplaytest.py" -unattended -nullrhi
# Arazi materyalini yeniden kurmak için: ortam değişkeni NL_GT_REMAT=1
import json
import math
import os
import random

import unreal

SRC = "/Game/Levels/Lvl_Ada_Art"
MAP = "/Game/Levels/GameplayTest"
DATA = "/Game/Levels/GameplayTest_Data"
MATS = "/Game/Environment/Materials/"
TEXS = "/Game/Environment/Textures/"
PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC_DIR = os.path.join(PROJ, "SourceArt", "GameplayTest")
LOG = []
V = unreal.Vector
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()


def log(m):
    LOG.append(m)
    unreal.log("[NLGT] " + m)


def rot(pitch=0.0, yaw=0.0, roll=0.0):
    r = unreal.Rotator()
    r.pitch, r.yaw, r.roll = pitch, yaw, roll
    return r


def mat(name):
    return unreal.load_asset(MATS + name)


with open(os.path.join(SRC_DIR, "gt_layout.json")) as f:
    L = json.load(f)
LS = L["landscape"]

# ------------------------------------------------------------------ patika maskesi dokusu

mask_path = DATA + "/T_GT_PathMask"
task = unreal.AssetImportTask()
task.set_editor_property("filename", os.path.join(SRC_DIR, "T_GT_PathMask.png"))
task.set_editor_property("destination_path", DATA)
task.set_editor_property("replace_existing", True)
task.set_editor_property("automated", True)
task.set_editor_property("save", True)
at.import_asset_tasks([task])
mask_tex = unreal.load_asset(mask_path)
mask_tex.set_editor_property("srgb", False)
mask_tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
mask_tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
mask_tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
eal.save_loaded_asset(mask_tex)

# ------------------------------------------------------------------ arazi materyali (M_NL_Landscape_GT)
# Orman zemini, patikada ıslak çamur (maske), dik yüzlerde üç yönden yansıtılmış kaya (yalıyarlar uzamaz),
# kıyıda ıslak kum. Tek Custom düğüm grubu: renk, normal, pürüzlülük.

GT_MAT = DATA + "/M_NL_Landscape_GT"
if os.environ.get("NL_GT_REMAT") == "1" and eal.does_asset_exist(GT_MAT):
    eal.delete_asset(GT_MAT)

WEIGHTS_HLSL = """
float2 uvm = (WP.xy - Origin) / Size;
float path = saturate(Texture2DSample(Mask, MaskSampler, uvm).r * 1.25);
float slope = 1.0 - saturate(N.z);
float rock = saturate((slope - 0.28) * 5.0);
float shore = saturate((160.0 - WP.z) / 140.0) * (1.0 - rock);
path *= (1.0 - rock * 0.8);
return float3(path, rock, shore);
"""

COLOR_HLSL = """
float2 p = WP.xy;
float3 g1 = Texture2DSample(Ground, GroundSampler, p / 380.0).rgb;
float3 g2 = Texture2DSample(Ground, GroundSampler, p / 1130.0).rgb;
float3 ground = lerp(g1, g2, 0.45) * float3(0.92, 1.0, 0.9);
float3 mud = Texture2DSample(Mud, MudSampler, p / 260.0).rgb;
float3 sand = Texture2DSample(Sand, SandSampler, p / 300.0).rgb * 0.75;
float3 an = abs(N); an = an * an; an /= (an.x + an.y + an.z);
float3 rx = Texture2DSample(Rock, RockSampler, WP.yz / 520.0).rgb;
float3 ry = Texture2DSample(Rock, RockSampler, WP.xz / 520.0).rgb;
float3 rz = Texture2DSample(Rock, RockSampler, p / 520.0).rgb;
float3 rock = (rx * an.x + ry * an.y + rz * an.z) * 0.8;
float3 c = lerp(ground, mud, W.x);
c = lerp(c, sand, W.z);
c = lerp(c, rock, W.y);
return c;
"""

NORMAL_HLSL = """
float2 p = WP.xy;
// Sıkıştırılmış normal dokusu (BC5) yalnız XY saklar: Z yeniden kurulur
float2 gn = Texture2DSample(GroundN, GroundNSampler, p / 380.0).rg * 2.0 - 1.0;
float2 mn = Texture2DSample(MudN, MudNSampler, p / 260.0).rg * 2.0 - 1.0;
float2 rn = Texture2DSample(RockN, RockNSampler, p / 520.0).rg * 2.0 - 1.0;
float2 xy = lerp(gn, mn, W.x);
xy = lerp(xy, rn * 0.6, W.y);
return float3(xy, sqrt(saturate(1.0 - dot(xy, xy))));
"""

ROUGH_HLSL = """
return lerp(lerp(lerp(0.88, 0.4, W.x), 0.5, W.z), 0.72, W.y);
"""


def make_gt_material():
    if eal.does_asset_exist(GT_MAT):
        log("Arazi materyali var: " + GT_MAT)
        return unreal.load_asset(GT_MAT)
    m = at.create_asset("M_NL_Landscape_GT", DATA, unreal.Material, unreal.MaterialFactoryNew())

    def E(cls, x, y, **props):
        e = mel.create_material_expression(m, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def C(a, out, b, inp):
        if not mel.connect_material_expressions(a, out, b, inp):
            log("UYARI: baglanamadi %s -> %s.%s" % (a.get_name(), b.get_name(), inp))

    def texobj(name, x, y, normal=False):
        t = E(unreal.MaterialExpressionTextureObject, x, y, texture=unreal.load_asset(TEXS + name))
        if normal:
            t.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        return t

    def custom(code, otype, inputs, x, y):
        c = E(unreal.MaterialExpressionCustom, x, y, code=code, output_type=otype)
        ins = []
        for nm in inputs:
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", nm)
            ins.append(ci)
        c.set_editor_property("inputs", ins)
        return c

    wp = E(unreal.MaterialExpressionWorldPosition, -1800, 0)
    nrm = E(unreal.MaterialExpressionVertexNormalWS, -1800, 150)
    origin = E(unreal.MaterialExpressionConstant2Vector, -1800, 300, r=LS["origin"][0], g=LS["origin"][1])
    size = E(unreal.MaterialExpressionConstant, -1800, 400, r=(LS["size"] - 1) * LS["step_cm"])
    mask = E(unreal.MaterialExpressionTextureObject, -1800, 500, texture=mask_tex)
    mask.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)

    w = custom(WEIGHTS_HLSL, unreal.CustomMaterialOutputType.CMOT_FLOAT3, ["WP", "N", "Mask", "Origin", "Size"], -1400, 300)
    for src, pin in ((wp, "WP"), (nrm, "N"), (mask, "Mask"), (origin, "Origin"), (size, "Size")):
        C(src, "", w, pin)

    col = custom(COLOR_HLSL, unreal.CustomMaterialOutputType.CMOT_FLOAT3, ["WP", "N", "W", "Ground", "Mud", "Sand", "Rock"], -900, -200)
    for src, pin in ((wp, "WP"), (nrm, "N"), (w, "W"), (texobj("T_NL_Ground_C", -1400, -400), "Ground"),
                     (texobj("T_NL_Mud_C", -1400, -300), "Mud"), (texobj("T_NL_Sand_C", -1400, -200), "Sand"),
                     (texobj("T_NL_Rock_C", -1400, -100), "Rock")):
        C(src, "", col, pin)
    nm = custom(NORMAL_HLSL, unreal.CustomMaterialOutputType.CMOT_FLOAT3, ["WP", "W", "GroundN", "MudN", "RockN"], -900, 200)
    for src, pin in ((wp, "WP"), (w, "W"), (texobj("T_NL_Ground_N", -1400, 600, True), "GroundN"),
                     (texobj("T_NL_Mud_N", -1400, 700, True), "MudN"), (texobj("T_NL_Rock_N", -1400, 800, True), "RockN")):
        C(src, "", nm, pin)
    rg = custom(ROUGH_HLSL, unreal.CustomMaterialOutputType.CMOT_FLOAT1, ["W"], -900, 450)
    C(w, "", rg, "W")
    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(nm, "", unreal.MaterialProperty.MP_NORMAL)
    mel.connect_material_property(rg, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    log("Arazi materyali kuruldu")
    return m


land_mat = make_gt_material()

# ------------------------------------------------------------------ level: Lvl_Ada_Art'ın gece ayarlarıyla boş kopya

src_world = unreal.EditorLoadingAndSavingUtils.load_map(SRC)
unreal.EditorLoadingAndSavingUtils.save_map(src_world, MAP)
unreal.EditorLoadingAndSavingUtils.load_map(MAP)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
KEEP = ("DirectionalLight", "SkyLight", "ExponentialHeightFog", "PostProcessVolume", "SkyAtmosphere",
        "NLWeatherDirector", "NavMeshBoundsVolume", "WorldSettings", "Brush", "PlayerStart",
        "WorldDataLayers", "WorldPartitionMiniMap", "AbstractNavData", "RecastNavMesh", "LevelBounds")
removed = 0
player_start = None
nav_bounds = None
for a in eas.get_all_level_actors():
    cls = a.get_class().get_name()
    if cls == "PlayerStart":
        player_start = a
    if cls == "NavMeshBoundsVolume":
        nav_bounds = a
    if cls not in KEEP:
        eas.destroy_actor(a)
        removed += 1
gm = world.get_world_settings().get_editor_property("default_game_mode")
log("Level kopyalandi, %d aktor silindi; GameMode: %s" % (removed, gm))

# ------------------------------------------------------------------ ışık: şimdilik gündüz (level incelensin)
# Gece/sis/yağmur sonra eklenecek: NL_GT_NIGHT=1 ile Lvl_Ada_Art'ın gece ayarları olduğu gibi kalır.
if os.environ.get("NL_GT_NIGHT") != "1":
    have_atmo = False
    for a in eas.get_all_level_actors():
        cls = a.get_class().get_name()
        if cls == "NLWeatherDirector":
            # Yağmur ve şimşek kapalı (GameMode yoksa yenisini kurar, bu yüzden silinmez)
            a.set_editor_property("rainy_days", [])
            a.set_editor_property("lightning", False)
        elif cls == "SkyAtmosphere":
            have_atmo = True
        elif cls == "DirectionalLight":
            a.set_actor_rotation(rot(pitch=-38.0, yaw=-55.0), False)
            c = a.get_component_by_class(unreal.DirectionalLightComponent)
            c.set_editor_property("intensity", 7.0)
            c.set_editor_property("light_color", unreal.Color(r=255, g=246, b=232, a=255))
            c.set_editor_property("atmosphere_sun_light", True)
            c.set_editor_property("volumetric_scattering_intensity", 1.0)
        elif cls == "SkyLight":
            c = a.get_component_by_class(unreal.SkyLightComponent)
            c.set_editor_property("intensity", 1.0)
            c.set_editor_property("real_time_capture", True)
        elif cls == "ExponentialHeightFog":
            c = a.get_component_by_class(unreal.ExponentialHeightFogComponent)
            c.set_editor_property("fog_density", 0.004)
            c.set_editor_property("fog_inscattering_luminance", unreal.LinearColor(r=0.45, g=0.55, b=0.7, a=1.0))
            c.set_editor_property("enable_volumetric_fog", False)
            try:
                f2 = c.get_editor_property("second_fog_data")
                f2.set_editor_property("fog_density", 0.0)
                c.set_editor_property("second_fog_data", f2)
            except Exception:
                pass
        elif cls == "PostProcessVolume":
            pp = a.get_editor_property("settings")
            for k, v in (("auto_exposure_method", unreal.AutoExposureMethod.AEM_HISTOGRAM), ("auto_exposure_bias", 0.0),
                         ("auto_exposure_min_brightness", -2.0), ("auto_exposure_max_brightness", 16.0),
                         ("film_grain_intensity", 0.0), ("vignette_intensity", 0.3), ("color_saturation", unreal.Vector4(1, 1, 1, 1))):
                try:
                    pp.set_editor_property("override_" + k, True)
                    pp.set_editor_property(k, v)
                except Exception as ex:
                    log("UYARI: post process %s: %s" % (k, ex))
            a.set_editor_property("settings", pp)
    if not any(a.get_class().get_name() == "NLWeatherDirector" for a in eas.get_all_level_actors()):
        wd = eas.spawn_actor_from_class(unreal.NLWeatherDirector, V(0, 0, 0), rot())
        wd.set_actor_label("GT_Weather")
        wd.set_editor_property("rainy_days", [])
        wd.set_editor_property("lightning", False)
    if not have_atmo:
        eas.spawn_actor_from_class(unreal.SkyAtmosphere, V(0, 0, 0), rot()).set_actor_label("GT_SkyAtmosphere")
    log("Gunduz isigi (gece sonra eklenecek)")

# ------------------------------------------------------------------ landscape

raw = os.path.join(SRC_DIR, "GT_Height.r16")
step = LS["step_cm"]
land = unreal.NLLandscapeTools.create_landscape_from_raw(
    world, raw, LS["size"], LS.get("subsection_quads", 63), LS.get("subsections", 2),
    V(LS["origin"][0], LS["origin"][1], 0.0), V(step, step, LS["z_scale"]), land_mat)
if land:
    land.set_actor_label("GT_Landscape")
    log("Landscape: %d parca" % len(land.get_components_by_class(unreal.LandscapeComponent)))
else:
    log("HATA: landscape olusturulamadi")

# ------------------------------------------------------------------ deniz

sea = eas.spawn_actor_from_object(unreal.load_asset("/Engine/BasicShapes/Plane"), V(0, 0, 0), rot())
sea.set_actor_label("GT_Sea")
sea.set_actor_scale3d(V(1200, 1200, 1))
smc = sea.get_component_by_class(unreal.StaticMeshComponent)
smc.set_material(0, mat("M_NL_Sea"))
smc.set_editor_property("cast_shadow", False)
smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)

# ------------------------------------------------------------------ binalar


def opening(wall, offset, width, height, sill=0.0, window=False, lit=True, shutters=True, door_panel=True, lantern=1):
    o = unreal.NLCabinOpening()
    o.set_editor_property("wall", wall)
    o.set_editor_property("offset", offset)
    o.set_editor_property("width", width)
    o.set_editor_property("height", height)
    o.set_editor_property("sill", sill)
    o.set_editor_property("window", window)
    o.set_editor_property("lit", lit)
    o.set_editor_property("shutters", shutters)
    o.set_editor_property("door_panel", door_panel)
    o.set_editor_property("lantern_side", lantern)
    return o


W = unreal.NLCabinWall
B = L["buildings"]


def cabin(label, key, width, depth, wall_h, seed, lit_side=True):
    b = B[key]
    c = eas.spawn_actor_from_class(unreal.NLLogCabin, V(*b["loc"]), rot(yaw=b["yaw"]))
    c.set_actor_label(label)
    c.set_editor_property("width", width)
    c.set_editor_property("depth", depth)
    c.set_editor_property("wall_height", wall_h)
    c.set_editor_property("seed", seed)
    c.set_editor_property("foundation_depth", 120.0)
    c.set_editor_property("openings", [
        opening(W.FRONT, -width * 0.18, 110.0, 215.0, lantern=1),
        opening(W.FRONT, width * 0.22, 70.0, 80.0, 100.0, window=True, lit=True),
        opening(W.LEFT, 0.0, 66.0, 76.0, 104.0, window=True, lit=lit_side),
        opening(W.RIGHT, -depth * 0.15, 66.0, 76.0, 104.0, window=True, lit=False),
    ])
    c.rebuild_now()
    return c


cabin("GT_RidgeCabin", "ridge_cabin", 640.0, 480.0, 270.0, 11)
cabin("GT_WestCabin", "west_cabin", 600.0, 460.0, 265.0, 23)
cabin("GT_DockShed", "dock_shed", 720.0, 520.0, 290.0, 31)

lh = eas.spawn_actor_from_class(unreal.NLLighthouse, V(*B["lighthouse"]["loc"]), rot(yaw=0.0))
lh.set_actor_label("GT_Lighthouse")
lh.set_editor_property("tower_height", 1900.0)
lh.set_editor_property("base_radius", 300.0)
lh.set_editor_property("require_power", False)     # jeneratör henüz yok: fener hep yanar
lh.set_editor_property("beam_pitch", -4.0)
lh.rebuild_now()
# Çizimdeki gibi koyu, yıpranmış taş kule (bantlı boya yerine)
for c in lh.get_components_by_class(unreal.StaticMeshComponent):
    if c.get_name() == "Tower":
        for i in range(c.get_num_materials()):
            c.set_material(i, mat("MI_NL_World_PlasterDark"))

dk = L["dock"]
dock = eas.spawn_actor_from_class(unreal.NLPlankDock, V(*dk["loc"]), rot(yaw=dk["yaw"]))
dock.set_actor_label("GT_Dock")
dock.set_editor_property("length", dk["length"])
dock.set_editor_property("width", dk["width"])
dock.set_editor_property("post_depth", 900.0)
dock.rebuild_now()

# ------------------------------------------------------------------ ağaç ve kaya (HISM)

scat = eas.spawn_actor_from_class(unreal.NLEnvScatter, V(0, 0, 0), rot())
scat.set_actor_label("GT_Scatter")
pines = [scat.get_editor_property(n) for n in ("pine_a", "pine_b", "pine_c")]
dead = scat.get_editor_property("dead_pine")
rocks = [scat.get_editor_property(n) for n in ("rock_a", "rock_b", "rock_c")]


def mesh_size(comp):
    bb = comp.get_editor_property("static_mesh").get_bounding_box()
    return bb.max - bb.min


pine_h = [max(mesh_size(p).z, 1.0) for p in pines]
dead_h = max(mesh_size(dead).z, 1.0)
rock_s = [max(mesh_size(r).x, mesh_size(r).y, mesh_size(r).z, 1.0) for r in rocks]
r = random.Random(5)
for (x, y, z, hm, yaw, kind) in L["trees"]:
    if kind == "dead":
        comp, s = dead, hm * 100.0 / dead_h
    else:
        k = r.randrange(3)
        comp, s = pines[k], hm * 100.0 / pine_h[k]
    comp.add_instance(unreal.Transform(V(x, y, z), rot(yaw=yaw, pitch=r.uniform(-2, 2), roll=r.uniform(-2, 2)), V(s, s, s * r.uniform(0.92, 1.08))), True)
for (x, y, z, sm, yaw, k) in L["rocks"]:
    s = sm * 100.0 / rock_s[k]
    rocks[k].add_instance(unreal.Transform(V(x, y, z), rot(yaw=yaw, pitch=r.uniform(-12, 12), roll=r.uniform(-12, 12)),
                                           V(s, s, s * r.uniform(0.7, 1.3))), True)
log("Agac %d, kaya %d" % (len(L["trees"]), len(L["rocks"])))

# ------------------------------------------------------------------ merdiven ve çit (aynı HISM aktörünün boş bileşenleri)
# Basamaklar sadece görsel (çarpışma rampada); çit direk + iki kuşak.

built = eas.spawn_actor_from_class(unreal.NLEnvScatter, V(0, 0, 0), rot())
built.set_actor_label("GT_StairsFence")
cube = unreal.load_asset("/Engine/BasicShapes/Cube")
for n in ("pine_a", "pine_b", "pine_c", "dead_pine", "rock_a", "rock_b", "rock_c"):
    built.get_editor_property(n).set_editor_property("static_mesh", None)
steps = built.get_editor_property("barrels")
posts = built.get_editor_property("crates")
rails = built.get_editor_property("stumps")
for comp, m in ((steps, "MI_NL_World_Concrete"), (posts, "MI_NL_World_Wood"), (rails, "MI_NL_World_Wood")):
    comp.set_editor_property("static_mesh", cube)
    comp.set_material(0, mat(m))
    comp.set_cull_distances(0, 7000)
steps.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
rails.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
for (x, y, z, yaw) in L["stairs"]:
    # Dolu blok: üstü arazinin 4 cm üstünde, gövdesi yokuşa gömülü (havada durmaz)
    steps.add_instance(unreal.Transform(V(x, y, z + 4.0 - 35.0), rot(yaw=yaw), V(0.52, 2.4, 0.7)), True)
for (x, y, z, yaw, _) in L["fence"]:
    posts.add_instance(unreal.Transform(V(x, y, z + 55.0), rot(yaw=yaw, roll=r.uniform(-3, 3)), V(0.12, 0.12, 1.2)), True)
    for hgt in (45.0, 90.0):
        rails.add_instance(unreal.Transform(V(x, y, z + hgt), rot(yaw=yaw, pitch=r.uniform(-2, 2)), V(2.5, 0.06, 0.08)), True)
log("Basamak %d, cit diregi %d" % (len(L["stairs"]), len(L["fence"])))

# ------------------------------------------------------------------ oyuncu başlangıcı, NavMesh sınırı

ps = L["player_start"]
if not player_start:
    player_start = eas.spawn_actor_from_class(unreal.PlayerStart, V(*ps["loc"]), rot(yaw=ps["yaw"]))
player_start.set_actor_location(V(ps["loc"][0], ps["loc"][1], ps["loc"][2] + 100.0), False, False)
player_start.set_actor_rotation(rot(yaw=ps["yaw"]), False)
if nav_bounds:
    nav_bounds.set_actor_location(V(0, 0, 2000), False, False)
    nav_bounds.set_actor_scale3d(V(220, 170, 40))

ok = unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
log("Kaydedildi: %s" % ok)
with open(os.path.join(PROJ, "Saved", "NLGameplayTest.log"), "w", encoding="utf-8") as f:
    f.write("\n".join(LOG))
