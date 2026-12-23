# No Light After Midnight - Lurker'ı (kamera köşelerinde beliren yaratık) level'lere koyar
# Masanın yanına bir tane ANLLurker konur (kendi yerini kameralara göre kendisi seçer; masayı kendisi bulur).
# Level'de zaten varsa dokunulmaz. Showcase'i yeniden kurmak (nl_build_showcase.py) Art'taki Lurker'ı korur.
# Çalıştırma (editör kapalıyken):
#   UnrealEditor-Cmd.exe <uproject> -ExecutePythonScript="<tam yol>\Scripts\nl_place_lurker.py" -unattended -nullrhi
import os

import unreal

LEVELS = ["/Game/Levels/Lvl_Ada_Art", "/Game/Levels/MechanicsShowcase"]

les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
cls = unreal.load_class(None, "/Script/NoLightAfterMidnight.NLLurker")
out = []
for level in LEVELS:
    if not unreal.EditorAssetLibrary.does_asset_exist(level):
        continue
    les.load_level(level)
    actors = eas.get_all_level_actors()
    if any(a.get_class().get_name() == "NLLurker" for a in actors):
        out.append("%s: zaten var" % level)
        continue
    desk = next((a for a in actors if a.get_class().get_name() == "NLSecurityDesk"), None)
    loc = desk.get_actor_location() + unreal.Vector(0, 0, -2000) if desk else unreal.Vector(0, 0, -2000)
    lurker = eas.spawn_actor_from_class(cls, loc, unreal.Rotator(0, 0, 0))
    lurker.set_actor_label("NLLurker")
    if desk:
        lurker.set_editor_property("desk", desk)
    out.append("%s: eklendi, kaydedildi=%s" % (level, les.save_current_level()))
open(os.path.join(unreal.Paths.project_saved_dir(), "NLPlaceLurker.log"), "w").write("\n".join(out))
unreal.SystemLibrary.quit_editor()
