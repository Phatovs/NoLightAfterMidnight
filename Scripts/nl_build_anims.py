# -*- coding: utf-8 -*-
# Videodan yakalanan animasyonlardan oyunda kullanılan temiz kopyaları üretir: /Game/Animasyonlar/Oyun
# Orijinallere dokunmaz; tekrar çalıştırılırsa kopyaları yeniden yazar.
#
# Yürüme/koşma: çekimlerde ayaklar yerden kalkmıyor (çekim hatası). Gövde + baş + kollar çekimden,
#   bacaklar Unreal'ın yürüyüş/koşusundan alınır; kol salınımı adımlarla eşlenir, tek adımlık kusursuz döngü olur.
#   Her döngü sol ayak en öndeyken başlar (oyunda karışırken adımlar aynı fazda kalır).
# Diğerleri: tüm vücut çekimden; sıçrama ve titreme temizlenir, yön ve başlangıç yeri düzeltilir.
#
# Çalıştırma (editör kapalıyken): UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<tam yol>\Scripts\nl_build_anims.py" -nullrhi -unattended
# Editör açıkken: Tools > Execute Python Script
import json
import math
import os
import traceback

import unreal

OUT = "/Game/Animasyonlar/Oyun"
FPS = 30
CM = "/Game/CaptureManager/"
VID = CM + "Imports/video/animasyonlar/"
NEW = CM + "Imports/Yeni_Animasyon/"
UN = "/Game/Characters/Mannequins/Anims/Unarmed/"

WALK = VID + "Yürüme_Animasyonu/AS_Perf_20_33_52_2"
BACK = VID + "GeriGeri_Yürüme/WhatsApp_Video_2026-11-29_at_20_33_39_1/AS_Perf_20_33_39_2"
SIDE = VID + "Yandan_Yürüme/AS_Perf_20_34_03_2"
RUN = CM + "Animasyon/diğer_animasyon/ss/kk/AS_NewMetaHumanPerformance1"
SNEAK = CM + "Animasyon/diğer_animasyon/ss/AS_NewMetaHumanPerformance1"

# ad, bacaklar, üst gövde, (çekimde aranacak aralık sn), (döngü süresi aralığı sn)
LOCO = [
    ("AS_NL_Walk_Fwd", UN + "Walk/MF_Unarmed_Walk_Fwd", WALK, (1.0, 6.8), (1.0, 2.0)),
    ("AS_NL_Walk_Bwd", UN + "Walk/MF_Unarmed_Walk_Bwd", BACK, (1.0, 7.0), (1.0, 2.2)),
    ("AS_NL_Walk_Left", UN + "Walk/MF_Unarmed_Walk_Left", SIDE, (2.5, 10.5), (1.0, 2.0)),
    ("AS_NL_Walk_Right", UN + "Walk/MF_Unarmed_Walk_Right", SIDE, (2.5, 10.5), (1.0, 2.0)),
    ("AS_NL_Run_Fwd", UN + "Jog/MF_Unarmed_Jog_Fwd", RUN, (3.0, 9.4), (0.8, 2.0)),
    ("AS_NL_Run_Bwd", UN + "Jog/MF_Unarmed_Jog_Bwd", RUN, (3.0, 9.4), (0.8, 2.0)),
    ("AS_NL_Run_Left", UN + "Jog/MF_Unarmed_Jog_Left", RUN, (3.0, 9.4), (0.8, 2.0)),
    ("AS_NL_Run_Right", UN + "Jog/MF_Unarmed_Jog_Right", RUN, (3.0, 9.4), (0.8, 2.0)),
    ("AS_NL_Saboteur_Sneak", UN + "Walk/MF_Unarmed_Walk_Fwd", SNEAK, (0.6, 7.5), (1.2, 2.6)),
]
# ad, çekim, başlangıç, bitiş, döngü mü (baş-son karıştırma süresi sn; 0 = döngü değil),
# sabit yön: "" = çekimdeki gibi, "hips" = gövde hep ileri baksın, "head" = yüz hep ileri baksın (çekimde dönülmüşse)
ACTIONS = [
    ("AS_NL_Drowned_Threat", VID + "Boğulmuş_kamerahareketyapıyor/AS_Perf_20_31_39_2", 2.6, 9.4, 0.6, ""),
    ("AS_NL_Drowned_CoverFace", NEW + "Boğulmuş_ışık/AS_Perf_12_37_16_2", 7.0, 9.9, 0.0, "hips"),
    ("AS_NL_Drowned_FlashHit", NEW + "Boğulmuş_kamera_flash_patlaması/AS_Perf_12_37_18_2", 2.6, 3.95, 0.0, ""),   # sonrası yatağa düşüyor: oyunda havada yatar gibi görünürdü
    # Kamera ışığı patlayınca rastgele oynayan diğer tepkiler
    ("AS_NL_Drowned_Flash_Shield", NEW + "Boğulmuş_ışık/AS_Perf_12_37_16_2", 2.3, 4.4, 0.0, "hips"),
    ("AS_NL_Drowned_Flash_Double", NEW + "Boğulmuş_ışık/AS_Perf_12_37_16_2", 3.3, 4.95, 0.0, ""),
    ("AS_NL_Drowned_Flash_Arm", NEW + "Boğulmuş_ışık/AS_Perf_12_37_16_2", 6.0, 7.7, 0.0, "hips"),
    ("AS_NL_Drowned_Flash_Head", NEW + "Boğulmuş_kamera_flash_patlaması/AS_Perf_12_37_18_2", 1.4, 3.3, 0.0, "hips"),
    ("AS_NL_Drowned_Flash_Turn", CM + "Animasyon/Duzeltilmis/AS_PERF_19_59_23_Duzeltilmis", 0.7, 3.8, 0.0, ""),
    # Kameraya bakışlar (çekimlerin saldırıdan önceki, sadece baktığı kısımları; döngü)
    ("AS_NL_Drowned_Look_Stare", NEW + "Boğulmuş_kamera_saldırısı/AS_Perf_12_37_23_2", 0.8, 6.3, 0.6, "hips"),
    ("AS_NL_Drowned_Look_Lean", VID + "Boğulmuş_Kamera_Saldırı_1/WhatsApp_Video_2026-11-29_at_20_22_25_1/AS_Perf_20_22_25_2", 2.4, 6.4, 0.6, "hips"),
    ("AS_NL_Drowned_Attack", NEW + "Boğulmuş_oyuncuyaSaldırısııı/AS_Perf_12_35_33_2", 0.8, 2.05, 0.0, "head"),
    # Oyuncuya saldırılar: Boğulmuş, Koşucu ve Anne her seferinde rastgele birini yapar
    ("AS_NL_Attack_Wide", NEW + "Boğulmuş_oyuncuyaSaldırısı/AS_Perf_12_35_30_2", 3.8, 5.0, 0.0, "head"),
    ("AS_NL_Attack_Claw", NEW + "Boğulmuş_oyuncuyaSaldırısıııııııı/AS_Perf_12_35_36_2", 2.9, 4.3, 0.0, "head"),
    ("AS_NL_Attack_Slam", NEW + "Boğulmuş_1Saldırı/AS_Perf_12_37_06__1__2", 5.7, 7.0, 0.0, "head"),
    ("AS_NL_Attack_Swing", NEW + "Saldırı/AS_Perf_12_37_10_2", 5.9, 7.4, 0.0, "head"),
    ("AS_NL_Attack_Crush", NEW + "Boğulmuş_kamera_saldırısı/AS_Perf_12_37_23_2", 6.9, 8.1, 0.0, "head"),
    ("AS_NL_Saboteur_Tamper", VID + "Sabotajcı_jeneretörü_bozuyordur/AS_Perf_20_22_47_2", 1.9, 7.2, 0.0, ""),
    ("AS_NL_Player_PickupCan", VID + "Benzin_yerden_alma/AS_Perf_20_33_15_2", 6.9, 10.3, 0.0, ""),
    ("AS_NL_Player_DropCan", VID + "Benzin_bırakma/AS_Perf_20_22_49_2", 0.6, 4.0, 0.0, ""),
]

EAL = unreal.EditorAssetLibrary
APE = unreal.AnimPoseExtensions
WS, LS = unreal.AnimPoseSpaces.WORLD, unreal.AnimPoseSpaces.LOCAL
REPORT = {}


# ---- quaternion (x, y, z, w) ----
def qmul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)


def qinv(q): return (-q[0], -q[1], -q[2], q[3])


def qn(q):
    l = math.sqrt(sum(c * c for c in q)) or 1.0
    return tuple(c / l for c in q)


def qrot(q, p):
    r = qmul(qmul(q, (p[0], p[1], p[2], 0.0)), qinv(q))
    return r[:3]


def qyaw(rad): return (0.0, 0.0, math.sin(rad / 2), math.cos(rad / 2))


def nlerp(a, b, t):
    if sum(x * y for x, y in zip(a, b)) < 0:
        b = tuple(-x for x in b)
    return qn(tuple(x + (y - x) * t for x, y in zip(a, b)))


def lerp(a, b, t): return tuple(x + (y - x) * t for x, y in zip(a, b))


def qang(a, b): return 2 * math.acos(min(1.0, abs(sum(x * y for x, y in zip(a, b)))))


def smooth(x):
    x = min(1.0, max(0.0, x))
    return x * x * (3 - 2 * x)


class Clip(object):
    """Bir animasyonun bütün karelerini (yerel uzayda) okur, isteğe bağlı temizler."""

    def __init__(self, path, clean):
        self.seq = unreal.load_asset(path)
        if not self.seq:
            raise RuntimeError("bulunamadı: " + path)
        self.length = self.seq.get_play_length()
        self.n = int(round(self.length * FPS)) + 1
        opt = unreal.AnimPoseEvaluationOptions()
        self.names, self.pos, self.rot = None, [], []
        self.cs = {b: [] for b in ("root", "pelvis", "spine_01", "spine_03", "head", "thigh_l", "thigh_r", "foot_l", "foot_r", "hand_l", "hand_r")}
        for f in range(self.n):
            pose = APE.get_anim_pose_at_time(self.seq, min(f / float(FPS), self.length), opt)
            if self.names is None:
                self.names = [str(b) for b in APE.get_bone_names(pose)]
            P, R = [], []
            for b in self.names:
                t = APE.get_bone_pose(pose, b, LS)
                P.append((t.translation.x, t.translation.y, t.translation.z))
                q = (t.rotation.x, t.rotation.y, t.rotation.z, t.rotation.w)
                R.append(q)
            self.pos.append(P)
            self.rot.append(R)
            for b in self.cs:
                t = APE.get_bone_pose(pose, b, WS)
                self.cs[b].append(((t.translation.x, t.translation.y, t.translation.z), (t.rotation.x, t.rotation.y, t.rotation.z, t.rotation.w)))
        self.idx = {b: i for i, b in enumerate(self.names)}
        self.fixed = 0
        if clean:
            self._clean()

    def _clean(self):
        # Tek karelik sıçramalar (Hampel) + titreme (Gauss). Quaternion işareti önce düzeltilir.
        n = self.n
        r = 3
        k = [math.exp(-(j * j) / (2 * 1.3 * 1.3)) for j in range(-r, r + 1)]

        def filt(s):
            out = list(s)
            for i in range(n):
                w = sorted(s[max(0, i - 3):i + 4])
                m = w[len(w) // 2]
                mad = sorted(abs(x - m) for x in w)[len(w) // 2]
                if abs(s[i] - m) > 3 * 1.4826 * max(mad, 1e-4) and abs(s[i] - m) > 0.03:
                    out[i] = m
                    self.fixed += 1
            res = []
            for i in range(n):
                a = b = 0.0
                for j in range(-r, r + 1):
                    a += out[min(n - 1, max(0, i + j))] * k[j + r]
                    b += k[j + r]
                res.append(a / b)
            return res

        for bi in range(len(self.names)):
            for f in range(1, n):
                if sum(x * y for x, y in zip(self.rot[f][bi], self.rot[f - 1][bi])) < 0:
                    self.rot[f][bi] = tuple(-x for x in self.rot[f][bi])
            ch = [filt([self.rot[f][bi][c] for f in range(n)]) for c in range(4)]
            for f in range(n):
                self.rot[f][bi] = qn(tuple(ch[c][f] for c in range(4)))
        pb = self.idx["pelvis"]
        ch = [filt([self.pos[f][pb][c] for f in range(n)]) for c in range(3)]
        for f in range(n):
            self.pos[f][pb] = tuple(ch[c][f] for c in range(3))

    def sample(self, t, wrap=False):
        if wrap:
            t = t % self.length
        x = min(max(t, 0.0) * FPS, self.n - 1.0)
        a = int(x)
        b = min(a + 1, self.n - 1)
        u = x - a
        return ([lerp(p, q, u) for p, q in zip(self.pos[a], self.pos[b])], [nlerp(p, q, u) for p, q in zip(self.rot[a], self.rot[b])])

    def sig(self, t, fn, wrap=False):
        if wrap:
            t = t % self.length
        x = min(max(t, 0.0) * FPS, self.n - 1.0)
        a = int(x)
        b = min(a + 1, self.n - 1)
        return fn(a) + (fn(b) - fn(a)) * (x - a)

    def facing(self, f):
        a, b = self.cs["thigh_l"][f][0], self.cs["thigh_r"][f][0]
        return math.atan2(-(b[0] - a[0]), b[1] - a[1])  # ileri = sağ x yukarı

    def mean_facing(self, t0, t1):
        fs = range(int(t0 * FPS), min(self.n, int(t1 * FPS) + 1))
        return math.atan2(sum(math.sin(self.facing(f)) for f in fs), sum(math.cos(self.facing(f)) for f in fs))


CACHE = {}


def clip(path, clean):
    if path not in CACHE:
        CACHE[path] = Clip(path, clean)
    return CACHE[path]


def write(name, names, frames):
    """frames: [(pos listesi, rot listesi)] yerel uzay"""
    path = OUT + "/" + name
    # Varsa üzerine yaz (C++ sınıfları bu asset'lere bağlı: silinip yeniden oluşturulamaz)
    seq = unreal.load_asset(path) if EAL.does_asset_exist(path) else None
    if not seq:
        fac = unreal.AnimSequenceFactory()
        mesh = unreal.load_asset("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple")
        fac.set_editor_property("target_skeleton", mesh.get_editor_property("skeleton"))
        fac.set_editor_property("preview_skeletal_mesh", mesh)
        seq = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, OUT, unreal.AnimSequence, fac)
    c = seq.get_editor_property("controller")
    c.open_bracket("NL anim", False)
    c.set_frame_rate(unreal.FrameRate(FPS, 1), False)
    c.set_number_of_frames(unreal.FrameNumber(len(frames) - 1), False)
    c.remove_all_bone_tracks(False)
    one = [unreal.Vector(1, 1, 1)] * len(frames)
    for bi, b in enumerate(names):
        rot = [frames[0][1][bi]]
        for f in frames[1:]:
            q = f[1][bi]
            if sum(x * y for x, y in zip(q, rot[-1])) < 0:
                q = tuple(-x for x in q)
            rot.append(q)
        c.add_bone_curve(b, False)
        c.set_bone_track_keys(b, [unreal.Vector(*f[0][bi]) for f in frames], [unreal.Quat(*q) for q in rot], one, False)
    c.close_bracket(False)
    seq.set_editor_property("enable_root_motion", False)
    EAL.save_loaded_asset(seq, False)
    return seq


def build_loco(name, legs_path, up_path, rng, prange):
    legs = clip(legs_path, False)
    up = clip(up_path, True)
    rt = legs.cs["root"]
    move = (rt[-1][0][0] - rt[0][0][0], rt[-1][0][1] - rt[0][0][1])
    dist = math.hypot(*move)
    d = (move[0] / dist, move[1] / dist)
    # adım sayısı ve sol ayağın hareket yönünde en önde olduğu an
    stride = lambda f: (legs.cs["foot_l"][f][0][0] - legs.cs["foot_r"][f][0][0]) * d[0] + (legs.cs["foot_l"][f][0][1] - legs.cs["foot_r"][f][0][1]) * d[1]
    s = [stride(f) for f in range(legs.n)]
    cyc = max(1, int(round(sum(1 for a, b in zip(s, s[1:]) if a * b < 0) / 2.0)))
    LP = legs.length / cyc
    lead = max(range(int(LP * FPS)), key=lambda f: s[f]) / float(FPS)

    # çekimde en iyi döngü: sağ elin en önde olduğu anda başlar, baş ve son en benzer
    def hand(f):
        fc = up.facing(f)
        fx, fy = math.cos(fc), math.sin(fc)
        a, b = up.cs["hand_l"][f][0], up.cs["hand_r"][f][0]
        return (a[0] - b[0]) * fx + (a[1] - b[1]) * fy
    H = [hand(f) for f in range(up.n)]
    amp = max(H[int(rng[0] * FPS):int(rng[1] * FPS)]) - min(H[int(rng[0] * FPS):int(rng[1] * FPS)])
    keys = [up.idx[b] for b in ("spine_01", "spine_03", "neck_01", "upperarm_l", "lowerarm_l", "upperarm_r", "lowerarm_r")]
    best = None
    mins = [f for f in range(max(3, int((rng[0] + 0.35) * FPS)), min(up.n - 3, int(rng[1] * FPS))) if H[f] <= min(H[f - 3:f + 4])]
    for i, a in enumerate(mins):
        for b in mins[i + 1:]:
            P = (b - a) / float(FPS)
            if not prange[0] <= P <= prange[1]:
                continue
            seg = H[a:b]
            swing = (max(seg) - min(seg)) / max(amp, 1e-3)
            err = sum(qang(up.rot[a][k], up.rot[b][k]) for k in keys) / len(keys)
            err += abs(math.atan2(math.sin(up.facing(b) - up.facing(a)), math.cos(up.facing(b) - up.facing(a)))) * 0.5
            score = err + 0.35 * (1.0 - swing)
            if best is None or score < best[0]:
                best = (score, a / float(FPS), P, math.degrees(err), swing)
    if best is None:
        raise RuntimeError("döngü bulunamadı (%d aday)" % len(mins))
    _, U0, UP, uerr, swing = best

    # yön farkı: çekimin ortalama yönü bacakların yönüne çevrilir (gövde burulması korunur)
    lf = legs.mean_facing(0, legs.length)
    dyaw = lf - up.mean_facing(U0, U0 + UP)
    turn = qyaw(dyaw)
    pel, sp1, root = legs.idx["pelvis"], legs.idx["spine_01"], legs.idx["root"]
    upper = [i for i, b in enumerate(legs.names) if b in UPPER]
    N = int(round(LP * FPS))
    frames = []
    for f in range(N + 1):
        u = (f % N) / float(N)
        lp, lr = legs.sample(lead + u * LP, True)
        k = smooth((u - 0.7) / 0.3)
        if k > 0:  # bacak döngüsü bir önceki adıma kapanır
            p2, r2 = legs.sample(lead + (u - 1) * LP, True)
            lp = [lerp(a, b, k) for a, b in zip(lp, p2)]
            lr = [nlerp(a, b, k) for a, b in zip(lr, r2)]
        t = U0 + u * UP
        up_p, up_r = up.sample(t)
        fp = up.sample(t)[1]
        s1 = csrot(up, up_r)
        if k > 0:
            _, r2 = up.sample(t - UP)
            s2 = csrot(up, r2)
            up_r = [nlerp(a, b, k) for a, b in zip(up_r, r2)]
            s1 = nlerp(s1, s2, k)
        lp, lr = list(lp), list(lr)
        lp[root], lr[root] = (0.0, 0.0, 0.0), (0.0, 0.0, 0.0, 1.0)
        for i in upper:
            j = up.idx.get(legs.names[i])
            if j is not None:
                lr[i] = up_r[j]
        lr[sp1] = qn(qmul(qinv(lr[pel]), qmul(turn, s1)))
        frames.append((lp, lr))
    write(name, legs.names, frames)
    REPORT[name] = "bacak %d adım/klip, hız %.0f cm/sn, döngü %.2f sn | çekim %.2f-%.2f sn, baş-son farkı %.1f derece, kol salınımı %%%d, temizlenen %d" % (
        cyc, dist / legs.length, LP, U0, U0 + UP, uerr, swing * 100, up.fixed)


UPPER = set()


def csrot(c, rot):
    """spine_01'in bileşen uzayındaki dönüşü (root * pelvis * spine_01)"""
    q = (0.0, 0.0, 0.0, 1.0)
    for b in ("root", "pelvis", "spine_01"):
        q = qmul(q, rot[c.idx[b]])
    return qn(q)


def head_axis(ref):
    """Kafa kemiğinin yerel uzayında 'yüzün baktığı yön' (hazır yürüyüşten: orada yüz ileri bakar)"""
    s = [0.0, 0.0, 0.0]
    for f in range(ref.n):
        a = ref.mean_facing(0, ref.length)
        v = qrot(qinv(ref.cs["head"][f][1]), (math.cos(a), math.sin(a), 0.0))
        s = [x + y for x, y in zip(s, v)]
    l = math.sqrt(sum(x * x for x in s))
    return tuple(x / l for x in s)


def turn_track(c, ref, t0, t1, mode):
    """Her kare için, seçilen yönü ileriye çeviren (yumuşatılmış) dönüş açısı"""
    want = ref.mean_facing(0, ref.length)
    ax = head_axis(ref)
    out = []
    for f in range(c.n):
        if mode == "head":
            v = qrot(c.cs["head"][f][1], ax)
            a = math.atan2(v[1], v[0])
        else:
            a = c.facing(f)
        d = want - a
        if out:
            d = out[-1] + math.atan2(math.sin(d - out[-1]), math.cos(d - out[-1]))
        out.append(d)
    r = 6 if mode == "head" else 10
    return [sum(out[min(c.n - 1, max(0, f + j))] for j in range(-r, r + 1)) / (2 * r + 1) for f in range(c.n)]


def leg_fk(c, p, r, side):
    """Kalça, diz, bilek ve ayak ucu (bileşen uzayı) ile kalça kemiğinin dönüşü"""
    q, x = r[c.idx["pelvis"]], p[c.idx["pelvis"]]
    out = []
    for b in ("thigh_", "calf_", "foot_", "ball_"):
        i = c.idx[b + side]
        x = tuple(a + d for a, d in zip(x, qrot(q, p[i])))
        q = qmul(q, r[i])
        out.append((x, qn(q)))
    return out


def sub(a, b): return tuple(x - y for x, y in zip(a, b))


def dot(a, b): return sum(x * y for x, y in zip(a, b))


def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def unit(a):
    l = math.sqrt(dot(a, a)) or 1.0
    return tuple(x / l for x in a)


def fix_knees(c, frames, limit=50.0):
    """Çekimde ters dönen diz: bacak, kalça-bilek ekseni çevresinde öne çevrilir (ayak yerinde ve yönünde kalır)"""
    worst = 0.0
    pel = c.idx["pelvis"]
    for s in ("l", "r"):
        turn = []
        for p, r in frames:
            hip, knee, ankle, _ = leg_fk(c, p, r, s)
            side = unit(sub(leg_fk(c, p, r, "r")[0][0], leg_fk(c, p, r, "l")[0][0]))
            axis = unit(sub(ankle[0], hip[0]))
            k = sub(knee[0], hip[0])
            off = sub(k, tuple(a * dot(k, axis) for a in axis))
            size = math.sqrt(dot(off, off))
            front = unit(cross(axis, side))
            a = math.degrees(math.atan2(dot(cross(front, off), axis), dot(front, off)))
            over = 0.0 if abs(a) <= limit else -(a - math.copysign(limit, a))
            over *= smooth((size - 1.5) / 3.0)
            worst = max(worst, abs(over))
            turn.append(over)
        n = len(turn)
        turn = [sum(turn[min(n - 1, max(0, f + j))] for j in range(-3, 4)) / 7.0 for f in range(n)]
        for f, (p, r) in enumerate(frames):
            if abs(turn[f]) < 0.2:
                continue
            hip, knee, ankle, _ = leg_fk(c, p, r, s)
            axis = unit(sub(ankle[0], hip[0]))
            h = math.radians(turn[f]) / 2
            q = (axis[0] * math.sin(h), axis[1] * math.sin(h), axis[2] * math.sin(h), math.cos(h))
            thigh, calf, foot = qmul(q, hip[1]), qmul(q, knee[1]), ankle[1]
            r[c.idx["thigh_" + s]] = qn(qmul(qinv(r[pel]), thigh))
            r[c.idx["foot_" + s]] = qn(qmul(qinv(calf), foot))
    return worst


def plant_feet(c, frames, loop):
    """Yere basan ayak yerinde kalır: gövdenin yatay hareketi, basan ayağın kaymasını sıfırlayacak şekilde yeniden hesaplanır"""
    pel = c.idx["pelvis"]
    legs = [[leg_fk(c, p, r, s) for s in ("l", "r")] for p, r in frames]
    low = [[min(l[k][j][0][2] for l in legs) for j in (2, 3)] for k in (0, 1)]
    dx = [(0.0, 0.0)]
    for a, b in zip(legs, legs[1:]):
        vx = vy = total = 0.0
        for k in (0, 1):
            for j in (2, 3):
                w = math.exp(-max(0.0, 0.5 * (a[k][j][0][2] + b[k][j][0][2]) - low[k][j - 2]) / 1.5) + 1e-4
                vx += w * (b[k][j][0][0] - a[k][j][0][0])
                vy += w * (b[k][j][0][1] - a[k][j][0][1])
                total += w
        dx.append((dx[-1][0] - vx / total, dx[-1][1] - vy / total))
    n = len(frames) - 1
    if loop:   # döngünün başı ve sonu aynı yerde
        dx = [(x - dx[n][0] * f / n, y - dx[n][1] * f / n) for f, (x, y) in enumerate(dx)]
    for (p, r), (x, y) in zip(frames, dx):
        p[pel] = (p[pel][0] + x, p[pel][1] + y, p[pel][2])
    if loop:
        m = [sum(p[pel][k] for p, r in frames) / len(frames) for k in (0, 1)]
        for p, r in frames:
            p[pel] = (p[pel][0] - m[0], p[pel][1] - m[1], p[pel][2])
    return max(math.hypot(*d) for d in dx)


# Ayakları yerde kayan çekimler (saldırılarda kafa kameraya sabitlenir, gerek yok)
PLANT = ("Drowned_CoverFace", "Drowned_Flash", "Drowned_Look", "Drowned_Threat")


def build_action(name, path, t0, t1, loop, steady):
    c = clip(path, True)
    ref = clip(UN + "Walk/MF_Unarmed_Walk_Fwd", False)
    # başlangıçta ileri bakar; oyundaki yerinden kaymadan başlar
    turn = qyaw(ref.mean_facing(0, ref.length) - c.mean_facing(t0, t0 + (t1 - t0 if loop else 0.5)))
    track = turn_track(c, ref, t0, t1, steady) if steady else None
    pel, root = c.idx["pelvis"], c.idx["root"]

    def world_pelvis(p, r):
        a = qrot(r[root], p[pel])
        return tuple(x + y for x, y in zip(p[root], a)), qmul(r[root], r[pel])
    p0 = world_pelvis(*c.sample(t0))[0]
    if loop:
        fs = [world_pelvis(*c.sample(t0 + (t1 - t0) * i / 20.0))[0] for i in range(21)]
        p0 = tuple(sum(x[k] for x in fs) / len(fs) for k in range(3))
    N = int(round((t1 - t0 - loop) * FPS))
    frames = []
    for f in range(N + 1):
        t = t0 + loop + f / float(FPS)
        p, r = c.sample(t)
        if loop:
            k = smooth((f / float(FPS) - (N / float(FPS) - loop)) / loop)
            if k > 0:
                p2, r2 = c.sample(t - N / float(FPS))
                p = [lerp(a, b, k) for a, b in zip(p, p2)]
                r = [nlerp(a, b, k) for a, b in zip(r, r2)]
        p, r = list(p), list(r)
        wp, wr = world_pelvis(p, r)
        if track:
            turn = qyaw(track[min(c.n - 1, int(round(t * FPS)))])
        q = qrot(turn, (wp[0] - p0[0], wp[1] - p0[1], 0.0))
        p[root], r[root] = (0.0, 0.0, 0.0), (0.0, 0.0, 0.0, 1.0)
        p[pel], r[pel] = (q[0], q[1], wp[2]), qn(qmul(turn, wr))
        frames.append((p, r))
    knee = moved = 0.0
    if any(k in name for k in PLANT):
        knee = fix_knees(c, frames)
        moved = plant_feet(c, frames, loop)
    write(name, c.names, frames)
    REPORT[name] = "%.2f sn, temizlenen %d, diz düzeltme %.0f derece, ayak sabitleme %.0f cm" % (N / float(FPS), c.fixed, knee, moved)


def main():
    if not EAL.does_directory_exist(OUT):
        EAL.make_directory(OUT)
    ref = clip(UN + "Walk/MF_Unarmed_Walk_Fwd", False)
    mesh = unreal.load_asset("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple")
    # spine_01 ve altındaki bütün kemikler (parmaklar dahil)
    stack = ["spine_01"]
    kids = {}
    for b in ref.names:
        p = str(mesh.get_bone_parent(b))
        kids.setdefault(p, []).append(b)
    while stack:
        b = stack.pop()
        UPPER.add(b)
        stack += kids.get(b, [])
    REPORT["_upper"] = "%d / %d kemik" % (len(UPPER), len(ref.names))
    only = os.environ.get("NL_ANIM_ONLY", "")
    for fn, items in ((build_loco, LOCO), (build_action, ACTIONS)):
        for it in items:
            if only and not any(o in it[0] for o in only.split(",")):
                continue
            try:
                fn(*it)
            except Exception:
                REPORT[it[0]] = "HATA " + traceback.format_exc()[-600:]
    for k in sorted(REPORT):
        (unreal.log_error if REPORT[k].startswith("HATA") else unreal.log)("NLANIM %s: %s" % (k, REPORT[k]))
    out = os.environ.get("NL_ANIM_REPORT")
    if out:
        json.dump(REPORT, open(out, "w", encoding="utf-8"), ensure_ascii=False, indent=1)


main()
