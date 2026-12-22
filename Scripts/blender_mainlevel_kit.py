# No Light After Midnight - MainLevel modüler parça kiti (Blender)
# Eksik parçalar: uçurum/kaya, iskele, merdiven, çit, deniz feneri, depo kulübesi, evin temeli/düz duvarları, ağaç, bitki.
# Kurallar: her yüz DÖRTGEN (üçgen ve çokgen yok, betik denetler), ölçü metre, pivot parçanın altında, modüller ızgaraya oturur.
# Çalıştırma: blender.exe -b --factory-startup --python Scripts/blender_mainlevel_kit.py -- <çıktı klasörü>
# Çıktı: <çıktı>/FBX/SM_ML_*.fbx ve <çıktı>/kit.blend (ön izleme ve düzenleme için)
import json
import math
import os
import random
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

OUT = sys.argv[sys.argv.index("--") + 1]
os.makedirs(os.path.join(OUT, "FBX"), exist_ok=True)
V = Vector
TAU = math.tau

# Malzeme -> dokunun bir karosu kaç metre
TILE = {"Rock": 3.2, "Wood": 1.6, "WoodDark": 1.6, "White": 3.0, "Red": 3.0, "Stone": 1.8, "Needles": 1.1, "Bark": 1.0,
        "Metal": 1.0, "RedMetal": 1.4, "Glass": 1.0, "Lens": 1.0, "Tuft": 0.8, "Rope": 0.4, "duvar1": 1.0}
MODELS = []


class Part:
    def __init__(self, name, smooth_angle=35.0):
        self.name, self.angle = name, smooth_angle
        self.bm = bmesh.new()
        self.uv = self.bm.loops.layers.uv.new("UVMap")
        self.mats = []
        self.rng = random.Random(name)

    def quad(self, pts, mat, uvs=None, grain=None, off=(0.0, 0.0)):
        f = self.bm.faces.new([self.bm.verts.new(p) for p in pts])
        f.smooth = True
        if mat not in self.mats:
            self.mats.append(mat)
        f.material_index = self.mats.index(mat)
        if uvs is None:
            s = TILE[mat]
            n = (V(pts[2]) - V(pts[0])).cross(V(pts[3]) - V(pts[1]))
            n = n.normalized() if n.length > 1e-9 else V((0, 0, 1))
            t = V(grain) if grain is not None else (V((0, 0, 1)).cross(n) if abs(n.z) < 0.8 else V((1, 0, 0)))
            t = t - n * t.dot(n)
            if t.length < 0.2:   # tahtanın uç kesiti
                t = n.orthogonal()
            t.normalize()
            b = n.cross(t)
            uvs = [(V(p).dot(t) / s + off[0], V(p).dot(b) / s + off[1]) for p in pts]
        for lp, uv in zip(f.loops, uvs):
            lp[self.uv].uv = uv

    def solid(self, fn, ni, nj, nk, mat, present=None, wrap_i=False, uvfn=None, grain=None, off=(0.0, 0.0)):
        """Yapısal ızgaradan kapalı hacim: dolu hücre ile boş hücre arasındaki her yüz bir dörtgendir.
        fn(i, j, k) -> nokta; i, j, k sağ el sırasında artmalı. mat bir ad ya da mat(i, j, k, yön)."""
        def has(i, j, k):
            if wrap_i:
                i %= ni
            if not (0 <= i < ni and 0 <= j < nj and 0 <= k < nk):
                return False
            return present is None or present(i, j, k)

        P = lambda i, j, k: V(fn(i, j, k))
        for i in range(ni):
            for j in range(nj):
                for k in range(nk):
                    if not has(i, j, k):
                        continue
                    a, b, c = i + 1, j + 1, k + 1
                    for d, nb, idx in (
                            ("-i", (i - 1, j, k), ((i, j, k), (i, j, c), (i, b, c), (i, b, k))),
                            ("+i", (a, j, k), ((a, j, k), (a, b, k), (a, b, c), (a, j, c))),
                            ("-j", (i, j - 1, k), ((i, j, k), (a, j, k), (a, j, c), (i, j, c))),
                            ("+j", (i, b, k), ((i, b, k), (i, b, c), (a, b, c), (a, b, k))),
                            ("-k", (i, j, k - 1), ((i, j, k), (i, b, k), (a, b, k), (a, j, k))),
                            ("+k", (i, j, c), ((i, j, c), (a, j, c), (a, b, c), (i, b, c)))):
                        if has(*nb):
                            continue
                        m = mat(i, j, k, d) if callable(mat) else mat
                        pts = [P(*q) for q in idx]
                        self.quad(pts, m, uvfn(pts, m) if uvfn else None, grain, off)

    def box(self, c, size, mat, rot=None, grain=None, seg=(1, 1, 1)):
        """Merkez + ölçü. grain: 0/1/2 yerel lif ekseni (varsayılan: en uzun eksen)."""
        c, s = V(c), V(size)
        rot = rot or Matrix.Identity(3)
        g = grain if grain is not None else max(range(3), key=lambda q: s[q])
        axis = rot @ V([1.0 if q == g else 0.0 for q in range(3)])
        fn = lambda i, j, k: c + rot @ V(((i / seg[0] - 0.5) * s.x, (j / seg[1] - 0.5) * s.y, (k / seg[2] - 0.5) * s.z))
        self.solid(fn, seg[0], seg[1], seg[2], mat, grain=axis if mat in ("Wood", "WoodDark", "Metal") else None,
                   off=(self.rng.random(), self.rng.random()))

    def beam(self, a, b, w, h, mat):
        """a-b arası kiriş (w yatay, h dikey kesit)."""
        a, b = V(a), V(b)
        x = (b - a).normalized()
        up = V((0, 0, 1)) if abs(x.z) < 0.95 else V((0, 1, 0))
        y = up.cross(x).normalized()
        self.box((a + b) / 2, ((b - a).length, w, h), mat, Matrix((x, y, x.cross(y))).transposed(), 0)

    def rings(self, fn, seg, nj, nk, mat, present=None, a0=0.0, a1=TAU, uvfn="cyl"):
        """Silindirik ızgara: fn(açı, j, k) -> (r, z). i açı, j yarıçap (içten dışa), k yükseklik."""
        full = abs(a1 - a0 - TAU) < 1e-6
        # sağ el sırası: j (dışa), i (açı), k (yukarı) -> solid'e (j, i, k) olarak verilir
        def pt(j, i, k):
            a = a0 + (a1 - a0) * i / seg
            r, z = fn(a, j, k)
            return (r * math.cos(a), r * math.sin(a), z)
        pres = (lambda j, i, k: present(i, j, k)) if present else None
        mat2 = (lambda j, i, k, d: mat(i, j, k, d)) if callable(mat) else mat

        def cyl(pts, m):
            s = TILE[m]
            c = sum(pts, V((0, 0, 0))) / 4
            n = (pts[2] - pts[0]).cross(pts[3] - pts[1])
            if abs(n.z) > 0.7 * n.length or uvfn != "cyl":
                return [(p.x / s, p.y / s) for p in pts]
            ca = math.atan2(c.y, c.x) % TAU
            rep = max(1, round(TAU * max(math.hypot(p.x, p.y) for p in pts) / s))
            out = []
            for p in pts:
                a = math.atan2(p.y, p.x) % TAU
                a += TAU if a - ca < -math.pi else -TAU if a - ca > math.pi else 0
                rad = math.hypot(p.x, p.y)
                side = abs(n.normalized().dot(V((-math.sin(ca), math.cos(ca), 0)))) > 0.7
                out.append((rad / s if side else a / TAU * rep, p.z / s))
            return out

        if not full:
            self.solid(pt, nj, seg, nk, mat2, pres, uvfn=cyl)
            return
        # tam tur: i ekseni sarılır (solid yalnız ilk ekseni sarar, sırayı koruyarak çevir)
        self.solid(lambda i, k, j: pt(j, i, k), seg, nk, nj, (lambda i, k, j, d: mat(i, j, k, d)) if callable(mat) else mat,
                   (lambda i, k, j: present(i, j, k)) if present else None, wrap_i=True, uvfn=cyl)

    def cyl(self, c, r, h, mat, seg=8, r2=None):
        """Dolu silindir; kapaklar dörtgen şeritlerle kapanır (seg çift olmalı)."""
        r2 = r if r2 is None else r2
        c = V(c)
        ring = lambda rr, z: [c + V((rr * math.cos(TAU * i / seg), rr * math.sin(TAU * i / seg), z)) for i in range(seg)]
        self.loft([ring(r, 0), ring(r2, h)], mat)

    def loft(self, rings, mat, cap0=True, cap1=True, cylinder_uv=True):
        n, s = len(rings[0]), TILE[mat]
        per = sum((rings[0][(i + 1) % n] - rings[0][i]).length for i in range(n))
        rep = max(1, round(per / s))
        v = 0.0
        for lo, hi in zip(rings, rings[1:]):
            dv = sum((b - a).length for a, b in zip(lo, hi)) / n / s
            for i in range(n):
                q = (i + 1) % n
                uv = [(i / n * rep, v), ((i + 1) / n * rep, v), ((i + 1) / n * rep, v + dv), (i / n * rep, v + dv)]
                if mat in ("Wood", "WoodDark"):      # lif yukarı doğru
                    uv = [(b, a) for a, b in uv]
                self.quad([lo[i], lo[q], hi[q], hi[i]], mat, uv if cylinder_uv else None)
            v += dv
        if cap1:
            self.cap(rings[-1], mat)
        if cap0:
            self.cap(rings[0][::-1], mat)

    def cap(self, ring, mat):
        n = len(ring)
        for i in range(n // 2 - 1):
            self.quad([ring[i], ring[i + 1], ring[n - 2 - i], ring[n - 1 - i]], mat)

    def finish(self, weld=1e-4, normals=None):
        bmesh.ops.remove_doubles(self.bm, verts=self.bm.verts, dist=weld)
        bad = [f for f in self.bm.faces if len(f.verts) != 4]
        if bad:
            raise RuntimeError("%s: %d yüz dörtgen değil" % (self.name, len(bad)))
        me = bpy.data.meshes.new(self.name)
        self.bm.to_mesh(me)
        self.bm.free()
        for m in self.mats:
            nm = "M_ML_" + m
            me.materials.append(bpy.data.materials.get(nm) or bpy.data.materials.new(nm))
        me.set_sharp_from_angle(angle=math.radians(self.angle))
        if normals:
            me.normals_split_custom_set_from_vertices([normals(v.co) for v in me.vertices])
        ob = bpy.data.objects.new(self.name, me)
        bpy.context.scene.collection.objects.link(ob)
        MODELS.append(ob)
        return ob


# ------------------------------------------------------------------ kaya

def rock_column(p, cx, cy, r, h, z0=0.0, levels=4, taper=0.75, n=8, squash=1.0, tilt=0.35):
    g = p.rng
    base = [r * g.uniform(0.78, 1.18) for _ in range(n)]
    ang = [TAU * (i + g.uniform(-0.28, 0.28)) / n for i in range(n)]
    tx, ty = g.uniform(-tilt, tilt), g.uniform(-tilt, tilt)
    lean = V((g.uniform(-0.05, 0.05), g.uniform(-0.05, 0.05), 0)) * h
    rings = []
    for k in range(levels + 1):
        t = k / levels
        s = 1 - (1 - taper) * t ** 1.4
        ring = []
        for i in range(n):
            rr = base[i] * s * g.uniform(0.93, 1.07)
            x, y = rr * math.cos(ang[i]), rr * math.sin(ang[i]) * squash
            z = z0 + h * (t + (g.uniform(-0.35, 0.35) / levels if 0 < k < levels else 0)) + (tx * x + ty * y) * t
            ring.append(V((cx + x, cy + y, z)) + lean * t)
        rings.append(ring)
    c = sum(rings[-1], V()) / n
    rings.append([c + (q - c) * 0.72 + V((0, 0, r * 0.16)) for q in rings[-1]])   # pahlı üst kenar
    p.loft(rings, "Rock", cap0=False, cylinder_uv=False)


def cliff(name, width, height, cols, depth):
    """Uçurum modülü: ön yüz -Y; arka taraf araziye gömülür. Altı açıktır (denizin içinde kalır)."""
    p = Part(name, 28)
    g = p.rng
    for i in range(cols):
        x = -width / 2 + width * (i + 0.5) / cols
        rock_column(p, x + g.uniform(-0.2, 0.2), g.uniform(-0.25, 0.35) * depth, width / cols * g.uniform(0.72, 0.9),
                    height * g.uniform(0.72, 1.0), levels=5, taper=0.8)
    for i in range(cols - 1):   # önde alçak ikinci sıra
        x = -width / 2 + width * (i + 1) / cols
        rock_column(p, x, -depth * g.uniform(0.45, 0.7), width / cols * g.uniform(0.45, 0.62), height * g.uniform(0.28, 0.58), levels=3, taper=0.7)
    return p.finish()


cliff("SM_ML_Cliff_A", 6.0, 9.0, 4, 1.8)
cliff("SM_ML_Cliff_B", 5.0, 6.5, 3, 1.8)
cliff("SM_ML_Cliff_C", 4.0, 4.0, 3, 1.4)
for nm, r, h, sq in (("SM_ML_Rock_A", 1.0, 1.1, 0.8), ("SM_ML_Rock_B", 0.7, 0.6, 1.1), ("SM_ML_Rock_C", 0.35, 0.32, 0.9)):
    p = Part(nm, 28)
    rock_column(p, 0, 0, r, h, z0=-0.25 * h, levels=2, taper=0.7, squash=sq, tilt=0.2)
    if nm != "SM_ML_Rock_C":
        rock_column(p, r * 0.9, r * 0.25, r * 0.55, h * 0.55, z0=-0.2 * h, levels=2, taper=0.7)
    p.finish()
for nm, r, h in (("SM_ML_SeaStack_A", 1.9, 7.5), ("SM_ML_SeaStack_B", 1.4, 4.8)):
    p = Part(nm, 28)
    rock_column(p, 0, 0, r, h, levels=5, taper=0.32, tilt=0.8)
    rock_column(p, r * 0.8, r * 0.3, r * 0.75, h * 0.55, levels=4, taper=0.4, tilt=0.6)
    rock_column(p, -r * 0.6, -r * 0.6, r * 0.8, h * 0.36, levels=3, taper=0.45, tilt=0.6)
    p.finish()

# ------------------------------------------------------------------ iskele (4 x 4 m karo, üst yüz z = 0)


def planks(p, w, d, n, z=0.0, th=0.07, mat="Wood"):
    """w (X) boyunca uzanan, Y'de dizili n tahta; üst yüz z."""
    pitch = d / n
    for i in range(n):
        y = -d / 2 + pitch * (i + 0.5)
        dz = p.rng.uniform(-0.012, 0.0)
        p.box((p.rng.uniform(-0.02, 0.02), y, z - th / 2 + dz), (w - 0.02, pitch - 0.018, th), mat,
              Matrix.Rotation(math.radians(p.rng.uniform(-0.25, 0.25)), 3, "Z"), 0)


p = Part("SM_ML_DockDeck_4x4")
planks(p, 4.0, 4.0, 16)
for x in (-1.7, 0.0, 1.7):
    p.box((x, 0, -0.19), (0.18, 4.0, 0.22), "WoodDark")
p.finish()
p = Part("SM_ML_Landing_2x4")          # merdiven sahanlığı
planks(p, 2.0, 4.0, 16)
for x in (-0.85, 0.85):
    p.box((x, 0, -0.17), (0.16, 4.0, 0.18), "WoodDark")
p.finish()
p = Part("SM_ML_DockPost_6m")           # üst uç z = 0.35, suya iner
p.cyl((0, 0, -5.65), 0.17, 5.9, "WoodDark", 8, 0.15)
p.cyl((0, 0, 0.25), 0.18, 0.1, "Metal", 8, 0.13)
p.finish(1e-5)
p = Part("SM_ML_CrossBrace_4m")         # kazıklar arası çapraz, X boyunca
p.beam((-2, 0, -2.6), (2, 0, -0.5), 0.09, 0.16, "WoodDark")
p.beam((-2, 0.1, -0.5), (2, 0.1, -2.6), 0.09, 0.16, "WoodDark")
p.finish()


def railing(name, L, rise=0.0, top=1.0):
    """Korkuluk, X boyunca 0..L; rise: uçtaki yükseklik farkı."""
    p = Part(name)
    n = max(1, round(L / 1.6))
    for i in range(n + 1):
        x = L * i / n
        z = rise * i / n
        p.box((min(max(x, 0.06), L - 0.06), 0, z + top / 2 - 0.05), (0.12, 0.12, top + 0.1), "WoodDark")
    for h in (0.5, 0.95):
        p.beam((0, 0, h), (L, 0, h + rise), 0.06, 0.1, "Wood")
    p.finish()


STEP_H, STEP_D, STEPS = 0.19, 0.30, 8
railing("SM_ML_Railing_2m", 2.0)
railing("SM_ML_Railing_4m", 4.0)
railing("SM_ML_StairRailing", STEP_D * STEPS, STEP_H * STEPS)
p = Part("SM_ML_StairFlight")            # 8 basamak: +X yönünde 2.4 m ileri, 1.52 m yukarı, 1.8 m geniş
for i in range(STEPS):
    p.box((STEP_D * (i + 0.5) - 0.01, 0, STEP_H * (i + 1) - 0.03), (STEP_D + 0.03, 1.8, 0.06), "Wood", None, 1)
    p.box((STEP_D * i + 0.02, 0, STEP_H * (i + 0.5) - 0.03), (0.03, 1.7, STEP_H - 0.06), "WoodDark", None, 1)
for y in (-0.86, 0.86):
    p.beam((0.02, y, -0.08), (STEP_D * STEPS + 0.02, y, STEP_H * STEPS - 0.08), 0.08, 0.26, "WoodDark")
p.finish()

p = Part("SM_ML_Crane")                  # iskele vinci, kol +X
p.box((0, 0, 1.75), (0.24, 0.24, 3.5), "WoodDark")
p.beam((-0.7, 0, 3.4), (2.3, 0, 3.4), 0.2, 0.2, "WoodDark")
p.beam((0, 0, 2.3), (1.1, 0, 3.32), 0.12, 0.14, "WoodDark")
p.beam((0, 0, 0.1), (-0.75, 0, 0.1), 0.2, 0.2, "WoodDark")
p.beam((-0.65, 0, 0.15), (0, 0, 1.5), 0.1, 0.12, "WoodDark")
p.cyl((2.1, 0, 1.75), 0.025, 1.6, "Rope", 6)
p.box((2.1, 0, 1.62), (0.14, 0.08, 0.26), "Metal")
p.box((2.17, 0, 1.44), (0.22, 0.05, 0.06), "Metal")
p.finish()
p = Part("SM_ML_Crate")
p.box((0, 0, 0.35), (0.64, 0.64, 0.64), "Wood")
for sx in (-1, 1):
    for sy in (-1, 1):
        p.box((sx * 0.31, sy * 0.31, 0.35), (0.09, 0.09, 0.7), "WoodDark")
for z in (0.05, 0.65):
    for s in (-1, 1):
        p.box((0, s * 0.33, z), (0.54, 0.05, 0.09), "WoodDark")
        p.box((s * 0.33, 0, z), (0.05, 0.54, 0.09), "WoodDark")
p.finish()
p = Part("SM_ML_Barrel", 50)
prof = [(0.26, 0), (0.315, 0.22), (0.33, 0.42), (0.315, 0.64), (0.26, 0.86)]
p.loft([[V((r * math.cos(TAU * i / 12), r * math.sin(TAU * i / 12), z)) for i in range(12)] for r, z in prof], "Wood")
for z, r in ((0.16, 0.312), (0.62, 0.325)):
    p.rings(lambda a, j, k, z=z, r=r: (r - 0.02 + 0.03 * j, z + 0.07 * k), 12, 1, 1, "Metal")
p.finish()

# ------------------------------------------------------------------ çit ve taş basamak

p = Part("SM_ML_Fence_250")              # X boyunca 0..2.5; direk başta (son parçaya FencePost eklenir)
p.box((0, 0, 0.45), (0.14, 0.14, 1.5), "WoodDark")
p.beam((-0.05, 0.02, 0.42), (2.55, -0.01, 0.46), 0.06, 0.13, "Wood")
p.beam((-0.05, -0.01, 0.88), (2.55, 0.02, 0.85), 0.06, 0.13, "Wood")
p.finish()
p = Part("SM_ML_FencePost")
p.box((0, 0, 0.45), (0.14, 0.14, 1.5), "WoodDark")
p.finish()
for nm, w in (("SM_ML_StepStone_A", 0.42), ("SM_ML_StepStone_B", 0.3)):
    p = Part(nm)
    g = p.rng
    ring = [V((w * g.uniform(0.8, 1.15) * math.cos(TAU * i / 8), 0.8 * w * g.uniform(0.85, 1.1) * math.sin(TAU * i / 8), 0)) for i in range(8)]
    p.loft([[q + V((0, 0, -0.12)) for q in ring], [q + V((0, 0, 0.02)) for q in ring], [q * 0.9 + V((0, 0, 0.045)) for q in ring]], "Rock", cap0=False, cylinder_uv=False)
    p.finish()

# ------------------------------------------------------------------ evin eksikleri (kullanıcının duvarlarıyla aynı kesit ve doku)
# Düz duvar, duvar1 dokusunun pencere solundaki dolu bölgesini kullanır: komşu duvarlarla rengi birebir tutar.


def plain_wall(name, L, n):
    """X boyunca ortalı; dış yüz +Y (süpürgelik 6 cm çıkık), iç yüz -Y. Kalınlık 0.41, yükseklik 2.8 (duvar1 ile aynı)."""
    p = Part(name)
    zs, ys_out = (0.0, 0.505, 2.8), (0.205, 0.205, 0.146)
    U = lambda t: 0.176 + 0.081 * t      # duvar1 dış yüzü: 2.19 m
    for i in range(n):
        x0, x1 = -L / 2 + L * i / n, -L / 2 + L * (i + 1) / n
        t0, t1 = (0.02, 0.98) if i % 2 == 0 else (0.98, 0.02)
        # süpürgelik, eşik, sıva (dış)
        p.quad([(x1, .205, 0), (x0, .205, 0), (x0, .205, .505), (x1, .205, .505)], "duvar1",
               [(.094, .002 + .25 * (i + 1) / n), (.094, .002 + .25 * i / n), (.050, .002 + .25 * i / n), (.050, .002 + .25 * (i + 1) / n)])
        p.quad([(x1, .205, .505), (x0, .205, .505), (x0, .146, .505), (x1, .146, .505)], "duvar1",
               [(.052, .1), (.052, .02), (.050, .02), (.050, .1)])
        p.quad([(x1, .146, .505), (x0, .146, .505), (x0, .146, 2.8), (x1, .146, 2.8)], "duvar1",
               [(U(t1), .606), (U(t0), .606), (U(t0), .812), (U(t1), .812)])
        # iç yüz
        W = lambda t: 0.210 + 0.076 * t
        p.quad([(x0, -.205, 0), (x1, -.205, 0), (x1, -.205, 2.8), (x0, -.205, 2.8)], "duvar1",
               [(.782, W(t0)), (.782, W(t1)), (.530, W(t1)), (.530, W(t0))])
        p.quad([(x0, -.205, 2.8), (x1, -.205, 2.8), (x1, .146, 2.8), (x0, .146, 2.8)], "duvar1",
               [(.80, .66), (.82, .68), (.81, .70), (.79, .68)])
        p.quad([(x0, .205, 0), (x1, .205, 0), (x1, -.205, 0), (x0, -.205, 0)], "duvar1",
               [(.80, .66), (.82, .68), (.81, .70), (.79, .68)])
    for x, s in ((-L / 2, -1), (L / 2, 1)):     # uç yüzler
        for a, b, yo in ((0, .505, .205), (.505, 2.8, .146)):
            q = [(x, -.205, a), (x, yo, a), (x, yo, b), (x, -.205, b)]
            uv = [(.782, .22), (.782, .25), (.76, .25), (.76, .22)] if yo > .2 else [(.73, .22), (.73, .25), (.54, .25), (.54, .22)]
            p.quad(q if s > 0 else q[::-1], "duvar1", uv if s > 0 else uv[::-1])
    return p


plain_wall("SM_ML_Wall_700", 7.0, 4).finish()
plain_wall("SM_ML_Wall_550", 5.5, 3).finish()
p = Part("SM_ML_WallCorner")             # duvar köşelerindeki 0.41 m boşluğu kapatan direk
p.box((0, 0, 1.4), (0.44, 0.44, 2.8), "WoodDark")
p.finish()
p = Part("SM_ML_Foundation_200")         # taş temel, X boyunca ortalı, üst yüz z = 0, 1.2 m derine iner
p.box((0, 0, -0.6), (2.0, 0.5, 1.2), "Stone", seg=(2, 1, 1))
p.finish()
p = Part("SM_ML_Chimney")
p.box((0, 0, 0.9), (0.75, 0.75, 1.8), "Stone")
p.box((0, 0, 1.85), (0.95, 0.95, 0.14), "Stone")
p.solid(lambda i, j, k: ((i - 1.5) * 0.26, (j - 1.5) * 0.26, 1.92 + k * 0.28), 3, 3, 1, "Stone", lambda i, j, k: not (i == 1 and j == 1))
p.finish()
p = Part("SM_ML_DoorStep")               # kapı önü taş basamak, ön -Y
p.box((0, 0, 0.0), (2.2, 1.3, 0.24), "Stone")
p.box((0, -0.85, -0.12), (2.6, 0.9, 0.2), "Stone")
p.finish()

# ------------------------------------------------------------------ deniz feneri: kaide + 3 kule katı + balkon + fener odası + çatı
SEG = 24
R_IN, FLOOR = 1.9, 4.5
RO = lambda z: 2.75 - 0.5 * z / (3 * FLOOR)     # kule dışı yukarı daralır (z: kule tabanından)

p = Part("SM_ML_LH_Base")                # kaide: üst yüz z = 0
p.rings(lambda a, j, k: ((0.5, 1.5, 2.6, 3.3)[j], (-1.6, -0.35, 0.0)[k]) if not (j == 3 and k == 2) else (3.15, 0.0),
        SEG, 3, 2, "Stone")
ring = [V((0.5 * math.cos(TAU * i / SEG), 0.5 * math.sin(TAU * i / SEG), 0.0)) for i in range(SEG)]
p.cap(ring, "Stone")
p.box((3.55, 0, -0.24), (0.9, 1.9, 0.18), "Stone")
p.finish()


def tower(name, floor, openings, col):
    """Bir kule katı. openings: [(açı başı, açı sonu, z0, z1)] derece/m. col: dış yüz rengi."""
    p = Part(name, 40)
    zs = sorted({0.0, FLOOR} | {round(q, 3) for o in openings for q in o[2:]} | ({2.25} if not openings else set()))
    step = 360 / SEG
    # açıklık kenarları köşelere denk gelsin diye köşe açıları kaydırılır
    angs = [i * step for i in range(SEG + 1)]
    for a0, a1, _, _ in openings:
        for q in (a0, a1):
            i = round((q % 360) / step)
            angs[i % SEG] = q % 360 if i % SEG else (q if abs(q) < step else 0)
    angs[SEG] = angs[0] + 360

    def hole(i, j, k):
        m = (angs[i] + angs[i + 1]) / 2 % 360
        zc = (zs[k] + zs[k + 1]) / 2
        return not any(((m - a0) % 360) < ((a1 - a0) % 360) and z0 < zc < z1 for a0, a1, z0, z1 in openings)

    # rings eşit açı kullanır; kaydırılmış açı için eşleme
    def fn(i, k, j):
        a = math.radians(angs[i % SEG] if i < SEG else angs[SEG])
        z = zs[k]
        r = R_IN if j == 0 else RO(floor * FLOOR + z)
        return (r * math.cos(a), r * math.sin(a), z)

    def uv(pts, m):
        s = TILE[m]
        n = (pts[2] - pts[0]).cross(pts[3] - pts[1]).normalized()
        if abs(n.z) > 0.7:
            return [(q.x / s, q.y / s) for q in pts]
        c = sum(pts, V()) / 4
        ca = math.atan2(c.y, c.x)
        if abs(n.dot(V((math.cos(ca), math.sin(ca), 0)))) < 0.5:
            return [(math.hypot(q.x, q.y) / s, q.z / s) for q in pts]
        out = []
        for q in pts:
            d = (math.atan2(q.y, q.x) - ca + math.pi) % TAU - math.pi
            out.append(((ca % TAU + d) / TAU * 5, q.z / s))
        return out

    p.solid(fn, SEG, len(zs) - 1, 1, lambda i, k, j, d: col if d == "+k" else "White",
            lambda i, k, j: hole(i, j, k), wrap_i=True, uvfn=uv)
    for a0, a1, z0, z1 in openings:             # söve
        am = math.radians((a0 + a1) / 2)
        half = math.radians((a1 - a0) / 2)
        R = RO(floor * FLOOR + (z0 + z1) / 2) + 0.0
        c, t = V((math.cos(am), math.sin(am), 0)), V((-math.sin(am), math.cos(am), 0))
        w = R * math.sin(half)
        x = R * math.cos(half) + 0.03
        for s in (-1, 1):
            p.beam(c * x + t * (w + 0.05) * s + V((0, 0, z0)), c * x + t * (w + 0.05) * s + V((0, 0, z1)), 0.14, 0.16, "WoodDark")
        p.beam(c * x - t * (w + 0.16) + V((0, 0, z1 + 0.07)), c * x + t * (w + 0.16) + V((0, 0, z1 + 0.07)), 0.2, 0.15, "WoodDark")
        if z0 > 0.3:
            p.beam(c * x - t * (w + 0.16) + V((0, 0, z0 - 0.05)), c * x + t * (w + 0.16) + V((0, 0, z0 - 0.05)), 0.22, 0.1, "WoodDark")
            g = R - 0.35
            p.beam(c * g - t * (w + 0.1) + V((0, 0, (z0 + z1) / 2)), c * g + t * (w + 0.1) + V((0, 0, (z0 + z1) / 2)), 0.04, 0.05, "WoodDark")
            p.beam(c * g + V((0, 0, z0)), c * g + V((0, 0, z1)), 0.04, 0.05, "WoodDark")
    return p.finish()


DOOR_HALF = math.degrees(math.asin(0.55 / R_IN))      # kapı açıklığı içte 1.10 m
tower("SM_ML_LH_Tower_Door", 0, [(-DOOR_HALF, DOOR_HALF, 0.0, 2.25)], "White")
tower("SM_ML_LH_Tower_Red", 1, [(82, 98, 1.7, 2.8), (262, 278, 1.7, 2.8)], "Red")
tower("SM_ML_LH_Tower_White", 2, [(172, 188, 1.7, 2.8), (352, 368, 1.7, 2.8)], "White")

p = Part("SM_ML_LH_StairQuarter")        # çeyrek tur döner merdiven: 6 basamak, 1.125 m; 4 parça = 1 kat
N, RISE = 6, 1.125 / 6
for i in range(N):
    a0, a1 = math.pi / 2 * i / N, math.pi / 2 * (i + 1) / N + 0.03
    z = RISE * (i + 1)
    p.rings(lambda a, j, k: ((0.2, 1.05, 1.89)[j], z - 0.07 + 0.07 * k), 1, 2, 1, "Wood", a0=a0, a1=a1, uvfn="flat")
p.cyl((0, 0, 0), 0.22, 1.125, "WoodDark", 8)
p.finish()

HOLE = (math.radians(165), math.radians(345))         # merdivenin son bölümünün üstü açık
p = Part("SM_ML_LH_Gallery", 40)         # balkon döşemesi: üst yüz z = 0
RG = (0.2, 1.9, 2.3, 3.4)
p.rings(lambda a, j, k: (RG[j], -0.2 + 0.2 * k), 24, 3, 1, lambda i, j, k, d: "WoodDark" if j == 2 else "Wood",
        lambda i, j, k: not (j == 0 and HOLE[0] <= TAU * (i + 0.5) / 24 < HOLE[1]))
p.cyl((0, 0, -0.2), 0.2, 0.2, "WoodDark", 24)
for i in range(12):                      # konsollar
    a = TAU * (i + 0.5) / 12
    c = V((math.cos(a), math.sin(a), 0))
    p.beam(c * 2.2 + V((0, 0, -1.0)), c * 3.2 + V((0, 0, -0.22)), 0.1, 0.12, "WoodDark")
    q = c * 3.3
    p.box(q + V((0, 0, 0.5)), (0.07, 0.07, 1.0), "Metal", Matrix.Rotation(a, 3, "Z"), 2)
for z in (0.35, 0.68, 1.0):              # korkuluk halkaları
    p.rings(lambda a, j, k, z=z: (3.275 + 0.05 * j, z - 0.025 + 0.05 * k), 24, 1, 1, "Metal")
p.rings(lambda a, j, k: (1.72 + 0.05 * j, 0.95 + 0.05 * k), 12, 1, 1, "Metal", a0=HOLE[0], a1=HOLE[1])   # merdiven boşluğu iç korkuluğu
for i in range(5):
    a = HOLE[0] + (HOLE[1] - HOLE[0]) * i / 4
    p.box((1.745 * math.cos(a), 1.745 * math.sin(a), 0.5), (0.05, 0.05, 1.0), "Metal", None, 2)
p.finish()

p = Part("SM_ML_LH_LanternRoom", 40)     # fener odası: kapı boşluğu +Y (90 derece), dış yarıçap 2.15
door = (5, 6)                            # 24 dilimin 2'si: 75..105 derece
p.rings(lambda a, j, k: (2.0 + 0.15 * j, 0.6 * k), 24, 1, 1, "Red", lambda i, j, k: i not in door)
p.rings(lambda a, j, k: (2.0 + 0.15 * j, 2.35 + 0.2 * k), 24, 1, 1, "Red")
for i in range(12):
    a = TAU * (i * 2 + 1) / 24
    if i * 2 + 1 == 6:
        continue
    p.box((2.075 * math.cos(a), 2.075 * math.sin(a), 1.475), (0.09, 0.07, 1.75), "Metal", Matrix.Rotation(a, 3, "Z"), 2)
p.finish()
p = Part("SM_ML_WindowPane")             # büyük pencerenin (pencere1_2) camı: modelde çerçeve var, cam yok
p.box((0, 0, 0.6), (2.28, 0.006, 1.2), "Glass")
p.finish()
p = Part("SM_ML_LH_Glass", 60)           # camlar ayrı parça (yarı saydam malzeme)
p.rings(lambda a, j, k: (2.06 + 0.02 * j, 0.6 + 0.875 * k), 24, 1, 2, "Glass", lambda i, j, k: i not in door)
p.finish()
p = Part("SM_ML_LH_Lens", 40)            # mercek ve kaidesi
p.cyl((0, 0, 0), 0.34, 0.75, "Metal", 12, 0.26)
p.loft([[V((r * math.cos(TAU * i / 12), r * math.sin(TAU * i / 12), z)) for i in range(12)] for r, z in
        ((0.24, 0.75), (0.40, 0.95), (0.33, 1.05), (0.46, 1.2), (0.38, 1.3), (0.46, 1.4), (0.33, 1.55), (0.40, 1.65), (0.22, 1.85))], "Lens")
p.finish()
p = Part("SM_ML_LH_Roof", 30)            # kubbe çatı: alt yüz z = 0
prof = [(2.45, 0.0), (2.5, 0.12), (1.75, 0.62), (0.95, 1.05), (0.35, 1.32), (0.2, 1.42), (0.26, 1.56), (0.2, 1.74), (0.05, 1.85), (0.035, 2.5)]
p.loft([[V((r * math.cos(TAU * i / 24), r * math.sin(TAU * i / 24), z)) for i in range(24)] for r, z in prof], "RedMetal")
p.finish(1e-5)
p = Part("SM_ML_LH_Door")                # kapı kanadı: menteşe orijinde, +X'e uzanır (ANLSwingDoor düzeni)
for i in range(5):
    p.box((0.02 + 0.214 * (i + 0.5), 0, 1.1), (0.206, 0.06, 2.18), "Wood", None, 2)
for z in (0.3, 1.1, 1.9):
    p.box((0.55, 0.045, z), (1.0, 0.04, 0.14), "WoodDark")
    p.box((0.3, -0.036, z), (0.55, 0.015, 0.05), "Metal")
for s in (-1, 1):
    p.box((0.98, s * 0.08, 1.02), (0.05, 0.05, 0.18), "Metal")
p.finish()

# ------------------------------------------------------------------ depo kulübesi (3 x 3 m, duvar yüksekliği 2.4)


def shed_wall(name, door=False):
    """X boyunca ortalı 3 m tahta duvar, dış yüz -Y."""
    p = Part(name)
    n, w = 12, 3.0 / 12
    for i in range(n):
        x = -1.5 + w * (i + 0.5)
        z0 = 2.1 if door and 4 <= i <= 7 else 0.0       # kapı boşluğu 1.0 m... 2.1 m yüksek
        p.box((x, -0.05, (z0 + 2.4) / 2), (w - 0.012, 0.045, 2.4 - z0 + p.rng.uniform(-0.03, 0.0)), "Wood", None, 2)
    for z in ((0.25, 2.25) if not door else (2.25,)):
        p.box((0, 0.015, z), (3.0, 0.08, 0.1), "WoodDark")
    for x in ((-1.45, 1.45) if not door else (-1.45, -0.54, 0.54, 1.45)):
        p.box((x, 0.015, 1.2), (0.09, 0.09, 2.4), "WoodDark")
    p.finish()


shed_wall("SM_ML_ShedWall")
shed_wall("SM_ML_ShedWall_Door", True)
p = Part("SM_ML_ShedDoor")               # kanat: menteşe orijinde, +X'e uzanır
for i in range(4):
    p.box((0.01 + 0.24 * (i + 0.5), 0, 1.04), (0.23, 0.045, 2.04), "Wood", None, 2)
p.beam((0.08, 0.035, 0.25), (0.9, 0.035, 1.8), 0.03, 0.11, "WoodDark")
for z in (0.25, 1.8):
    p.box((0.48, 0.035, z), (0.92, 0.03, 0.12), "WoodDark")
p.box((0.88, -0.05, 1.0), (0.04, 0.05, 0.16), "Metal")
p.finish()
p = Part("SM_ML_ShedRoof")               # tek yöne eğimli çatı, alt kenar -Y; z = 0 duvar üstü
sl = math.radians(12)
R = Matrix.Rotation(sl, 3, "X")
for i in range(9):
    y = -1.9 + 0.42 * (i + 0.5)
    p.box(R @ V((0, y, 0.42 + 0.02 * (i % 2))), (3.6, 0.44, 0.045), "WoodDark", R @ Matrix.Rotation(math.radians(-4), 3, "X"), 0)
for x in (-1.45, 0, 1.45):
    p.box(R @ V((x, 0, 0.34)), (0.09, 3.6, 0.12), "WoodDark", R)
for s in (-1, 1):                        # yan alınlıklar: eğime uyan dörtgen
    x = 1.5 * s
    lo, hi = 0.30 - 1.5 * math.tan(sl), 0.30 + 1.5 * math.tan(sl)
    p.solid(lambda i, j, k: (x - 0.02 + 0.04 * i, -1.5 + 3.0 * j, 0.0 if k == 0 else (lo if j == 0 else hi)), 1, 1, 1, "Wood")
hi = 0.30 + 1.5 * math.tan(sl)
p.box((0, 1.5, hi / 2), (3.0, 0.04, hi), "Wood")
p.finish()

# ------------------------------------------------------------------ odun yığını, kütük

p = Part("SM_ML_WoodPile", 50)           # X boyunca 1.8 m
for r in range(4):
    for i in range(9 - r):
        y0, rr = p.rng.uniform(-0.05, 0.05), 0.095 * p.rng.uniform(0.85, 1.05)
        c = V((-0.8 + 0.2 * i + 0.1 * r, y0, 0.1 + 0.175 * r))
        ring = lambda y: [c + V((rr * math.cos(TAU * q / 6), y, -rr * math.sin(TAU * q / 6))) for q in range(6)]
        p.loft([ring(-0.3), ring(0.3)][::-1], "Bark", False, False)
        p.cap(ring(-0.3)[::-1], "Wood") if False else p.cap([v for v in ring(0.3)][::-1], "Wood")
        p.cap(ring(-0.3), "Wood")
p.finish(1e-6)
p = Part("SM_ML_Stump", 50)
g = p.rng
ring = lambda r, z: [V((r * (1 + 0.15 * math.sin(i * 2.4)) * math.cos(TAU * i / 10), r * (1 + 0.12 * math.cos(i * 1.7)) * math.sin(TAU * i / 10), z)) for i in range(10)]
p.loft([ring(0.42, -0.15), ring(0.28, 0.12), ring(0.25, 0.42)], "Bark", False, False)
p.cap(ring(0.25, 0.42), "Wood")
p.finish()

# ------------------------------------------------------------------ ladin (saydam doku yok: dallar gerçek yüzey)


def spruce(name, h, rad, tiers, fr, bare=0.12):
    p = Part(name, 180)
    g = p.rng
    ring = lambda r, z: [V((r * math.cos(TAU * i / 8), r * math.sin(TAU * i / 8), z)) for i in range(8)]
    tr = 0.022 * h
    p.loft([ring(tr * 1.5, -0.4), ring(tr, 0.25), ring(tr * 0.7, h * 0.5), ring(tr * 0.12, h * 0.985)], "Bark", False, True)
    for t in range(tiers):
        f = t / (tiers - 1)
        z = h * (bare + (0.97 - bare) * f ** 0.92)
        L = rad * (1 - f) ** 0.85 + 0.16
        n = max(4, round(fr * (1 - 0.5 * f)))
        ph = g.uniform(0, TAU)
        for i in range(n):
            a = ph + TAU * (i + g.uniform(-0.2, 0.2)) / n
            l = L * g.uniform(0.82, 1.14)
            d, s = V((math.cos(a), math.sin(a), 0)), V((-math.sin(a), math.cos(a), 0))
            w = l * 0.36 + 0.06
            droop = l * g.uniform(0.34, 0.5)
            # omurga boyunca kesitler: (uzaklık, genişlik); genişlik testere gibi değişir, dal ucu incelir
            secs = [(0.02, 0.25), (0.34, 1.0), (0.38, 0.62), (0.66, 0.80), (0.70, 0.44), (1.0, 0.05)]
            row = []
            for q, ww in secs:
                c = d * (l * q) + V((0, 0, z + l * 0.10 * (1 - q) - droop * q ** 1.5 + (0.10 * l if q == 1.0 else 0)))
                e = V((0, 0, -w * ww * 0.55))
                back = d * (l * 0.09 * ww)
                row.append((c - s * w * ww + e + back, c, c + s * w * ww + e + back))
            for (l0, c0, r0), (l1, c1, r1) in zip(row, row[1:]):
                for q in ((c0, l0, l1, c1), (r0, c0, c1, r1)):
                    uv = []
                    for v in q:
                        o = v - V((0, 0, z))
                        uv.append((o.dot(s) / 1.1 + i * 0.37, V((o.x, o.y, 0)).dot(d) / 1.1 + t * 0.23))
                    p.quad(list(q), "Needles", uv)
    def nrm(co):      # yumuşak, dışa ve yukarı bakan normaller: dallar tek kütle gibi gölgelenir
        r = V((co.x, co.y, 0))
        if r.length < tr * 1.3 and co.z < h * 0.9:
            return r.normalized() if r.length > 1e-5 else V((0, 0, 1))
        return (r.normalized() * 0.8 + V((0, 0, 0.75))).normalized() if r.length > 1e-5 else V((0, 0, 1))
    return p.finish(1e-5, nrm)


spruce("SM_ML_Spruce_A", 11.5, 2.4, 12, 9, 0.24)
spruce("SM_ML_Spruce_B", 9.0, 2.0, 10, 9, 0.27)
spruce("SM_ML_Spruce_C", 6.5, 1.7, 9, 8, 0.08)
spruce("SM_ML_Spruce_Sapling", 2.4, 0.85, 6, 7, 0.06)


def tuft(name, n, h, spread, w, mat="Tuft"):
    p = Part(name, 180)
    g = p.rng
    for i in range(n):
        a = TAU * i / n + g.uniform(-0.4, 0.4)
        d, s = V((math.cos(a), math.sin(a), 0)), V((-math.sin(a), math.cos(a), 0))
        b = d * g.uniform(0, spread * 0.45)
        hh, lean = h * g.uniform(0.65, 1.1), spread * g.uniform(0.5, 1.1)
        rows = [(b + d * (lean * t * t) + V((0, 0, hh * (t - 0.25 * t * t) - 0.04)), w * k) for t, k in ((0, 0.8), (0.5, 1.0), (1.0, 0.12))]
        for (c0, w0), (c1, w1) in zip(rows, rows[1:]):
            p.quad([c0 - s * w0, c0 + s * w0, c1 + s * w1, c1 - s * w1], mat)
    return p.finish(1e-6, lambda co: V((co.x * 0.6, co.y * 0.6, 1)).normalized())


tuft("SM_ML_Grass_A", 12, 0.34, 0.24, 0.022)
tuft("SM_ML_Grass_B", 18, 0.5, 0.36, 0.026)
tuft("SM_ML_Fern", 11, 0.42, 0.6, 0.085, "Needles")

# ------------------------------------------------------------------ dışa aktarma

total, BOUNDS = 0, {}
for ob in MODELS:
    q = [len(f.vertices) for f in ob.data.polygons]
    assert set(q) == {4}, ob.name
    total += len(q)
    print("KIT %-26s %5d dortgen  %s" % (ob.name, len(q), tuple(round(d, 2) for d in ob.dimensions)))
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, "FBX", ob.name + ".fbx"), use_selection=True, object_types={"MESH"},
                             apply_scale_options="FBX_SCALE_UNITS", mesh_smooth_type="FACE", add_leaf_bones=False, bake_anim=False,
                             use_mesh_modifiers=False)
    co = [v.co for v in ob.data.vertices]
    BOUNDS[ob.name] = [[round(f(c[i] for c in co), 4) for i in range(3)] for f in (min, max)]
with open(os.path.join(OUT, "kit.json"), "w") as f:
    json.dump(BOUNDS, f, indent=0)
print("KIT toplam: %d model, %d dortgen, ucgen yok" % (len(MODELS), total))
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "kit.blend"))
