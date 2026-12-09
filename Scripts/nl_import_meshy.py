# No Light After Midnight - Meshy modellerini içe aktarır (Scripts/blender_meshy_models.py çıktısı: Saved/NLMeshy)
# - Dokular: /Game/Environment/Meshy/T_NL_Meshy_<ad>_C/N/R/M
# - Ana materyal M_NL_MeshyPBR (BaseColor/Normal/Roughness/Metallic dokuları) + her model için MI_NL_Meshy_<ad>
# - Mesh'ler /Game/Environment/Kit altına, ESKİ MODELLERİN ADIYLA yazılır (SM_NL_CRT, SM_NL_Desk, SM_NL_Chair,
#   SM_NL_JerryCan, SM_NL_OldGenerator, SM_NL_FuseCabinet, SM_NL_Trawler): onları kullanan her şey yeni modele geçer.
#   Yeni: SM_NL_SecurityCam (güvenlik kameraları), SM_NL_LightPole, SM_NL_HangingLamp.
# - Level'lerde bu mesh'lerin üstündeki eski malzeme geçersiz kılmaları temizlenir, kameralar yeni modele geçer.
# Eski Blender modellerine dönmek: nl_env_kit.py / nl_import_models.py / blender_fusebox.py zincirini tekrar çalıştır.
#
# Çalıştırma (editör kapalıyken):
#   UnrealEditor-Cmd.exe <uproject> -ExecutePythonScript="<tam yol>\Scripts\nl_import_meshy.py" -unattended -nullrhi
import os

import unreal

SRC = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "NLMeshy")
KIT = "/Game/Environment/Kit"
TEX = "/Game/Environment/Meshy"
MAT = "/Game/Environment/Materials"
LEVELS = ["/Game/Levels/Lvl_Ada_Art", "/Game/Levels/MechanicsShowcase"]
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
LOG = []

# (Meshy adı, mesh adı, çarpışma)
MODELS = [
    ("CamMonitor", "SM_NL_CRT", False),
    ("FuelTank", "SM_NL_JerryCan", True),
    ("Masa", "SM_NL_Desk", True),
    ("Sandalye", "SM_NL_Chair", False),
    ("Jenerator", "SM_NL_OldGenerator", True),
    ("Panel", "SM_NL_FuseCabinet", True),   # Scripts/blender_meshy_fusebox.py: kapaksız pano + sigorta plakaları
    ("Gemi", "SM_NL_Trawler", False),
    ("Kamera", "SM_NL_SecurityCam", False),
    ("Lightpole", "SM_NL_LightPole", True),
    ("Light", "SM_NL_HangingLamp", False),
]


def log(m):
    LOG.append(m)
    unreal.log("NLMeshy: " + m)


def import_texture(path, name, kind):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", TEX)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", False)
    at.import_asset_tasks([task])
    t = unreal.load_asset(TEX + "/" + name)
    if not t:
        return None
    if kind == "N":
        t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        t.set_editor_property("srgb", False)
        t.set_editor_property("flip_green_channel", True)   # Meshy normal dokuları OpenGL (Y+)
    elif kind in ("R", "M"):
        t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
        t.set_editor_property("srgb", False)
    t.set_editor_property("max_texture_size", 2048)
    eal.save_loaded_asset(t)
    return t


# ------------------------------------------------------------------ ana materyal

MASTER = MAT + "/M_NL_MeshyPBR"


def make_master(defaults):
    # Doku parametresinin varsayılan dokusu yoksa materyal derlenmez (her şey gri görünür): bir modelin dokuları varsayılan olur
    if eal.does_asset_exist(MASTER):
        return unreal.load_asset(MASTER)
    m = at.create_asset("M_NL_MeshyPBR", MAT, unreal.Material, unreal.MaterialFactoryNew())

    def param(name, x, y, sampler, tex):
        e = mel.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
        e.set_editor_property("parameter_name", name)
        e.set_editor_property("sampler_type", sampler)
        e.set_editor_property("texture", tex)
        return e

    st = unreal.MaterialSamplerType
    c = param("BaseColor", -600, -200, st.SAMPLERTYPE_COLOR, defaults["C"])
    n = param("Normal", -600, 50, st.SAMPLERTYPE_NORMAL, defaults["N"])
    r = param("Roughness", -600, 300, st.SAMPLERTYPE_LINEAR_GRAYSCALE, defaults["R"])
    mt = param("Metallic", -600, 550, st.SAMPLERTYPE_LINEAR_GRAYSCALE, defaults["M"])
    tint = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -600, -400)
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
    mul = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -250, -250)
    mel.connect_material_expressions(c, "RGB", mul, "A")
    mel.connect_material_expressions(tint, "", mul, "B")
    mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(n, "RGB", unreal.MaterialProperty.MP_NORMAL)
    mel.connect_material_property(r, "R", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(mt, "R", unreal.MaterialProperty.MP_METALLIC)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    log("Olusturuldu: " + MASTER)
    return m


# Önce bütün dokular
TEXS = {}
for meshy, name, _ in MODELS:
    TEXS[meshy] = {}
    for k in ("C", "N", "R", "M"):
        p = os.path.join(SRC, "T_NL_Meshy_%s_%s.png" % (meshy, k))
        if os.path.exists(p):
            TEXS[meshy][k] = import_texture(p, "T_NL_Meshy_%s_%s" % (meshy, k), k)

# Ana materyal her seferinde yeniden kurulur (instance'lar aşağıda yeniden bağlanır)
if eal.does_asset_exist(MASTER):
    eal.delete_asset(MASTER)
master = make_master(TEXS["Masa"])

# ------------------------------------------------------------------ modeller

monitor_mat = unreal.load_asset("/Game/Mechanics/M_NLCameraMonitor")
replaced = []
for meshy, name, collision in MODELS:
    fbx = os.path.join(SRC, name + ".fbx")
    if not os.path.exists(fbx):
        log("HATA: yok " + fbx)
        continue
    texs = TEXS[meshy]
    mi_name = "MI_NL_Meshy_" + meshy
    mi_path = TEX + "/" + mi_name
    mi = unreal.load_asset(mi_path) if eal.does_asset_exist(mi_path) else \
        at.create_asset(mi_name, TEX, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, master)
    for k, pname in (("C", "BaseColor"), ("N", "Normal"), ("R", "Roughness"), ("M", "Metallic")):
        if texs.get(k):
            mel.set_material_instance_texture_parameter_value(mi, pname, texs[k])
    eal.save_loaded_asset(mi)

    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_as_skeletal", False)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("import_animations", False)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    sm = ui.get_editor_property("static_mesh_import_data")
    sm.set_editor_property("combine_meshes", True)
    sm.set_editor_property("auto_generate_collision", collision)
    sm.set_editor_property("generate_lightmap_u_vs", False)
    sm.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", fbx)
    task.set_editor_property("destination_path", KIT)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    task.set_editor_property("options", ui)
    at.import_asset_tasks([task])
    mesh = unreal.load_asset(KIT + "/" + name)
    if not mesh:
        log("HATA: " + name + " ice aktarilamadi")
        continue
    slots = []
    for s in mesh.get_editor_property("static_materials"):
        sn = str(s.get_editor_property("material_slot_name"))
        s.set_editor_property("material_interface", monitor_mat if "CameraMonitor" in sn else mi)
        slots.append(s)
    mesh.set_editor_property("static_materials", slots)
    if not collision:
        unreal.EditorStaticMeshLibrary.remove_collisions(mesh)
    eal.save_loaded_asset(mesh)
    replaced.append(mesh)
    b = mesh.get_bounding_box()
    log("%s <- %s: min(%.0f, %.0f, %.0f) max(%.0f, %.0f, %.0f) yuvalar=%s" % (
        name, meshy, b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z,
        [str(s.get_editor_property("material_slot_name")) for s in slots]))

# ------------------------------------------------------------------ level'ler: eski malzeme geçersiz kılmaları, kameralar

cam_mesh = unreal.load_asset(KIT + "/SM_NL_SecurityCam")
names = set(m.get_name() for m in replaced)
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
for lvl in LEVELS:
    if not eal.does_asset_exist(lvl) or not les.load_level(lvl):
        continue
    cleared = cams = 0
    for a in eas.get_all_level_actors():
        if a.get_class().get_name() == "NLSecurityCamera" and cam_mesh:
            for c in a.get_components_by_class(unreal.StaticMeshComponent):
                if c.get_name() == "CameraMesh":
                    c.set_editor_property("static_mesh", cam_mesh)
                    c.set_editor_property("override_materials", [])
                    c.set_relative_location(unreal.Vector(0, 0, 0), False, False)
                    c.set_relative_scale3d(unreal.Vector(1, 1, 1))
                    cams += 1
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            sm_ = c.get_editor_property("static_mesh")
            if sm_ and sm_.get_name() in names and len(c.get_editor_property("override_materials")) > 0:
                c.set_editor_property("override_materials", [])
                cleared += 1
            if sm_ and sm_.get_name() == "SM_NL_OldGenerator":
                c.set_relative_scale3d(unreal.Vector(1, 1, 1))
    les.save_current_level()
    log("%s: %d malzeme gecersiz kilmasi temizlendi, %d kamera yeni modele gecti" % (lvl, cleared, cams))

with open(os.path.join(unreal.Paths.project_saved_dir(), "NLMeshy.log"), "w", encoding="utf-8") as f:
    f.write("\n".join(LOG))
if "-unattended" in unreal.SystemLibrary.get_command_line().lower():
    unreal.SystemLibrary.quit_editor()
