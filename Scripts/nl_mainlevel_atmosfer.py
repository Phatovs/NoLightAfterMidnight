# No Light After Midnight - MainLevel korku atmosferi: gece, sis, yağmur, şimşek, loş ev, deniz feneri huzmesi, 5 güvenlik kamerası
#
# Çalıştırma (editör kapalıyken):
#   UnrealEditor-Cmd.exe NoLightAfterMidnight.uproject -ExecutePythonScript="<tam yol>\Scripts\nl_mainlevel_atmosfer.py" -unattended -nullrhi
# Yeniden çalıştırılabilir. Bütün ayarlar ATM sözlüğünde. Level önce yedeklenir.
# Kameralar: level'da hiç SM_Kamera yoksa konur; varsa (yerini değiştirdiysen) hiçbirine dokunulmaz. NL_KAMERA_YENILE=1: betiğin koydukları yeniden dizilir.
import math
import os
import sys
import traceback

import unreal

PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
sys.path.insert(0, os.path.join(PROJ, "Scripts"))
import nl_mainlevel_ortak as K  # noqa: E402

ATM = {
    # Ay: soluk, soğuk mavi-gri. Gökyüzünü aydınlatmaz (gökyüzü karanlık kalır)
    "moon_lux": 0.65, "moon_color": (140, 160, 205), "moon_rot": (-38.0, -35.0),
    "sky_intensity": 1.0,
    # Sis: uzaklar kaybolur, fener huzmesi görünür; ikinci katman yere yakın
    "fog_density": 0.20, "fog_falloff": 0.07, "fog_color": (0.014, 0.0172, 0.023),
    "fog2_density": 0.18, "fog2_falloff": 0.9, "fog2_offset": 1400.0,
    "vol_fog_extinction": 1.0, "vol_fog_distance": 5000.0,
    # Görüntü: sabit pozlama (göz karanlığa alışmaz), gren, vinyet, soluk renkler
    "exposure_bias": 1.8, "grain": 0.3, "vignette": 0.6, "fringe": 0.4, "bloom": 0.5,
    "saturation": 0.74, "contrast": 1.08, "gain": (0.94, 0.98, 1.05),
    # Ev: sıcak, loş iki tavan lambası (lümen); mutfaktaki ara ara tekler
    "lamps": {"ML_TavanIsigi_Isik_1": 42.0, "ML_TavanIsigi_Isik_2": 26.0}, "lamp_color": (255, 176, 104), "flicker": ("ML_TavanIsigi_Isik_2",),
    "cam_boost": 4.2,              # güvenlik kameralarının gece görüşü (EV)
    # Yağmurda ıslanan yüzeyler (zemin, kaya, ahşap iskele): pürüz ve renk çarpanı
    "wet_rough": 0.6, "wet_dark": 0.72,
}
WET = ("M_MLR_Zemin", "M_MLR_Kaya", "M_MLR_Kit")
F = "Isik"

# Kamera ekranındaki haritaya göre (kuzey yukarı, YOU = evdeki masa): ad, direğin yeri (cm), baktığı nokta (dünya x, y, z)
CAMS = [
    ("KAM_01_BACK_DOOR", (850, -1420), (800, -760, 1500)),       # YOU'nun hemen üstü
    ("KAM_02_LIGHTHOUSE", (-440, -960), (-1180, -640, 1558)),     # sol üst
    ("KAM_03_GENERATOR", (700, -1850), (960, -2680, 1515)),        # en üst
    ("KAM_04_FRONT_YARD", (1800, 290), (900, 10, 1506)),           # sağ
    ("KAM_05_DOCK", (985, 4330), (560, 3560, 278)),               # alt
]
POST_H = 270.0


def setp(o, **kw):
    for k, v in kw.items():
        K.soft(k, lambda: o.set_editor_property(k, v))


def comp_of(label, cls):
    a = K.by_label(label)
    return a.get_component_by_class(cls) if a else None


# ------------------------------------------------------------------ malzemeler

def bolt_material():
    path = "/Game/FX/NL/M_NLBolt"
    if K.eal.does_asset_exist(path):
        return
    m = K.at.create_asset("M_NLBolt", "/Game/FX/NL", unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    setp(m, use_translucency_vertex_fog=False, used_with_instanced_static_meshes=True)
    c = K.vector(m, "Color", (0.75, 0.84, 1.0), -700, 0)
    g = K.scalar(m, "Glow", 1.0, -700, 200)
    s = K.expr(m, unreal.MaterialExpressionConstant, -700, 300, r=9.0)
    a = K.expr(m, unreal.MaterialExpressionMultiply, -450, 200)
    K.link(g, "", a, "A")
    K.link(s, "", a, "B")
    b = K.expr(m, unreal.MaterialExpressionMultiply, -250, 50)
    K.link(c, "", b, "A")
    K.link(a, "", b, "B")
    K.link_out(b, "", K.MP.MP_EMISSIVE_COLOR)
    K.mel.recompile_material(m)
    K.eal.save_loaded_asset(m)
    K.log("M_NLBolt olusturuldu")


def wet(name):
    """Ana malzemenin pürüz ve renk çıkışına çarpan ekler (parametre: IslakPuruz, IslakRenk; 1 = kuru)."""
    m = K.load(K.DATA + "/Materials/" + name)
    if "IslakPuruz" in [str(p) for p in K.mel.get_scalar_parameter_names(m)]:
        return
    for prop, par, val, y in ((K.MP.MP_ROUGHNESS, "IslakPuruz", ATM["wet_rough"], 900), (K.MP.MP_BASE_COLOR, "IslakRenk", ATM["wet_dark"], 1100)):
        src = K.mel.get_material_property_input_node(m, prop)
        if not src:
            K.log("UYARI: %s: %s girisi bos" % (name, par))
            continue
        out = K.mel.get_material_property_input_node_output_name(m, prop)
        p = K.scalar(m, par, val, -300, y)
        x = K.expr(m, unreal.MaterialExpressionMultiply, -120, y)
        K.link(src, out, x, "A")
        K.link(p, "", x, "B")
        K.link_out(x, "", prop)
    K.mel.recompile_material(m)
    K.eal.save_loaded_asset(m)
    K.log("%s islak" % name)


# ------------------------------------------------------------------ ışık, sis, görüntü, hava

def atmosphere():
    a = K.by_label("ML_Gunes")
    c = a.get_component_by_class(unreal.DirectionalLightComponent)
    p, y = ATM["moon_rot"]
    a.set_actor_rotation(K.rot(p, y), False)
    mc = ATM["moon_color"]
    setp(c, intensity=ATM["moon_lux"], light_color=unreal.Color(r=mc[0], g=mc[1], b=mc[2], a=255), atmosphere_sun_light=False,
         volumetric_scattering_intensity=0.25)
    setp(comp_of("ML_GokIsigi", unreal.SkyLightComponent), intensity=ATM["sky_intensity"])

    c = comp_of("ML_Sis", unreal.ExponentialHeightFogComponent)
    fc = ATM["fog_color"]
    setp(c, fog_density=ATM["fog_density"], fog_height_falloff=ATM["fog_falloff"], fog_inscattering_luminance=unreal.LinearColor(fc[0], fc[1], fc[2], 1.0),
         enable_volumetric_fog=True, volumetric_fog_albedo=unreal.Color(r=204, g=204, b=204, a=255),
         volumetric_fog_extinction_scale=ATM["vol_fog_extinction"], volumetric_fog_distance=ATM["vol_fog_distance"])
    f2 = c.get_editor_property("second_fog_data")
    setp(f2, fog_density=ATM["fog2_density"], fog_height_falloff=ATM["fog2_falloff"], fog_height_offset=ATM["fog2_offset"])
    setp(c, second_fog_data=f2)

    v = K.by_label("ML_PostProcess") or K.spawn(unreal.PostProcessVolume, "ML_PostProcess", F)
    v.set_editor_property("unbound", True)
    pp = v.get_editor_property("settings")

    def s(name, value):
        setp(pp, **{"override_" + name: True, name: value})
    s("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL)
    s("auto_exposure_apply_physical_camera_exposure", False)
    s("auto_exposure_bias", ATM["exposure_bias"])
    s("film_grain_intensity", ATM["grain"])
    s("vignette_intensity", ATM["vignette"])
    s("scene_fringe_intensity", ATM["fringe"])
    s("bloom_intensity", ATM["bloom"])
    k = ATM["saturation"]
    s("color_saturation", unreal.Vector4(k, k, k, 1.0))
    k = ATM["contrast"]
    s("color_contrast", unreal.Vector4(k, k, k, 1.0))
    s("color_gain", unreal.Vector4(*ATM["gain"], 1.0))
    # Performans (Lvl_Ada_Art ile aynı)
    s("reflection_method", unreal.ReflectionMethod.SCREEN_SPACE)
    s("lumen_scene_lighting_quality", 0.5)
    s("lumen_final_gather_quality", 0.6)
    s("lumen_scene_detail", 0.75)
    v.set_editor_property("settings", pp)

    w = K.by_label("ML_Hava")
    # Işığa duyarlılık: bir şimşekte en fazla 2 yumuşak parlama, şimşekler 20-55 sn arayla
    setp(w, rainy_days=list(range(1, 8)), lightning=True, first_lightning_delay=14.0, lightning_gap_min=20.0, lightning_gap_max=55.0,
         lightning_intensity=9.0, lightning_shadows=True, lightning_fog_glow=0.1, lightning_max_pulses=2, lightning_pulse_gap=unreal.Vector2D(0.26, 0.38),
         lightning_rise=0.05, visible_bolt=True, fog_density_multiplier=1.25)

    lc = ATM["lamp_color"]
    for lb, lm in ATM["lamps"].items():
        a = K.by_label(lb)
        if not a:
            K.log("UYARI: lamba yok: " + lb)
            continue
        c = a.get_component_by_class(unreal.LightComponent)
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
        setp(c, intensity=lm, light_color=unreal.Color(r=lc[0], g=lc[1], b=lc[2], a=255))
        if lb in ATM["flicker"]:
            K.add_tag(a, "NLFlicker")
    if not K.by_label("NLLampFlicker"):
        K.spawn(unreal.NLLampFlicker, "NLLampFlicker", "Mekanik")

    # Deniz fenerinin dönen huzmesi: kule modeli Esat'ın, bu aktör yalnızca ışık (elektrik kesilince söner)
    if not K.by_label("NLLighthouse_Huzme"):
        o, _ = K.by_label("ML_Fener_Isik").get_actor_bounds(False)
        K.spawn(unreal.NLLighthouse, "NLLighthouse_Huzme", "Mekanik", (o.x, o.y, o.z))
    b = K.by_label("NLLighthouse_Huzme")
    setp(b, build_tower=False, build_house=False, door_panel=False, rotation_period=18.0, beam_intensity=600.0, beam_glow=0.035)
    b.rebuild_now()
    setp(next(a for a in K.actors() if isinstance(a, unreal.NLSecurityDesk)), auto_camera_night_boost=ATM["cam_boost"])
    K.log("Atmosfer ayarlandi")


# ------------------------------------------------------------------ kameralar

def ground(x, y, z):
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    hit = unreal.SystemLibrary.line_trace_single(world, K.V(x, y, z), K.V(x, y, z - 4000.0), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    tops = [hit.to_tuple()[4].z] if hit else []
    for a, _ in K.with_mesh("SM_ML_DockDeck"):
        o, e = a.get_actor_bounds(False)
        if abs(x - o.x) <= e.x and abs(y - o.y) <= e.y:
            tops.append(o.z + e.z)
    return max(tops)


def cameras():
    old = [a for a, n in K.with_mesh("SM_Kamera") if n == "SM_Kamera"]
    mine = [c[0] for c in CAMS]
    if old and os.environ.get("NL_KAMERA_YENILE") != "1":
        K.log("Level'da %d kamera var: yerlerine dokunulmadi" % len(old))
        return
    for a in K.actors():
        if a.get_actor_label() in mine + [m + "_Direk" for m in mine]:
            K.eas.destroy_actor(a)
    post = K.load(K.DATA + "/Kit/SM_ML_DockPost_6m")
    pb = post.get_bounds()
    top = pb.origin.z + pb.box_extent.z
    for lb, (x, y), (tx, ty, tz) in CAMS:
        z = ground(x, y, 1700.0 if y < 2000 else 600.0)
        # Direk zemine gömülür; tepesi kameranın altında
        d = K.put(post, lb + "_Direk", "Mekanik/Kameralar", (x, y, z + POST_H - top), K.rot(yaw=20.0), (0.62, 0.62, 1.0))
        d.static_mesh_component.set_editor_property("can_ever_affect_navigation", True)
        # Modelin ayağı arkasında (merceğin tersinde): ayak direğin tepesine otursun diye kamera öne kayar
        h = math.hypot(tx - x, ty - y)
        at_ = K.V(x + (tx - x) / h * 17.0, y + (ty - y) / h * 17.0, z + POST_H - 6.0)
        look = K.V(tx - x, ty - y, tz - at_.z - 26.0)
        r = unreal.MathLibrary.make_rot_from_yz(look, K.V(0, 0, 1))
        c = K.put(K.DATA + "/Mesh/SM_Kamera", lb, "Mekanik/Kameralar", at_.to_tuple(), r, 1.0, collide=False)
        K.add_tag(c, lb)                   # paketlenmiş oyunda da sıra ve ad buradan
        K.log("%s: (%.0f, %.0f, %.0f) zemin %.0f, egim %.0f" % (lb, x, y, at_.z, z, math.degrees(math.atan2(look.z, math.hypot(look.x, look.y)))))


def main():
    if unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages():
        raise RuntimeError("acik level'da kaydedilmemis degisiklik var: once kaydet")
    if not K.les.load_level(K.MAP):
        raise RuntimeError("MainLevel acilamadi")
    K.backup_level()
    bolt_material()
    for n in WET:
        wet(n)
    atmosphere()
    cameras()
    K.log("Kaydedildi: %s" % K.les.save_current_level())


if __name__ == "__main__":
    try:
        main()
    except Exception:
        K.log("HATA:\n" + traceback.format_exc())
        unreal.log_error("[NLUP] atmosfer kurulamadi, level kaydedilmedi")
    if "-unattended" in unreal.SystemLibrary.get_command_line().lower():
        unreal.SystemLibrary.quit_editor()
