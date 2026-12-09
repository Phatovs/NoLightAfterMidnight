# No Light After Midnight - Duvar lamba anahtarı: malzemeleri oluşturur, modelleri içe aktarır
# Önce: blender.exe -b --factory-startup --python Scripts/blender_wallswitch.py -- <proje>/Saved/NLProps
# Çalıştırma (editör kapalıyken): UnrealEditor-Cmd.exe <uproject> -ExecutePythonScript="<tam yol>\Scripts\nl_import_wallswitch.py" -unattended -nullrhi
# (Malzemeler nl_env_materials.py'de de tanımlı; bu script master'ları yeniden kurmadan sadece bu ikisini yapar.)
import os
import unreal

MAT = "/Game/Environment/Materials"
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
LOG = []


def instance(name, parent, textures=None, scalars=None, vectors=None):
    path = MAT + "/" + name
    mi = unreal.load_asset(path) if eal.does_asset_exist(path) else at.create_asset(name, MAT, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", unreal.load_asset(MAT + "/" + parent))
    for k, v in (textures or {}).items():
        mel.set_material_instance_texture_parameter_value(mi, k, unreal.load_asset("/Game/Environment/Textures/" + v))
    for k, v in (scalars or {}).items():
        mel.set_material_instance_scalar_parameter_value(mi, k, v)
    for k, v in (vectors or {}).items():
        mel.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(v[0], v[1], v[2], 1))
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    LOG.append("MI " + name)


instance("MI_NL_SwitchBlack", "M_NL_Surface", {"BaseTex": "T_NL_Plaster_C", "NormalTex": "T_NL_Plaster_N"},
         {"Roughness": 0.62, "UVScale": 4.0, "NormalStrength": 0.15}, {"Tint": (0.035, 0.035, 0.037)})
instance("MI_NL_SwitchLed", "M_NL_Glow", scalars={"Intensity": 0.4}, vectors={"Color": (1.0, 0.95, 0.85)})
open(os.path.join(unreal.Paths.project_saved_dir(), "NLWallSwitch.log"), "w", encoding="utf-8").write("\n".join(LOG))

os.environ["NL_MODELS"] = "SM_NL_WallSwitchPlate,SM_NL_WallSwitchRocker"
os.environ["NL_SKIP_LEVEL"] = "1"
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "nl_import_models.py"), encoding="utf-8").read())
# Model sonuçları Saved/NLImport.log dosyasında
