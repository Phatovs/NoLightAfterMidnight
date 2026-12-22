# No Light After Midnight - MainLevel dokuları (döşenebilir, 1024 px)
# Her set: T_ML_<ad>_C (renk), _N (normal, DirectX yönü), _ORM (R=AO, G=pürüz, B=metal)
# Çalıştırma: python Scripts/mainlevel_textures.py <çıktı klasörü>      (numpy + Pillow gerekir)
import os
import sys

import numpy as np
from PIL import Image

N = 1024
OUT = sys.argv[1]
os.makedirs(OUT, exist_ok=True)
yy, xx = np.mgrid[0:N, 0:N].astype(np.float32) / N


def fbm(seed, freq, octaves=5, gain=0.5, sx=1, sy=1):
    """Döşenebilir değer gürültüsü, 0..1. sx/sy: eksen başına ek sıklık (lif için uzatma)."""
    rng = np.random.default_rng(seed)
    total, amp, norm = np.zeros((N, N), np.float32), 1.0, 0.0
    for o in range(octaves):
        fx, fy = int(freq * sx * 2 ** o), int(freq * sy * 2 ** o)
        if max(fx, fy) > N // 2:
            break
        g = rng.random((fy, fx), dtype=np.float32)
        u, v = xx * fx, yy * fy
        i, j = u.astype(int), v.astype(int)
        fu, fv = u - i, v - j
        fu, fv = fu * fu * (3 - 2 * fu), fv * fv * (3 - 2 * fv)
        a, b = g[j % fy, i % fx], g[j % fy, (i + 1) % fx]
        c, d = g[(j + 1) % fy, i % fx], g[(j + 1) % fy, (i + 1) % fx]
        total += amp * ((a * (1 - fu) + b * fu) * (1 - fv) + (c * (1 - fu) + d * fu) * fv)
        norm += amp
        amp *= gain
    return total / norm


def worley(seed, cells, warp=None, sy=1.0):
    """Döşenebilir hücre gürültüsü: (kenara uzaklık, hücre rastgelesi)."""
    rng = np.random.default_rng(seed)
    cy = max(1, int(cells * sy))
    px, py, pv = rng.random((cy, cells)), rng.random((cy, cells)), rng.random((cy, cells))
    u, v = xx * cells, yy * cy
    if warp is not None:
        u, v = u + warp[0], v + warp[1]
    i, j = np.floor(u).astype(int), np.floor(v).astype(int)
    f1 = np.full((N, N), 9.0, np.float32)
    f2 = f1.copy()
    val = np.zeros((N, N), np.float32)
    for dj in (-1, 0, 1):
        for di in (-1, 0, 1):
            ii, jj = (i + di) % cells, (j + dj) % cy
            d = np.hypot(i + di + px[jj, ii] - u, j + dj + py[jj, ii] - v).astype(np.float32)
            near = d < f1
            f2 = np.where(near, f1, np.minimum(f2, d))
            val = np.where(near, pv[jj, ii], val)
            f1 = np.minimum(f1, d)
    return f2 - f1, val.astype(np.float32)


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def ramp(t, stops):
    """t (0..1) -> renk; stops: [(konum, (r, g, b) 0..255)]."""
    p = [s[0] for s in stops]
    return np.stack([np.interp(t, p, [s[1][k] for s in stops]) for k in range(3)], -1).astype(np.float32)


def save(name, color, height, rough, strength, metal=0.0, ao=None):
    Image.fromarray(np.clip(color, 0, 255).astype(np.uint8)).save(os.path.join(OUT, "T_ML_%s_C.png" % name))
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * strength
    dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * strength
    l = np.sqrt(dx * dx + dy * dy + 1)
    nrm = np.stack([-dx / l, -dy / l, 1 / l], -1) * 127.5 + 127.5
    Image.fromarray(nrm.astype(np.uint8)).save(os.path.join(OUT, "T_ML_%s_N.png" % name))
    ao = np.ones((N, N), np.float32) if ao is None else ao
    orm = np.stack([ao, np.broadcast_to(rough, (N, N)), np.broadcast_to(np.float32(metal), (N, N))], -1)
    Image.fromarray((np.clip(orm, 0, 1) * 255).astype(np.uint8)).save(os.path.join(OUT, "T_ML_%s_ORM.png" % name))


def rock():
    big, fine = fbm(1, 4, 6), fbm(2, 24, 5)
    w = (fbm(3, 5, 4) * 1.6, fbm(4, 5, 4) * 1.6)
    e1, v1 = worley(5, 6, w, 0.7)
    e2, v2 = worley(6, 15, w, 0.7)
    crack = smooth(0.0, 0.07, e1) * (0.45 + 0.55 * smooth(0.0, 0.07, e2))
    h = 0.35 * v1 + 0.2 * v2 + 0.25 * big + 0.2 * fine
    c = ramp(np.clip(0.15 + h * 0.85, 0, 1), [(0, (58, 54, 62)), (0.45, (96, 91, 98)), (0.75, (126, 119, 121)), (1, (158, 150, 146))])
    lichen = smooth(0.6, 0.75, fbm(7, 7, 5)) * 0.35
    c = c * (1 - lichen[..., None]) + np.array([104, 110, 84]) * lichen[..., None]
    c *= (0.62 + 0.38 * crack)[..., None]
    save("Rock", c, h * 0.7 + crack * 0.3, 0.78 + 0.15 * fine, 9.0, ao=0.6 + 0.4 * crack)


def wood():
    """Lif U (yatay) yönünde uzanır."""
    ring = fbm(10, 3, 5, 0.55, 1, 9)
    fib = fbm(11, 8, 5, 0.6, 1, 24)
    band = 0.5 + 0.5 * np.sin((ring * 9 + yy * 4) * 2 * np.pi)
    crack = smooth(0.60, 0.72, fbm(12, 3, 4, 0.5, 1, 26))
    t = np.clip(0.45 * band + 0.55 * fib, 0, 1)
    c = ramp(t, [(0, (84, 55, 36)), (0.5, (134, 92, 58)), (1, (172, 128, 86))])
    grey = 0.35 * smooth(0.45, 0.7, fbm(13, 4, 4))[..., None]
    c = c * (1 - grey) + c.mean(-1, keepdims=True) * np.array([1.0, 0.97, 0.92]) * grey
    c *= (1 - 0.5 * crack)[..., None]
    save("Wood", c, 0.5 * fib + 0.2 * band - 0.5 * crack, 0.72 + 0.15 * fib, 5.0, ao=1 - 0.4 * crack)


def plaster():
    """Boyalı sıva: beyaz taban, renk malzeme örneğinin Tint değeriyle verilir (kırmızı bant)."""
    big, fine = fbm(20, 4, 5), fbm(21, 30, 4)
    streak = fbm(22, 3, 5, 0.6, 10, 1)
    chip_n = fbm(23, 8, 6)
    chip = smooth(0.66, 0.69, chip_n)
    t = 0.55 * big + 0.25 * streak + 0.2 * fine
    c = ramp(t, [(0.2, (186, 181, 170)), (0.5, (216, 212, 203)), (0.8, (234, 231, 224))])
    c = c * (1 - 0.8 * chip[..., None]) + np.array([139, 130, 120]) * 0.8 * chip[..., None]
    save("Plaster", c, 0.25 * fine + 0.3 * big - 0.35 * chip, 0.75 + 0.12 * fine, 5.0, ao=1 - 0.2 * chip)


def stone():
    """Örme taş: temel, fener kaidesi, baca."""
    rows, cols = 8, 5
    rng = np.random.default_rng(30)
    wx, wy = (fbm(31, 7, 4) - 0.5) * 0.05, (fbm(32, 7, 4) - 0.5) * 0.05
    v = ((yy + wy) % 1) * rows
    r = v.astype(int) % rows
    fv = v % 1
    u = ((xx + wx) % 1) * cols + (r % 2) * 0.5
    col = u.astype(int) % cols
    fu = u % 1
    val = rng.random((rows, cols)).astype(np.float32)[r, col]
    edge = np.minimum(np.minimum(fu, 1 - fu) * rows / cols, np.minimum(fv, 1 - fv))
    body = smooth(0.04, 0.16, edge)
    fine = fbm(33, 20, 5)
    c = ramp(np.clip(0.55 * val + 0.45 * fine, 0, 1), [(0, (88, 84, 82)), (0.5, (124, 118, 112)), (1, (160, 152, 142))])
    c = c * body[..., None] + np.array([74, 69, 64]) * (0.8 + 0.4 * fine)[..., None] * (1 - body[..., None])
    save("Stone", c, body * (0.6 + 0.2 * val) + 0.2 * fine, 0.82 + 0.1 * fine, 8.0, ao=0.55 + 0.45 * body)


def needles():
    """Ladin yaprağı: V yönünde uzanan iğne demetleri."""
    a, b = fbm(40, 26, 3, 0.6, 3, 1), fbm(41, 12, 3, 0.6, 5, 1)
    big = fbm(42, 5, 4)
    t = np.clip(0.55 * a + 0.3 * b + 0.25 * big - 0.05, 0, 1)
    c = ramp(t, [(0.2, (28, 42, 32)), (0.5, (50, 72, 50)), (0.8, (84, 106, 68))])
    save("Needles", c, 0.6 * a + 0.4 * b, 0.85, 6.0, ao=0.6 + 0.4 * smooth(0.3, 0.6, a))


def bark():
    a, b = fbm(50, 5, 5, 0.55, 5, 1), fbm(51, 16, 4)
    ridge = 1 - np.abs(2 * a - 1)
    c = ramp(np.clip(0.75 * (1 - ridge) * 1.6 + 0.3 * b, 0, 1), [(0, (48, 37, 30)), (0.5, (88, 69, 54)), (1, (124, 102, 82))])
    save("Bark", c, 1 - ridge + 0.2 * b, 0.88, 7.0, ao=0.6 + 0.4 * (1 - ridge))


def grass():
    big, mid, fine = fbm(60, 4, 5), fbm(61, 20, 4), fbm(62, 70, 3)
    blades = fbm(63, 60, 2, 0.6, 3, 1) * 0.5 + fbm(64, 60, 2, 0.6, 1, 3) * 0.5
    t = np.clip(0.3 * big + 0.25 * mid + 0.45 * blades, 0, 1)
    c = ramp(t, [(0.25, (54, 60, 40)), (0.5, (82, 90, 56)), (0.75, (116, 120, 76))])
    soil = smooth(0.62, 0.74, fbm(65, 9, 5))[..., None] * 0.55
    c = c * (1 - soil) + np.array([92, 74, 54]) * soil * (0.8 + 0.4 * fine[..., None])
    save("Grass", c, 0.6 * blades + 0.4 * mid, 0.9, 5.0, ao=0.7 + 0.3 * blades)


def path():
    """Patika: sıkışmış toprak ve gömülü çakıl (çamur değil, kuru)."""
    big, fine = fbm(70, 4, 5), fbm(71, 40, 4)
    e, v = worley(72, 26, (fbm(73, 8, 3), fbm(74, 8, 3)))
    peb = smooth(0.12, 0.3, e) * (v > 0.62)
    c = ramp(np.clip(0.6 * big + 0.4 * fine, 0, 1), [(0.2, (112, 90, 66)), (0.5, (146, 121, 90)), (0.8, (174, 149, 114))])
    pc = ramp(v, [(0.6, (118, 112, 106)), (1, (170, 162, 150))])
    c = c * (1 - 0.85 * peb[..., None]) + pc * 0.85 * peb[..., None]
    save("Path", c, 0.5 * peb + 0.3 * fine + 0.2 * big, 0.88 - 0.12 * peb, 6.0, ao=0.75 + 0.25 * peb)


def metal():
    big, fine = fbm(80, 5, 6), fbm(81, 40, 4)
    rust = smooth(0.52, 0.66, big)
    c = ramp(fine, [(0.2, (66, 66, 68)), (0.8, (104, 104, 106))])
    c = c * (1 - rust[..., None]) + ramp(fine, [(0.2, (92, 52, 32)), (0.8, (140, 84, 50))]) * rust[..., None]
    save("Metal", c, 0.6 * fine + 0.3 * rust, 0.5 + 0.35 * rust, 3.0, metal=0.8 * (1 - rust))


if __name__ == "__main__":
    names = sys.argv[2:] or ["rock", "wood", "plaster", "stone", "needles", "bark", "grass", "path", "metal"]
    for n in names:
        globals()[n]()
        print("doku:", n)
