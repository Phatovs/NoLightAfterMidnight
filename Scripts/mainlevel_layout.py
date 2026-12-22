# No Light After Midnight - MainLevel yerleşimi: arazi yüksekliği, patika maskesi ve bütün aktörlerin yeri
# Çalıştırma: python Scripts/mainlevel_layout.py <models.json> <çıktı klasörü>        (numpy + Pillow)
# Çıktı: ML_Height.r16 (253 x 253), T_ML_PathMask.png, ml_layout.json (Unreal: cm, derece)
#
# Koordinat: metre, x doğu, y kuzey, z yukarı, deniz z = 0. Unreal'a yazarken (x, -y, z) * 100 ve yaw = -açı.
# Ölçü: oyuncu kapsülü r 40 cm, boy 192 cm, basamak 45 cm. Ada yaklaşık 80 x 70 m, plato 14 m.
import json
import math
import os
import random
import sys

import numpy as np
from PIL import Image

MODELS = json.load(open(sys.argv[1]))
KIT = json.load(open(os.path.join(os.path.dirname(sys.argv[1]), "kit.json")))      # blender_mainlevel_kit.py: modül sınırları
CLIFF_C_H = 4.0
OUT = sys.argv[2]
os.makedirs(OUT, exist_ok=True)
rng = random.Random(1912)
N, STEP, HALF, ZSCALE = 253, 0.5, 63.0, 20.0
TOP = 14.0                       # plato
SEA_FLOOR = -4.0
ACT = []                         # yerleştirilen aktörler
rad = math.radians


def put(mesh, x, y, z, yaw=0.0, folder="Cevre", scale=1.0, label=None, **kw):
    s = scale if isinstance(scale, (list, tuple)) else (scale,) * 3
    ACT.append(dict(mesh=mesh, x=x, y=y, z=z, yaw=yaw, folder=folder, scale=list(s), label=label, **kw))


def turn(x, y, deg):
    c, s = math.cos(rad(deg)), math.sin(rad(deg))
    return x * c - y * s, x * s + y * c


# ------------------------------------------------------------------ ana noktalar
HOUSE = (8.0, 4.0)               # ev: ön kapı güneye, büyük pencere batıya (fenere), arka kapı kuzeye bakar
LH, LH_YAW = (-13.5, 8.5), -35.0 # deniz feneri, kapısı güneydoğuya
GEN = (9.5, 27.5)                # jeneratör düzlüğü
DECK = 1.84                      # iskele üst yüzü
STAIR_TOP = (3.4, -27.0)

# Evden çıkan 3 patika ve onları bağlayan yollar (genişlik m)
PATHS = {
    "A_BuyukPencere": (1.7, [(0.3, 4.0), (-3.0, 3.4), (-6.5, 4.0), (-9.4, 5.6)]),
    "B_OnKapi": (1.8, [(8.0, -1.0), (7.4, -5.0), (4.6, -11.0), (0.8, -17.0), (1.6, -22.0), (3.4, -25.4)]),
    "C_ArkaKapi": (1.7, [(8.0, 9.0), (8.6, 12.5), (6.4, 17.0), (8.4, 21.5), (9.4, 24.6)]),
    "Fener_Baglanti": (1.4, [(5.6, -8.6), (0.5, -5.0), (-5.0, 0.4), (-9.4, 5.6)]),
    "Orman_Bati": (1.2, [(-6.5, 4.0), (-7.0, 10.0), (-7.5, 16.0), (-1.5, 20.5), (8.4, 21.5)]),
    "Orman_Dogu": (1.2, [(9.4, 24.6), (17.5, 21.0), (22.0, 12.0), (20.5, 2.5), (14.0, -5.0), (7.4, -5.0)]),
}


def spline(pts, step=0.4):
    """Catmull-Rom ile yumuşatılmış nokta dizisi."""
    P = [pts[0]] + list(pts) + [pts[-1]]
    out = []
    for i in range(1, len(P) - 2):
        a, b, c, d = (np.array(P[i + k - 1], float) for k in range(4))
        n = max(2, int(np.linalg.norm(c - b) / step))
        for t in np.linspace(0, 1, n, endpoint=False):
            out.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    out.append(np.array(P[-2], float))
    return np.array(out)


CURVE = {k: (w, spline(p)) for k, (w, p) in PATHS.items()}

# ------------------------------------------------------------------ arazi


def island_radius(a):
    """Kıyı çizgisi (platonun dış kenarı), açıya göre."""
    r = 38.5 + 1.8 * np.sin(2 * a + 0.6) + 1.5 * np.sin(3 * a + 2.1) + 0.9 * np.sin(5 * a + 0.4) + 0.6 * np.sin(9 * a)
    d = np.angle(np.exp(1j * (a + math.pi / 2)))
    return r + (30.2 - r) * np.exp(-(d / 0.42) ** 2)     # güneyde iskele koyu


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def fbm(seed, X, Y, freq, octaves=4):
    g = np.random.default_rng(seed)
    out, amp = np.zeros_like(X), 0.5
    for o in range(octaves):
        T = g.random((64, 64))
        u, v = X * freq * 2 ** o + 200, Y * freq * 2 ** o + 200
        i, j = np.floor(u).astype(int), np.floor(v).astype(int)
        fu, fv = smooth(0, 1, u - i), smooth(0, 1, v - j)
        q = lambda a, b: T[(j + b) % 64, (i + a) % 64]
        out += amp * ((q(0, 0) * (1 - fu) + q(1, 0) * fu) * (1 - fv) + (q(0, 1) * (1 - fu) + q(1, 1) * fu) * fv - 0.5)
        amp *= 0.5
    return out


gx = np.linspace(-HALF, HALF, N)
X, Y = np.meshgrid(gx, gx[::-1])                  # satır 0 kuzey: Unreal'da en küçük Y
inside = island_radius(np.arctan2(Y, X)) - np.hypot(X, Y)
EDGE = 3.0                                        # yalıyar bu kadar yatay mesafede iner
hill = TOP + 1.7 * fbm(3, X, Y, 0.07) + 1.6 * smooth(14, 30, Y) - 3.2 * smooth(19, 34, X + 0.25 * Y)


def pad(H, cx, cy, hx, hy, blend, z=TOP, ang=0.0):
    dx, dy = X - cx, Y - cy
    c, s = math.cos(rad(-ang)), math.sin(rad(-ang))
    dx, dy = dx * c - dy * s, dx * s + dy * c
    d = np.hypot(np.maximum(np.abs(dx) - hx, 0), np.maximum(np.abs(dy) - hy, 0))
    w = 1 - smooth(0, blend, d)
    return H * (1 - w) + z * w


hill = pad(hill, 8, 4, 8.6, 6.6, 4)
hill = pad(hill, LH[0], LH[1], 4.8, 4.8, 4)
hill = pad(hill, GEN[0], GEN[1], 3.6, 3.0, 3, z=14.6)
hill = pad(hill, 2.0, -25.2, 5.5, 1.6, 4)
mask = np.zeros_like(X)
for w, C in CURVE.values():
    d2 = np.min(np.hypot(X[..., None] - C[None, None, :, 0], Y[..., None] - C[None, None, :, 1]), -1)
    hill -= 0.10 * (1 - smooth(w * 0.3, w * 0.75, d2))      # patika hafif çökük
cliff_t = smooth(0.0, EDGE, inside)
low = np.where(inside < 0, np.maximum(-1.2 + inside * 0.7, SEA_FLOOR), -1.2)
rough = 1.4 * fbm(8, X, Y, 0.35)
Z = low + (hill - low) * cliff_t + rough * cliff_t * (1 - cliff_t) * 4
# Uçurum merdiveninin altı: her kuşak kendi merdiveninin altında kalan teras
terr = np.select([Y > -26.2, Y > -29.0, Y > -31.0, Y > -33.0, Y > -35.2], [Z, 10.3, 7.2, 4.2, 1.0], SEA_FLOOR)
wz = 1 - smooth(5.4, 8.0, np.abs(X - 0.0))
Z = np.where(Y > -26.2, Z, Z * (1 - wz) + np.minimum(terr, np.maximum(Z, terr)) * wz)
dock = (X > 1.0) & (X < 12.0) & (Y < -33.0)
Z = np.where(dock, np.minimum(Z, 0.9 - 2.5 * smooth(-33, -36, Y)), Z)
Z = np.clip(Z, -9, 40)


def ground(x, y):
    u, v = (x + HALF) / STEP, (HALF - y) / STEP
    i, j = int(np.clip(u, 0, N - 2)), int(np.clip(v, 0, N - 2))
    fu, fv = u - i, v - j
    return float((Z[j, i] * (1 - fu) + Z[j, i + 1] * fu) * (1 - fv) + (Z[j + 1, i] * (1 - fu) + Z[j + 1, i + 1] * fu) * fv)


raw = np.clip(np.round(32768 + Z * 100 * 128 / ZSCALE), 0, 65535).astype("<u2")
raw.tofile(os.path.join(OUT, "ML_Height.r16"))

# Patika maskesi: 1024 px, kenarı gürültüyle bozulmuş
M = 1024
mx = np.linspace(-HALF, HALF, M)
MX, MY = np.meshgrid(mx, mx[::-1])
edge = 0.55 * fbm(21, MX, MY, 0.9, 5) + 0.35 * fbm(22, MX, MY, 0.25, 3)
pm = np.zeros_like(MX)
for w, C in CURVE.values():
    d = np.full_like(MX, 99.0)
    for c in C[::2]:
        x0, x1 = np.searchsorted(mx, (c[0] - 3, c[0] + 3))
        y0, y1 = M - np.searchsorted(mx, c[1] + 3), M - np.searchsorted(mx, c[1] - 3)
        s = np.s_[max(y0, 0):y1, x0:x1]
        d[s] = np.minimum(d[s], np.hypot(MX[s] - c[0], MY[s] - c[1]))
    pm = np.maximum(pm, 1 - smooth(w * 0.36, w * 0.72, d + edge))
for cx, cy, r in ((GEN[0], GEN[1] - 0.5, 3.6), (LH[0] + 3.6, LH[1] - 2.6, 2.4), (3.0, -25.6, 1.9)):
    pm = np.maximum(pm, 1 - smooth(r * 0.75, r * 1.05, np.hypot(MX - cx, MY - cy) + edge))
Image.fromarray((pm * 255).astype(np.uint8)).save(os.path.join(OUT, "T_ML_PathMask.png"))

# ------------------------------------------------------------------ ev
# Kullanıcının modelleri dosyalarında zaten birbirine göre duruyor (parçalar dağıtılmış). Aynı koordinatlar kullanılır,
# yalnız dağıtılmış parçalar (kapı, pencere, çatı, tezgah) duvardaki boşluğuna geri itilir.
HC = (18.906, -3.703)            # evin model koordinatındaki ortası
HZ = TOP + 0.22 + 0.409          # model zemini (-0.409) platonun 22 cm üstünde
FLOOR = -0.409


def house(name, dx=0.0, dy=0.0, dz=0.0, at=None, yaw=0.0, back=False, folder="Ev", mesh=None, **kw):
    """Model koordinatından dünyaya: 90 derece döner (ön kapı güneye). back: evin ortasına göre 180 derece döndür."""
    p = at or [a + b for a, b in zip(MODELS[name]["pivot"], (dx, dy, dz))]
    lx, ly = p[0] - HC[0], p[1] - HC[1]
    if back:
        lx, ly = -lx, -ly
    wx, wy = turn(lx, ly, 90)
    put(mesh or name, HOUSE[0] + wx, HOUSE[1] + wy, HZ + p[2], (90 + (180 if back else 0) + yaw) % 360, folder, **kw)


WALL2 = -8.018                   # ikinci duvar2: kapının öbür yanı
house("Zemin")
house("Tavan")
# Dört duvarın hepsi kullanıcının modelleri: kısa kenarlarda duvar1 + pencere1_2, uzun kenarlarda ikişer duvar2 + pencere2_2
for tag, back in (("BuyukPencere", False), ("Yatak", True)):
    house("duvar1", back=back, label="duvar1_" + tag)
    house("pencere1_2", dy=-1.367, back=back)
    house(None, at=(18.911, 2.846, 0.627), back=back, mesh="SM_ML_WindowPane")
for tag, back in (("On", False), ("Arka", True)):
    house("kapi_Kasa", dx=3.152, back=back, label="kapi_Kasa_" + tag)
    lf = MODELS["kapi_Kanat"]["pivot"]
    house("kapi_Kanat", at=(lf[0] + 3.152, lf[1], lf[2]), yaw=90, back=back, label="kapi_Kanat_" + tag, door=95.0, folder="Ev/Kapilar")
for dy in (0, WALL2):
    for back in (False, True):
        house("duvar2", dx=0.008, dy=dy, back=back)       # duvar1 ucuna tam değsin (dosyada 7 mm boşluk var)
        house("pencere2_2", dx=1.091, dy=dy, back=back)
house("cati", dx=-0.12, dy=0.127, dz=2.351 - MODELS["cati"]["pivot"][2])
house(None, at=(19.6, -6.4, 3.75), mesh="SM_ML_Chimney")
for i in range(7):
    y = -10.466 + 13.526 / 7 * (i + 0.5)
    for x in (15.26, 22.55):
        house(None, at=(x, y, -0.45), yaw=90, mesh="SM_ML_Foundation_200", scale=(0.967, 1, 1), folder="Ev/Temel")
for i in range(4):
    x = 15.01 + 7.79 / 4 * (i + 0.5)
    for y in (2.90, -10.31):
        house(None, at=(x, y, -0.451), mesh="SM_ML_Foundation_200", scale=(0.974, 1, 1), folder="Ev/Temel")
house(None, at=(14.45, -3.706, -0.575), yaw=-90, mesh="SM_ML_DoorStep")
house(None, at=(14.45, -3.700, -0.575), yaw=-90, back=True, mesh="SM_ML_DoorStep")

F = "Ev/Esya"
house("tezgah2", dz=FLOOR - MODELS["tezgah2"]["pivot"][2], folder=F)
house("yatak", dx=-0.09, folder=F)                    # dosyadaki yerinde 8 cm duvarın içinde kalıyor
for n in ("cekmeceliraf", "TavanIsigi"):
    house(n, folder=F)
house("TavanIsigi", dy=-5.2, folder=F)
for dz in (0.0, -0.363, -0.695):
    house("cekmecelirafcekmece", dz=dz, folder=F)
house("Dolap1", folder=F)                            # büyük pencerenin iki yanında dolap
house("Dolap1Kapak", dy=1.033, folder=F)
house("Dolap1", dx=4.76, folder=F)                   # ikinci dolap köşedeki küçük pencereyi kapatmaz
house("Dolap2Kapak", dx=-1.109, dy=0.527, folder=F)
# Kitaplık ön duvarda, pencere ile dolap arasında (camların önü boş kalsın)
rp = MODELS["raf"]["pivot"]
for n in ("raf", "kitap1", "kitap2"):
    q = MODELS[n]["pivot"]
    house(n, at=(15.62 + q[1] - rp[1], 0.32 - (q[0] - rp[0]), q[2]), yaw=-90, folder=F)
# Güvenlik masası büyük pencerenin önünde: oturan kişi pencereden feneri ve A patikasını görür
dx, dy = 18.9, 2.15
house("Masa", at=(dx, dy, FLOOR), folder=F)
mp, cp = MODELS["Masa"]["pivot"], MODELS["Masa_Cekmece"]["pivot"]
house("Masa_Cekmece", at=(dx + cp[0] - mp[0], dy + cp[1] - mp[1] + 0.88, FLOOR + cp[2] - mp[2]), folder=F)
desk = FLOOR + MODELS["Masa"]["hi"][2]
house("CamMonitor", at=(dx - 0.35, dy + 0.1, desk), folder=F)
house("lamba", at=(dx + 0.75, dy + 0.12, desk), folder=F)
house("Sandalye", at=(dx - 0.25, dy - 1.05, FLOOR), folder=F)
house("YemekMASASI", at=(21.72, 0.05, FLOOR), yaw=90, folder=F)
house("ElFeneri", at=(21.72, 0.05, FLOOR + MODELS["YemekMASASI"]["hi"][2]), folder=F)
house("MutfakSandalyesi", at=(20.42, 0.05, FLOOR), yaw=90, folder=F)
house("MutfakSandalyesi", at=(21.80, 1.80, FLOOR), yaw=0, folder=F)
house("RafliDolap", at=(21.95, -1.70, FLOOR), yaw=-90, folder=F)
house("Ayicik", at=(21.55, -8.0, FLOOR + 0.64), yaw=180, folder=F, drop="yatak")

# ------------------------------------------------------------------ deniz feneri
F = "DenizFeneri"
bz = ground(*LH) + 0.32
put("SM_ML_LH_Base", *LH, bz, LH_YAW, F)
put("SM_ML_LH_Tower_Door", *LH, bz, LH_YAW, F)
put("SM_ML_LH_Tower_Red", *LH, bz + 4.5, LH_YAW, F)
put("SM_ML_LH_Tower_White", *LH, bz + 9.0, LH_YAW, F)
for i in range(12):
    put("SM_ML_LH_StairQuarter", *LH, bz + 1.125 * i, LH_YAW + 45 + 90 * i, F + "/Merdiven")
gz = bz + 13.52
for m, dz in (("Gallery", 0), ("LanternRoom", 0), ("Glass", 0), ("Lens", 0), ("Roof", 2.55)):
    put("SM_ML_LH_" + m, *LH, gz + dz, LH_YAW + 45, F)
hx, hy = turn(1.97, -0.535, LH_YAW)
put("SM_ML_LH_Door", LH[0] + hx, LH[1] + hy, bz + 0.02, LH_YAW + 90, F, label="Fener_Kapi", door=95.0)

# ------------------------------------------------------------------ uçurum merdiveni: 4 kol, 3 sahanlık
F = "Merdiven"
FL, RUN = 3.04, 2.4


def rail(kind, x, y, z, yaw, folder):
    put(kind, x, y, z, yaw, folder)


def landing(cx, cy, z, sides):
    put("SM_ML_Landing_2x4", cx, cy, z, 0, F)
    for s in sides:
        if s == "W": put("SM_ML_Railing_4m", cx - 0.94, cy - 2, z, 90, F)
        if s == "E": put("SM_ML_Railing_4m", cx + 0.94, cy - 2, z, 90, F)
        if s == "S": put("SM_ML_Railing_2m", cx - 1, cy - 1.94, z, 0, F)
        if s == "N": put("SM_ML_Railing_2m", cx - 1, cy + 1.94, z, 0, F)
    for px in (-0.8, 0.8):
        for py in (-1.75, 1.75):
            if ground(cx + px, cy + py) < z - 0.7:
                put("SM_ML_DockPost_6m", cx + px, cy + py, z - 0.62, 0, F)


top = TOP + 0.04
landing(3.4, -27.0, top, "ES")
for k in range(4):
    zlow, y = top - FL * (k + 1), -28.0 - 2 * k
    for j in range(2):
        z = zlow + FL / 2 * j
        if k % 2 == 0:
            x, yaw = -2.4 + RUN * j, 0
        else:
            x, yaw = 2.4 - RUN * j, 180
        put("SM_ML_StairFlight", x, y, z, yaw, F)
        for s in (-0.86, 0.86):
            put("SM_ML_StairRailing", x, y + s, z, yaw, F)
    if k < 3:
        cx = -3.4 if k % 2 == 0 else 3.4
        landing(cx, y - 1.0, zlow, "WNS" if k % 2 == 0 else "ENS")
DECK = top - FL * 4

# ------------------------------------------------------------------ iskele, depo kulübesi, tekne
F = "Iskele"
for ix in range(2):
    for iy in range(3):
        put("SM_ML_DockDeck_4x4", 4.4 + 4 * ix, -35.0 - 4 * iy, DECK, 90 * ((ix + iy) % 2), F)
for x in (2.4, 6.4, 10.4):
    for y in (-33.0, -37.0, -41.0, -45.0):
        edge_post = x != 6.4 or y in (-33.0, -45.0)
        put("SM_ML_DockPost_6m", x, y, DECK + (0.7 if edge_post else -0.62), 0, F)
        if x < 10 and y in (-37.0, -45.0):
            put("SM_ML_CrossBrace_4m", x + 2, y, DECK, 0, F)
for y in (-33.06, -44.94):
    for x in (2.4, 6.4):
        put("SM_ML_Railing_4m", x, y, DECK, 0, F)
for y in (-45, -41, -37):
    put("SM_ML_Railing_4m", 10.34, y, DECK, 90, F)
put("SM_ML_Railing_4m", 2.46, -39.0, DECK, 90, F)
put("SM_ML_Railing_2m", 2.46, -45.0, DECK, 90, F)
put("SM_ML_Crane", 9.6, -43.6, DECK, -30, F)
for x, y, a, z in ((9.6, -41.6, 10, 0), (9.7, -40.8, -14, 0), (9.6, -41.3, 32, 0.7), (3.2, -44.2, 20, 0)):
    put("SM_ML_Crate", x, y, DECK + z, a, F)
for x, y in ((8.6, -44.3), (7.9, -44.4), (3.2, -38.6)):
    put("SM_ML_Barrel", x, y, DECK, rng.uniform(0, 360), F)
put("Gemi", 1.55, -41.0, -0.42, 90, F, label="Gemi")
F = "Iskele/Depo"
SC, SY = (8.72, -34.85), -90
for i, (lx, ly, a) in enumerate(((0, -1.5, 0), (1.5, 0, 90), (0, 1.5, 180), (-1.5, 0, -90))):
    ox, oy = turn(lx, ly, SY)
    put("SM_ML_ShedWall_Door" if i == 0 else "SM_ML_ShedWall", SC[0] + ox, SC[1] + oy, DECK, SY + a, F)
put("SM_ML_ShedRoof", *SC, DECK + 2.4, SY, F)
ox, oy = turn(-0.485, -1.47, SY)
put("SM_ML_ShedDoor", SC[0] + ox, SC[1] + oy, DECK + 0.02, SY, F, label="Depo_Kapi", door=-95.0)
put("Panel", SC[0] + 1.27, SC[1] + 0.2, DECK + 1.0, SY, F, label="Panel_Sigorta", mount="back")
put("FuelTank", SC[0] + 1.0, SC[1] - 1.0, DECK, 40, F)
put("SM_ML_Crate", SC[0] + 0.95, SC[1] + 1.05, DECK, 8, F)

# ------------------------------------------------------------------ jeneratör düzlüğü
gz = ground(*GEN)
put("Jenerator", *GEN, gz - 0.03, 0, "Jenerator")
put("SM_ML_Barrel", GEN[0] + 3.0, GEN[1] + 0.8, ground(GEN[0] + 3.0, GEN[1] + 0.8), 20, "Jenerator")
put("SM_ML_Crate", GEN[0] - 3.0, GEN[1] + 0.9, ground(GEN[0] - 3.0, GEN[1] + 0.9), 15, "Jenerator")
put("SM_ML_WoodPile", 12.8, 9.0, ground(12.8, 9.0), 0, "Ev")

# ------------------------------------------------------------------ kıyı: uçurum modülleri, kayalar, deniz kayaları


def contour(off, spacing):
    """Kıyıdan 'off' metre içeride, eşit aralıklı noktalar: (x, y, dışa bakan açı)."""
    A = np.linspace(-math.pi, math.pi, 4000)
    R = island_radius(A) - off
    P = np.stack([R * np.cos(A), R * np.sin(A)], 1)
    L = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(P, axis=0).T))])
    n = round(L[-1] / spacing)
    out = []
    for q in np.linspace(0, L[-1], n, endpoint=False):
        i = min(np.searchsorted(L, q), len(P) - 2)
        t = P[i + 1] - P[i]
        out.append((P[i][0], P[i][1], math.degrees(math.atan2(-t[0], t[1]))))
    return out


stairs_zone = lambda x, y, m=0.0: -6.4 - m < x < 12.5 + m and y < -24.0 + m
F = "Ucurum"
for off, spacing, base, kinds in ((0.2, 3.8, -2.4, "AAB"), (2.7, 3.7, 5.6, "AAB")):
    for x, y, a in contour(off, spacing):
        if stairs_zone(x, y, 1.2):
            continue
        k = rng.choice(kinds)
        ref = ground(x * 0.9, y * 0.9)                    # arkasındaki plato
        height = {"A": 9.0, "B": 6.5}[k]
        z = base + rng.uniform(-0.5, 0.5)
        if base > 0:
            z = ref - height * 0.95 + rng.uniform(-0.4, 0.15)
        sc = rng.uniform(0.95, 1.12)
        sz = sc * (1.25 if base < 0 else 1.0)
        if base > 0:                                      # alt ucu havada kalmasın: önündeki zemine kadar uzat
            foot = min(ground(x + q * math.cos(rad(a)), y + q * math.sin(rad(a))) for q in (0.8, 1.5, 2.2)) - 0.4
            top_z = z + height * sz
            z = max(min(z, foot), top_z - height * 1.75, 3.6)
            sz = (top_z - z) / height
        put("SM_ML_Cliff_" + k, x, y, z, a + 90 + rng.uniform(-14, 14), F, (sc, sc, sz))
for x, y, a in ((-7.0, -27.4, -110), (-6.9, -31.6, -100), (7.6, -28.2, -70), (6.9, -30.6, -60), (-5.9, -35.4, -80)):
    # Üstü yerinde kalır, altı önündeki zemine kadar uzar (havada kalmasın)
    z, foot = ground(x, y) - 1.6, min(ground(x + q * math.cos(rad(a)), y + q * math.sin(rad(a))) for q in (0.8, 1.5, 2.2, 3.0)) - 0.5
    drop = max(z - foot, 0.0)
    put("SM_ML_Cliff_C", x, y, z - drop, a + 90, F, (1.0, 1.0, (CLIFF_C_H + drop) / CLIFF_C_H))
F = "Kayalar"
for x, y, a in contour(-1.6, 5.5):
    if not stairs_zone(x, y, 3):
        put("SM_ML_Rock_A", x + rng.uniform(-1, 1), y + rng.uniform(-1, 1), rng.uniform(-0.5, 0.1), rng.uniform(0, 360), F, rng.uniform(1.0, 2.2))
for x, y, k, s in ((-22, -42, "A", 1.1), (-29, -36, "B", 1.0), (-17, -50, "B", 0.9), (20, -46, "B", 1.1), (47, -14, "A", 0.9), (50, 8, "B", 1.2),
                   (-47, 6, "A", 1.2), (-50, 14, "B", 1.1), (-36, 36, "B", 1.0), (12, 50, "A", 0.8), (38, 38, "B", 1.0)):
    put("SM_ML_SeaStack_" + k, x, y, -2.4, rng.uniform(0, 360), F, s)

# ------------------------------------------------------------------ çit (açık kıyılar) ve oyuncu sınırı


def near_path(x, y):
    return min(float(np.min(np.hypot(C[:, 0] - x, C[:, 1] - y))) - w / 2 for w, C in CURVE.values())


C = contour(5.3, 2.5)
for i, (x, y, a) in enumerate(C):
    x2, y2, _ = C[(i + 1) % len(C)]
    ang = math.degrees(math.atan2(y, x))
    open_side = ang < -28 or ang > 128                     # fener ve evin önü
    on_path = min(near_path(x, y), near_path(x2, y2)) < 0.25     # patikanın önünü kapatmasın
    if open_side and not on_path and not (stairs_zone(x, y, -1.2) or stairs_zone(x2, y2, -1.2)):
        yaw = math.degrees(math.atan2(y2 - y, x2 - x))
        z1, z2 = ground(x, y), ground(x2, y2)
        put("SM_ML_Fence_250", x, y, z1, yaw, "Cit", (math.hypot(x2 - x, y2 - y) / 2.5, 1, 1), pitch=math.degrees(math.atan2(z2 - z1, 2.5)))
# Sahanlığın iki yanını çite bağla
for (x, y), (x2, y2) in (((-4.8, -25.0), (2.3, -26.3)), ((4.5, -26.3), (10.4, -24.6))):
    n = max(1, round(math.hypot(x2 - x, y2 - y) / 2.5))
    yaw = math.degrees(math.atan2(y2 - y, x2 - x))
    for i in range(n):
        px, py = x + (x2 - x) * i / n, y + (y2 - y) * i / n
        put("SM_ML_Fence_250", px, py, ground(px, py), yaw, "Cit", (math.hypot(x2 - x, y2 - y) / n / 2.5, 1, 1))
    put("SM_ML_FencePost", x2, y2, ground(x2, y2), yaw, "Cit")
WALLS = []                                                 # görünmez duvar: orta, uzunluk, açı
W = [(x, y) for x, y, _ in contour(4.9, 3.0) if not stairs_zone(x, y, 0.2)]
W.sort(key=lambda p: (math.atan2(p[1], p[0]) + math.pi / 2 - 0.25) % math.tau)
W = [(4.75, -26.9)] + W + [(2.0, -26.9)]
for (x, y), (x2, y2) in zip(W, W[1:]):
    WALLS.append([(x + x2) / 2, (y + y2) / 2, ground((x + x2) / 2, (y + y2) / 2), math.hypot(x2 - x, y2 - y) + 0.2, math.degrees(math.atan2(y2 - y, x2 - x))])

# ------------------------------------------------------------------ orman
KEEP = [(8, 4, 11.0, 8.4), (LH[0], LH[1], 7.0, 7.0), (GEN[0], GEN[1], 4.4, 3.6)]


def free(x, y, path_gap, edge_gap=1.6):
    a, r = math.atan2(y, x), math.hypot(x, y)
    if island_radius(np.array(a)) - r < EDGE + edge_gap or stairs_zone(x, y, 2.5):
        return False
    if any(abs(x - cx) < hx and abs(y - cy) < hy for cx, cy, hx, hy in KEEP):
        return False
    if -14 < x < 2 and -4 < y < 9 and path_gap > 0.8:      # büyük pencereden fenere görüş açık
        return False
    return near_path(x, y) > path_gap


trees = []
for _ in range(9000):
    x, y = rng.uniform(-40, 40), rng.uniform(-34, 40)
    dens = 1.0 if (y > 11 or x > 16) else 0.035            # orman kuzeyde ve doğuda, ön taraf açık
    if rng.random() > dens or not free(x, y, 1.9, 2.6):
        continue
    gap = 3.0 if dens == 1.0 else 6.0
    if any((x - a) ** 2 + (y - b) ** 2 < gap * gap for a, b in trees):
        continue
    trees.append((x, y))
    if len(trees) >= 170:
        break
for x, y in trees:
    k = rng.choices("ABC", (5, 4, 2))[0]
    put("SM_ML_Spruce_" + k, x, y, ground(x, y) - 0.05, rng.uniform(0, 360), "Orman", rng.uniform(0.85, 1.15))
extra = {"SM_ML_Spruce_Sapling": 26, "SM_ML_Stump": 7, "SM_ML_Rock_B": 26, "SM_ML_Rock_C": 34}
for m, n in extra.items():
    c = 0
    while c < n:
        x, y = rng.uniform(-38, 38), rng.uniform(-30, 38)
        if free(x, y, 0.45, 0.4) and all((x - a) ** 2 + (y - b) ** 2 > 1.4 for a, b in trees):
            put(m, x, y, ground(x, y), rng.uniform(0, 360), "Orman" if "Rock" not in m else "Kayalar", rng.uniform(0.75, 1.25))
            c += 1
# Kapı önlerinde basamak taşları
for key, n in (("A_BuyukPencere", 7), ("B_OnKapi", 9), ("C_ArkaKapi", 9)):
    C = CURVE[key][1]
    L = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(C, axis=0).T))])
    for i in range(n):
        q = 0.3 + 0.85 * i
        j = int(np.searchsorted(L, q))
        t = C[min(j + 1, len(C) - 1)] - C[max(j - 1, 0)]
        t /= np.linalg.norm(t)
        s = 0.22 * (1 if i % 2 else -1)
        x, y = C[j][0] - t[1] * s, C[j][1] + t[0] * s
        put("SM_ML_StepStone_" + ("A" if i % 2 else "B"), x, y, ground(x, y) - 0.01, rng.uniform(0, 360), "Patika")

# Çim ve eğrelti: binlerce küçük parça, tek aktör içinde instance
GRASS = {"SM_ML_Grass_A": [], "SM_ML_Grass_B": [], "SM_ML_Fern": []}
for m, n in (("SM_ML_Grass_A", 2600), ("SM_ML_Grass_B", 1300), ("SM_ML_Fern", 170)):
    c = 0
    while c < n:
        x, y = rng.uniform(-39, 39), rng.uniform(-31, 39)
        a = math.atan2(y, x)
        if island_radius(np.array(a)) - math.hypot(x, y) < EDGE + 0.2 or stairs_zone(x, y) or near_path(x, y) < 0.1:
            continue
        if abs(x - 8) < 7.3 and abs(y - 4) < 4.3 or math.hypot(x - LH[0], y - LH[1]) < 3.6 or (abs(x - GEN[0]) < 2.6 and abs(y - GEN[1]) < 2.2):
            continue
        GRASS[m].append([x, y, ground(x, y), rng.uniform(0, 360), rng.uniform(0.75, 1.35) * (0.7 if m == "SM_ML_Fern" else 1.0)])
        c += 1

# ------------------------------------------------------------------ Panel: arka yüzü duvara yaslanır (pivot ortada)
for a in ACT:
    if a.pop("mount", None) == "back":
        d = MODELS[a["mesh"]]["hi"][1]
        ox, oy = turn(0, -d, a["yaw"])
        a["x"], a["y"] = SC[0] + 1.43 + ox, a["y"] + oy

# ------------------------------------------------------------------ yazım (Unreal: cm, sol el)
count = {}
for a in ACT:
    m = a["mesh"] if a["mesh"].startswith("SM_") else "SM_" + a["mesh"]
    count[m] = count.get(m, 0) + 1
    a["mesh"] = m
    a["label"] = "ML_" + (a["label"] or m[3:].replace("ML_", "") + "_%03d" % count[m])
ue = lambda x, y, z: [round(x * 100, 2), round(-y * 100, 2), round(z * 100, 2)]
data = {
    "landscape": {"size": N, "step_cm": STEP * 100, "origin": [-HALF * 100, -HALF * 100], "z_scale": ZSCALE},
    "actors": [dict(mesh=a["mesh"], label=a["label"], folder=a["folder"], loc=ue(a["x"], a["y"], a["z"]), yaw=round(-a["yaw"] % 360, 3),
                    pitch=round(a.get("pitch", 0.0), 3), scale=[round(s, 4) for s in a["scale"]],
                    **({"door": a["door"]} if "door" in a else {})) for a in ACT],
    "instances": {m: [ue(x, y, z) + [round(-w % 360, 2), round(s, 3)] for x, y, z, w, s in L] for m, L in GRASS.items()},
    "walls": [ue(x, y, z) + [round(L * 100, 1), round(-w, 2)] for x, y, z, L, w in WALLS],
    "player_start": {"loc": ue(5.0, -42.0, DECK), "yaw": round(-90.0, 1)},
    "paths": {k: [ue(p[0], p[1], ground(p[0], p[1])) for p in C[::3]] for k, (w, C) in CURVE.items()},
    "deck_z": DECK * 100,
    # Beklenen mesh sınırları (cm): Unreal betiği içe aktarmanın ölçü ve yönünü bununla denetler
    "bounds": {k: ue(a[0], b[1], a[2]) + ue(b[0], a[1], b[2])
               for k, a, b in [("SM_" + k, v["lo"], v["hi"]) for k, v in MODELS.items()] + [(k, *v) for k, v in KIT.items()]},
}
with open(os.path.join(OUT, "ml_layout.json"), "w") as f:
    json.dump(data, f, separators=(",", ":"))
print("aktor %d, agac %d, cim %d, gorunmez duvar %d, arazi %.1f..%.1f m, iskele %.2f" % (
    len(ACT), len(trees), sum(map(len, GRASS.values())), len(WALLS), Z.min(), Z.max(), DECK))
print({k: v for k, v in sorted(count.items(), key=lambda q: -q[1])[:14]})
