# No Light After Midnight - Duvar lamba anahtarı (kare, mat siyah, tek tuşlu rocker)
# Çalıştırma: blender.exe -b --factory-startup --python Scripts/blender_wallswitch.py -- <çıktı klasörü>
# Çıktı (Unreal cm, ön yüz +X = odaya bakar, orijin = duvar yüzeyi, kutunun ortası):
#   SM_NL_WallSwitchPlate  : 8.6 x 8.6 cm çerçeve + içte gömme yuva. X 0..1.25
#   SM_NL_WallSwitchRocker : 5.8 x 5.8 cm tuş, orijin = arka yüzün ortası (C++ Y ekseninde eğer).
#                            Üstte ince LED çizgisi (malzeme slotu MI_NL_SwitchLed, C++ yakar/söndürür)
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
from blender_nl_common import *  # noqa

reset()
OUT = out_dir("wallswitch_out")
B, LED = "MI_NL_SwitchBlack", "MI_NL_SwitchLed"

# ------------------------------------------------------------------ çerçeve
P = []
P.append(box("plate", (0.0, -4.3, -4.3), (0.85, 4.3, 4.3), B, 0.22, segs=3))
# İçteki gömme yuvanın kenarları (tuşun etrafında ince oluk)
for (lo, hi) in (((0.85, -3.25, 2.95), (1.25, 3.25, 3.25)),
                 ((0.85, -3.25, -3.25), (1.25, 3.25, -2.95)),
                 ((0.85, -3.25, -2.95), (1.25, -2.95, 2.95)),
                 ((0.85, 2.95, -2.95), (1.25, 3.25, 2.95))):
    P.append(box("rim", lo, hi, B, 0.08, segs=2))
plate = join("SM_NL_WallSwitchPlate", P, uv_size=0.1)
export(plate, OUT)

# ------------------------------------------------------------------ tuş
R = []
R.append(box("rocker", (0.0, -2.88, -2.88), (0.75, 2.88, 2.88), B, 0.18, segs=3))
# Üstte LED çizgisi
R.append(box("led", (0.72, -0.48, 2.05), (0.8, 0.48, 2.2), LED, 0.03))
rocker = join("SM_NL_WallSwitchRocker", R, uv_size=0.1)
export(rocker, OUT)
