# No Light After Midnight - Lvl_Ada_Art: 8 güvenlik kamerasından 5'e (kamera ekranındaki haritaya göre)
# Harita (masadan bakınca): CAM01 masanın önü, CAM02 ve CAM03 daha ileride, CAM04 masanın yanı, CAM05 masanın arkası.
# Kalan 3 kamera level'den silinir; masanın kamera listesi yeni sırayla kurulur, adları Cam01..Cam05 olur.
# Çalıştırma (editör kapalıyken):
#   UnrealEditor-Cmd.exe <uproject> -ExecutePythonScript="<tam yol>\Scripts\nl_cameras_five.py" -unattended -nullrhi
import os

import unreal

LEVEL = "/Game/Levels/Lvl_Ada_Art"
# Harita sırası: yer adı (LocationLabel) ile seçilir
ORDER = ["CROSSROADS", "FUEL DEPOT", "DOCK", "WEST PATH", "LIGHTHOUSE GATE"]

les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les.load_level(LEVEL)
out = []

actors = eas.get_all_level_actors()
desk = next((a for a in actors if a.get_class().get_name() == "NLSecurityDesk"), None)
cams = [a for a in actors if a.get_class().get_name() == "NLSecurityCamera"]
by_label = {str(c.get_editor_property("location_label")).upper(): c for c in cams}

chosen = [by_label[n] for n in ORDER if n in by_label]
if desk and len(chosen) == len(ORDER):
    for c in cams:
        if c not in chosen:
            out.append("Silindi: %s (%s)" % (c.get_actor_label(), c.get_editor_property("location_label")))
            eas.destroy_actor(c)
    for i, c in enumerate(chosen):
        c.set_actor_label("NLSecurityCamera_%02d" % (i + 1))
        c.set_editor_property("camera_name", "Cam%02d" % (i + 1))
        out.append("CAM%02d = %s" % (i + 1, c.get_editor_property("location_label")))
    desk.set_editor_property("cameras", chosen)
    out.append("Kaydedildi: %s" % les.save_current_level())
else:
    out.append("HATA: masa ya da kameralar bulunamadi (%s)" % sorted(by_label))

open(os.path.join(unreal.Paths.project_saved_dir(), "NLCamerasFive.log"), "w").write("\n".join(out))
unreal.SystemLibrary.quit_editor()
