"""MainLevel, küçük mutfak düzeltmesi: lavabonun ortasındaki siyah levha ve buzdolabının dikey kulpu.
Editör KAPALIYKEN: UnrealEditor-Cmd.exe <proje>.uproject -ExecutePythonScript="<tam yol>/Scripts/nl_mainlevel_ev4.py" -unattended -nullrhi
Tekrar çalıştırılabilir. Önce level'ı yedekler; aktörlerin yeri, boyu ve malzemesi değişmez, V4 modeline dokunulmaz.
Modeller: blender_mainlevel_mutfak.py (evye), blender_mainlevel_buzdolabi.py (buzdolabı); dokusu: mainlevel_buzdolabi_dokusu.py."""
import os
import sys
import traceback

import unreal

PROJ = os.path.normpath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
sys.path.insert(0, os.path.join(PROJ, "Scripts"))
import nl_mainlevel_ortak as K  # noqa: E402
from nl_mainlevel_ev2 import ART, MUT, import_mesh  # noqa: E402
from nl_mainlevel_ev3 import ART as WEAR_ART, tex_import  # noqa: E402


def main():
    if unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages():
        raise RuntimeError("acik level'da kaydedilmemis degisiklik var: once kaydet")
    if not K.les.load_level(K.MAP):
        raise RuntimeError("MainLevel acilamadi")
    K.backup_level()
    old = {str(s.get_editor_property("material_slot_name")): s.get_editor_property("material_interface")
           for s in K.load(MUT + "/SM_MLK_Evye").get_editor_property("static_materials")}
    import_mesh(ART, "SM_MLK_Evye", MUT, old)
    mi = K.load(K.DATA + "/Materials/MI_ML_Buzdolabi")                      # izleri silinmiş doku kopyaları, ayarlar aynı
    for par, kind in (("BaseColor", "C"), ("Normal", "N"), ("ORM", "ORM"), ("WearMask", "W")):
        t = tex_import("T_ML_Buzdolabi_Kapi_%s.png" % kind, WEAR_ART, "M" if kind in ("ORM", "W") else kind, 512 if kind == "W" else 0)
        K.mel.set_material_instance_texture_parameter_value(mi, par, t)
    K.mel.update_material_instance(mi)
    K.eal.save_loaded_asset(mi)
    fridge = import_mesh(ART, "SM_ML_Buzdolabi", MUT, {None: mi})
    n = 0
    for a, _ in K.with_mesh("SM_Mutfak_Buzdolabi"):
        c = a.static_mesh_component
        mat = c.get_material(0)                                            # elle verilen malzeme korunur
        c.set_static_mesh(fridge)
        c.set_material(0, mat)
        n += 1
    for pre in ("SM_ML_Buzdolabi", "SM_MLK_Evye"):
        for a, m in K.with_mesh(pre):
            p = a.get_actor_location()
            K.log("%s: %s (%.0f, %.0f, %.0f) %s" % (a.get_actor_label(), m, p.x, p.y, p.z, a.static_mesh_component.get_material(0).get_name()))
    K.log("Buzdolabi: %d aktor degisti. Kaydedildi: %s" % (n, K.les.save_current_level()))


try:
    main()
except Exception:
    unreal.log_error("[NLUP] HATA:\n" + traceback.format_exc())
