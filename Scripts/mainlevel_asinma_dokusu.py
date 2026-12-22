"""T_ML_Asinma (2048, döşenir): R = ince çizikler, G = parçalı ayrıntılı gürültü (boya dökülmesi), B = geniş lekeler / akıntılar.
  python Scripts/mainlevel_asinma_dokusu.py <çıktı klasörü>     (numpy + Pillow)"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

N = 2048
R = np.random.default_rng(7)


def norm(a, lo=1, hi=99):
    p, q = np.percentile(a, lo), np.percentile(a, hi)
    return np.clip((a - p) / (q - p), 0, 1)


def noise(beta, lo=1, hi=1e9, stretch=(1, 1)):
    """Döşenen kesirli gürültü (frekans uzayında)."""
    fy, fx = np.meshgrid(np.fft.fftfreq(N) * N * stretch[1], np.fft.rfftfreq(N) * N * stretch[0], indexing="ij")
    f = np.hypot(fx, fy)
    amp = np.where((f >= lo) & (f <= hi), 1 / np.maximum(f, 1) ** beta, 0)
    return norm(np.fft.irfft2(amp * np.exp(2j * np.pi * R.random(f.shape)), s=(N, N)))


def scratches():
    S = 2
    im = Image.new("L", (N * S, N * S), 0)
    d = ImageDraw.Draw(im)
    for _ in range(520):
        x, y = R.random(2) * N * S
        a = R.normal(0.5, 0.5) if R.random() < .6 else R.random() * np.pi
        n = int(R.integers(3, 9))
        step, bend = R.uniform(10, 70) * S, R.normal(0, .05)
        pts = [(x, y)]
        for _ in range(n):
            a += bend + R.normal(0, .03)
            pts.append((pts[-1][0] + np.cos(a) * step, pts[-1][1] + np.sin(a) * step))
        v, w = int(R.integers(90, 255)), int(R.choice([1, 1, 2, 2, 3, 4]))
        for ox in (-N * S, 0, N * S):
            for oy in (-N * S, 0, N * S):
                q = [(px + ox, py + oy) for px, py in pts]
                if max(p[0] for p in q) > 0 and min(p[0] for p in q) < N * S and max(p[1] for p in q) > 0 and min(p[1] for p in q) < N * S:
                    d.line(q, fill=v, width=w)
    a = np.asarray(im.resize((N, N), Image.LANCZOS), float) / 255
    return np.clip(a * (.35 + .9 * noise(.6, 8)), 0, 1)           # çizik yer yer kesilir


chips = norm(noise(1.25, 3) * .65 + noise(.75, 24, 700) * .35)
blot = noise(1.9, 1, 60)
drip = noise(1.3, 2, 500, (1, 9))                                  # dikey akıntı izleri
stain = norm(.65 * noise(1.7, 2, 400) + .35 * drip)
Image.fromarray((np.dstack([scratches(), chips, stain]) * 255).round().astype(np.uint8)).save(os.path.join(sys.argv[1], "T_ML_Asinma.png"))
