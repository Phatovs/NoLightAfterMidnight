"""Buzdolabının dokularının kopyasında, silinen dikey kulpun kapıda bıraktığı izleri siler (V4 dokularına dokunulmaz).
  python Scripts/mainlevel_buzdolabi_dokusu.py <V4 Renk.png> <V4 Normal.png> <SourceArt/MainLevel/Eskitme>
Çıktı: T_ML_Buzdolabi_Kapi_C / _N / _ORM / _W. İzin yerine kapının 25 model birimi yukarısındaki temiz boya gelir."""
import os
import sys

import numpy as np
from PIL import Image, ImageFilter

COL, NRM, ART = sys.argv[1:4]
UP = 0.25                                                                 # modelde yukarı kaydırma


def box(x0, x1, z0, z1, X, Z):
    return (X > x0) & (X < x1) & (Z > z0) & (Z < z1)


for src, out in ((COL, "C"), (NRM, "N"), (os.path.join(ART, "T_ML_Buzdolabi_ORM.png"), "ORM"), (os.path.join(ART, "T_Buzdolabi_W.png"), "W")):
    a = np.asarray(Image.open(src).convert("RGB")).astype(float)
    n = a.shape[0]
    u, v = (np.arange(n) + .5) / n, 1 - (np.arange(n) + .5) / n
    X, Z = np.meshgrid((u - .796791) / .53767, (v - .226415) / .538386)   # kapının düz yüzü: UV -> model konumu
    m = box(.002, .056, -.1, .152, X, Z) | box(-.045, .056, -.1, .03, X, Z) | box(-.045, .056, .095, .152, X, Z)
    m = np.asarray(Image.fromarray((m * 255).astype("uint8")).filter(ImageFilter.GaussianBlur(n * .0022))).astype(float)[..., None] / 255
    clean = np.roll(a, int(round(UP * .538386 * n)), axis=0)
    Image.fromarray(np.clip(a * (1 - m) + clean * m + .5, 0, 255).astype("uint8")).save(os.path.join(ART, "T_ML_Buzdolabi_Kapi_%s.png" % out))
