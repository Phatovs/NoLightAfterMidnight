# No Light After Midnight - MainLevel'ı yerinde geliştirir: düzgün modeller, cam ve perdeler, gerçekçi doğa, mekanikler
# Level baştan KURULMAZ: var olan aktörler yerinde kalır ya da mesh'i değişir; elle taşınan / eklenen aktörlere dokunulmaz.
#
# Girdi:
#   /Game/Levels/MainLevel (nl_build_mainlevel.py'nin kurduğu, sonra elle düzenlenmiş level)
#   Saved/NLMainLevel/FBX        : SM_tezgah2, SM_pencere2_2, SM_kapi_Kanat, SM_ML_WindowPane (yüzeyleri ve camı düzeltilmiş)
#   Saved/NLMainLevel/TexGercek  : Scripts/mainlevel_realistic_textures.py çıktısı
#   SourceArt/MainLevel          : ml_layout.json (patikalar), ML_Height.r16, fener_carpisma.json
#   IslandBlockout/V4 ve PN_interactiveSpruceForest modelleri YALNIZ başvurulur, hiçbiri değiştirilmez.
#
# Çalıştırma (editör KAPALIYKEN):
#   UnrealEditor-Cmd.exe NoLightAfterMidnight.uproject -ExecutePythonScript="<tam yol>\Scripts\nl_upgrade_mainlevel.py" -unattended -nullrhi
# İşi bitmiş level'da hiçbir şey yapmadan durur. Yeniden uygulamak için: nl_build_mainlevel.py'nin kurduğu hali
# (Content/Levels/MainLevel_Yedek_<tarih>) MainLevel olarak geri koyup çalıştırın.
# Kayıt: Saved/NLMainLevelUpgrade.log
import json
import math
import os
import random
import struct
import sys
import time
import traceback
import zlib

import unreal

PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
sys.path.insert(0, os.path.join(PROJ, "Scripts"))
import nl_mainlevel_ortak as K  # noqa: E402  (ortak yardımcılar)
import nl_mainlevel_doga as DOGA  # noqa: E402
import nl_mainlevel_mekanik as MEK  # noqa: E402

DONE = "NL_MainLevel_Gercekci"


def main():
    if unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages():
        raise RuntimeError("acik level'da kaydedilmemis degisiklik var: once kaydet")
    if not K.les.load_level(K.MAP):
        raise RuntimeError("MainLevel acilamadi")
    if K.has_tag(DONE):
        K.log("MainLevel zaten gelistirilmis, dokunulmadi")
        return
    K.backup_level()
    L = json.load(open(os.path.join(K.SRC_DIR, "ml_layout.json"), encoding="utf-8"))
    import nl_mainlevel_ev as EV
    EV.run(L)
    DOGA.run(L)
    MEK.run(L)
    K.tag_start(DONE)
    if not K.les.save_current_level():
        raise RuntimeError("level kaydedilemedi")
    K.log("TAMAM")


try:
    main()
except Exception:
    K.log("HATA:\n" + traceback.format_exc())
    unreal.log_error("[NLUP] basarisiz, level kaydedilmedi")
with open(os.path.join(PROJ, "Saved", "NLMainLevelUpgrade.log"), "w", encoding="utf-8") as f:
    f.write("\n".join(K.LOG))
if "-unattended" in unreal.SystemLibrary.get_command_line().lower():
    unreal.SystemLibrary.quit_editor()
