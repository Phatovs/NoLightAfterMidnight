# MainLevel'ın gerçekçi, döşenebilir zemin / kaya / ahşap dokuları. Kaynaklar projede ve Unreal'ın içinde zaten var:
#   Moss_A, Moss_N        : /Game/PN_interactiveSpruceForest (ladin iğneli çim)
#   groundmoss_albedo     : Unreal TextureGraph eklentisi (orman tabanı)
#   thbnbdaew_1K_Albedo   : Unreal TextureGraph eklentisi (taşlı toprak)
#   T_V4_IskeleTahta, T_V4_EvKiris, T_feneralt_Renk : /Game/IslandBlockout/V4 (yalnız okunur, değiştirilmez)
# Çalıştırma: blender -b --factory-startup -P Scripts/mainlevel_realistic_textures.py -- <PNG kaynak klasörü> <çıktı klasörü>
# Çıktı: T_MLR_<Cim|Orman|Toprak|Kaya|Ahsap|AhsapKoyu|Tas>_<C|N>.png, T_MLR_Dalga_N.png (normaller DirectX, Y-)
import os
import sys

import bpy
import numpy as np

SRC, OUT = sys.argv[sys.argv.index("--") + 1:][:2]
os.makedirs(OUT, exist_ok=True)
rng = np.random.default_rng(1912)


def load(name, size):
    im = bpy.data.images.load(os.path.join(SRC, name + ".png"))
    im.colorspace_settings.name = "Non-Color"
    if tuple(im.size) != (size, size):
        im.scale(size, size)
    b = np.empty(size * size * 4, np.float32)
    im.pixels.foreach_get(b)
    bpy.data.images.remove(im)
    return b.reshape(size, size, 4)[..., :3].copy()          # satır 0 altta (Blender)


def save(name, a):
    h, w = a.shape[:2]
    o = np.ones((h, w, 4), np.float32)
    o[..., :3] = np.clip(a, 0, 1)
    im = bpy.data.images.new(name, w, h)
    im.colorspace_settings.name = "Non-Color"
    im.pixels.foreach_set(o.ravel())
    im.filepath_raw, im.file_format = os.path.join(OUT, "T_MLR_" + name + ".png"), "PNG"
    im.save()
    bpy.data.images.remove(im)


def lum(a):
    return a @ np.array([0.3, 0.59, 0.11], np.float32)


def blur(a, s):
    """Döşenebilir Gauss bulanıklığı (FFT)."""
    f = np.fft.fftfreq(a.shape[0])[:, None] ** 2 + np.fft.fftfreq(a.shape[1])[None, :] ** 2
    g = np.exp(-2 * (np.pi * s) ** 2 * f)
    if a.ndim == 3:
        return np.stack([blur(a[..., i], s) for i in range(a.shape[2])], -1)
    return np.fft.ifft2(np.fft.fft2(a) * g).real.astype(np.float32)


def noise(n, beta, lo=1, hi=1e9, sx=1.0, sy=1.0):
    """Döşenebilir bulut gürültüsü: 1/f^beta, frekans lo..hi; ortalama 0, sapma 1."""
    fy, fx = np.fft.fftfreq(n, 1 / n)[:, None] * sy, np.fft.fftfreq(n, 1 / n)[None, :] * sx
    r = np.hypot(fx, fy)
    amp = np.where((r >= lo) & (r <= hi), 1 / np.maximum(r, 1e-6) ** beta, 0)
    a = np.fft.ifft2(amp * np.exp(2j * np.pi * rng.random((n, n)))).real
    return ((a - a.mean()) / a.std()).astype(np.float32)


def normal(h, strength):
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * strength
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * strength
    v = np.stack([-dx, dy, np.ones_like(h)], -1)              # satır 0 altta: DirectX için Y ters
    return v / np.linalg.norm(v, axis=-1, keepdims=True) * 0.5 + 0.5


def even(a, s, keep=0.35):
    """Büyük lekeleri bastırır: doku tekrarları uzaktan göze batmaz."""
    low = blur(a, s)
    return a - low * (1 - keep) + low.mean((0, 1)) * (1 - keep)


def tint(a, col, sat):
    g = lum(a)[..., None]
    a = g + (a - g) * sat
    return a * (np.array(col, np.float32) / a.mean((0, 1)))


# Çim: iğne yapraklı yosunlu çim, doygunluğu düşürülmüş
c = even(load("Moss_A", 2048), 110)
save("Cim_C", tint(c, (0.300, 0.330, 0.185), 0.70))
save("Cim_N", load("Moss_N", 1024))

# Orman tabanı: koyu, kahveye çalan
c = even(load("groundmoss_albedo", 1024), 70)
save("Orman_C", tint(c, (0.275, 0.262, 0.165), 0.60))
save("Orman_N", normal(blur(lum(c), 0.8), 9.0))

# Toprak: siyah katran lekeleri temizlenir
c = load("thbnbdaew_1K_Albedo", 1024)
m = np.clip(blur((lum(c) < 0.27).astype(np.float32), 9) * 6, 0, 1)[..., None]
for sh in ((330, 0), (0, 410), (500, 260)):
    r = np.roll(c, sh, (0, 1))
    rm = np.roll(m, sh, (0, 1))
    w = m * (1 - rm)
    c, m = c * (1 - w) + r * w, m * rm
c = even(c, 90)
dirt_h = lum(c)
save("Toprak_C", tint(c, (0.375, 0.325, 0.265), 0.85))
save("Toprak_N", normal(blur(dirt_h, 0.7), 6.0))

# Kaya: tabakalı ve çatlaklı yükseklik + gerçek taş yüzeyi ayrıntısı
N = 1024
warp = noise(N, 2.0, 1, 24) * 26
yy, xx = np.mgrid[0:N, 0:N]


def shift(a, d):
    return a[(yy + d.astype(int)) % N, (xx + np.roll(d, 300, 1).astype(int)) % N]


ridge = 1 - np.abs(shift(noise(N, 1.7, 2, 40, 1.0, 0.45), warp))
crack = np.clip(1 - np.abs(shift(noise(N, 1.4, 3, 26, 1.0, 1.6), warp * 1.4)) * 16, 0, 1)
crack2 = np.clip(1 - np.abs(shift(noise(N, 1.3, 5, 40), warp)) * 12, 0, 1) * 0.5
base = noise(N, 1.9, 1, 200)
detail = np.roll(dirt_h, (170, 90), (0, 1)) - blur(dirt_h, 40)
hgt = 0.16 * ridge + 0.10 * base - 0.22 * blur(np.maximum(crack, crack2), 1.0) + 1.5 * detail
g = 0.335 + 0.040 * base + 0.035 * ridge + 0.85 * detail - 0.17 * blur(np.maximum(crack, crack2), 1.2)
rock = np.clip(g, 0.05, 0.9)[..., None] * np.array([1.0, 0.985, 0.955], np.float32)
warm = np.clip(noise(N, 1.8, 1, 60) * 0.6, 0, 1)[..., None]
rock = rock * (1 - 0.25 * warm) + rock * np.array([1.12, 0.98, 0.80], np.float32) * 0.25 * warm
lich = np.clip(shift(noise(N, 1.2, 4, 160), warp) - 1.5, 0, 1)[..., None] * 0.55
rock = rock * (1 - lich) + np.array([0.44, 0.45, 0.38], np.float32) * lich
save("Kaya_C", rock)
save("Kaya_N", normal(blur(hgt, 0.8), 7.0))


# Ahşap: tahtaların yalnız damarı (derz ve çiviler ayıklanır), damar U yönünde
def grain(name, planks, inset, col, sat, strength, nails):
    a = load(name, 1024)
    h = 1024 // planks
    if nails:
        red = np.clip(blur(((a[..., 0] - a[..., 2]) > 0.09).astype(np.float32), 5) * 8, 0, 1)[..., None]
        for sh in (75, -95, 150):
            r, rm = np.roll(a, sh, 1), np.roll(red, sh, 1)
            w = red * (1 - rm)
            a, red = a * (1 - w) + r * w, red * rm
    strips = []
    for i in range(planks):
        s = a[i * h + inset:(i + 1) * h - inset]
        strips.append(np.roll(s - s.mean((0, 1)) + a.mean((0, 1)), int(rng.integers(0, 1024)), 1))
    f, out = 14, np.zeros((0, 1024, 3), np.float32)
    ramp = np.linspace(0, 1, f, dtype=np.float32)[:, None, None]
    ring = strips + [strips[0]]
    for i in range(planks):                                    # komşu şeritler yumuşak geçer
        s, nx = ring[i], ring[i + 1]
        out = np.concatenate([out, s[f:-f], s[-f:] * (1 - ramp) + nx[:f] * ramp])
    im = bpy.data.images.new("t", 1024, out.shape[0])
    im.colorspace_settings.name = "Non-Color"
    o = np.ones((out.shape[0], 1024, 4), np.float32)
    o[..., :3] = np.clip(out, 0, 1)
    im.pixels.foreach_set(o.ravel())
    im.scale(1024, 1024)
    b = np.empty(1024 * 1024 * 4, np.float32)
    im.pixels.foreach_get(b)
    out = even(b.reshape(1024, 1024, 4)[..., :3], 60, 0.6)
    return tint(out, col, sat), normal(blur(lum(out), 0.7), strength)


for nm, src, planks, inset, col, nails in (("Ahsap", "T_V4_IskeleTahta", 8, 12, (0.405, 0.375, 0.335), True),
                                           ("AhsapKoyu", "T_V4_EvKiris", 12, 9, (0.255, 0.215, 0.180), False)):
    c, n = grain(src, planks, inset, col, 0.9, 5.0, nails)
    save(nm + "_C", c)
    save(nm + "_N", n)

# Taş (temel, baca, basamak): düzensiz derzli moloz taş, yüzeyi kaya dokusundan
rows, cols = 6, 4
pts = np.array([[(j + 0.5 * (i % 2) + 0.5 + rng.uniform(-.2, .2)) / cols, (i + 0.5 + rng.uniform(-.13, .13)) / rows]
                for i in range(rows) for j in range(cols)], np.float32)
px, py = (xx + warp * 0.25) / N, (yy + np.roll(warp, 200, 0) * 0.25) / N
d1, d2, idx = np.full((N, N), 9.0, np.float32), np.full((N, N), 9.0, np.float32), np.zeros((N, N), int)
for k, (u, v) in enumerate(pts):
    dx, dy = np.abs(px - u), np.abs(py - v)
    dx, dy = np.minimum(dx % 1, 1 - dx % 1) * cols, np.minimum(dy % 1, 1 - dy % 1) * rows * 0.95
    d = (dx ** 4 + dy ** 4) ** 0.25
    nearer = d < d1
    d2 = np.where(nearer, d1, np.minimum(d2, d))
    d1, idx = np.where(nearer, d, d1), np.where(nearer, k, idx)
joint = np.clip((d2 - d1) / 0.13, 0, 1)
joint = blur(joint * joint * (3 - 2 * joint), 1.2)[..., None]
shade = rng.uniform(0.82, 1.18, len(pts)).astype(np.float32)[idx][..., None]
warmth = rng.uniform(-1, 1, len(pts)).astype(np.float32)[idx][..., None] * np.array([0.05, 0.0, -0.06], np.float32)
stone = rock * 1.12 * shade * (1 + warmth)
mortar = np.array([0.30, 0.285, 0.26], np.float32) * (1 + 1.2 * detail[..., None])
save("Tas_C", stone * joint + mortar * (1 - joint) * 0.8)
save("Tas_N", normal(blur(joint[..., 0] * 0.6 + hgt * 0.5 * joint[..., 0], 1.0), 7.0))

# Deniz dalgası: yalnız normal
save("Dalga_N", normal(blur(noise(512, 1.6, 2, 90), 0.6), 1.6))
print("TAMAM", len(os.listdir(OUT)))
