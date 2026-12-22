# No Light After Midnight - nl_upgrade_mainlevel.py ve nl_mainlevel_*.py betiklerinin ortak yardımcıları (tek başına çalıştırılmaz)
import math
import os
import time

import unreal

MAP = "/Game/Levels/MainLevel"
DATA = "/Game/Levels/MainLevel_Data"
PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC_DIR = os.path.join(PROJ, "SourceArt", "MainLevel")
ART_DIR = os.path.join(PROJ, "Saved", "NLMainLevel")
V = unreal.Vector
LOG = []
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
MP = unreal.MaterialProperty
ST = unreal.MaterialSamplerType


def log(m):
    LOG.append(m)
    unreal.log("[NLUP] " + m)


def soft(what, fn):
    """Sürüme göre değişebilen ayarlar: hata verirse bir kez not düşer, devam eder."""
    try:
        return fn()
    except Exception as ex:
        m = "UYARI: %s: %s" % (what, ex)
        if m not in LOG:
            log(m)


def rot(pitch=0.0, yaw=0.0, roll=0.0):
    r = unreal.Rotator()
    r.pitch, r.yaw, r.roll = pitch, yaw, roll
    return r


def load(path):
    a = unreal.load_asset(path)
    if not a:
        raise RuntimeError("asset yok: " + path)
    return a


def turn(x, y, deg):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    return x * c - y * s, x * s + y * c


# ------------------------------------------------------------------ aktörler

def actors():
    return eas.get_all_level_actors()


def by_label(label):
    return next((a for a in actors() if a.get_actor_label() == label), None)


def with_mesh(prefix):
    """Mesh adı prefix ile başlayan StaticMeshActor'lar: (aktör, mesh adı)."""
    out = []
    for a in actors():
        if a.get_class().get_name() == "StaticMeshActor" and a.static_mesh_component.static_mesh:
            n = a.static_mesh_component.static_mesh.get_name()
            if n.startswith(prefix):
                out.append((a, n))
    return out


def spawn(cls, label, folder, loc=(0, 0, 0), r=None):
    a = eas.spawn_actor_from_class(cls, V(*loc), r or rot())
    if not a:
        raise RuntimeError("aktor olusturulamadi: " + label)
    a.set_actor_label(label)
    a.set_folder_path(folder)
    return a


def put(mesh, label, folder, loc, r=None, scale=1.0, collide=True, shadow=True):
    a = spawn(unreal.StaticMeshActor, label, folder, loc, r)
    s = scale if isinstance(scale, (tuple, list)) else (scale,) * 3
    a.set_actor_scale3d(V(*s))
    c = a.static_mesh_component
    c.set_static_mesh(load(mesh) if isinstance(mesh, str) else mesh)
    if not collide:
        c.set_collision_profile_name("NoCollision")
        c.set_editor_property("can_ever_affect_navigation", False)
    if not shadow:
        c.set_editor_property("cast_shadow", False)
    return a


def destroy(labels):
    n = 0
    for lb in labels:
        a = by_label(lb)
        if a:
            eas.destroy_actor(a)
            n += 1
        else:
            log("UYARI: silinecek aktor yok: " + lb)
    return n


def comp(actor, name):
    return next((c for c in actor.get_components_by_class(unreal.ActorComponent) if c.get_name() == name), None)


def has_tag(tag):
    return any(tag in [str(t) for t in a.get_editor_property("tags")] for a in actors())


def add_tag(a, tag):
    tags = list(a.get_editor_property("tags"))
    if tag not in [str(t) for t in tags]:
        tags.append(unreal.Name(tag))
        a.set_editor_property("tags", tags)


def tag_start(tag):
    add_tag(next(a for a in actors() if a.get_class().get_name() == "PlayerStart"), tag)


def backup_level():
    dst = MAP + "_Yedek_" + time.strftime("%Y%m%d_%H%M%S")
    if os.environ.get("NLUP_YEDEKSIZ") != "1":
        if not eal.duplicate_asset(MAP, dst):
            raise RuntimeError("yedek alinamadi, level'a dokunulmadi")
        eal.save_asset(dst, False)
        log("Yedek: " + dst)
        if not les.load_level(MAP):
            raise RuntimeError("level yeniden acilamadi")


# ------------------------------------------------------------------ içe aktarma

def run_import(path, dest, name, options=None):
    t = unreal.AssetImportTask()
    for k, v in (("filename", path), ("destination_path", dest), ("destination_name", name), ("automated", True),
                 ("replace_existing", True), ("save", False)):
        t.set_editor_property(k, v)
    if options:
        t.set_editor_property("options", options)
    at.import_asset_tasks([t])
    return load(dest + "/" + name)


def import_tex(name, size=0):
    """TexGercek içindeki T_MLR_* dokusu: _C renk, _N normal (DirectX)."""
    path = DATA + "/Textures/" + name
    t = run_import(os.path.join(ART_DIR, "TexGercek", name + ".png"), DATA + "/Textures", name)
    if name.endswith("_N"):
        t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        t.set_editor_property("srgb", False)
        t.set_editor_property("flip_green_channel", False)
    if size:
        t.set_editor_property("max_texture_size", size)
    eal.save_loaded_asset(t)
    return load(path)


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


def custom(m, code, inputs, x, y, floats=3):
    kinds = {1: unreal.CustomMaterialOutputType.CMOT_FLOAT1, 3: unreal.CustomMaterialOutputType.CMOT_FLOAT3,
             4: unreal.CustomMaterialOutputType.CMOT_FLOAT4}
    c = expr(m, unreal.MaterialExpressionCustom, x, y, code=code, output_type=kinds[floats])
    ins = []
    for nm, _ in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", nm)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    for nm, src in inputs:
        link(src, "", c, nm)
    return c


def texobj(m, t, y, x=-1500):
    n = t.get_name().endswith("_N")
    return expr(m, unreal.MaterialExpressionTextureObject, x, y, texture=t,
                sampler_type=ST.SAMPLERTYPE_NORMAL if n else ST.SAMPLERTYPE_COLOR)


def scalar(m, name, value, x, y):
    return expr(m, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=value)


def vector(m, name, rgb, x, y):
    return expr(m, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=unreal.LinearColor(*rgb, 1.0))


def finish(m, instanced=True):
    for u in ("MATUSAGE_NANITE",) + (("MATUSAGE_INSTANCED_STATIC_MESHES",) if instanced else ()):
        soft(u, lambda: mel.set_material_usage(m, getattr(unreal.MaterialUsage, u)))
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def instance(name, master, tex=None, vec=None, sca=None):
    """MainLevel_Data/Materials altında instance; varsa ana malzemesi değiştirilip yeniden ayarlanır."""
    path = DATA + "/Materials/" + name
    mi = unreal.load_asset(path) if eal.does_asset_exist(path) else at.create_asset(
        name, DATA + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.clear_all_material_instance_parameters(mi)
    mel.set_material_instance_parent(mi, master)
    for k, v in (tex or {}).items():
        mel.set_material_instance_texture_parameter_value(mi, k, v)
    for k, v in (vec or {}).items():
        mel.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v, 1.0))
    for k, v in (sca or {}).items():
        mel.set_material_instance_scalar_parameter_value(mi, k, v)
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi


def tint_instance(name, rgb):
    """Kullanıcının modelinin rengini hafifçe çeker (dokuya dokunmaz)."""
    mi = load(DATA + "/Materials/" + name)
    mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(*rgb, 1.0))
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
