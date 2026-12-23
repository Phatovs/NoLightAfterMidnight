# No Light After Midnight - MainLevel'ı kurar: uçurumlu ada, deniz feneri, ev, iskele, jeneratör, evden çıkan 3 patika
# Girdi:
#   SourceArt/MainLevel : ML_Height.r16, T_ML_PathMask.png, ml_layout.json   (Scripts/mainlevel_layout.py)
#   Saved/NLMainLevel   : FBX/ ve Tex/   (Scripts/blender_mainlevel_kit.py, blender_mainlevel_models.py, mainlevel_textures.py)
#                         ya da bunların paketi paket_*.zip (betik kendisi açar)
# Çıktı: /Game/Levels/MainLevel ve /Game/Levels/MainLevel_Data (Mesh, Kit, Materials, Textures)
#
# - Her şey tek tek StaticMeshActor'dür (elle taşınabilir); kapılar NLSwingDoor (E ile açılır). Yalnız çimler tek
#   NLEnvScatter aktöründe örneklenir. Mesh'ler Nanite.
# - Gündüz ışığı kurulur, atmosfer ayarı yapılmaz (yağmur ve şimşek kapalı).
# - SM_Kamera, SM_Light, SM_Lightpole içe aktarılır ama level'a KONMAZ (elle yerleştirilecek).
#
# MainLevel tamamlanmışsa betik hiçbir şeye dokunmadan durur: elle yapılan yerleşim silinmesin.
# Baştan kurmak için ortam değişkeni NL_ML_REBUILD=1 (eski level önce MainLevel_Yedek_<tarih> adıyla kopyalanır).
#
# Çalıştırma, iki yol:
#   Editör açıkken : Tools > Execute Python Script... > Scripts/nl_build_mainlevel.py
#   Editör kapalıyken: UnrealEditor-Cmd.exe NoLightAfterMidnight.uproject -ExecutePythonScript="<tam yol>\Scripts\nl_build_mainlevel.py" -unattended -nullrhi
# Kayıt: Saved/NLMainLevel.log
import json
import os
import time
import traceback
import zipfile

import unreal

MAP = "/Game/Levels/MainLevel"
DATA = "/Game/Levels/MainLevel_Data"
DONE_TAG = "NL_MainLevel_Tamam"
PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC_DIR = os.path.join(PROJ, "SourceArt", "MainLevel")
ART_DIR = os.path.join(PROJ, "Saved", "NLMainLevel")
LOG = []
V = unreal.Vector
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)

# Kit malzemesi -> (doku takımı, renk çarpanı, ana malzeme)
KIT_MATS = {
    "Rock": ("ML_Rock", (1.0, 1.0, 1.0), "PBR"),
    "Wood": ("ML_Wood", (1.15, 1.1, 1.05), "PBR"),
    "WoodDark": ("ML_Wood", (0.6, 0.56, 0.54), "PBR"),
    "White": ("ML_Plaster", (1.0, 1.0, 1.0), "PBR"),
    "Red": ("ML_Plaster", (0.62, 0.10, 0.08), "PBR"),
    "Stone": ("ML_Stone", (1.0, 1.0, 1.0), "PBR"),
    "Bark": ("ML_Bark", (1.0, 1.0, 1.0), "PBR"),
    "Rope": ("ML_Bark", (1.6, 1.4, 1.1), "PBR"),
    "Metal": ("ML_Metal", (0.6, 0.6, 0.62), "PBR"),
    "RedMetal": ("ML_Metal", (1.1, 0.35, 0.28), "PBR"),
    "Lens": ("ML_Plaster", (1.2, 1.1, 0.8), "PBR"),
    "duvar1": ("duvar1", (1.0, 1.0, 1.0), "PBR"),
    "Needles": ("ML_Needles", (1.0, 1.0, 1.0), "Foliage"),
    "Tuft": ("ML_Grass", (1.15, 1.2, 1.0), "Foliage"),
    "Glass": (None, (0.6, 0.75, 0.8), "Glass"),
}
# Ayrı dosyaya çıkan parçalar ana modelin dokusunu kullanır
SHARED_TEX = {"kapi_Kasa": "kapi", "kapi_Kanat": "kapi", "Masa_Cekmece": "Masa"}
# Ağaç çarpışması yalnız gövdede (dallar oyuncuyu tutmaz): (yarıçap, boy) cm
TRUNK = {"SM_ML_Spruce_A": (30.0, 1000.0), "SM_ML_Spruce_B": (24.0, 800.0), "SM_ML_Spruce_C": (18.0, 560.0)}
NO_COLLISION = ("SM_ML_Spruce_Sapling", "SM_ML_Grass_A", "SM_ML_Grass_B", "SM_ML_Fern")
TWO_SIDED = ("CamMonitor",)                           # içi boş kabuk: tek yüzlü malzemede ekranından arkası görünür
SIMPLE_BOX = ("SM_Gemi", "SM_Ayicik")                 # çok yüzlü modeller: çarpışma yalnız kutu
NOT_PLACED = ("SM_Kamera", "SM_Light", "SM_Lightpole")
WALL_H = 600.0                                        # görünmez sınırın yüksekliği


def log(m):
    LOG.append(m)
    unreal.log("[NLML] " + m)


def rot(pitch=0.0, yaw=0.0, roll=0.0):
    r = unreal.Rotator()
    r.pitch, r.yaw, r.roll = pitch, yaw, roll
    return r


def soft(what, fn):
    """Sürüme göre değişebilen, olmasa da level'ı bozmayan ayarlar: hata verirse bir kez not düşüp devam eder."""
    try:
        return fn()
    except Exception as ex:
        m = "UYARI: %s: %s" % (what, ex)
        if m not in LOG:
            log(m)
        return None


def run_import(path, dest, name, options=None):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    if options:
        task.set_editor_property("options", options)
    at.import_asset_tasks([task])
    a = unreal.load_asset(dest + "/" + name)
    if not a:
        raise RuntimeError("ice aktarilamadi: " + path)
    return a


# ------------------------------------------------------------------ dokular

def import_textures():
    out = {}
    tex_dir = os.path.join(ART_DIR, "Tex")
    for f in sorted(os.listdir(tex_dir)):
        if not f.lower().endswith(".png"):
            continue
        name = f[:-4]
        base, kind = name[2:].rsplit("_", 1)          # T_<ad>_<C|N|ORM>
        t = run_import(os.path.join(tex_dir, f), DATA + "/Textures", name)
        if kind == "N":
            t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            t.set_editor_property("srgb", False)
            # Kit dokuları DirectX (Y-); Meshy dokuları OpenGL (Y+)
            t.set_editor_property("flip_green_channel", not base.startswith("ML_"))
        elif kind == "ORM":
            t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
            t.set_editor_property("srgb", False)
        eal.save_loaded_asset(t)
        out.setdefault(base, {})[kind] = t
    log("Doku takimi: %d" % len(out))
    return out


# ------------------------------------------------------------------ malzemeler

def new_material(name):
    path = DATA + "/Materials/" + name
    if eal.does_asset_exist(path):
        m = unreal.load_asset(path)
        mel.delete_all_material_expressions(m)
        return m
    return at.create_asset(name, DATA + "/Materials", unreal.Material, unreal.MaterialFactoryNew())


def expr(m, cls, x, y, **props):
    e = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def link(a, out, b, inp):
    if not mel.connect_material_expressions(a, out, b, inp):
        raise RuntimeError("malzeme baglantisi: %s.%s -> %s.%s" % (a.get_name(), out, b.get_name(), inp))


def link_out(a, out, prop):
    if not mel.connect_material_property(a, out, prop):
        raise RuntimeError("malzeme cikisi: %s.%s" % (a.get_name(), out))


def finish(m):
    for u in ("MATUSAGE_NANITE", "MATUSAGE_INSTANCED_STATIC_MESHES"):
        soft(u, lambda: mel.set_material_usage(m, getattr(unreal.MaterialUsage, u)))
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def make_pbr(name, tex, two_sided):
    """Renk x Tint, normal, ORM (R gölge, G pürüz, B metal). Doku parametrelerinin varsayılanı dolu olmalı, yoksa derlenmez."""
    m = new_material(name)
    m.set_editor_property("two_sided", two_sided)
    st = unreal.MaterialSamplerType
    tp = unreal.MaterialExpressionTextureSampleParameter2D
    c = expr(m, tp, -700, -200, parameter_name="BaseColor", texture=tex["C"], sampler_type=st.SAMPLERTYPE_COLOR)
    n = expr(m, tp, -700, 100, parameter_name="Normal", texture=tex["N"], sampler_type=st.SAMPLERTYPE_NORMAL)
    o = expr(m, tp, -700, 400, parameter_name="ORM", texture=tex["ORM"], sampler_type=st.SAMPLERTYPE_MASKS)
    tint = expr(m, unreal.MaterialExpressionVectorParameter, -700, -450, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1))
    mul = expr(m, unreal.MaterialExpressionMultiply, -300, -300)
    link(c, "RGB", mul, "A")
    link(tint, "", mul, "B")
    P = unreal.MaterialProperty
    link_out(mul, "", P.MP_BASE_COLOR)
    link_out(n, "RGB", P.MP_NORMAL)
    link_out(o, "R", P.MP_AMBIENT_OCCLUSION)
    link_out(o, "G", P.MP_ROUGHNESS)
    link_out(o, "B", P.MP_METALLIC)
    return finish(m)


def make_glass():
    m = new_material("M_ML_Glass")
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("two_sided", True)
    soft("cam aydinlatmasi", lambda: m.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE))
    P = unreal.MaterialProperty
    link_out(expr(m, unreal.MaterialExpressionConstant3Vector, -400, 0, constant=unreal.LinearColor(0.6, 0.75, 0.8, 1)), "", P.MP_BASE_COLOR)
    link_out(expr(m, unreal.MaterialExpressionConstant, -400, 200, r=0.08), "", P.MP_ROUGHNESS)
    link_out(expr(m, unreal.MaterialExpressionConstant, -400, 300, r=0.18), "", P.MP_OPACITY)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def make_instance(name, master, tex, tint=(1.0, 1.0, 1.0), two_sided=False):
    path = DATA + "/Materials/" + name
    mi = unreal.load_asset(path) if eal.does_asset_exist(path) else at.create_asset(
        name, DATA + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, master)
    for kind, param in (("C", "BaseColor"), ("N", "Normal"), ("ORM", "ORM")):
        mel.set_material_instance_texture_parameter_value(mi, param, tex[kind])
    mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1.0))
    if two_sided:
        o = mi.get_editor_property("base_property_overrides")
        o.set_editor_property("override_two_sided", True)
        o.set_editor_property("two_sided", True)
        mi.set_editor_property("base_property_overrides", o)
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi


# Arazi: çim, patikada toprak (maske), dik yüzde ve plato kenarının altında üç yönden yansıtılmış kaya (yalıyar uzamaz)
WEIGHTS_HLSL = """
float2 uvm = (WP.xy - Origin) / Size;
float path = saturate(Texture2DSample(Mask, MaskSampler, uvm).r);
float rock = max(saturate((0.86 - N.z) / 0.14), saturate((960.0 - WP.z) / 100.0));
return float3(path * (1.0 - rock), rock, 0.0);
"""
COLOR_HLSL = """
float2 p = WP.xy;
float3 g1 = Texture2DSample(Grass, GrassSampler, p / 380.0).rgb;
float3 g2 = Texture2DSample(Grass, GrassSampler, p / 1310.0).rgb;
float3 grass = lerp(g1, g2, 0.4);
float3 soil = Texture2DSample(Path, PathSampler, p / 300.0).rgb;
float3 an = abs(N); an = an * an; an /= (an.x + an.y + an.z);
float3 rx = Texture2DSample(Rock, RockSampler, WP.yz / 400.0).rgb;
float3 ry = Texture2DSample(Rock, RockSampler, WP.xz / 400.0).rgb;
float3 rz = Texture2DSample(Rock, RockSampler, p / 400.0).rgb;
return lerp(lerp(grass, soil, W.x), rx * an.x + ry * an.y + rz * an.z, W.y);
"""
NORMAL_HLSL = """
// Sıkıştırılmış normal dokusu yalnız XY saklar: Z yeniden kurulur
float2 p = WP.xy;
float2 g = Texture2DSample(GrassN, GrassNSampler, p / 380.0).rg * 2.0 - 1.0;
float2 s = Texture2DSample(PathN, PathNSampler, p / 300.0).rg * 2.0 - 1.0;
float2 r = Texture2DSample(RockN, RockNSampler, p / 400.0).rg * 2.0 - 1.0;
float2 xy = lerp(lerp(g, s, W.x), r * 0.6, W.y);
return float3(xy, sqrt(saturate(1.0 - dot(xy, xy))));
"""


def make_landscape_material(LS, tex):
    mask = run_import(os.path.join(SRC_DIR, "T_ML_PathMask.png"), DATA + "/Textures", "T_ML_PathMask")
    mask.set_editor_property("srgb", False)
    mask.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
    mask.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    mask.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    eal.save_loaded_asset(mask)

    m = new_material("M_ML_Landscape")
    st = unreal.MaterialSamplerType
    F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3

    def texobj(t, y, sampler):
        return expr(m, unreal.MaterialExpressionTextureObject, -1400, y, texture=t, sampler_type=sampler)

    def custom(code, inputs, x, y):
        c = expr(m, unreal.MaterialExpressionCustom, x, y, code=code, output_type=F3)
        ins = []
        for nm, _ in inputs:
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", nm)
            ins.append(ci)
        c.set_editor_property("inputs", ins)
        for nm, src in inputs:
            link(src, "", c, nm)
        return c

    wp = expr(m, unreal.MaterialExpressionWorldPosition, -1900, 0)
    nrm = expr(m, unreal.MaterialExpressionVertexNormalWS, -1900, 150)
    origin = expr(m, unreal.MaterialExpressionConstant2Vector, -1900, 300, r=LS["origin"][0], g=LS["origin"][1])
    size = expr(m, unreal.MaterialExpressionConstant, -1900, 420, r=(LS["size"] - 1) * LS["step_cm"])
    w = custom(WEIGHTS_HLSL, [("WP", wp), ("N", nrm), ("Mask", texobj(mask, 500, st.SAMPLERTYPE_LINEAR_GRAYSCALE)),
                              ("Origin", origin), ("Size", size)], -1000, 400)
    col = custom(COLOR_HLSL, [("WP", wp), ("N", nrm), ("W", w)] + [
        (k, texobj(tex["ML_" + k]["C"], y, st.SAMPLERTYPE_COLOR)) for k, y in (("Grass", -500), ("Path", -350), ("Rock", -200))], -500, -200)
    nm = custom(NORMAL_HLSL, [("WP", wp), ("W", w)] + [
        (k + "N", texobj(tex["ML_" + k]["N"], y, st.SAMPLERTYPE_NORMAL)) for k, y in (("Grass", 700), ("Path", 850), ("Rock", 1000))], -500, 200)
    P = unreal.MaterialProperty
    link_out(col, "", P.MP_BASE_COLOR)
    link_out(nm, "", P.MP_NORMAL)
    link_out(expr(m, unreal.MaterialExpressionConstant, -300, 450, r=0.9), "", P.MP_ROUGHNESS)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


# ------------------------------------------------------------------ mesh'ler

def fbx_options():
    ui = unreal.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("import_materials", False), ("import_textures", False),
                 ("import_animations", False), ("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)):
        ui.set_editor_property(k, v)
    sm = ui.get_editor_property("static_mesh_import_data")
    for k, v in (("combine_meshes", True), ("auto_generate_collision", False), ("generate_lightmap_u_vs", False),
                 ("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)):
        sm.set_editor_property(k, v)
    return ui


def add_trunk(body, r, h):
    cap = unreal.KSphylElem()
    cap.set_editor_property("center", V(0, 0, h / 2 - 20))
    cap.set_editor_property("radius", r)
    cap.set_editor_property("length", h - 2 * r)
    agg = body.get_editor_property("agg_geom")
    agg.set_editor_property("sphyl_elems", [cap])
    body.set_editor_property("agg_geom", agg)


def set_collision(mesh, name):
    sms.remove_collisions(mesh)
    body = mesh.get_editor_property("body_setup")
    flag = unreal.CollisionTraceFlag.CTF_USE_DEFAULT
    if name in TRUNK:
        soft("agac govdesi carpismasi", lambda: add_trunk(body, *TRUNK[name]))
    elif name in SIMPLE_BOX:
        sms.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)
    elif name not in NO_COLLISION:
        flag = unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE     # kapı boşluğu, merdiven, raf: çarpışma modelin kendisi
    body.set_editor_property("collision_trace_flag", flag)
    if (name in TRUNK or name in SIMPLE_BOX) and sms.get_simple_collision_count(mesh) < 1:
        log("UYARI: %s basit carpisma almadi" % name)


def import_meshes(L, mats, tex):
    out, bad = {}, []
    for f in sorted(os.listdir(os.path.join(ART_DIR, "FBX"))):
        if not f.lower().endswith(".fbx"):
            continue
        name = f[:-4]
        kit = name.startswith("SM_ML_")
        mesh = run_import(os.path.join(ART_DIR, "FBX", f), DATA + ("/Kit" if kit else "/Mesh"), name, fbx_options())

        own = None
        if not kit:
            key = SHARED_TEX.get(name[3:], name[3:])
            own = mats.get("own:" + key) or make_instance("MI_" + key, mats["PBR"], tex[key], two_sided=key in TWO_SIDED)
            mats["own:" + key] = own
        slots, glass = [], False
        for s in mesh.get_editor_property("static_materials"):
            sn = str(s.get_editor_property("material_slot_name"))
            mi = mats["Glass"] if sn == "M_ML_Glass" else own if own else mats.get(sn.replace("M_ML_", "", 1))
            if not mi:
                raise RuntimeError("%s: bilinmeyen malzeme yuvasi %s" % (name, sn))
            glass = glass or sn == "M_ML_Glass"
            s.set_editor_property("material_interface", mi)
            slots.append(s)
        mesh.set_editor_property("static_materials", slots)

        # Nanite (cam hariç: yarı saydam olmaz). Yedek mesh kısılmaz, çünkü çarpışma ondan okunur.
        ns = sms.get_nanite_settings(mesh)
        ns.set_editor_property("enabled", not glass)
        soft("Nanite yedek mesh", lambda: ns.set_editor_property("fallback_target", unreal.NaniteFallbackTarget.PERCENT_TRIANGLES))
        soft("Nanite yedek mesh", lambda: ns.set_editor_property("fallback_percent_triangles", 1.0))
        if name.startswith("SM_ML_Spruce"):           # uzaktan bakınca dallar seyrelmesin
            if hasattr(unreal, "NaniteShapePreservation"):
                soft("Nanite yaprak", lambda: ns.set_editor_property("shape_preservation", unreal.NaniteShapePreservation.PRESERVE_AREA))
            else:
                soft("Nanite yaprak", lambda: ns.set_editor_property("preserve_area", True))
        sms.set_nanite_settings(mesh, ns, True)

        set_collision(mesh, name)
        eal.save_loaded_asset(mesh)
        out[name] = mesh

        # Ölçü ve yön denetimi: içe aktarma modeli döndürmüş ya da ölçeklemişse yerleşim bozulur
        b, want = mesh.get_bounding_box(), L["bounds"][name]
        have = (b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z)
        if max(abs(p - q) for p, q in zip(have, want)) > 1.5:
            bad.append("%s beklenen %s, gelen %s" % (name, want, [round(q, 1) for q in have]))
    if bad:
        raise RuntimeError("olcu ya da yon tutmuyor (%d model): %s" % (len(bad), "; ".join(bad[:5])))
    log("Mesh: %d, hepsinin olcusu ve yonu dogru" % len(out))
    return out


# ------------------------------------------------------------------ level

def open_level():
    """Boş MainLevel açar; varsa eskisini yedekleyip boşaltır (tamamlanmış level'ı main() daha önce ayıklar)."""
    if not eal.does_asset_exist(MAP):
        if not les.new_level(MAP, False):
            raise RuntimeError("level olusturulamadi: " + MAP)
        return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if not les.load_level(MAP):
        raise RuntimeError("level acilamadi: " + MAP)
    old = [a for a in eas.get_all_level_actors() if a.get_class().get_name() not in ("WorldSettings", "Brush")]
    if old:
        # Eski hali yedek adıyla kaydet, sonra asıl level'a dönüp boşalt
        backup = MAP + "_Yedek_" + time.strftime("%Y%m%d_%H%M%S")
        world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        if not unreal.EditorLoadingAndSavingUtils.save_map(world, backup) or not les.load_level(MAP):
            raise RuntimeError("yedek alinamadi, level'a dokunulmadi")
        log("Eski level yedeklendi: " + backup)
        eas.destroy_actors([a for a in eas.get_all_level_actors() if a.get_class().get_name() not in ("WorldSettings", "Brush")])
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def spawn(cls, label, folder, loc=(0, 0, 0), r=None):
    a = eas.spawn_actor_from_class(cls, V(*loc), r or rot())
    if not a:
        raise RuntimeError("aktor olusturulamadi: " + label)
    a.set_actor_label(label)
    a.set_folder_path(folder)
    return a


def spawn_mesh(mesh, label, folder, loc, r=None, scale=(1, 1, 1)):
    a = spawn(unreal.StaticMeshActor, label, folder, loc, r)
    a.set_actor_scale3d(V(*scale))
    c = a.static_mesh_component
    c.set_static_mesh(mesh)
    return a, c


def build_daylight():
    """Sade gündüz: güneş, gökyüzü, çok hafif sis. Atmosfer daha sonra ayarlanacak."""
    F = "Isik"
    c = spawn(unreal.DirectionalLight, "ML_Gunes", F, (0, 0, 5000), rot(pitch=-42.0, yaw=-60.0)).get_component_by_class(unreal.DirectionalLightComponent)
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_editor_property("intensity", 7.0)
    c.set_editor_property("light_color", unreal.Color(r=255, g=246, b=232, a=255))
    c.set_editor_property("atmosphere_sun_light", True)
    spawn(unreal.SkyAtmosphere, "ML_Gokyuzu", F)
    c = spawn(unreal.SkyLight, "ML_GokIsigi", F, (0, 0, 5000)).get_component_by_class(unreal.SkyLightComponent)
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_editor_property("real_time_capture", True)
    c = spawn(unreal.ExponentialHeightFog, "ML_Sis", F).get_component_by_class(unreal.ExponentialHeightFogComponent)
    c.set_editor_property("fog_density", 0.004)
    # GameMode level'da bulamazsa yağmurlu olanı kendisi ekler: yağmursuz hali burada dursun
    w = spawn(unreal.NLWeatherDirector, "ML_Hava", F)
    w.set_editor_property("rainy_days", [])
    w.set_editor_property("lightning", False)


def build_grass(L, meshes):
    a = spawn(unreal.NLEnvScatter, "ML_Cimler", "Orman")
    for n in ("pine_a", "pine_b", "pine_c", "dead_pine", "rock_a", "rock_b", "rock_c"):
        a.get_editor_property(n).set_static_mesh(None)
    for slot, (name, items) in zip(("barrels", "crates", "stumps"), sorted(L["instances"].items())):
        c = a.get_editor_property(slot)
        c.set_static_mesh(meshes[name])
        c.set_editor_property("override_materials", [])
        c.set_collision_profile_name("NoCollision")
        c.set_editor_property("cast_shadow", False)
        c.set_editor_property("can_ever_affect_navigation", False)
        c.set_cull_distances(3500, 5000)
        c.add_instances([unreal.Transform(V(x, y, z), rot(yaw=w), V(s, s, s)) for x, y, z, w, s in items], False, True)
        log("%s: %d ornek" % (name, c.get_instance_count()))


def build_level(L, meshes, land_mat):
    world = open_level()
    world.get_world_settings().set_editor_property("default_game_mode", unreal.NLGameMode.static_class())
    build_daylight()

    LS = L["landscape"]
    land = unreal.NLLandscapeTools.create_landscape_from_raw(
        world, os.path.join(SRC_DIR, "ML_Height.r16"), LS["size"], 63, 2, V(LS["origin"][0], LS["origin"][1], 0.0),
        V(LS["step_cm"], LS["step_cm"], LS["z_scale"]), land_mat)
    if not land:
        raise RuntimeError("landscape olusturulamadi")
    land.set_actor_label("ML_Landscape")
    land.set_folder_path("Arazi")
    log("Landscape: %d parca" % len(land.get_components_by_class(unreal.LandscapeComponent)))

    _, c = spawn_mesh(unreal.load_asset("/Engine/BasicShapes/Plane"), "ML_Deniz", "Arazi", (0, 0, 0), None, (1200, 1200, 1))
    c.set_material(0, unreal.load_asset("/Game/Environment/Materials/M_NL_Sea"))
    c.set_editor_property("cast_shadow", False)
    c.set_collision_profile_name("NoCollision")

    doors = 0
    for a in L["actors"]:
        mesh, r = meshes[a["mesh"]], rot(pitch=a["pitch"], yaw=a["yaw"])
        if "door" in a:
            d = spawn(unreal.NLSwingDoor, a["label"], a["folder"], a["loc"], r)
            d.set_editor_property("open_angle", a["door"])
            d.get_component_by_class(unreal.StaticMeshComponent).set_static_mesh(mesh)
            doors += 1
            continue
        _, c = spawn_mesh(mesh, a["label"], a["folder"], a["loc"], r, a["scale"])
        if a["mesh"] in NO_COLLISION:
            c.set_collision_profile_name("NoCollision")
            c.set_editor_property("can_ever_affect_navigation", False)
    log("Aktor: %d, kapi: %d" % (len(L["actors"]), doors))
    build_grass(L, meshes)

    # Oyuncu uçurumdan düşmesin: görünmez duvarlar (yalnız çarpışma)
    cube = unreal.load_asset("/Engine/BasicShapes/Cube")
    for i, (x, y, z, length, yaw) in enumerate(L["walls"]):
        a, c = spawn_mesh(cube, "ML_Sinir_%02d" % (i + 1), "Sinir", (x, y, z + WALL_H / 2 - 100), rot(yaw=yaw), (length / 100, 0.2, WALL_H / 100))
        c.set_visibility(False)
        c.set_editor_property("cast_shadow", False)
        c.set_collision_profile_name("InvisibleWall")

    ps = L["player_start"]
    p = spawn(unreal.PlayerStart, "ML_OyuncuBaslangic", "Oyun", (ps["loc"][0], ps["loc"][1], ps["loc"][2] + 100), rot(yaw=ps["yaw"]))
    n = spawn(unreal.NavMeshBoundsVolume, "ML_NavMesh", "Oyun", (0, 0, 1400))
    n.set_actor_scale3d(V(55, 55, 20))                # 110 x 110 x 40 m
    ext = n.get_actor_bounds(False)[1]
    if ext.x < 5000:
        log("UYARI: NavMesh hacmi bos geldi (%.0f cm): editorde ML_NavMesh boyutunu ayarla" % ext.x)
    p.set_editor_property("tags", [DONE_TAG])          # en son: yarıda kalan level bir sonraki çalıştırmada yeniden kurulur
    if not les.save_current_level():
        raise RuntimeError("level kaydedilemedi")


def unpack():
    """paket_*.zip içindeki FBX/ ve Tex/ dosyalarını açar (daha önce açılmışsa atlar)."""
    for f in sorted(os.listdir(ART_DIR)):
        if f.startswith("paket_") and f.endswith(".zip"):
            with zipfile.ZipFile(os.path.join(ART_DIR, f)) as z:
                for i in z.infolist():
                    p = os.path.join(ART_DIR, i.filename)
                    if not os.path.exists(p) or os.path.getsize(p) != i.file_size:
                        z.extract(i, ART_DIR)


def main():
    unpack()
    with open(os.path.join(SRC_DIR, "ml_layout.json"), encoding="utf-8") as f:
        L = json.load(f)
    missing = ({a["mesh"] for a in L["actors"]} | set(L["instances"]) | set(NOT_PLACED)) - {
        f[:-4] for f in os.listdir(os.path.join(ART_DIR, "FBX"))}
    if missing:
        raise RuntimeError("Saved/NLMainLevel/FBX icinde eksik: " + ", ".join(sorted(missing)))
    if unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages():
        raise RuntimeError("acik level'da kaydedilmemis degisiklik var: once kaydet (Ctrl+S), sonra betigi yeniden calistir")
    if eal.does_asset_exist(MAP) and os.environ.get("NL_ML_REBUILD") != "1":
        # İçe aktarmadan önce bak: level tamamsa malzeme ve mesh'lere de dokunma
        les.load_level(MAP)
        if any(DONE_TAG in [str(t) for t in a.get_editor_property("tags")] for a in eas.get_all_level_actors()):
            log("MainLevel zaten kurulu, dokunulmadi. Bastan kurmak icin NL_ML_REBUILD=1")
            return
    tex = import_textures()
    mats = {"PBR": make_pbr("M_ML_PBR", tex["ML_Rock"], False), "Foliage": make_pbr("M_ML_Foliage", tex["ML_Needles"], True), "Glass": make_glass()}
    for k, (t, tint, master) in KIT_MATS.items():
        if t:
            mats[k] = make_instance("MI_ML_" + k, mats[master], tex[t], tint)
    log("Malzemeler hazir")
    meshes = import_meshes(L, mats, tex)
    build_level(L, meshes, make_landscape_material(L["landscape"], tex))
    log("TAMAM: " + MAP)


try:
    main()
except Exception:
    log("HATA:\n" + traceback.format_exc())
    unreal.log_error("[NLML] MainLevel kurulamadi, ayrinti: Saved/NLMainLevel.log")
with open(os.path.join(PROJ, "Saved", "NLMainLevel.log"), "w", encoding="utf-8") as f:
    f.write("\n".join(LOG))
if "-unattended" in unreal.SystemLibrary.get_command_line().lower():
    unreal.SystemLibrary.quit_editor()
