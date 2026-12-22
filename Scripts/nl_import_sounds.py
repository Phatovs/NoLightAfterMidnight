# Content/Audio/NL altındaki .wav dosyalarını aynı adlı SoundWave assetlerine içe aktarır.
# Var olan asset aynı yolda güncellenir, referanslar bozulmaz. *_loop adlılar döngüye alınır.
# Editörde: Tools > Execute Python Script > Scripts/nl_import_sounds.py
# Sadece bazıları için: NL_SOUNDS=ad1,ad2
import os

import unreal

DEST = "/Game/Audio/NL"
SRC_DIR = os.path.join(unreal.Paths.project_content_dir(), "Audio", "NL")

_only = [s.strip() for s in os.environ.get("NL_SOUNDS", "").split(",") if s.strip()]
names = sorted(f[:-4] for f in os.listdir(SRC_DIR) if f.lower().endswith(".wav"))
if _only:
    names = [n for n in names if n in _only]

tasks = []
for name in names:
    t = unreal.AssetImportTask()
    t.filename = os.path.join(SRC_DIR, name + ".wav")
    t.destination_path = DEST
    t.destination_name = name
    t.automated = True
    t.replace_existing = True
    t.save = True
    tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

lines = []
for name in names:
    a = unreal.load_asset(DEST + "/" + name)
    if a:
        a.set_editor_property("looping", name.endswith("_loop"))
        unreal.EditorAssetLibrary.save_loaded_asset(a)
    lines.append("%s: %s (%.2fs)" % (name, "OK" if a else "MISSING", a.get_editor_property("duration") if a else 0))
with open(os.path.join(unreal.Paths.project_saved_dir(), "NLImportSounds.log"), "w", encoding="utf-8") as f:
    f.write("\n".join(lines))
unreal.log("NL sounds imported: %d" % len(names))
