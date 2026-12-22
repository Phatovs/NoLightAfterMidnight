# Onaylanan "güvenli" temizlik (A grubu). Editörde: Tools > Execute Python Script.
# Silmeden önce her assetin başka bir yerden kullanılıp kullanılmadığına bakar;
# kullanılıyorsa onu silmez ve Saved/NLCleanup.log'a yazar. Önce sadece denemek için: NL_DRY_RUN=1
import os

import unreal

DRY = os.environ.get("NL_DRY_RUN", "") == "1"
FOLDERS = ["/Game/FPSAnimationTest", "/Game/Input/Touch"]
EMPTY_DIRS = ["Collections", os.path.join("Developers", "yveif", "Collections")]
ZIP = os.path.join(unreal.Paths.project_dir(), "Claude outputs", "NLMechanics.zip")

reg = unreal.AssetRegistryHelpers.get_asset_registry()
opts = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True)

targets = []
for f in FOLDERS:
    targets += [str(p).split(".")[0] for p in unreal.EditorAssetLibrary.list_assets(f, recursive=True)]
tset = set(targets)

log, blocked = [], set()
for pkg in targets:
    refs = reg.get_referencers(pkg, opts) or []
    outside = [str(r) for r in refs if str(r) not in tset and not str(r).startswith("/Script/")]
    if outside:
        blocked.add(pkg)
        log.append("KALDI %s <- %s" % (pkg, ", ".join(outside)))

for pkg in targets:
    if pkg in blocked:
        continue
    ok = True if DRY else unreal.EditorAssetLibrary.delete_asset(pkg)
    log.append("%s %s" % ("SILINECEK" if DRY else ("SILINDI" if ok else "HATA"), pkg))

if not blocked and not DRY:
    for f in FOLDERS:
        unreal.EditorAssetLibrary.delete_directory(f)

content = unreal.Paths.project_content_dir()
for d in EMPTY_DIRS:
    p = os.path.join(content, d)
    if os.path.isdir(p) and not os.listdir(p):
        if not DRY:
            os.rmdir(p)
        log.append("%s klasör %s" % ("SILINECEK" if DRY else "SILINDI", p))
    elif os.path.isdir(p):
        log.append("KALDI klasör boş değil: %s" % p)

if os.path.exists(ZIP):
    if not DRY:
        os.remove(ZIP)
        zdir = os.path.dirname(ZIP)
        if not os.listdir(zdir):
            os.rmdir(zdir)
    log.append("%s %s" % ("SILINECEK" if DRY else "SILINDI", ZIP))

with open(os.path.join(unreal.Paths.project_saved_dir(), "NLCleanup.log"), "w", encoding="utf-8") as fh:
    fh.write("\n".join(log))
unreal.log("NL cleanup: %d satır, %d asset kullanıldığı için kaldı" % (len(log), len(blocked)))
