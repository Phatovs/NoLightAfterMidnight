# No Light After Midnight - MainLevel evi: mutfak, soba, penceresiz duvar ve kapı üstü dolgusu (nl_mainlevel_ev2.py içe aktarır)
# Kaynak: Poly Haven (polyhaven.com), hepsi CC0: scandinavian_masonry_heater, electric_stove, painted_wooden_cabinet,
#         pot_enamel_01, vintage_electric_kettle, wooden_cutting_board, brass_pan_01  (glTF; doku 2k, küçük eşya 1k)
# Duvar parçaları kullanıcının SM_duvar2 modelinden çıkar: aynı doku, aynı sıva, yalnız pencere boşluğu yok.
# Evye teknesi ve musluk burada modellenir.
# Çalıştırma: blender.exe -b --factory-startup --python Scripts/blender_mainlevel_mutfak.py -- <glTF klasörü> <SM_duvar2.fbx> <çıktı: SourceArt/MainLevel/Mutfak>
# Yön: Blender'da ön yüz -Y  ->  Unreal'da +Y. Ölçü: metre, pivot alt orta.
import json
import math
import os
import shutil
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector

SRC, WALL, OUT = sys.argv[sys.argv.index("--") + 1:][:3]
os.makedirs(OUT, exist_ok=True)
INFO = {}
WALL_S = 1.18                    # duvarlar bu kadar uzar (nl_mainlevel_ev2.py ile aynı)
CEIL = 1736.9 - 1422.0           # yeni tavanın altı, zeminden (cm)
CAB = (0.865, 0.75, 1.05)        # alt dolap: en, derinlik, boy (m)


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def gltf(name):
    """Bütün parçaları tek nesnede birleştirmeden getirir: {ad: nesne}, dönüşümler uygulanmış."""
    reset()
    bpy.ops.import_scene.gltf(filepath=os.path.join(SRC, name, name + ".gltf"))
    out = {}
    for o in [o for o in bpy.data.objects if o.type == "MESH"]:
        o.data = o.data.copy()
        o.data.transform(o.matrix_world)
        o.parent = None
        o.matrix_world = Matrix.Identity(4)
        out[o.name] = o
    for t in os.listdir(os.path.join(SRC, name, "textures")):       # <ad>_diff_2k.jpg -> T_MLK_<ad>_C.jpg
        kind = "C" if "_diff_" in t else "N" if "_nor_gl_" in t else "ORM"
        shutil.copyfile(os.path.join(SRC, name, "textures", t), os.path.join(OUT, "T_MLK_%s_%s.jpg" % (name, kind)))
    return out


def join(obs, name):
    bpy.ops.object.select_all(action="DESELECT")
    for o in obs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = obs[0]
    if len(obs) > 1:
        bpy.ops.object.join()
    obs[0].name = obs[0].data.name = name
    return obs[0]


def bounds(ob):
    P = np.array([v.co[:] for v in ob.data.vertices])
    return P.min(0), P.max(0)


def export(ob, name, keep_pivot=False):
    if not keep_pivot:
        lo, hi = bounds(ob)
        ob.data.transform(Matrix.Translation((-(lo[0] + hi[0]) / 2, -(lo[1] + hi[1]) / 2, -lo[2])))
    join([ob], name)
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, name + ".fbx"), use_selection=True, object_types={"MESH"},
                             apply_scale_options="FBX_SCALE_UNITS", mesh_smooth_type="FACE", add_leaf_bones=False, bake_anim=False)
    lo, hi = bounds(ob)
    INFO[name] = {"lo": [round(float(v), 4) for v in lo], "hi": [round(float(v), 4) for v in hi], "faces": len(ob.data.polygons),
                  "mats": [m.name for m in ob.data.materials]}
    print("MODEL", name, INFO[name])


def kill(ob, test):
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if test(f)], context="FACES")
    bm.to_mesh(ob.data)
    bm.free()


def mat(name):
    return bpy.data.materials.get(name) or bpy.data.materials.new(name)


# ------------------------------------------------------------------ alt dolap ve evye

def cabinet():
    o = gltf("painted_wooden_cabinet")
    d = "painted_wooden_cabinet"
    o[d + "_drawer_01"].data.transform(Matrix.Translation((0, 0.05, 0)))        # açık duran çekmece kapanır
    return o, d


def fit(ob, size):
    lo, hi = bounds(ob)
    # Derinlik tablaya göre: kulplar tablanın önüne taşar
    ob.data.transform(Matrix.Diagonal((size[0] / (hi[0] - lo[0]), size[1] / 0.546, size[2] / (hi[2] - lo[2]), 1)))


o, d = cabinet()
ob = join(list(o.values()), "cab")
fit(ob, CAB)
back = max(v.co.y for v in ob.data.vertices)
ob.data.transform(Matrix.Translation((-(bounds(ob)[0][0] + bounds(ob)[1][0]) / 2, -back, 0)))     # pivot: arka alt orta (duvara dayanır)
export(ob, "SM_MLK_AltDolap", True)

o, d = cabinet()
for k in ("_drawer_01", "_drawer_02"):                                         # tekneye yer: çekmecenin yalnız önü kalır
    kill(o[d + k], lambda f: max(v.co.y for v in f.verts) > -0.19)
ob = join(list(o.values()), "sink")
fit(ob, CAB)
back = max(v.co.y for v in ob.data.vertices)
ob.data.transform(Matrix.Translation((-(bounds(ob)[0][0] + bounds(ob)[1][0]) / 2, -back, 0)))
HX, Y0, Y1, TOP = 0.29, -0.60, -0.19, bounds(ob)[1][2]                         # tekne ağzı
bm = bmesh.new()
bm.from_mesh(ob.data)
for co, no in (((-HX, 0, 0), (1, 0, 0)), ((HX, 0, 0), (1, 0, 0)), ((0, Y0, 0), (0, 1, 0)), ((0, Y1, 0), (0, 1, 0))):
    g = [f for f in bm.faces if min(v.co.z for v in f.verts) > TOP - 0.06]
    bmesh.ops.bisect_plane(bm, geom=g + list({e for f in g for e in f.edges}) + list({v for f in g for v in f.verts}), plane_co=co, plane_no=no, dist=1e-5)
hole = [f for f in bm.faces if min(v.co.z for v in f.verts) > TOP - 0.06 and abs(f.calc_center_median().x) < HX - 1e-4 and Y0 < f.calc_center_median().y < Y1]
assert hole
bmesh.ops.delete(bm, geom=hole, context="FACES")
# Dolabın orta bölmesi teknenin içine giriyordu (ortadaki siyah levha): teknenin kapladığı kutunun içi boşalır
BX, B0, B1, BZ = HX + 0.03, Y0 - 0.03, Y1 + 0.03, TOP - 0.185
body = lambda f: max(v.co.z for v in f.verts) > BZ and min(v.co.z for v in f.verts) < TOP - 0.037 and max(v.co.y for v in f.verts) > B0
for co, no in (((-BX, 0, 0), (1, 0, 0)), ((BX, 0, 0), (1, 0, 0)), ((0, B0, 0), (0, 1, 0)), ((0, B1, 0), (0, 1, 0)), ((0, 0, BZ), (0, 0, 1))):
    g = [f for f in bm.faces if body(f)]
    bmesh.ops.bisect_plane(bm, geom=g + list({e for f in g for e in f.edges}) + list({v for f in g for v in f.verts}), plane_co=co, plane_no=no, dist=1e-5)
inside = [f for f in bm.faces if body(f) and abs(f.calc_center_median().x) < BX and B0 < f.calc_center_median().y < B1 and f.calc_center_median().z > BZ]
print("tekne icinden silinen dolap yuzu:", len(inside))
assert inside
bmesh.ops.delete(bm, geom=inside, context="FACES")
bm.to_mesh(ob.data)
bm.free()


def rrect(cx, cy, hx, hy, r, z, n=5):
    P = []
    for i, (sx, sy) in enumerate(((1, 1), (-1, 1), (-1, -1), (1, -1))):
        for k in range(n + 1):
            a = math.radians(90 * i + 90 * k / n)
            P.append((cx + sx * (hx - r) + r * math.cos(a), cy + sy * (hy - r) + r * math.sin(a), z))
    return P


def loft(bm, rings, cap=True, closed=True):
    V = [[bm.verts.new(p) for p in R] for R in rings]
    for A, B in zip(V, V[1:]):
        for i in range(len(A) if closed else len(A) - 1):
            j = (i + 1) % len(A)
            bm.faces.new((A[i], A[j], B[j], B[i]))
    if cap:
        bm.faces.new(V[-1])
    return V


def tube(bm, pts, r, n=12):
    """Verilen noktalardan geçen boru."""
    P = [Vector(p) for p in pts]
    rings = []
    for i, p in enumerate(P):
        t = (P[min(i + 1, len(P) - 1)] - P[max(i - 1, 0)]).normalized()
        a = t.cross(Vector((1, 0, 0)) if abs(t.x) < 0.9 else Vector((0, 1, 0))).normalized()
        b = t.cross(a)
        rings.append([p + (a * math.cos(2 * math.pi * k / n) + b * math.sin(2 * math.pi * k / n)) * r for k in range(n)])
    V = loft(bm, rings, cap=False)
    bm.faces.new(V[0][::-1])
    bm.faces.new(V[-1])


bm = bmesh.new()
cy, hy = (Y0 + Y1) / 2, (Y1 - Y0) / 2
loft(bm, [rrect(0, cy, HX + 0.022, hy + 0.022, 0.05, TOP - 0.001), rrect(0, cy, HX + 0.022, hy + 0.022, 0.05, TOP + 0.006),
          rrect(0, cy, HX + 0.004, hy + 0.004, 0.045, TOP + 0.006), rrect(0, cy, HX - 0.006, hy - 0.006, 0.045, TOP - 0.004),
          rrect(0, cy, HX - 0.012, hy - 0.012, 0.045, TOP - 0.15), rrect(0, cy, HX - 0.04, hy - 0.04, 0.03, TOP - 0.17)])
loft(bm, [[(0.03 * math.cos(2 * math.pi * k / 16), cy + 0.03 * math.sin(2 * math.pi * k / 16), TOP - 0.17 + z) for k in range(16)] for z in (0.0, 0.004)])
fy = Y1 + 0.085                                                                # musluk teknenin arkasında
tube(bm, [(0, fy, TOP), (0, fy, TOP + 0.04)], 0.028, 16)
arc = [(0, fy - 0.09 + 0.09 * math.cos(math.radians(a)), TOP + 0.26 + 0.09 * math.sin(math.radians(a))) for a in range(0, 181, 20)]
tube(bm, [(0, fy, TOP + 0.03)] + arc + [(0, fy - 0.18, TOP + 0.20)], 0.012)
for s in (-1, 1):
    tube(bm, [(s * 0.09, fy, TOP), (s * 0.09, fy, TOP + 0.05)], 0.016)
    tube(bm, [(s * 0.055, fy, TOP + 0.055), (s * 0.125, fy, TOP + 0.055)], 0.009)
tube(bm, [(-0.09, fy, TOP + 0.02), (0.09, fy, TOP + 0.02)], 0.012)
bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
me = bpy.data.meshes.new("tekne")
uv = bm.loops.layers.uv.new("UVMap")
for f in bm.faces:
    f.smooth = not (len({round(v.co.z, 4) for v in f.verts} - {round(TOP - 0.17, 4), round(TOP - 0.166, 4)}) == 0 and max(abs(v.co.x) for v in f.verts) < 0.031)   # gider düz kapak
    k = max(range(3), key=lambda i: abs(f.normal[i]))
    for lp in f.loops:
        c = [lp.vert.co[i] for i in range(3) if i != k]
        lp[uv].uv = (c[0] / 0.8, c[1] / 0.8)
# Tekne içi açık kabuk: yüz yönü yukarı / içeri bakmalı
inner = [f for f in bm.faces if abs(f.calc_center_median().z - (TOP - 0.17)) < 1e-3 and len(f.verts) > 16]
if inner and inner[0].normal.z < 0:
    isl, st = set(), [inner[0]]
    while st:
        f = st.pop()
        if f in isl:
            continue
        isl.add(f)
        st += [g for e in f.edges for g in e.link_faces if g not in isl]
    bmesh.ops.reverse_faces(bm, faces=list(isl))
bm.to_mesh(me)
bm.free()
ob.data.uv_layers[0].name = "UVMap"
sk = bpy.data.objects.new("tekne", me)
bpy.context.scene.collection.objects.link(sk)
me.materials.append(mat("Celik"))
export(join([ob, sk], "sink"), "SM_MLK_Evye", True)

# ------------------------------------------------------------------ fırın, mutfak eşyası

o = gltf("electric_stove")
ob = join(list(o.values()), "stove")
s = CAB[2] / bounds(ob)[1][2]                                                  # ocak yüzü tezgahla aynı boyda
ob.data.transform(Matrix.Scale(s, 4))
ob.data.transform(Matrix.Translation((0, -bounds(ob)[1][1], 0)))
export(ob, "SM_MLK_Firin", True)
for n, nm, k in (("pot_enamel_01", "Tencere", 1.15), ("vintage_electric_kettle", "Caydanlik", 1.0), ("wooden_cutting_board", "KesmeTahtasi", 1.1), ("brass_pan_01", "Tava", 1.2)):
    ob = join(list(gltf(n).values()), nm)
    ob.data.transform(Matrix.Scale(k, 4))
    export(ob, "SM_MLK_" + nm)

# ------------------------------------------------------------------ soba: borusu kendi boru parçasından tavana kadar uzar

S = 0.80
o = gltf("scandinavian_masonry_heater")
ob = join(list(o.values()), "soba")
bm = bmesh.new()
bm.from_mesh(ob.data)
# Göz hizasında yana uzanan sürgü çubukları ve zinciri oyuncuya takılır: gövdeden ayrı parçalar, çıkarılır
seen, drop = set(), []
for f0 in bm.faces:
    if f0 in seen:
        continue
    isl, st = [], [f0]
    seen.add(f0)
    while st:
        f = st.pop()
        isl.append(f)
        for v in f.verts:
            for g in v.link_faces:
                if g not in seen:
                    seen.add(g)
                    st.append(g)
    xs = [v.co.x for f in isl for v in f.verts]
    if min(xs) < -0.5:
        assert max(xs) < 0.1, "cubuk govdeye bagli"
        drop += isl
print("SOBA cikarilan yuz", len(drop))
bmesh.ops.delete(bm, geom=drop, context="FACES")
zt = max(v.co.z for v in bm.verts)
rim = [v.co for v in bm.verts if v.co.z > zt - 0.005]
pc = Vector((sum(c.x for c in rim) / len(rim), sum(c.y for c in rim) / len(rim), 0))
pr = max((Vector((c.x, c.y, 0)) - pc).length for c in rim)
near = lambda v: (Vector((v.co.x, v.co.y, 0)) - pc).length < pr + 0.02
pipe = [f for f in bm.faces if all(near(v) for v in f.verts) and min(v.co.z for v in f.verts) > zt - 0.32 and max(v.co.z for v in f.verts) - min(v.co.z for v in f.verts) > 0.02]
zb = min(v.co.z for f in pipe for v in f.verts)
seg, need = zt - zb, CEIL / 100 / S + 0.03 - zt
print("SOBA boru: orta", pc[:], "r", pr, "parca", zb, zt, "yuz", len(pipe), "eksik", need)
assert len(pipe) >= 6 and seg > 0.05
n = math.ceil(need / (seg - 0.004))
for i in range(1, n + 1):
    dup = bmesh.ops.duplicate(bm, geom=pipe)["geom"]
    for v in (g for g in dup if isinstance(g, bmesh.types.BMVert)):
        v.co.z = zb + (v.co.z - zb) + (seg - 0.004) * i
        v.co.z = min(v.co.z, zt + need)
bm.to_mesh(ob.data)
bm.free()
ob.data.transform(Matrix.Scale(S, 4))
export(ob, "SM_MLK_Soba", True)                                                # pivot gövdenin ortasında
INFO["SM_MLK_Soba"]["boru"] = [round(pc.x * S, 4), round(pc.y * S, 4), round(pr * S, 4)]
bpy.context.view_layer.update()

# ------------------------------------------------------------------ duvar: penceresi kapalı duvar2 ve kapı üstü dolgusu

reset()
bpy.ops.import_scene.fbx(filepath=WALL)
ob = next(o for o in bpy.data.objects if o.type == "MESH")
ob.data.transform(ob.matrix_world)
ob.parent = None
ob.matrix_world = Matrix.Identity(4)
bm = bmesh.new()
bm.from_mesh(ob.data)
uv = bm.loops.layers.uv.active
W0, W1, YA, YB, ZT = -2.218, -1.101, -2.75, 2.75, 2.8                          # pencere y aralığı, duvarın uçları, boyu
AFF = {}
for side, x, z0 in (("ic", -0.115, 0.504), ("dis", 0.161, 0.0)):
    on = [f for f in bm.faces if all(abs(v.co.x - x) < 0.003 for v in f.verts) and abs(f.normal.x) > 0.9]
    # Büyük sıva adasının köşelerinden doku izdüşümü: uv = A * (y, z, 1)
    seed = max(on, key=lambda f: f.calc_area())
    def solve(fs):
        P = np.array([[lp.vert.co.y, lp.vert.co.z, 1] for f in fs for lp in f.loops])
        Q = np.array([lp[uv].uv[:] for f in fs for lp in f.loops])
        A, *_ = np.linalg.lstsq(P, Q, rcond=None)
        return A, float(np.abs(P @ A - Q).max())
    A, _ = solve([seed])
    same = [f for f in on if max(np.abs(np.array([lp.vert.co.y, lp.vert.co.z, 1]) @ A - np.array(lp[uv].uv[:])).max() for lp in f.loops) < 0.01]
    print("DUVAR", side, "yuz", len(on), "ayni ada", len(same), "ada y", [round(min(v.co.y for f in same for v in f.verts), 2), round(max(v.co.y for f in same for v in f.verts), 2)],
          "z", [round(min(v.co.z for f in same for v in f.verts), 2), round(max(v.co.z for f in same for v in f.verts), 2)])
    AFF[side] = (A, x, z0, 1 if x > 0 else -1)
    bmesh.ops.delete(bm, geom=on, context="FACES")
bmesh.ops.delete(bm, geom=[f for f in bm.faces if all(W0 - 0.004 < v.co.y < W1 + 0.004 for v in f.verts)], context="FACES")      # pencere pervazı


def quad(bm, uv, A, x, y0, y1, z0, z1, sgn, at=None, mirror=None, ztop=None):
    """x düzleminde dikdörtgen; doku (at ile kaydırılmış ya da mirror ekseninde aynalanmış) duvarın kendi izdüşümünden."""
    P = [(y0, z0), (y1, z0), (y1, z1), (y0, z1)]
    P = P if sgn > 0 else P[::-1]
    f = bm.faces.new([bm.verts.new((x, y, z)) for y, z in P])
    for lp, (y, z) in zip(f.loops, P):
        ty = 2 * mirror - y if mirror is not None else y + (at[0] if at else 0)
        tz = ztop if ztop and z == z1 else z + (at[1] if at else 0)
        lp[uv].uv = (np.array([ty, tz, 1]) @ A).tolist()
    return f


for side, (A, x, z0, sgn) in AFF.items():
    # Sıva adasının kenarları eğik: yalnız sağlam orta kısmı kullanılır (y > M, z < 2.53). Boşluk yanı aynalanır, ek yeri belli olmaz
    M, LAM = -0.9, 0.505
    for a, b in ((z0, LAM), (LAM, ZT)):
        if b - a < 0.01:
            continue
        zt = 2.53 if b == ZT else None
        quad(bm, uv, A, x, M, YB, a, b, sgn, ztop=zt)
        quad(bm, uv, A, x, YA, M, a, b, sgn, mirror=M, ztop=zt)
bm.normal_update()
bm.to_mesh(ob.data)
bm.free()
export(ob, "SM_ML_duvar2_Dolu", True)

bm = bmesh.new()
uv = bm.loops.layers.uv.new("UVMap")
h = ZT * (WALL_S - 1)
for side, (A, x, z0, sgn) in AFF.items():
    quad(bm, uv, A, x, -1.262, 1.262, -0.01, h, sgn, at=(1.3, 1.6))            # üst yüzler çatının altında, görünmez
bm.normal_update()
me = bpy.data.meshes.new("dolgu")
bm.to_mesh(me)
bm.free()
ob = bpy.data.objects.new("dolgu", me)
bpy.context.scene.collection.objects.link(ob)
me.materials.append(mat("duvar2"))
export(ob, "SM_ML_KapiUstu", True)
with open(os.path.join(OUT, "mutfak.json"), "w") as f:
    json.dump(INFO, f, indent=1)
