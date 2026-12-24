"""MainLevel'de eksik kalan mekanikler: Lurker, gemiyle açılış sahnesi, yol fenerleri + tabela, ev ve depoda toz, hedef yazısı.
Editör KAPALIYKEN: UnrealEditor-Cmd.exe <proje>.uproject -ExecutePythonScript="<tam yol>/Scripts/nl_mainlevel_eksikler.py" -unattended -nullrhi
Tekrar çalıştırılabilir: aktör varsa yenisi konmaz, yalnız ayarları yazılır. Önce level'ı yedekler; elle konan hiçbir aktör taşınmaz.
Yol fenerlerinin yeri oyun başlarken hesaplanır (ANLGuideLanterns, Strict Placement): sokak lambası konursa o çevrede fener dikilmez."""
import os
import sys
import traceback

import unreal

PROJ = os.path.normpath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
sys.path.insert(0, os.path.join(PROJ, "Scripts"))
import nl_mainlevel_ortak as K  # noqa: E402

V = unreal.Vector
F = "MainLevel/Mekanik"
DOCK = V(640.0, 3900.0, 188.0)          # iskele döşemesinin ortası; uzun ekseni +Y (deniz)


def first(cls_name):
    return next((a for a in K.actors() if a.get_class().get_name() == cls_name), None)


def ensure(cls, label, loc):
    a = K.by_label(label) or first(cls.static_class().get_name())
    if a:
        K.log("%s zaten var" % a.get_actor_label())
        return a
    K.log("eklendi: " + label)
    return K.spawn(cls, label, F, loc)


def props(a, **kw):
    a.modify()
    for k, v in kw.items():
        a.set_editor_property(k, v)


def main():
    if unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages():
        raise RuntimeError("acik level'da kaydedilmemis degisiklik var: once kaydet")
    if not K.les.load_level(K.MAP):
        raise RuntimeError("MainLevel acilamadi")
    K.backup_level()                     # level'ı yeniden açar: aktörler bundan SONRA bulunur
    desk, ship = first("NLSecurityDesk"), K.by_label("ML_Gemi")
    if not desk or not ship:
        raise RuntimeError("masa ya da ML_Gemi yok")

    props(desk, objective_text="Get to the house.")
    d = desk.get_actor_location()
    props(ensure(unreal.NLLurker, "NLLurker", (d.x, d.y, d.z - 2000.0)), desk=desk)

    ship.static_mesh_component.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)   # sinematikte gizlenip geri gelir
    props(ensure(unreal.NLIntroDirector, "NLIntroDirector", (DOCK.x, DOCK.y, DOCK.z)),
          dock_center=DOCK, dock_yaw=90.0, dock_half_length=600.0, dock_half_width=400.0, water_z=0.0,
          moored_ship=ship, dock_camera=V(985.0, 3700.0, 345.0))
    props(ensure(unreal.NLGuideLanterns, "NLGuideLanterns", (0.0, 0.0, 0.0)),
          strict_placement=True, sign_text="HOUSE", mask_file="NLPathMask_MainLevel.png", mask_min=-6300.0, mask_size=12600.0,
          spacing=800.0, skip_start=300.0, skip_end=700.0)
    for label, c, ext, dens in (("NLToz_Ev", (470.0, -400.0, 1575.0), V(325.0, 355.0, 148.0), 28.0),
                                ("NLToz_Ev2", (1125.0, -400.0, 1575.0), V(325.0, 355.0, 148.0), 28.0),
                                ("NLToz_Depo", (872.0, 3485.0, 300.0), V(145.0, 145.0, 108.0), 45.0)):
        a = K.by_label(label) or K.spawn(unreal.NLDustVolume, label, F, c)
        props(a, extent=ext, density=dens)
        a.rebuild_now()
    # Depo kapısı NavMesh'te kopuk (dar geçit): iki yanı bağlanır, Sabotajcı ve Koşucu içeri girebilir
    link = ensure(unreal.NavLinkProxy, "NLDepo_KapiGecidi", (700.0, 3483.0, 190.0))
    nl = unreal.NavigationLink()
    nl.set_editor_property("left", V(80.0, 0.0, 0.0))
    nl.set_editor_property("right", V(-80.0, 0.0, 0.0))
    nl.set_editor_property("direction", unreal.NavLinkDirection.BOTH_WAYS)
    props(link, point_links=[nl])
    K.log("Kaydedildi: %s" % K.les.save_current_level())


try:
    main()
except Exception:
    unreal.log_error("[NLUP] HATA:\n" + traceback.format_exc())
unreal.SystemLibrary.quit_editor()
