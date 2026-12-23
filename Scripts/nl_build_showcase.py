# No Light After Midnight - MechanicsShowcase level'i (mekanik vitrini)
# Düz bir alanda ortadan geçen yolun iki yanında numaralı bölmeler; her bölmede başlık + madde madde açıklama
# tabelası (ANLShowcaseSign) ve o mekaniğin çalışan aktörleri. Oyun kuralları (GameMode) aynen çalışır.
# Ayarlı oynanış aktörleri (masa, 8 kamera, Boğulmuş, jeneratör, şalter, şarj, bidon, Koşucu, saklanma kapısı)
# Lvl_Ada_Art'tan alınıp bölmelere taşınır; Lvl_Ada_Art'a dokunulmaz. Her çalıştırmada level baştan kurulur.
#
# Çalıştırma (editör kapalıyken):
#   UnrealEditor-Cmd.exe NoLightAfterMidnight.uproject -ExecutePythonScript="<tam yol>\Scripts\nl_build_showcase.py" -unattended -nullrhi
# Oyunda açmak: konsolda  open MechanicsShowcase
import math
import os
import random

import unreal

SRC = "/Game/Levels/Lvl_Ada_Art"
MAP = "/Game/Levels/MechanicsShowcase"
DATA = "/Game/Levels/MechanicsShowcase_Data"
MATS = "/Game/Environment/Materials/"
TEXS = "/Game/Environment/Textures/"
LOG = []
V = unreal.Vector
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
CUBE = unreal.load_asset("/Engine/BasicShapes/Cube")
CYL = unreal.load_asset("/Engine/BasicShapes/Cylinder")


def log(m):
    LOG.append(m)
    unreal.log("[NLSC] " + m)


def rot(pitch=0.0, yaw=0.0, roll=0.0):
    r = unreal.Rotator()
    r.pitch, r.yaw, r.roll = pitch, yaw, roll
    return r


def mat(name):
    return unreal.load_asset(MATS + name)


# ------------------------------------------------------------------ yerleşim
# Yol +X boyunca (y = 0). Tek numaralar solda (-Y), çiftler sağda (+Y).
# Bölme içi koordinat: lx = bölme merkezinden X farkı, d = yoldan uzaklık (cm).
WALK_HALF = 400.0
BAY_W = 2500.0
BAY_D = 2200.0
X0 = 1200.0


def bay_frame(n):
    k = (n - 1) // 2
    side = -1.0 if n % 2 == 1 else 1.0
    return X0 + k * BAY_W, side


def P(n, lx, d, z=0.0):
    cx, side = bay_frame(n)
    return V(cx + lx, side * (WALK_HALF + d), z)


def face_yaw(n):
    """+X'i yola bakan aktörlerin yaw'ı."""
    return -90.0 * bay_frame(n)[1]


def front_yaw(n):
    """Önü -Y olan aktörlerin (kulübe) yaw'ı: ön yüz yola bakar."""
    return 0.0 if bay_frame(n)[1] > 0 else 180.0


# ------------------------------------------------------------------ tabela metinleri

SIGNS = {
    1: ("Güvenlik Masası ve Kameralar", "Security Desk & CCTV", [
        "Masaya E ile oturulur: karakter sandalyeye yürür, oturur, ellerini masaya koyar; monitör açılır.",
        "8 kamera arasında A/D, ←/→ ya da 1–8 ile geçilir. Görüntü gri, grenli, taramalı CCTV filtresinden geçer.",
        "SPACE: aktif kameranın ışığını yakar (Boğulmuş'u kovar). Bekleme süresi nişangahın altındaki çizgide.",
        "Ekranda kamera adı, gece, pil (jeneratör benzini), tarih ve saat yazar.",
        "Elektrik yoksa monitör NO SIGNAL gösterir; teşhis paneli yedek aküyle çalışmaya devam eder.",
        "Bu vitrinde 8 kameranın her biri başka bir bölmeye bakıyor.",
    ], "Dene: kulübeye gir, masaya E · kamera değiştir: A / D"),
    2: ("Boğulmuş", "The Drowned", [
        "Gece boyunca bir kameranın 15 m gerisinden koşarak gelir, varınca kameraya döner.",
        "Masadan o kameranın ışığı yakılırsa (SPACE) yüzünü kapatır, geldiği hattan geri koşup kaybolur.",
        "Üst üste 2 kez ışık tutulmazsa saldırır (jumpscare). İlk kaçırmada çığlıkla uyarıp başka kameraya geçer.",
        "Dışarıda el fenerini 0,35 sn üstüne tutmak da onu kovar. Oyuncu dışarıdayken jumpscare yapmaz.",
        "Koşucu kovalarken ya da elektrik arızalıyken gelmez: aynı anda iki tehdit olmaz.",
        "1. gece ilk 120 sn, sonraki gecelerin başında 40 sn gelmez.",
    ], "Test: NLDebugDrowned 4 · NLDebugDrownedRoutes · NLDebugShots3"),
    3: ("Jeneratör", "Generator", [
        "Bütün elektriği verir: kameralar, monitör, fener şarjı, deniz feneri.",
        "Benzini zamanla azalır; bitince motor öksürüp durur. Benzin bidonuyla doldurulur (E).",
        "Ara sıra bozulur: E ile tamir başlar, kayan ibre bölgedeyken SPACE'e basılır.",
        "Tamirde hata yapılırsa uzakta Koşucu belirir ve oyuncu tamirden çıkınca kovalar.",
        "Motor uğultusu sadece yakında duyulur; yanına gelince susmuşsa jeneratör durmuştur.",
    ], "Test: NLDebugGeneratorIn 1 · NLDebugRunnerRepair"),
    4: ("Benzin Bidonu", "Fuel Can", [
        "E ile alınır: karakter eğilir, sol eliyle kaldırıp taşır.",
        "Taşırken yürüme ve koşma yavaşlar (hız × 0,82).",
        "G ile önüne yere bırakılır; içindeki benzin korunur, tekrar alınabilir.",
        "Jeneratörde E: bidon iki elle kaldırılıp dökülür, benzin dökülmenin ortasında eklenir.",
        "Kullanılan bidon ilk konduğu yerde yeniden belirir.",
    ], "Test: bidonu al (E), bırak (G) · NLDebugDropCan"),
    5: ("Sigorta Kutusu", "Fuse Box", [
        "Elektrik ancak şalter açık ve 4 renkli sigorta doğru yuvadayken gelir.",
        "E: görüş kutunun yakın planına geçer. Sigortalar fareyle sürüklenip yer değiştirir.",
        "Şalter kolu fareyle yukarı / aşağı çekilir; yarıyı geçip bırakınca o tarafa oturur.",
        "Şalter açıkken sigortaya dokunmak elektrik çarptırır (ekran cızırdar, sarsılır).",
        "Sigortalar yanlışken şalter kaldırılırsa kıvılcımla geri düşer. Doğru sıra sadece masadaki monitörde yazar.",
        "Şalter gün içinde 2–4 dakikada bir atar.",
    ], "Test: NLDebugFuseIn 5 · NLDebugFuseUI · NLDebugFuseMouse"),
    6: ("Sabotajcı", "The Saboteur", [
        "Şalter atması ve jeneratör arızası görünür bir karakterle olur. Sahneye konmaz, kendiliğinden gelir.",
        "Oyuncunun görmediği bir yerde (hedefe 9–22 m) belirir, çömelerek sinsice hedefe yürür.",
        "Hedefi elleriyle kurcalar: sigortaların yerini karıştırır, şalteri %50 ihtimalle indirir.",
        "İş bitince koşarak görüş dışına kaçıp kaybolur.",
        "30 sn'de hedefe ulaşamazsa arıza yine olur: oyun akışı bozulmaz.",
    ], "Test: NLDebugFuseIn 1 · NLDebugGeneratorIn 1 · NLDebugShots6"),
    7: ("Arızalar ve Teşhis", "Power Failures & Diagnostics", [
        "Arıza ekranda yazmaz, sesten anlaşılır: röle klankı, lambaların pesleşip sönmesi.",
        "Ne bozulduğu sesin yönünden anlaşılır: jeneratör patlaması, motorun öksürmesi, şalter kıvılcımı.",
        "Masadaki monitörde POWER DIAGNOSTICS: jeneratör, yakıt, sigorta kutusu ve doğru sigorta sırası.",
        "Sigorta sırası her sabotajda değişir: önce masaya, sonra kutuya koşmak gerekir.",
        "Jeneratör arızası ve şalter atması üst üste binmez; aralarında en az 45 sn olur.",
    ], "Test: NLDebugDiag · NLDebugFuseIn 4 + NLDebugGeneratorIn 6"),
    8: ("Koşucu", "The Runner", [
        "Tamirde hata yapılınca 12–26 m uzakta, tercihen görülmediği yerde belirir ve çığlık atar.",
        "Oyuncu tamirden çıkana kadar bekler, sonra koşar.",
        "Hızı 250 (oyuncu yürürken 280, koşarken 480): kaçılabilir ama durursan yakalar.",
        "Kovalama süresiz: ancak bir odaya girip kapıyı tutarsan ya da seni yakalarsa biter.",
        "Yakalayınca kameraya atılır, iki eliyle kavrar: jumpscare.",
        "Pusu alanlarına girince düşük ihtimalle uzaktan çığlık atıp kovalamaya başlar.",
    ], "Test: NLDebugRunner · NLDebugShots4"),
    9: ("Saklanma Kapısı", "Hide Door", [
        "Koşucu kovalarken odaya girip kapıyı içeriden kapatırsan bütün gövdenle kapıya yüklenirsin.",
        "Koşucu kapıyı 4 kez zorlar: her seferinde HOLD THE DOOR! çubuğu çıkar.",
        "İbre bölgedeyken SPACE. Her denemede ibre hızlanır, bölge daralır.",
        "Hepsi başarılıysa Koşucu bırakıp gider. Kaçırırsan kapı içeri savrulur ve yakalanırsın.",
        "Panik nefesi, kamera sarsıntısı; kapı kolu her zorlamada aşağı basılıp titrer.",
    ], "Test: NLDebugDoor 1 (başarılı) · NLDebugDoor 0 (başarısız)"),
    10: ("El Feneri ve Şarj", "Flashlight & Charger", [
        "F ile açılıp kapanır. Açıkken göğüs önüne kalkar ve bakılan yöne tutulur.",
        "Pil açık havada (üstünde çatı yokken) 2 kat hızlı biter: dışarıda ~100 sn, içeride ~200 sn.",
        "Pil sadece şarj aletinde ve elektrik varken dolar: E ile fener istasyona bırakılır / alınır.",
        "Şarjdayken fener elde görünmez.",
        "Dışarıda Boğulmuş'u kovmanın tek yolu fenerdir; o da pile bağlı.",
    ], "Dene: F · şarj aletine E"),
    11: ("Koşma ve Stamina", "Sprint & Stamina", [
        "Shift basılıyken koşulur (hız 480); tam stamina ~5,5 sn yeter.",
        "Bırakınca ~0,9 sn sonra dolmaya başlar; dururken daha hızlı dolar.",
        "Biterse %30'a dolana kadar koşulamaz ve tamamen dolana kadar yavaş dolar (%45).",
        "Tükenince hırıltılı nefes başlar, ekran her nefeste griye çekilir.",
        "Alt ortadaki ince bar iki yandan kapanır; ekran kenarları kararır (tünel görüşü).",
    ], "Dene: bu pistte Shift ile koş · NLDebugStamina"),
    12: ("Etkileşim İşaretleri", "Interaction Markers", [
        "Etkileşimli her nesnenin üstünde 7 m'den itibaren yarı saydam bir yuvarlak belirir.",
        "Nesneye bakınca yuvarlak büyür, içinde E ve eylem yazısı çıkar.",
        "Ekranın ortasındaki artı, etkileşimli nesneye bakınca büyür ve parlar.",
        "2,8 m içinde ve artı nesnenin üstündeyse (ya da çok yakınındaysa) seçilir; arada duvar varsa seçilmez.",
        "Masada, sigorta kutusunda ve tamirde işaretler gizlenir.",
    ], "Test: NLDebugShots5 · NLDebugFocusShots"),
    13: ("Deniz Feneri", "Lighthouse", [
        "Tepede iki huzme 16 sn'de bir döner, hafif aşağı bakar, sisin içinde görünür.",
        "Elektrik kesilince fener ve içindeki lamba söner, gelince yavaşça yanar: uzaktan da anlaşılır.",
        "Zemin katına açık kapıdan girilir: tavandan sarkan gölgeli lamba ve havada toz.",
        "Kule boyu, huzme açısı, dönüş hızı ve parlaklık Details panelinden ayarlanır.",
    ], "Test: NLDebugFuseIn 3 (fenerin sönüşünü izle)"),
    14: ("Havada Toz", "Dust Motes", [
        "Kapalı yerlerde havada süzülen toz zerreleri.",
        "Karanlıkta görünmez; el feneri ya da lamba vurunca ışıkta parlar.",
        "Salınım materyalde yapılır: işlemciye yük getirmez.",
        "Alan, yoğunluk ve zerre boyu Details panelinden ayarlanır.",
    ], "Dene: kulübeye gir, feneri yak (F)"),
    15: ("Yağmur ve Şimşek", "Rain & Lightning", [
        "1. gece yağmurla açılır, 2. gece başlarken diner (hangi gecelerin yağmurlu olduğu ayarlanır).",
        "Damlalar oyuncunun çevresinde düşer ve çatıya değince durur: içeriye yağmur girmez.",
        "İçeride yağmur sesi boğuklaşır, çatıya vuran damlalar duyulur.",
        "35–80 sn'de bir şimşek çakar; gök gürültüsü uzaklığa göre gecikir.",
        "Bu vitrinde yağmur kapalı.",
    ], "Test: NLDebugRain 1 / NLDebugRain 0 · NLDebugLightning"),
    16: ("Ses Atmosferi", "Ambience", [
        "Rüzgâr katmanı yavaşça kabarıp söner; kıyıya yaklaştıkça dalga sesi gelir.",
        "18–45 sn'de bir arkadan ya da yandan uzak sesler: dal kırılması, fısıltı, ayak sesi, sis düdüğü.",
        "Tavan altındayken dış sesler boğuklaşır, alçak bir oda uğultusu gelir.",
        "Deniz fenerinin içinde camlara bastıran rüzgâr ve cama çarpan sert esintiler.",
    ], "Test: NLDebugAmbience"),
    17: ("Gece Döngüsü ve Kayıt", "Nights & Saves", [
        "7 gece; her gece varsayılan 10 dakika. Saat ve gece ekranda yazar.",
        "Her gece başında otomatik kayıt; ölünce aynı gece baştan başlar.",
        "7. gece bitince oyun kazanılır ve kayıt silinir.",
        "Ana menüde CONTINUE son geceden açar. Bu vitrin kayıt yapmaz.",
        "Oyunda ESC (editörde P): duraklatma menüsü ve ayarlar.",
    ], "Test: F9 (gün 5 sn sonra biter) · NLDebugDayLength 5"),
    18: ("Açılış Sinematiği ve Yol Gösterme", "Intro & Guidance", [
        "Oyun, bot ile rıhtıma yanaşma sinematiğiyle açılır (Boşluk / Enter / Esc ile geçilir).",
        "Sinematik bitince karakter rıhtıma adım atar, DAY 1 yazar.",
        "Rıhtımdan fenere giden patikada yanan fenerli direkler ve LIGHTHOUSE > tabelası.",
        "Sol üstte \"Get to the lighthouse.\" hedefi; masaya varınca söner.",
        "Bu ikisi oyun level'inde çalışır, vitrinde yoktur.",
    ], "Test: NLDebugIntroShots (oyun level'inde)"),
    19: ("Anne", "The Mother", [
        "Oyuncu evin içindeyken evin ortasında bir çocuk belirir ve ağlamaya başlar.",
        "Aynı anda evin bir köşesine oyuncak ayısı saklanır. Ayıcık bulunup E ile alınırsa çocuk susar ve kaybolur.",
        "Ararken çocuğun dibine girersen anne evin dışından çığlık atarak koşup gelir: jumpscare.",
        "45 sn içinde bulamazsan da anne gelir. Süre azaldıkça ekran kenarları kararır, hırıltılı nefes başlar.",
        "Çocuğa yaklaştıkça ağlaması tizleşir (uyarı). Anne koşan oyuncudan hızlıdır: kaçılamaz.",
        "Bu vitrinde eve girince birkaç saniye içinde başlar, bittikten 15–25 sn sonra tekrarlar.",
    ], "Dene: eve gir · Test: NLDebugMother 0 / 1 / 2 / 3"),
}

# Kameralar: (bölme, yer adı). Kamera bölmenin yol tarafında, Boğulmuş'un noktası bölmenin arkasında.
# 5 kamera (kamera ekranındaki haritada CAM01..CAM05); fazlası silinir
CAM_BAYS = [(2, "DROWNED"), (3, "GENERATOR"), (5, "FUSE BOX"), (9, "HIDE DOOR"), (13, "LIGHTHOUSE")]
CAM_POS = (850.0, 250.0, 420.0)
CAM_FEET = (-500.0, 1750.0)
CONTENT = (350.0, 1300.0)    # bölmenin asıl aktörünün yeri

# ------------------------------------------------------------------ zemin materyalleri (dünya hizalı, döşeme izi yok)

GROUND_HLSL = """
float2 p = WP.xy;
float3 a = Texture2DSample(T, TSampler, p / S).rgb;
float3 b = Texture2DSample(T, TSampler, p / (S * 2.97)).rgb;
return lerp(a, b, 0.45) * Tint;
"""
GROUND_N_HLSL = """
float2 n = Texture2DSample(TN, TNSampler, WP.xy / S).rg * 2.0 - 1.0;
return float3(n, sqrt(saturate(1.0 - dot(n, n))));
"""


def ground_material(name, tex, scale, tint, rough):
    path = DATA + "/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    m = at.create_asset(name, DATA, unreal.Material, unreal.MaterialFactoryNew())

    def E(cls, x, y, **props):
        e = mel.create_material_expression(m, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def custom(code, inputs, x, y):
        c = E(unreal.MaterialExpressionCustom, x, y, code=code, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3)
        ins = []
        for nm in inputs:
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", nm)
            ins.append(ci)
        c.set_editor_property("inputs", ins)
        return c

    wp = E(unreal.MaterialExpressionWorldPosition, -900, 0)
    s = E(unreal.MaterialExpressionConstant, -900, 120, r=scale)
    t = E(unreal.MaterialExpressionTextureObject, -900, 220, texture=unreal.load_asset(TEXS + tex + "_C"))
    tn = E(unreal.MaterialExpressionTextureObject, -900, 340, texture=unreal.load_asset(TEXS + tex + "_N"))
    tn.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    ti = E(unreal.MaterialExpressionConstant3Vector, -900, 460, constant=unreal.LinearColor(tint[0], tint[1], tint[2], 1))
    c = custom(GROUND_HLSL, ["WP", "S", "T", "Tint"], -500, 0)
    for src, pin in ((wp, "WP"), (s, "S"), (t, "T"), (ti, "Tint")):
        mel.connect_material_expressions(src, "", c, pin)
    n = custom(GROUND_N_HLSL, ["WP", "S", "TN"], -500, 250)
    for src, pin in ((wp, "WP"), (s, "S"), (tn, "TN")):
        mel.connect_material_expressions(src, "", n, pin)
    r = E(unreal.MaterialExpressionConstant, -500, 450, r=rough)
    mel.connect_material_property(c, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(n, "", unreal.MaterialProperty.MP_NORMAL)
    mel.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


GROUND_MAT = ground_material("M_NL_SC_Ground", "T_NL_Ground", 380.0, (0.92, 1.0, 0.9), 0.9)
PATH_MAT = ground_material("M_NL_SC_Path", "T_NL_Mud", 300.0, (0.85, 0.82, 0.78), 0.6)

# ------------------------------------------------------------------ level: Lvl_Ada_Art'ın kopyası

src_world = unreal.EditorLoadingAndSavingUtils.load_map(SRC)
unreal.EditorLoadingAndSavingUtils.save_map(src_world, MAP)
unreal.EditorLoadingAndSavingUtils.load_map(MAP)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def by_label(label):
    for a in eas.get_all_level_actors():
        if a.get_actor_label() == label:
            return a
    return None


def of_class(name):
    return [a for a in eas.get_all_level_actors() if a.get_class().get_name() == name]


def ground_below(p, ignore, up=0.0):
    """p'nin altındaki ilk yüzeyin z'si (bulamazsa None)."""
    hit = unreal.SystemLibrary.line_trace_single(world, V(p.x, p.y, p.z + up), V(p.x, p.y, p.z - 3000.0),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, ignore,
                                                 unreal.DrawDebugTrace.NONE, True)
    if not hit:
        return None
    vecs = [x for x in hit.to_tuple() if isinstance(x, unreal.Vector)]
    return vecs[0].z if vecs else None


# Taşınacak aktörler ve yerden yükseklikleri (Art'taki zemine göre)
MOVE = {}
for label in ("NLSecurityDesk", "NLDrowned", "NLFlashlightCharger", "NLFuelCan", "NLFuseBox", "JENERATOR_ANA",
              "NLRunner", "NLHideDoor_Dock", "NLRunnerAmbush_Shack", "NL_ENV_DockCabin", "NLDrownedDirector"):
    a = by_label(label)
    if not a:
        log("UYARI: bulunamadi: " + label)
        continue
    gz = ground_below(a.get_actor_location(), [a])
    off = a.get_actor_location().z - gz if gz is not None else 0.0
    if label == "NLSecurityDesk":
        off = 0.0   # masa kökü zeminde (Art'ta altındaki döşemenin çarpışması daha aşağıda)
    MOVE[label] = (a, off)
    log("%s: yerden %.0f cm" % (label, off))
cams = sorted(of_class("NLSecurityCamera"), key=lambda c: c.get_actor_label())
log("Kamera: %d" % len(cams))

# Saklanma kapısının kulübeye göre yeri (birlikte taşınır)
door_rel = None
if "NLHideDoor_Dock" in MOVE and "NL_ENV_DockCabin" in MOVE:
    door_rel = MOVE["NLHideDoor_Dock"][0].get_actor_transform().make_relative(MOVE["NL_ENV_DockCabin"][0].get_actor_transform())

KEEP = ("DirectionalLight", "SkyLight", "ExponentialHeightFog", "PostProcessVolume", "SkyAtmosphere",
        "NLWeatherDirector", "NavMeshBoundsVolume", "WorldSettings", "Brush", "PlayerStart",
        "WorldDataLayers", "WorldPartitionMiniMap", "AbstractNavData", "RecastNavMesh", "LevelBounds",
        "NLSecurityCamera", "NLLurker", "NLMother")
keep_actors = set(id(a) for (a, _) in MOVE.values())
removed = 0
for a in eas.get_all_level_actors():
    if a.get_class().get_name() in KEEP or id(a) in keep_actors:
        continue
    eas.destroy_actor(a)
    removed += 1
log("%d aktor silindi" % removed)

# ------------------------------------------------------------------ gündüz ışığı (gece sonra)

have_atmo = False
for a in eas.get_all_level_actors():
    cls = a.get_class().get_name()
    if cls == "NLWeatherDirector":
        a.set_editor_property("rainy_days", [])
        a.set_editor_property("lightning", False)
    elif cls == "SkyAtmosphere":
        have_atmo = True
    elif cls == "DirectionalLight":
        a.set_actor_rotation(rot(pitch=-42.0, yaw=-125.0), False)
        c = a.get_component_by_class(unreal.DirectionalLightComponent)
        c.set_editor_property("intensity", 7.0)
        c.set_editor_property("light_color", unreal.Color(r=255, g=246, b=232, a=255))
        c.set_editor_property("atmosphere_sun_light", True)
    elif cls == "SkyLight":
        c = a.get_component_by_class(unreal.SkyLightComponent)
        c.set_editor_property("intensity", 1.0)
        c.set_editor_property("real_time_capture", True)
    elif cls == "ExponentialHeightFog":
        c = a.get_component_by_class(unreal.ExponentialHeightFogComponent)
        c.set_editor_property("fog_density", 0.003)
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
if not of_class("NLWeatherDirector"):
    wd = eas.spawn_actor_from_class(unreal.NLWeatherDirector, V(0, 0, 0), rot())
    wd.set_actor_label("SC_Weather")
    wd.set_editor_property("rainy_days", [])
    wd.set_editor_property("lightning", False)
if not have_atmo:
    eas.spawn_actor_from_class(unreal.SkyAtmosphere, V(0, 0, 0), rot()).set_actor_label("SC_SkyAtmosphere")

# ------------------------------------------------------------------ zemin ve yol

NCOL = (len(SIGNS) + 1) // 2
X_END = X0 + (NCOL - 1) * BAY_W + BAY_W * 0.5


def block(label, center, size, material, collision=True, shadow=True):
    a = eas.spawn_actor_from_object(CUBE, center, rot())
    a.set_actor_label(label)
    a.set_actor_scale3d(V(size[0] / 100.0, size[1] / 100.0, size[2] / 100.0))
    c = a.get_component_by_class(unreal.StaticMeshComponent)
    c.set_material(0, material)
    c.set_editor_property("cast_shadow", shadow)
    if not collision:
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    return a


gx0, gx1 = -8000.0, X_END + 8000.0
block("SC_Ground", V((gx0 + gx1) / 2, 0, -50), (gx1 - gx0, 24000.0, 100.0), GROUND_MAT, shadow=False)
block("SC_Walkway", V((X0 - 2600 + X_END) / 2, 0, -49), (X_END - X0 + 2600, WALK_HALF * 2, 100.0), PATH_MAT, shadow=False)

# ------------------------------------------------------------------ bölme sınırları: alçak çit (sadece görsel)

built = eas.spawn_actor_from_class(unreal.NLEnvScatter, V(0, 0, 0), rot())
built.set_actor_label("SC_Fences")
for n_ in ("pine_a", "pine_b", "pine_c", "dead_pine", "rock_a", "rock_b", "rock_c"):
    built.get_editor_property(n_).set_editor_property("static_mesh", None)
posts = built.get_editor_property("crates")
rails = built.get_editor_property("stumps")
marks = built.get_editor_property("barrels")
for comp, m in ((posts, "MI_NL_World_Wood"), (rails, "MI_NL_World_Wood"), (marks, "MI_NL_World_Concrete")):
    comp.set_editor_property("static_mesh", CUBE)
    comp.set_material(0, mat(m))
    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    comp.set_cull_distances(0, 9000)


def fence(a, b):
    """a-b arası direk + iki kuşak (z = 0 zemin)."""
    dx, dy = b.x - a.x, b.y - a.y
    L = math.hypot(dx, dy)
    yaw = math.degrees(math.atan2(dy, dx))
    n = max(1, int(L // 300.0))
    for i in range(n + 1):
        t = i / n
        posts.add_instance(unreal.Transform(V(a.x + dx * t, a.y + dy * t, 50), rot(), V(0.1, 0.1, 1.0)), True)
    for h in (45.0, 85.0):
        rails.add_instance(unreal.Transform(V((a.x + b.x) / 2, (a.y + b.y) / 2, h), rot(yaw=yaw), V(L / 100.0, 0.05, 0.08)), True)


for side in (-1.0, 1.0):
    for k in range(NCOL + 1):
        x = X0 - BAY_W * 0.5 + k * BAY_W
        fence(V(x, side * (WALK_HALF + 250), 0), V(x, side * (WALK_HALF + BAY_D), 0))
    fence(V(X0 - BAY_W * 0.5, side * (WALK_HALF + BAY_D), 0), V(X0 - BAY_W * 0.5 + NCOL * BAY_W, side * (WALK_HALF + BAY_D), 0))

# ------------------------------------------------------------------ tabelalar

for n, (title, sub, lines, hint) in SIGNS.items():
    cx, side = bay_frame(n)
    s = eas.spawn_actor_from_class(unreal.NLShowcaseSign, P(n, -800.0, 330.0), rot(yaw=-side * 115.0))
    s.set_actor_label("SC_Sign_%02d" % n)
    s.set_editor_property("number", n)
    s.set_editor_property("title", title)
    s.set_editor_property("subtitle", sub)
    s.set_editor_property("description", "\n".join(lines))
    s.set_editor_property("test_hint", hint)
log("Tabela: %d" % len(SIGNS))

# ------------------------------------------------------------------ bölme içerikleri


def opening(wall, offset, width, height, sill=0.0, window=False, lit=True, door_panel=True, lantern=1, frame=True):
    o = unreal.NLCabinOpening()
    o.set_editor_property("wall", wall)
    o.set_editor_property("offset", offset)
    o.set_editor_property("width", width)
    o.set_editor_property("height", height)
    o.set_editor_property("sill", sill)
    o.set_editor_property("window", window)
    o.set_editor_property("lit", lit)
    o.set_editor_property("door_panel", door_panel)
    o.set_editor_property("lantern_side", lantern)
    o.set_editor_property("frame", frame)
    return o


W = unreal.NLCabinWall


def cabin(label, n, lx, d, width, depth, seed, openings):
    c = eas.spawn_actor_from_class(unreal.NLLogCabin, P(n, lx, d, 15.0), rot(yaw=front_yaw(n)))
    c.set_actor_label(label)
    c.set_editor_property("width", width)
    c.set_editor_property("depth", depth)
    c.set_editor_property("wall_height", 270.0)
    c.set_editor_property("seed", seed)
    c.set_editor_property("foundation_depth", 40.0)
    c.set_editor_property("openings", openings)
    c.rebuild_now()
    return c


def place(label, loc, yaw, ignore=()):
    """Taşınan aktörü loc'a (xy) koyar; z = altındaki yüzey + Art'taki yüksekliği."""
    if label not in MOVE:
        return None
    a, off = MOVE[label]
    gz = ground_below(V(loc.x, loc.y, 0.0), [a] + list(ignore), up=200.0)
    z = (gz if gz is not None else 0.0) + off
    a.set_actor_location_and_rotation(V(loc.x, loc.y, z), rot(yaw=yaw), False, True)
    log("%s -> (%.0f, %.0f, %.0f) yaw %.0f" % (label, loc.x, loc.y, z, yaw))
    return a


def wood_box(label, center, size, yaw=0.0, material="MI_NL_World_Wood"):
    a = block(label, center, size, mat(material))
    a.set_actor_rotation(rot(yaw=yaw), False)
    return a


cx_, cd_ = CONTENT

# 1 - Güvenlik masası: küçük kütük kulübe, masa arka duvarda (monitör yoldan uzağa bakar)
cabin("SC_DeskCabin", 1, 150.0, 1250.0, 600.0, 460.0, 41, [
    opening(W.FRONT, 0.0, 120.0, 220.0, door_panel=False, lantern=1),
    opening(W.FRONT, 190.0, 80.0, 80.0, 100.0, window=True),
    opening(W.LEFT, 0.0, 80.0, 80.0, 100.0, window=True),
    opening(W.RIGHT, 0.0, 80.0, 80.0, 100.0, window=True),
])
place("NLSecurityDesk", P(1, 150.0, 1250.0 + 120.0), -face_yaw(1))

# 2 - Boğulmuş: kameranın Boğulmuş noktasında bekler (Director gece boyunca kameralara taşır)
place("NLDrowned", P(2, CAM_FEET[0], CAM_FEET[1]), face_yaw(2))
if "NLDrownedDirector" in MOVE:
    MOVE["NLDrownedDirector"][0].set_actor_location(P(2, 0.0, 1000.0, 100.0), False, False)

# 3 - Jeneratör
place("JENERATOR_ANA", P(3, cx_, cd_), face_yaw(3))

# 4 - Benzin bidonu: küçük tahta palet üstünde değil, yerde (eğilip alma görünsün)
place("NLFuelCan", P(4, cx_, cd_ - 300.0), face_yaw(4))

# 5 - Sigorta kutusu: önü (+Y) yola bakar, arkasında tahta pano
fuse_yaw = 180.0 if bay_frame(5)[1] > 0 else 0.0
fb = place("NLFuseBox", P(5, cx_, cd_), fuse_yaw)
if fb:
    back = fb.get_actor_location() + fb.get_actor_right_vector() * -28.0
    top = fb.get_actor_location().z + 90.0
    wood_box("SC_FuseWall", V(back.x, back.y, top / 2.0), (360.0, 14.0, top), yaw=fuse_yaw, material="MI_NL_World_Planks")

# 8 - Koşucu: bölmede bekler; tamir hatasında ya da NLDebugRunner ile kovalar
place("NLRunner", P(8, cx_, cd_), face_yaw(8))

# 9 - Saklanma kapısı: rıhtım kulübesi kapısıyla birlikte, kapı yola bakar
if door_rel is not None:
    cab, coff = MOVE["NL_ENV_DockCabin"]
    door, _ = MOVE["NLHideDoor_Dock"]
    cl = P(9, 150.0, 1300.0, coff)
    cab.set_actor_location_and_rotation(cl, rot(yaw=front_yaw(9)), False, True)
    dt = door_rel.multiply(cab.get_actor_transform())
    door.set_actor_location_and_rotation(dt.translation, dt.rotation.rotator(), False, True)
    log("Saklanma kapisi kulubeyle tasindi: %s" % dt.translation)
    if "NLRunnerAmbush_Shack" in MOVE:
        amb = MOVE["NLRunnerAmbush_Shack"][0]
        amb.set_actor_location(P(9, 150.0, 900.0, 50.0), False, False)
        amb.set_editor_property("radius", 900.0)

# 10 - Fener şarj aleti: direk üstünde küçük raf
ch = place("NLFlashlightCharger", P(10, cx_, cd_), face_yaw(10))
if ch:
    z = ch.get_actor_location().z
    shelf = max(z - 14.0, 40.0)
    wood_box("SC_ChargerStand", V(ch.get_actor_location().x, ch.get_actor_location().y, shelf / 2.0), (50.0, 50.0, shelf), yaw=face_yaw(10))

# 11 - Koşu pisti: iki sıra beton işaret, 5 m arayla
for i in range(9):
    for d in (1000.0, 1450.0):
        p = P(11, -1000.0 + i * 250.0, d, 25.0)
        marks.add_instance(unreal.Transform(p, rot(), V(0.15, 0.15, 0.5)), True)

# 13 - Deniz feneri: elektriğe bağlı (şalter / jeneratör arızasında söner)
lh = eas.spawn_actor_from_class(unreal.NLLighthouse, P(13, -150.0, 1350.0), rot(yaw=front_yaw(13)))
lh.set_actor_label("SC_Lighthouse")
lh.set_editor_property("tower_height", 1300.0)
lh.set_editor_property("base_radius", 260.0)
lh.set_editor_property("require_power", True)
lh.set_editor_property("beam_pitch", -6.0)
lh.rebuild_now()

# 14 - Havada toz: loş kulübe, içinde toz alanı
dc = cabin("SC_DustCabin", 14, 150.0, 1300.0, 520.0, 420.0, 57, [
    opening(W.FRONT, 0.0, 120.0, 220.0, door_panel=False, lantern=1),
    opening(W.LEFT, 0.0, 70.0, 70.0, 110.0, window=True, lit=False),
])
dc.set_editor_property("interior_intensity", 6.0)
dc.rebuild_now()
dust = eas.spawn_actor_from_class(unreal.NLDustVolume, P(14, 150.0, 1300.0, 150.0), rot())
dust.set_actor_label("SC_Dust")
dust.set_editor_property("extent", V(230.0, 180.0, 120.0))

# 19 - Anne: eşyalı büyük kulübe. Çocuk evin ortasında belirir; ayıcık eşyaların arkasına / altına saklanır.
MH_LX, MH_D = 150.0, 1300.0          # evin merkezi
MH_W, MH_DEPTH = 900.0, 700.0
mh = cabin("SC_MotherCabin", 19, MH_LX, MH_D, MH_W, MH_DEPTH, 73, [
    opening(W.FRONT, 0.0, 120.0, 220.0, door_panel=False, lantern=1),
    opening(W.FRONT, 280.0, 80.0, 80.0, 100.0, window=True),
    opening(W.LEFT, 0.0, 80.0, 80.0, 100.0, window=True, lit=False),
    opening(W.RIGHT, 0.0, 80.0, 80.0, 100.0, window=True, lit=False),
])
mh.set_editor_property("interior_intensity", 4.0)   # loş: ayıcık hemen görünmesin
mh.rebuild_now()
mh_floor = ground_below(P(19, MH_LX, MH_D, 0.0), [], up=200.0)
mh_floor = mh_floor if mh_floor is not None else 15.0
log("Anne evi zemini: %.0f" % mh_floor)


def mh_box(label, lx, d, size, z=0.0, material="MI_NL_World_Wood"):
    """Ev içi eşya: (lx, d) bölme koordinatı, size = (X, Y, Z) cm, z = zeminden alt yüz."""
    c = P(19, lx, d, mh_floor + z + size[2] / 2.0)
    return wood_box(label, c, size, material=material)


# Yatak (yanında duvara kadar dar boşluk), dolap (arkasında boşluk), masa (altı boş), sandıklar, sepet, sandık
mh_box("SC_MH_Bed", 430.0, 1500.0, (160.0, 110.0, 50.0), material="MI_NL_World_Planks")
mh_box("SC_MH_Wardrobe", -180.0, 1500.0, (120.0, 60.0, 200.0))
mh_box("SC_MH_TableTop", 400.0, 1060.0, (130.0, 80.0, 6.0), z=70.0)
for ox in (-58.0, 58.0):
    for oy in (-34.0, 34.0):
        mh_box("SC_MH_TableLeg", 400.0 + ox, 1060.0 + oy, (6.0, 6.0, 70.0))
mh_box("SC_MH_CrateA", -190.0, 1080.0, (80.0, 80.0, 80.0))
mh_box("SC_MH_CrateB", -120.0, 1030.0, (60.0, 60.0, 60.0))
mh_box("SC_MH_CrateC", -190.0, 1080.0, (60.0, 60.0, 55.0), z=80.0)
mh_box("SC_MH_Chest", 60.0, 1580.0, (120.0, 50.0, 45.0))
mh_box("SC_MH_Basket", 490.0, 1010.0, (50.0, 50.0, 60.0), material="MI_NL_World_Planks")

# Olay yöneticisi: evin ortasında, +X kapıya (yola) bakar. Ev kutusu (yerel X: derinlik, Y: genişlik)
mother = eas.spawn_actor_from_class(unreal.NLMotherHouse, P(19, MH_LX, MH_D, mh_floor + 2.0), rot(yaw=face_yaw(19)))
mother.set_actor_label("SC_MotherHouse")
box = mother.get_component_by_class(unreal.BoxComponent)
if box:
    box.set_box_extent(V(MH_DEPTH / 2.0 - 30.0, MH_W / 2.0 - 30.0, 160.0), False)
mother.set_editor_property("first_event_delay", unreal.Vector2D(3.0, 5.0))
mother.set_editor_property("repeat_delay", unreal.Vector2D(15.0, 25.0))
mother.set_editor_property("time_limit", 45.0)
MH_SPOTS = [(545.0, 1500.0), (-180.0, 1588.0), (400.0, 1060.0), (-250.0, 1000.0), (-60.0, 1595.0), (548.0, 1010.0)]
mt = mother.get_actor_transform()
mother.set_editor_property("hide_spots", [mt.inverse_transform_location(P(19, lx, d, mh_floor + 2.0)) for (lx, d) in MH_SPOTS])
log("Anne evi: %d saklanma yeri" % len(MH_SPOTS))

# Kameralar: her biri bir bölmeye bakar; Boğulmuş o bölmenin arkasından koşarak gelir
pole_mat = mat("MI_NL_World_Wood")
for i, (n, label) in enumerate(CAM_BAYS):
    if i >= len(cams):
        break
    cam = cams[i]
    pos = P(n, CAM_POS[0], CAM_POS[1], CAM_POS[2])
    feet = P(n, CAM_FEET[0], CAM_FEET[1], 0.0)
    look = unreal.MathLibrary.find_look_at_rotation(pos, feet + V(0, 0, 100))
    cam.set_actor_location_and_rotation(pos, look, False, True)
    cam.set_editor_property("location_label", label)
    arrow = cam.get_component_by_class(unreal.ArrowComponent)
    for c in cam.get_components_by_class(unreal.ArrowComponent):
        if c.get_name() == "DrownedSpawnPoint":
            arrow = c
    face = unreal.MathLibrary.find_look_at_rotation(feet, V(pos.x, pos.y, 0))
    arrow.set_world_location_and_rotation(feet + V(0, 0, 90), rot(0, face.yaw, 0), False, True)
    # Direk kameranın duvar plakasının altında (model 52 cm geride, plaka ~30 cm aşağıda)
    fwd = cam.get_actor_forward_vector()
    back = pos - V(fwd.x, fwd.y, 0).normal() * 50.0
    pole = eas.spawn_actor_from_object(CYL, V(back.x, back.y, (CAM_POS[2] - 30) / 2.0), rot())
    pole.set_actor_label("SC_CamPole_%d" % (i + 1))
    pole.set_actor_scale3d(V(0.14, 0.14, (CAM_POS[2] - 30) / 100.0))
    pole.get_component_by_class(unreal.StaticMeshComponent).set_material(0, pole_mat)
    log("Kamera %d -> bolme %d (%s)" % (i + 1, n, label))

# Fazla kameralar silinir; masanın listesi harita sırasıyla (CAM01..CAM05)
for c in cams[len(CAM_BAYS):]:
    eas.destroy_actor(c)
cams = cams[:len(CAM_BAYS)]
for i, c in enumerate(cams):
    c.set_actor_label("NLSecurityCamera_%02d" % (i + 1))
    c.set_editor_property("camera_name", "Cam%02d" % (i + 1))
if "NLSecurityDesk" in MOVE:
    MOVE["NLSecurityDesk"][0].set_editor_property("cameras", cams)

# Yol kenarında fener direkleri (Meshy SM_NL_LightPole): her bölme sınırında iki yanda, kol yola uzanır
POLE = unreal.load_asset("/Game/Environment/Kit/SM_NL_LightPole")
LANTERN_AT = V(55.0, 0.0, 195.0)   # direğin dibine göre fenerin yeri
npole = 0
if POLE:
    for k in range(NCOL + 1):
        x = X0 - BAY_W * 0.5 + k * BAY_W
        for side in (-1.0, 1.0):
            yaw = -90.0 * side   # +X kolu yola doğru
            p = eas.spawn_actor_from_object(POLE, V(x, side * (WALK_HALF + 70.0), 0.0), rot(yaw=yaw))
            p.set_actor_label("SC_LightPole_%02d_%s" % (k, "L" if side < 0 else "R"))
            lamp_at = p.get_actor_transform().transform_location(LANTERN_AT)
            pl = eas.spawn_actor_from_class(unreal.PointLight, lamp_at, rot())
            pl.set_actor_label("SC_PoleLight_%02d_%s" % (k, "L" if side < 0 else "R"))
            lc = pl.get_component_by_class(unreal.PointLightComponent)
            lc.set_editor_property("intensity", 12.0)
            lc.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
            lc.set_editor_property("attenuation_radius", 900.0)
            lc.set_editor_property("light_color", unreal.Color(r=255, g=180, b=110, a=255))
            lc.set_editor_property("cast_shadows", False)
            npole += 1
log("Fener diregi: %d" % npole)

# Masa kulübesinin tavanında asılı lamba (Meshy SM_NL_HangingLamp)
HANG = unreal.load_asset("/Game/Environment/Kit/SM_NL_HangingLamp")
if HANG:
    top = P(1, 150.0 + 140.0, 1250.0 + 110.0, 15.0 + 262.0)   # masanın yanında, oturunca görüşü kapatmaz
    lamp = eas.spawn_actor_from_object(HANG, top, rot(yaw=face_yaw(1)))
    lamp.set_actor_label("SC_DeskLamp")
    lamp.get_component_by_class(unreal.StaticMeshComponent).set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    pl = eas.spawn_actor_from_class(unreal.PointLight, top - V(0, 0, 70), rot())
    pl.set_actor_label("SC_DeskLampLight")
    lc = pl.get_component_by_class(unreal.PointLightComponent)
    lc.set_editor_property("intensity", 25.0)
    lc.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
    lc.set_editor_property("attenuation_radius", 600.0)
    lc.set_editor_property("light_color", unreal.Color(r=255, g=200, b=140, a=255))

# Sadece tabelası olan bölmelere birkaç fıçı / sandık
rng = random.Random(7)
for n in (6, 7, 12, 15, 16, 17, 18):
    for j in range(3):
        p = P(n, rng.uniform(100, 900), rng.uniform(1100, 1900), 0.0)
        posts.add_instance(unreal.Transform(V(p.x, p.y, 40), rot(yaw=rng.uniform(0, 90)), V(0.8, 0.8, 0.8)), True)

# ------------------------------------------------------------------ çevre: dış sınırda çamlar

scat = eas.spawn_actor_from_class(unreal.NLEnvScatter, V(0, 0, 0), rot())
scat.set_actor_label("SC_Trees")
pines = [scat.get_editor_property(n_) for n_ in ("pine_a", "pine_b", "pine_c")]


def mesh_size(comp):
    bb = comp.get_editor_property("static_mesh").get_bounding_box()
    return bb.max - bb.min


pine_h = [max(mesh_size(p).z, 1.0) for p in pines]
ntree = 0
for i in range(420):
    x = rng.uniform(gx0 + 1000, gx1 - 1000)
    y = rng.choice((-1, 1)) * rng.uniform(WALK_HALF + BAY_D + 700, 10000)
    if x < X0 - BAY_W and abs(y) < 3500:
        continue
    k = rng.randrange(3)
    hm = rng.uniform(9, 16)
    s = hm * 100.0 / pine_h[k]
    pines[k].add_instance(unreal.Transform(V(x, y, 0), rot(yaw=rng.uniform(0, 360)), V(s, s, s)), True)
    ntree += 1
log("Agac %d" % ntree)

# ------------------------------------------------------------------ oyuncu ve NavMesh

for a in of_class("PlayerStart"):
    a.set_actor_location_and_rotation(V(X0 - 2000.0, 0, 100), rot(yaw=0.0), False, True)
    a.set_actor_label("SC_PlayerStart")
for a in of_class("NavMeshBoundsVolume"):
    mid = (X0 - 2600 + X_END) / 2
    a.set_actor_location(V(mid, 0, 300), False, False)
    a.set_actor_scale3d(V((X_END - X0 + 6000) / 200.0, (WALK_HALF + BAY_D + 3000) / 100.0, 6.0))

ok = unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
log("Kaydedildi: %s" % ok)
with open(os.path.join(unreal.Paths.project_saved_dir(), "NLShowcase.log"), "w", encoding="utf-8") as f:
    f.write("\n".join(LOG))
if "-unattended" in unreal.SystemLibrary.get_command_line().lower():
    unreal.SystemLibrary.quit_editor()
