"""Jumpscare ve çığlık seslerini güçlendirir: kazanç + ileri bakışlı sınırlayıcı (tepe -0,5 dB'yi aşmaz, kırpılma olmaz).
  python Scripts/nl_ses_guclendir.py <kaynak klasör> <hedef klasör>
Kaynak her zaman ilk (git'teki) .wav dosyaları olmalı; aynı dosyaya iki kez uygulanırsa ses iki kez yükselir.
Sonra editörde Scripts/nl_import_sounds.py ile içe aktarılır."""
import os
import sys
import wave

import numpy as np

GAIN = {"jumpscare": 7.5, "kill": 7.5, "runner_scream": 7.5, "drowned_screech": 7.5, "mother_scream": 6.0, "child_scream": 5.5, "door_burst": 5.0}   # dB
CEIL = 10 ** (-0.5 / 20)


def limit(x, sr, g):
    y = x * 10 ** (g / 20)
    need = np.minimum(1.0, CEIL / np.maximum(np.abs(y).max(1), 1e-9))
    n = int(sr * 0.004)                                     # 4 ms ileri bakış
    pad = np.pad(need, (n, n), mode="edge")
    m = np.lib.stride_tricks.sliding_window_view(pad, 2 * n + 1).min(1)
    k = np.hanning(n + 2)[1:-1]
    k = k / k.sum()
    s = np.convolve(np.pad(m, (n, n), mode="edge"), k, mode="same")[n:-n]
    return np.clip(y * np.minimum(s, 1.0)[:, None], -CEIL, CEIL)


def rms(x):
    return 20 * np.log10(np.sqrt((x ** 2).mean()) + 1e-9)


for name, g in GAIN.items():
    with wave.open(os.path.join(sys.argv[1], name + ".wav")) as w:
        p = w.getparams()
        x = np.frombuffer(w.readframes(p.nframes), np.int16).reshape(-1, p.nchannels) / 32768.0
    y = limit(x, p.framerate, g)
    out = np.round(y * 32767).astype(np.int16)
    with wave.open(os.path.join(sys.argv[2], name + ".wav"), "wb") as w:
        w.setparams(p)
        w.writeframes(out.tobytes())
    print("%-16s rms %.1f -> %.1f dB (%+.1f), tepe %.2f dB, tavanda ornek %.2f%%" % (name, rms(x), rms(y), rms(y) - rms(x), 20 * np.log10(np.abs(y).max()), 100 * (np.abs(y) > CEIL * 0.999).mean()))
