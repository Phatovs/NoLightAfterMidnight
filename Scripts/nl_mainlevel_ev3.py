# No Light After Midnight - MainLevel evi, üçüncü düzenleme (yerinde; level yeniden KURULMAZ, elle taşınanlar yerinde kalır)
#   - sigorta kutusunun (SM_Panel) kapağı kolun karşısından açılır        blender_mainlevel_panel.py
#   - ev ve eşyalar eskitilir: malzemede aşınma katmanı (dokular değişmez) blender_mainlevel_asinma.py, mainlevel_asinma_dokusu.py
#   - fener şarj istasyonunun yeni modeli                                  blender_mainlevel_sarj_istasyonu.py
#   - jeneratörün SPACE barı üstündeki düz siyah panelde                   NLGenerator > NL|Repair Panel
#
# Çalıştırma (editör KAPALIYKEN):
#   UnrealEditor-Cmd.exe NoLightAfterMidnight.uproject -ExecutePythonScript="<tam yol>/Scripts/nl_mainlevel_ev3.py" -unattended -nullrhi
# Önce MainLevel_Yedek_<tarih> alır. Yeniden çalıştırılabilir. Yalnız malzemeler için: NL_ESKITME=1 (level'a dokunmaz).
# Aşınmanın ayarı: MainLevel_Data/Materials altındaki MI_* > Wear (0 yeni .. 1 eski), EdgeWear, Grime, Stain, Scratch, Fade.
import os
import sys
import traceback

import unreal

PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
sys.path.insert(0, os.path.join(PROJ, "Scripts"))
import nl_mainlevel_ortak as K  # noqa: E402
from nl_mainlevel_ortak import MP, V, comp, expr, link, link_out, log, rot, scalar, vector  # noqa: E402
from nl_mainlevel_ev2 import import_mesh  # noqa: E402

ART = os.path.join(K.SRC_DIR, "Eskitme")                               # maskeler ve şarj istasyonunun dokuları
MAT, TEX = K.DATA + "/Materials/", K.DATA + "/Textures/"
mel = K.mel

WOOD, PAINT, PLASTER, STEEL = (.40, .27, .16), (.33, .24, .16), (.50, .46, .40), (.20, .19, .18)
# malzeme: (maske, dökülen yerin rengi, metal, {ayarlar})
LOOK = {
    "duvar1": ("duvar1", PLASTER, 0, dict(Wear=1, EdgeWear=1, Grime=.9, Stain=.7, Scratch=.2, Fade=.25, Foot=.75)),
    "duvar2": ("duvar2", PLASTER, 0, dict(Wear=1, EdgeWear=1, Grime=.9, Stain=.7, Scratch=.2, Fade=.25, Foot=.75)),
    "Tavan": ("Tavan", PLASTER, 0, dict(Wear=1, EdgeWear=.8, Grime=.8, Stain=.8, Scratch=0, Fade=.2, Foot=0)),
    "Zemin": ("Zemin", WOOD, 0, dict(Wear=1, EdgeWear=.75, Grime=.9, Stain=.7, Scratch=1, Fade=.5, Foot=0)),
    "kapi": ("kapi", WOOD, 0, dict(Foot=.5)), "pencere1_2": ("pencere1_2", WOOD, 0, dict(Grime=.8)), "pencere2_2": ("pencere2_2", WOOD, 0, dict(Grime=.8)),
    "Masa": ("Masa", WOOD, 0, {}), "Sandalye": ("Sandalye", WOOD, 0, {}), "YemekMASASI": ("YemekMASASI", WOOD, 0, {}),
    "MutfakSandalyesi": ("MutfakSandalyesi", WOOD, 0, {}), "Dolap1": ("Dolap1", WOOD, 0, {}), "Dolap1Kapak": ("Dolap1Kapak", WOOD, 0, {}),
    "Dolap2Kapak": ("Dolap2Kapak", WOOD, 0, {}), "cekmeceliraf": ("cekmeceliraf", WOOD, 0, {}), "cekmecelirafcekmece": ("cekmecelirafcekmece", WOOD, 0, {}),
    "raf": ("raf", WOOD, 0, {}), "tezgah2": ("tezgah2", WOOD, 0, {}), "yatak": ("yatak", WOOD, 0, dict(Scratch=.1, EdgeWear=.4, Stain=.45)),
    "lamba": ("lamba", STEEL, 0, dict(EdgeWear=.5, Scratch=.1, Stain=.5)), "TavanIsigi": ("TavanIsigi", STEEL, .6, dict(Scratch=.2)),
    "CamMonitor": ("CamMonitor", STEEL, .6, dict(Stain=.3)), "Panel": ("Panel", STEEL, .7, {}), "Jenerator": ("Jenerator", STEEL, .6, dict(EdgeWear=.5, Stain=.3, Foot=.3)),
    "FuelTank": ("FuelTank", STEEL, .7, {}),
    "MLK_painted_wooden_cabinet": ("MLK_painted_wooden_cabinet", WOOD, 0, dict(Foot=.5)),
    "MLK_electric_stove": ("MLK_electric_stove", STEEL, .7, dict(Grime=.9, Stain=.6)),
    "MLK_scandinavian_masonry_heater": ("MLK_scandinavian_masonry_heater", PLASTER, 0, dict(Grime=.8, Foot=.4)),
}
BASE = dict(Wear=1, EdgeWear=.95, Grime=.8, Stain=.5, Scratch=.75, Fade=.35, Foot=.4)

UV_CODE = """// Nesnenin kendi uzayında kutu izdüşümü (cm): çekmece kayarken, kapı dönerken leke yerinde kalır
float3 n = abs(N);
float2 uv = n.z > max(n.x, n.y) ? P.xy : (n.x > n.y ? P.yz : P.xz);
return float3(uv.x, -uv.y, P.z);"""
COL_CODE = """// G1 yakın ayrıntı, G2 geniş desen (R çizik, G parçalı gürültü, B leke). Mask: R açık kenar, G kuytu.
float lum = dot(Base, float3(.3, .59, .11));
float n = G1.g * .6 + G2.g * .4;
float cav = saturate((1 - Mask.g) * 1.35);
float foot = Foot * exp(-max(LocalZ, 0) / 22.0);
// Solma: yer yer rengi açılır
float3 c = lerp(Base, lerp(Base, lum.xxx, .45) * 1.12, saturate(Fade * Wear * smoothstep(.35, .75, G2.g)));
// Leke: dokuyu çarpar, üstünü örtmez (ayrıntı kalır, çamurlaşmaz)
float stain = smoothstep(.55, .78, G2.b) * (.55 + .45 * G1.g);
c *= lerp(float3(1, 1, 1), float3(.74, .67, .57), stain * Stain * Wear);
// Kuytularda ve dipte kir: gürültüyle parçalı
float grime = saturate((cav + foot) * (.35 + 1.1 * n) - .12);
c *= lerp(float3(1, 1, 1), float3(.40, .35, .29), grime * Grime * Wear);
// Boya dökülmesi: kenarda gürültüyle kırılmış keskin sınır, yüzeyde tek tük
float e = Mask.r * EdgeWear * Wear;
float chip = smoothstep(.47, .53, e * .85 + (n - .5) * 1.1) * saturate(e * 6);
chip = max(chip, smoothstep(.86, .875, G1.g * .5 + G2.g * .5) * EdgeWear * Wear * .8);
float rim = smoothstep(.41, .47, e * .85 + (n - .5) * 1.1) * saturate(e * 6) - chip;
c *= 1 - .3 * saturate(rim);
c = lerp(c, Chip * (.65 + .7 * G1.g), chip * .85);
// Çizik: açık ahşap / çıplak metal, kümelenmiş
float s = saturate(G1.r * 1.5) * smoothstep(.38, .6, G2.g) * Scratch * Wear;
c = lerp(c, lerp(c * 1.7 + .03, Chip, .5), s);
Extra = float3(chip, grime * Grime * Wear + stain * Stain * Wear * .5, s);
return saturate(c);"""
ORM_CODE = """float r = Orm.g;
r = lerp(r, max(r, .78), saturate(Extra.y));
r = lerp(r, ChipMetal > .1 ? .48 : .85, Extra.x * .85);
r = lerp(r, .6, Extra.z * .5);
return float3(Orm.r * lerp(1, Mask.g, Wear * .6), saturate(r), lerp(Orm.b, ChipMetal, Extra.x * .85));"""


def tex_import(name, folder, kind, size=0):
    t = K.run_import(os.path.join(folder, name), K.DATA + "/Textures", os.path.splitext(name)[0])
    t.set_editor_property("compression_settings", {"C": unreal.TextureCompressionSettings.TC_DEFAULT, "N": unreal.TextureCompressionSettings.TC_NORMALMAP,
                                                   "M": unreal.TextureCompressionSettings.TC_MASKS}[kind])
    t.set_editor_property("srgb", kind == "C")
    if kind == "N":
        t.set_editor_property("flip_green_channel", False)
    if size:
        t.set_editor_property("max_texture_size", size)
    K.eal.save_loaded_asset(t)
    return t


def custom(m, code, inputs, y, extra=None):
    c = expr(m, unreal.MaterialExpressionCustom, -500, y, code=code, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    ins = []
    for nm, _, _ in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", nm)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    if extra:
        o = unreal.CustomOutput()
        o.set_editor_property("output_name", extra)
        o.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
        c.set_editor_property("additional_outputs", [o])
    for nm, src, out in inputs:
        link(src, out, c, nm)
    return c


def master(grunge, mask):
    """M_ML_PBR_Eski: M_ML_PBR ile aynı parametreler + aşınma katmanı. M_ML_PBR'a dokunulmaz; geri dönmek için instance'ın Parent'ı o yapılır."""
    src = K.load(MAT + "M_ML_PBR")
    old = {p: mel.get_material_default_texture_parameter_value(src, p) for p in ("BaseColor", "Normal", "ORM")}
    m = K.new_material("M_ML_PBR_Eski")
    m.set_editor_property("two_sided", src.get_editor_property("two_sided"))
    tp, st = unreal.MaterialExpressionTextureSampleParameter2D, K.ST
    c = expr(m, tp, -1500, -200, parameter_name="BaseColor", texture=old["BaseColor"], sampler_type=st.SAMPLERTYPE_COLOR)
    n = expr(m, tp, -1500, 100, parameter_name="Normal", texture=old["Normal"], sampler_type=st.SAMPLERTYPE_NORMAL)
    o = expr(m, tp, -1500, 400, parameter_name="ORM", texture=old["ORM"], sampler_type=st.SAMPLERTYPE_MASKS)
    tint = vector(m, "Tint", (1, 1, 1), -1500, -450)
    base = expr(m, unreal.MaterialExpressionMultiply, -1100, -300)
    link(c, "RGB", base, "A")
    link(tint, "", base, "B")
    w = expr(m, tp, -1500, 700, parameter_name="WearMask", texture=mask, sampler_type=st.SAMPLERTYPE_MASKS)
    # yerel konum ve yerel yüzey yönü
    pos = expr(m, unreal.MaterialExpressionTransformPosition, -2600, 900, transform_source_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD,
               transform_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
    link(expr(m, unreal.MaterialExpressionWorldPosition, -2900, 900), "", pos, "")
    nrm = expr(m, unreal.MaterialExpressionTransform, -2600, 1100, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
               transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
    link(expr(m, unreal.MaterialExpressionVertexNormalWS, -2900, 1100), "", nrm, "")
    uv = custom(m, UV_CODE, [("P", pos, ""), ("N", nrm, "")], 1000)
    uv.set_editor_property("material_expression_editor_x", -2300)
    xy = expr(m, unreal.MaterialExpressionComponentMask, -2050, 950, r=True, g=True, b=False, a=False)
    z = expr(m, unreal.MaterialExpressionComponentMask, -2050, 1150, r=False, g=False, b=True, a=False)
    link(uv, "", xy, "")
    link(uv, "", z, "")
    gr = []
    for name, size, y in (("DetailSize", 110.0, 900), ("PatternSize", 370.0, 1200)):
        d = expr(m, unreal.MaterialExpressionDivide, -1800, y)
        link(xy, "", d, "A")
        link(scalar(m, name, size, -2050, y + 100), "", d, "B")
        g = expr(m, tp, -1500, y, parameter_name="Grunge", texture=grunge, sampler_type=st.SAMPLERTYPE_MASKS)
        link(d, "", g, "UVs")
        gr.append(g)
    sc = {k: scalar(m, k, v, -1100, 100 + i * 90) for i, (k, v) in enumerate(BASE.items())}
    chip = vector(m, "ChipColor", WOOD, -1100, 900)
    chipm = scalar(m, "ChipMetal", 0.0, -1100, 1100)
    col = custom(m, COL_CODE, [("Base", base, ""), ("Mask", w, "RGB"), ("G1", gr[0], "RGB"), ("G2", gr[1], "RGB"), ("LocalZ", z, ""), ("Chip", chip, "RGB")]
                 + [(k, s, "") for k, s in sc.items()], -100, "Extra")
    orm = custom(m, ORM_CODE, [("Orm", o, "RGB"), ("Mask", w, "RGB"), ("Extra", col, "Extra"), ("ChipMetal", chipm, ""), ("Wear", sc["Wear"], "")], 400)

    link_out(col, "return", MP.MP_BASE_COLOR)
    link_out(n, "RGB", MP.MP_NORMAL)
    for i, p in enumerate((MP.MP_AMBIENT_OCCLUSION, MP.MP_ROUGHNESS, MP.MP_METALLIC)):
        k = expr(m, unreal.MaterialExpressionComponentMask, 50, 350 + i * 120, r=i == 0, g=i == 1, b=i == 2, a=False)
        link(orm, "", k, "")
        link_out(k, "", p)
    return K.finish(m)


def wear(mi, parent, mask, chip, metal, vals):
    mel.set_material_instance_parent(mi, parent)                       # dokular ve Tint adlarıyla kalır
    mel.set_material_instance_texture_parameter_value(mi, "WearMask", mask)
    mel.set_material_instance_vector_parameter_value(mi, "ChipColor", unreal.LinearColor(*chip, 1))
    for k, v in dict(BASE, ChipMetal=metal, **vals).items():
        mel.set_material_instance_scalar_parameter_value(mi, k, v)
    mel.update_material_instance(mi)
    K.eal.save_loaded_asset(mi)


def materials():
    grunge = tex_import("T_ML_Asinma.png", ART, "M")
    masks = {k: tex_import("T_%s_W.png" % k, ART, "M", 512) for k in sorted({v[0] for v in LOOK.values()})}
    pbr = master(grunge, masks["Zemin"])
    for name, (mask, chip, metal, vals) in LOOK.items():
        wear(K.load(MAT + "MI_" + name), pbr, masks[mask], chip, metal, vals)
    # V4 buzdolabı: Esat'ın dokuları olduğu gibi kullanılır, malzemesi ayrı bir instance
    v4 = "/Game/IslandBlockout/V4/Modeller/EvIci/Mutfak_Buzdolabi/T_Mutfak_Buzdolabi_"
    bz = K.instance("MI_ML_Buzdolabi", pbr, {"BaseColor": K.load(v4 + "Renk"), "Normal": K.load(v4 + "Normal"), "ORM": tex_import("T_ML_Buzdolabi_ORM.png", ART, "M")})
    wear(bz, pbr, tex_import("T_Buzdolabi_W.png", ART, "M", 512), STEEL, .7, dict(Grime=.8, Stain=.5, Foot=.4))
    log("%d malzeme eskitildi" % (len(LOOK) + 1))
    return pbr


# ------------------------------------------------------------------ level

def panel():
    """Kapağı düzeltilmiş kopya; aktörün yeri, boyu ve malzemesi aynı."""
    m = import_mesh(K.SRC_DIR, "SM_Panel_Kapak", K.DATA + "/Mesh", {None: K.load(MAT + "MI_Panel")})
    n = 0
    for a, name in K.with_mesh("SM_Panel"):
        if name == "SM_Panel":
            a.static_mesh_component.set_static_mesh(m)
            n += 1
    log("sigorta kutusu kapagi: %d aktor" % n)


def fridge():
    for a, name in K.with_mesh("SM_Mutfak_Buzdolabi"):
        a.static_mesh_component.set_material(0, K.load(MAT + "MI_ML_Buzdolabi"))


def charger(pbr):
    t = {k: tex_import("T_MLR_PowerBox_%s.jpg" % k, ART, "M" if k == "ORM" else k) for k in ("C", "N", "ORM")}
    box = K.instance("MI_MLR_Sarj", pbr, {"BaseColor": t["C"], "Normal": t["N"], "ORM": t["ORM"]}, {"Tint": (.66, .70, .60)})
    wear(box, pbr, K.load(TEX + "T_Zemin_W"), (.20, .11, .06), .3, dict(Wear=1, EdgeWear=.9, Grime=.6, Stain=.7, Scratch=.9, Fade=.4, Foot=0))
    plain = K.load(MAT + "M_ML_PBR")
    cable = K.instance("MI_MLR_SarjKablo", plain, {"BaseColor": t["C"], "Normal": t["N"], "ORM": t["ORM"]}, {"Tint": (.06, .06, .06)})
    lamp = K.instance("MI_MLR_SarjGosterge", plain, {"BaseColor": t["C"], "Normal": t["N"], "ORM": t["ORM"]}, {"Tint": (.35, .08, .06)})
    m = import_mesh(K.SRC_DIR, "SM_MLR_SarjIstasyonu", K.DATA + "/Kit", {"Kutu": box, "Kablo": cable, "Gosterge": lamp})
    for a in K.actors():
        if isinstance(a, unreal.NLFlashlightCharger):
            comp(a, "Mesh").set_editor_property("override_materials", [])
            comp(a, "Mesh").set_static_mesh(m)
            comp(a, "IndicatorLight").set_relative_location(V(0.0, 15.5, -1.5), False, False)
            log("sarj istasyonu: %s yerinde" % a.get_actor_label())


def panel_glow():
    """Barın ışığı: göz uyumundan bağımsız, gündüz de zifiri karanlıkta da aynı parlaklıkta görünür."""
    m = K.new_material("M_ML_PanelIsik")
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mul = expr(m, unreal.MaterialExpressionMultiply, -500, 0)
    link(vector(m, "Color", (1, 1, 1), -800, 0), "", mul, "A")
    link(scalar(m, "Intensity", 1.0, -800, 200), "", mul, "B")
    eye = expr(m, unreal.MaterialExpressionEyeAdaptationInverse, -300, 0)
    link(mul, "", eye, "LightValueInput")
    link(expr(m, unreal.MaterialExpressionConstant, -500, 200, r=1.0), "", eye, "AlphaInput")
    link_out(eye, "", MP.MP_EMISSIVE_COLOR)
    return K.finish(m)


def generator():
    glow = panel_glow()
    for a in K.actors():
        if isinstance(a, unreal.NLGenerator) and comp(a, "Mesh").static_mesh.get_name() == "SM_Jenerator":
            a.set_editor_property("use_repair_panel", True)
            # göstergenin sağındaki düz siyah levha: x 71..135, z 140..172, yüzü y +66
            a.set_editor_property("repair_panel_transform", unreal.Transform(V(102.7, 66.6, 157.5), rot(), V(1, 1, 1)))
            a.set_editor_property("repair_panel_size", unreal.Vector2D(54.0, 9.0))
            a.set_editor_property("repair_panel_material", glow)
            log("jenerator paneli acildi")


def main():
    only_mat = os.environ.get("NL_ESKITME") == "1"
    if unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages():
        raise RuntimeError("acik level'da kaydedilmemis degisiklik var: once kaydet")
    if only_mat:
        materials()
        return
    if not K.les.load_level(K.MAP):
        raise RuntimeError("MainLevel acilamadi")
    K.backup_level()
    pbr = materials()
    panel()
    fridge()
    charger(pbr)
    generator()
    log("Kaydedildi: %s" % K.les.save_current_level())


if __name__ == "__main__":
    try:
        main()
    except Exception:
        log("HATA:\n" + traceback.format_exc())
        unreal.log_error("[NLUP] ev3 tamamlanamadi")
    with open(os.path.join(PROJ, "Saved", "NLMainLevelEv3.log"), "w", encoding="utf-8") as f:
        f.write("\n".join(K.LOG))
    if "-unattended" in unreal.SystemLibrary.get_command_line().lower():
        unreal.SystemLibrary.quit_editor()
