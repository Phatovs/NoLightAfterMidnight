# No Light After Midnight - GameplayTest adası: yükseklik haritası + patika maskesi + yerleşim verisi
# Level map çizimine göre basamaklı (yükseltili) ada: kıyıda yalıyar, alçak yol terası, ortada ormanlık tepe,
# batıda kulübe sekisi, kuzeyde yüksek sırt, en tepede deniz feneri + bekçi evi, doğuda rıhtım.
# Boyut: ~175 x 125 m (Lvl_Ada'dan biraz büyük).
#
# Blender sadece numpy'li Python olarak kullanılır (sahne yok):
#   blender.exe -b --factory-startup --python Scripts/blender_gameplaytest_terrain.py -- <çıkış klasörü>
# Çıktılar: GT_Height.r16 (505x505, 16 bit), T_GT_PathMask.png, gt_layout.json
#
# Tasarım planı "tasarım metresi" ile yazıldı (çizimin ölçeği); dünyaya K ile küçültülür, yükseklikler HZ ile.
# Koordinatlar: e = doğu (+), n = kuzey (+). Unreal: X = e*100, Y = -n*100, Z = h*100.
import json
import math
import os
import sys

import numpy as np

OUT = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else os.path.join(os.getcwd(), "SourceArt", "GameplayTest")
os.makedirs(OUT, exist_ok=True)

K = 0.45            # yatay ölçek: tasarım metresi -> dünya metresi
HZ = 0.6            # yükseklik ölçeği (eğimler yürünebilir kalsın diye K ile orantılı)
N = 505             # köşe sayısı (8x8 parça x 63 kare)
STEP = 0.5          # köşe aralığı (dünya m)
HALF = (N - 1) * STEP / 2.0     # 126 m
DHALF = HALF / K                # tasarım ölçeğinde yarı genişlik
Z_SCALE = 50.0      # landscape Z ölçeği: 1 birim = 50/128 cm
SEA_FLOOR = -10.0
rng = np.random.default_rng(11)

ew = -HALF + np.arange(N) * STEP                # i -> doğu (dünya m)
nw = HALF - np.arange(N) * STEP                 # j -> kuzey (Unreal +Y güneye bakar)
EW, NW = np.meshgrid(ew, nw)                    # [j, i] dünya
E, Nn = EW / K, NW / K                          # aynı ızgara, tasarım ölçeğinde


# ------------------------------------------------------------------ gürültü (tasarım ölçeğinde)

def value_noise(cell, seed):
    r = np.random.default_rng(seed)
    g = int(math.ceil(2 * DHALF / cell)) + 3
    grid = r.uniform(-1, 1, (g, g))
    u = (E + DHALF) / cell
    v = (DHALF - Nn) / cell
    i0, j0 = np.floor(u).astype(int), np.floor(v).astype(int)
    fu, fv = u - i0, v - j0
    fu, fv = fu * fu * (3 - 2 * fu), fv * fv * (3 - 2 * fv)
    a, b = grid[j0, i0], grid[j0, i0 + 1]
    c, d = grid[j0 + 1, i0], grid[j0 + 1, i0 + 1]
    return (a * (1 - fu) + b * fu) * (1 - fv) + (c * (1 - fu) + d * fu) * fv


def fbm(cell, octaves, seed):
    out, amp, tot = 0.0, 1.0, 0.0
    for k in range(octaves):
        out = out + value_noise(cell / (2 ** k), seed + k * 17) * amp
        tot += amp
        amp *= 0.5
    return out / tot


def smooth(x0, x1, x):
    t = np.clip((x - x0) / (x1 - x0), 0.0, 1.0)
    return t * t * (3 - 2 * t)


n_big = fbm(60.0, 4, 1)
n_mid = fbm(18.0, 3, 5)
n_fine = fbm(5.0, 2, 9)

# ------------------------------------------------------------------ ada silueti ve kıyı yalıyarları (tasarım ölçeği)
ax = np.where(E > 0, 190.0, 196.0)
by = np.where(Nn > 0, 150.0, 122.0)
rho = np.sqrt((E / ax) ** 2 + ((Nn - 4.0) / by) ** 2) * (1.0 + 0.07 * n_big + 0.025 * n_mid)
rho -= 0.10 * np.exp(-(((E - 165) / 30.0) ** 2 + ((Nn + 35) / 22.0) ** 2))       # rıhtım burnu
dcoast = (1.0 - rho) * 135.0

terrace = 10.0 + 1.6 * n_big + 0.5 * n_mid      # alçak teras (kıyı yolu)
inland = np.hypot(E - 5.0, (Nn - 80.0) * 1.15) / 175.0
terrace = terrace + 22.0 * smooth(0.0, 1.0, 1.0 - inland + 0.08 * n_big) ** 1.3
h = SEA_FLOOR / HZ + (terrace - SEA_FLOOR / HZ) * smooth(0.0, 3.5, dcoast + 1.2 * n_mid)


def mesa(ce, cn, re, rn, height, edge, ang=0.0, dome=0.0, wobble=0.22):
    ca, sa = math.cos(math.radians(ang)), math.sin(math.radians(ang))
    x, y = E - ce, Nn - cn
    u, v = (x * ca + y * sa) / re, (-x * sa + y * ca) / rn
    r = np.sqrt(u * u + v * v) * (1.0 + wobble * fbm(35.0, 3, int(ce * 7 + cn) & 0xffff) + 0.06 * n_mid)
    d = (1.0 - r) * min(re, rn)
    top = height + dome * np.clip(1.0 - r * r, 0, 1) + 0.8 * n_mid
    return top * smooth(0.0, edge, d) + (-100.0) * (1.0 - smooth(0.0, edge, d))


MESAS = [
    # e, n, re, rn, yükseklik, kenar, açı, kubbe (tasarım ölçeği)
    (-25, -40, 58, 36, 21.0, 26.0, 8, 6.0),      # yol halkasının içindeki ormanlık tepe
    (-160, 16, 42, 38, 21.0, 6.0, 0, 0.5),       # batı kulübesi sekisi
    (12, 34, 46, 32, 25.0, 9.0, 20, 2.0),        # orta sırt (merdivenli yol)
    (-35, 108, 150, 48, 40.0, 9.0, -6, 1.5),     # kuzey sırtı (üst kulübe)
    (48, 114, 46, 36, 46.0, 7.0, 0, 0.6),        # tepe: deniz feneri + bekçi evi
    (-150, 62, 34, 30, 28.0, 8.0, 30, 1.0),      # batı yamacı basamağı
]
for m in MESAS:
    h = np.maximum(h, mesa(*m))

gy, gx = np.gradient(h, STEP / K)
slope = np.sqrt(gx * gx + gy * gy)
rough = smooth(0.6, 1.6, slope)
h += rough * (1.4 * n_mid + 0.6 * n_fine)
h += (1 - rough) * 0.12 * n_fine

# Dünya yüksekliği
h = h * HZ
h = np.maximum(h, SEA_FLOOR)


# ------------------------------------------------------------------ yollar (tasarım ölçeğinde anahtar noktalar: e, n, h)

ROADS = {
    # Rıhtımdan batıya: güney kenarı boyunca, aşağı kıvrılıp batı kulübesine
    "main": [(178, -36, 4.0), (158, -38, 4.1), (130, -42, 5.6), (102, -49, 8.6), (70, -64, 10.6), (40, -88, 11.8),
             (8, -104, 12.6), (-32, -104, 13.4), (-70, -92, 14.6), (-104, -68, 16.2), (-128, -36, 18.4), (-134, -6, 20.4),
             (-158, 8, 21.0)],
    # Rıhtım yolundan tepeye: kıvrımlı, dik yerlerde merdiven
    "summit": [(104, -48, 8.4), (92, -26, 12.4), (74, -6, 16.4), (52, 10, 19.6), (30, 26, 23.4), (36, 50, 30.0),
               (48, 70, 37.6), (49, 88, 45.6), (46, 100, 46.0)],
    # Tepeden batıya, kuzey sırtındaki kulübeye
    "ridge": [(40, 100, 46.0), (18, 106, 45.0), (-14, 113, 43.0), (-44, 118, 41.0), (-66, 122, 40.2)],
    # Batı kulübesinden kuzey sırtına (batı yamacı)
    "west": [(-150, 18, 21.0), (-140, 38, 24.6), (-146, 60, 28.0), (-128, 82, 33.4), (-108, 100, 38.4), (-86, 116, 40.2)],
}
ROADS = {k: [(a * K, b * K, c * HZ) for (a, b, c) in v] for k, v in ROADS.items()}     # -> dünya
ROAD_HALF = 2.0      # yol yarı genişliği (dünya m)
SHOULDER = 4.0       # yol kenarından araziye geçiş


def densify(pts, step=0.5):
    out = []
    for (a, b) in zip(pts[:-1], pts[1:]):
        L = math.dist(a[:2], b[:2])
        k = max(1, int(L / step))
        for t in range(k):
            f = t / k
            out.append(tuple(a[c] + (b[c] - a[c]) * f for c in range(3)))
    out.append(pts[-1])
    return out


def cell(pe, pn):
    return int(np.clip(round((HALF - pn) / STEP), 0, N - 1)), int(np.clip(round((pe + HALF) / STEP), 0, N - 1))


road_d = np.full(h.shape, 1e9)
road_z = np.zeros(h.shape)
R = ROAD_HALF + SHOULDER
rad = int(math.ceil(R / STEP)) + 1
dense = {}
for name, pts in ROADS.items():
    # Yol yüksekliği: altındaki arazinin yol boyunca yumuşatılmışı; uçlar anahtar noktaya sabit
    raw = densify(pts)
    ground = np.array([h[cell(p[0], p[1])] for p in raw])
    ground[0], ground[-1] = pts[0][2], pts[-1][2]
    win = 20            # 0,5 m adım -> 10 m pencere
    pad = np.concatenate([np.full(win, ground[0]), ground, np.full(win, ground[-1])])
    kern = np.hanning(2 * win + 1)
    kern /= kern.sum()
    zs = np.convolve(pad, kern, mode="same")[win:-win]
    zs[0], zs[-1] = pts[0][2], pts[-1][2]
    dense[name] = [(p[0], p[1], float(z)) for p, z in zip(raw, zs)]
    for (pe, pn, pz) in dense[name]:
        cj, ci = cell(pe, pn)
        i0, i1, j0, j1 = max(ci - rad, 0), min(ci + rad + 1, N), max(cj - rad, 0), min(cj + rad + 1, N)
        d = np.hypot(EW[j0:j1, i0:i1] - pe, NW[j0:j1, i0:i1] - pn)
        sub_d, sub_z = road_d[j0:j1, i0:i1], road_z[j0:j1, i0:i1]
        closer = d < sub_d
        sub_d[closer] = d[closer]
        sub_z[closer] = pz

PADS = {
    # merkez (tasarım), yarı en/boy (dünya m), yükseklik (tasarım)
    "lighthouse": (48, 116, 11, 9, 46.0),
    "ridge_cabin": (-80, 128, 5.0, 4.5, 40.2),
    "west_cabin": (-170, 14, 5.0, 4.5, 21.0),
    "dock_shed": (150, -24, 5.5, 4.5, 4.1),
    "dock_yard": (164, -34, 7.0, 4.0, 4.0),
}
pad_w = np.zeros(h.shape)
pad_z = np.zeros(h.shape)
for (pe, pn, he, hn, pz) in PADS.values():
    dx = np.maximum(np.abs(EW - pe * K) - he, 0)
    dy = np.maximum(np.abs(NW - pn * K) - hn, 0)
    w = 1.0 - smooth(0.0, 4.0, np.hypot(dx, dy))
    take = w > pad_w
    pad_w[take], pad_z[take] = w[take], pz * HZ

road_w = 1.0 - smooth(ROAD_HALF, R, road_d)
h = h * (1 - road_w) + road_z * road_w
h = h * (1 - pad_w) + pad_z * pad_w
h = np.maximum(h, SEA_FLOOR)
h += (road_d < ROAD_HALF) * 0.03 * n_fine

# ------------------------------------------------------------------ yazma: yükseklik, maske

vals = np.clip(np.round(32768 + h * 100.0 * 128.0 / Z_SCALE), 0, 65535).astype("<u2")
vals.tofile(os.path.join(OUT, "GT_Height.r16"))

path_mask = 1.0 - smooth(ROAD_HALF - 0.5, ROAD_HALF + 0.7, road_d + 0.4 * n_fine)
pad_mask = (pad_w > 0.98).astype(float) * 0.55
mask = np.clip(np.maximum(path_mask, pad_mask), 0, 1)

try:
    import bpy
    img = bpy.data.images.new("T_GT_PathMask", N, N, alpha=False)
    px = np.zeros((N, N, 4), dtype=np.float32)
    px[..., 0] = mask[::-1, :]          # Blender görüntüsü alttan başlar
    px[..., 1] = px[..., 0]
    px[..., 2] = px[..., 0]
    px[..., 3] = 1.0
    img.pixels.foreach_set(px.ravel())
    img.filepath_raw = os.path.join(OUT, "T_GT_PathMask.png")
    img.file_format = "PNG"
    img.save()
except ImportError:
    np.save(os.path.join(OUT, "T_GT_PathMask.npy"), mask)


# ------------------------------------------------------------------ yerleşim verisi (hepsi dünya metresi)

def H(pe, pn):
    fi, fj = (pe + HALF) / STEP, (HALF - pn) / STEP
    i0, j0 = int(np.clip(math.floor(fi), 0, N - 2)), int(np.clip(math.floor(fj), 0, N - 2))
    u, v = fi - i0, fj - j0
    return float((h[j0, i0] * (1 - u) + h[j0, i0 + 1] * u) * (1 - v) + (h[j0 + 1, i0] * (1 - u) + h[j0 + 1, i0 + 1] * u) * v)


gy, gx = np.gradient(h, STEP)
slope = np.sqrt(gx * gx + gy * gy)


def S(pe, pn):
    return float(slope[cell(pe, pn)])


def RD(pe, pn):
    return float(road_d[cell(pe, pn)])


def U(pe, pn, z=None):
    return [round(pe * 100, 1), round(-pn * 100, 1), round((H(pe, pn) if z is None else z) * 100, 1)]


def yaw_to(pe, pn, te, tn):
    return round(math.degrees(math.atan2(-(tn - pn), te - pe)), 1)


def D(pe, pn):
    """Tasarım noktası -> dünya."""
    return pe * K, pn * K


layout = {"landscape": {"size": N, "step_cm": STEP * 100, "z_scale": Z_SCALE, "origin": [-HALF * 100, -HALF * 100, 0.0],
                        "subsection_quads": 63, "subsections": 1}}

layout["buildings"] = {
    "lighthouse": {"loc": U(*D(46, 122), 46.0 * HZ), "yaw": 0.0},
    "ridge_cabin": {"loc": U(*D(-80, 129), 40.2 * HZ), "yaw": yaw_to(-80, 129, -66, 122)},
    "west_cabin": {"loc": U(*D(-171, 15), 21.0 * HZ), "yaw": yaw_to(-171, 15, -150, 10)},
    "dock_shed": {"loc": U(*D(150, -23), 4.1 * HZ), "yaw": yaw_to(150, -23, 150, -40)},
}
DOCK_LEN = 20.0
dock_start = D(176, -36)
layout["dock"] = {"loc": U(dock_start[0] + DOCK_LEN / 2, dock_start[1], 4.0 * HZ), "yaw": 0.0, "length": DOCK_LEN * 100, "width": 360.0}
layout["player_start"] = {"loc": U(*D(168, -35), 4.0 * HZ + 1.0), "yaw": yaw_to(168, -35, 46, 110)}

# Merdivenler: yolun dik kısımları; basamak yüksekliği SON araziden okunur (havada kalmaz)
stairs = []
for name, pts in dense.items():
    acc = 0.0
    run = []
    for k in range(1, len(pts) + 1):
        steep = False
        if k < len(pts):
            a, b = pts[k - 1], pts[k]
            L = math.dist(a[:2], b[:2])
            steep = abs(H(b[0], b[1]) - H(a[0], a[1])) / max(L, 1e-3) > 0.24
        if not steep:
            # Kısa (5 basamaktan az) merdiven parçaları konmaz: düz yolda tek tük basamak olmasın
            if len(run) >= 5:
                stairs.extend(run)
            run, acc = [], 0.0
            continue
        acc += L
        if acc >= 0.4:
            acc = 0.0
            yaw = math.degrees(math.atan2(-(b[1] - a[1]), b[0] - a[0]))
            run.append([round(b[0] * 100, 1), round(-b[1] * 100, 1), round(H(b[0], b[1]) * 100, 1), round(yaw, 1)])
layout["stairs"] = stairs

# Çit: yolun yanında arazi düşüyorsa (uçurum tarafı) o kenara direk + iki kuşak
fence = []
for name, pts in dense.items():
    acc = 0.0
    for k in range(1, len(pts)):
        a, b = pts[k - 1], pts[k]
        acc += math.dist(a[:2], b[:2])
        if acc < 2.4:
            continue
        acc = 0.0
        dx, dy = b[0] - a[0], b[1] - a[1]
        L = math.hypot(dx, dy) or 1.0
        nx, ny = -dy / L, dx / L
        for side in (1, -1):
            off = ROAD_HALF + 0.4
            pe, pn = b[0] + nx * off * side, b[1] + ny * off * side
            drop = H(b[0], b[1]) - H(b[0] + nx * (off + 3.0) * side, b[1] + ny * (off + 3.0) * side)
            if drop > 0.8 and RD(pe, pn) > ROAD_HALF + 0.2:
                yaw = math.degrees(math.atan2(-dy, dx))
                fence.append([round(pe * 100, 1), round(-pn * 100, 1), round(H(pe, pn) * 100, 1), round(yaw, 1), name])
layout["fence"] = fence

# Ağaçlar: titreşimli ızgara; yol, bina, yalıyar ve kıyıdan uzak
keep_out = [(D(46, 116), 14), (D(-80, 129), 7), (D(-171, 15), 7), (D(150, -24), 8), (D(172, -35), 9)]
trees = []
for pe in np.arange(-HALF, HALF, 5.0):
    for pn in np.arange(-HALF, HALF, 5.0):
        x, y = pe + rng.uniform(-2.2, 2.2), pn + rng.uniform(-2.2, 2.2)
        z = H(x, y)
        if z < 4.5 or S(x, y) > 0.9 or RD(x, y) < ROAD_HALF + 1.8:
            continue
        if any((x - a[0]) ** 2 + (y - a[1]) ** 2 < r * r for (a, r) in keep_out):
            continue
        if min(H(x + 3, y), H(x - 3, y), H(x, y + 3), H(x, y - 3)) < z - 3.0:
            continue
        if rng.random() > 0.8:
            continue
        kind = "dead" if rng.random() < 0.06 else "pine"
        trees.append([round(x * 100, 1), round(-y * 100, 1), round((z - 0.25) * 100, 1), round(float(rng.uniform(8.0, 13.5)), 2),
                      round(float(rng.uniform(0, 360)), 1), kind])
layout["trees"] = trees

# Kayalar: yalıyar yüzlerine iri kayalar, kıyıya dalgakıranlar, açıkta deniz kayalıkları
rocks = []
for pe in np.arange(-HALF + 3, HALF - 3, 3.5):
    for pn in np.arange(-HALF + 3, HALF - 3, 3.5):
        x, y = pe + rng.uniform(-1.5, 1.5), pn + rng.uniform(-1.5, 1.5)
        z, s = H(x, y), S(x, y)
        if s > 1.3 and RD(x, y) > ROAD_HALF + 1.5 and -4 < z < 30 and rng.random() < 0.5:
            rocks.append([round(x * 100, 1), round(-y * 100, 1), round((z - 0.8) * 100, 1), round(float(rng.uniform(1.8, 4.0)), 2),
                          round(float(rng.uniform(0, 360)), 1), int(rng.integers(3))])
        elif -4.0 < z < 0.6 and rng.random() < 0.3:
            rocks.append([round(x * 100, 1), round(-y * 100, 1), round((z - 0.4) * 100, 1), round(float(rng.uniform(1.2, 3.0)), 2),
                          round(float(rng.uniform(0, 360)), 1), int(rng.integers(3))])
STACKS = [(222, 70, 24), (238, 40, 14), (205, 105, 10), (-236, 30, 20), (-224, -18, 12), (-190, -112, 16),
          (-140, -150, 10), (95, -150, 9), (150, -125, 12), (230, -90, 8), (-60, 175, 14), (60, 178, 10)]
for (se, sn, hh) in STACKS:
    for k in range(int(rng.integers(3, 6))):
        x, y = se * K + rng.uniform(-4, 4), sn * K + rng.uniform(-4, 4)
        size = hh * 0.6 * rng.uniform(0.45, 1.0)
        rocks.append([round(x * 100, 1), round(-y * 100, 1), round(-2.0 * 100, 1), round(float(size), 2),
                      round(float(rng.uniform(0, 360)), 1), int(rng.integers(3))])
layout["rocks"] = rocks
layout["roads"] = {k: [U(p[0], p[1], p[2]) for p in v] for k, v in ROADS.items()}

with open(os.path.join(OUT, "gt_layout.json"), "w") as f:
    json.dump(layout, f)
ext = np.argwhere(h > 0.5)
print("GT: h min %.1f max %.1f | ada %.0f x %.0f m | stairs %d fence %d trees %d rocks %d" % (
    h.min(), h.max(), (ext[:, 1].max() - ext[:, 1].min()) * STEP, (ext[:, 0].max() - ext[:, 0].min()) * STEP,
    len(stairs), len(fence), len(trees), len(rocks)))
