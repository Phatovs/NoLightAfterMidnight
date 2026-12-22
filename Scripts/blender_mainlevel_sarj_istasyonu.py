"""El feneri şarj istasyonu (Blender'da çalışır): duvara asılı eski elektrik kutusu, üstünde fenerin yattığı çelik beşik.
  blender --background --factory-startup --python Scripts/blender_mainlevel_sarj_istasyonu.py -- <power_box_01_2k.gltf> <çıktı klasörü>
Kutu: Poly Haven "Power Box 01" (Rico Cilliers, Yann Kervran), CC0 - https://polyhaven.com/a/power_box_01
Sigortaları içinden alındı, kapağı kapatıldı; beşik, kablo ve gösterge aynı dokunun boyalı metalini kullanır.
Orijin duvar yüzünde, ön yüz -Y (UE'de +Y). Fener üst kenarın 3 cm üstünde, beşiğin ortasında yatar."""
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector as V

SRC, OUT = sys.argv[sys.argv.index("--") + 1:][:2]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=SRC)
SX, SY, TOP = 0.70, 1.15, 0.030                                       # kutunun ölçeği ve üst yüzü
box, door = (next(o for o in bpy.data.objects if o.name.endswith(n)) for n in ("_box", "_door"))


def parts(bm):
    """Ayrı parçalar (dikişteki çift köşeler bir sayılır)."""
    at, par = {}, {}

    def root(a):
        while par[a] != a:
            par[a] = par[par[a]]
            a = par[a]
        return a
    for v in bm.verts:
        par[v] = v
        par[root(v)] = root(at.setdefault(tuple(round(c, 5) for c in v.co), v))
    for e in bm.edges:
        par[root(e.verts[0])] = root(e.verts[1])
    out = {}
    for f in bm.faces:
        out.setdefault(root(f.verts[0]), []).append(f)
    return list(out.values())


bm = bmesh.new()
bm.from_mesh(box.data)
shell = max(parts(bm), key=lambda q: max(v.co.z for f in q for v in f.verts) - min(v.co.z for f in q for v in f.verts))
keep = set(shell)
bmesh.ops.delete(bm, geom=[f for f in bm.faces if f not in keep], context="FACES")
T = Matrix.Diagonal(V((SX, SY, SX, 1)))
back = max(v.co.y for v in bm.verts) * SY
T = Matrix.Translation((0, -back, TOP - 0.252 * SX)) @ T
bm.transform(T)
d = bmesh.new()
d.from_mesh(door.data)
d.transform(T @ Matrix.Translation(door.matrix_world.translation))     # açısız: kapak kapalı
tmp = bpy.data.meshes.new("d")
d.to_mesh(tmp)
bm.from_mesh(tmp)
uv = bm.loops.layers.uv.active
front = min(v.co.y for v in bm.verts)
mid = front / 2                                                        # beşiğin ortası, sınır kutusunun da ortası


def paint(faces, u, v, size):
    """Yeni parçaların yüzleri dokudaki boş boyalı alana serilir (u, v: köşe; size: 1 m kaç birim)."""
    for f in faces:
        k = max(range(3), key=lambda i: abs(f.normal[i]))
        a, b = [i for i in range(3) if i != k]
        for lp in f.loops:
            lp[uv].uv = (u + (lp.vert.co[a] + .15) * size, v + (lp.vert.co[b] - TOP + .08) * size)


def bar(c, s, bevel=.0012, rot=None):
    m = Matrix.Translation(V(c)) @ (rot or Matrix.Identity(4)) @ Matrix.Diagonal(V((*s, 1)))
    vs = bmesh.ops.create_cube(bm, size=1.0, matrix=m)["verts"]
    es = list({e for w in vs for e in w.link_edges})
    fs = {f for w in vs for f in w.link_faces}
    r = bmesh.ops.bevel(bm, geom=es, offset=bevel, segments=1, affect="EDGES")
    fs = {f for f in fs if f.is_valid} | set(r["faces"])
    bm.normal_update()
    paint(fs, .55, .52, .55)


def tube(pts, r, seg=10):
    """Noktalar boyunca kablo / boru."""
    rings, fs = [], []
    for i, p in enumerate(pts):
        t = (V(pts[min(i + 1, len(pts) - 1)]) - V(pts[max(i - 1, 0)])).normalized()
        a = t.cross(V((0, 1, 0)) if abs(t.y) < .9 else V((1, 0, 0))).normalized()
        b = t.cross(a)
        rings.append([bm.verts.new(V(p) + (a * math.cos(q) + b * math.sin(q)) * r) for q in [2 * math.pi * k / seg for k in range(seg)]])
    for A, B in zip(rings, rings[1:]):
        fs += [bm.faces.new((A[k], A[(k + 1) % seg], B[(k + 1) % seg], B[k])) for k in range(seg)]
    fs += [bm.faces.new(rings[0]), bm.faces.new(rings[-1])]
    bmesh.ops.recalc_face_normals(bm, faces=fs)
    bm.normal_update()
    for f in fs:
        f.smooth = True
    return fs


# Beşik: tabla + iki U ayak + arka dayama; iki yanda temas yayları
bar((0, mid, TOP + .003), (.215, abs(front) * .92, .006))
for x in (-.078, .078):
    bar((x, mid, TOP + .012), (.022, .078, .014))
    for y in (-.036, .036):
        bar((x, mid + y, TOP + .030), (.022, .005, .040), rot=Matrix.Rotation(math.copysign(.16, -y), 4, "X"))
bar((-.112, mid, TOP + .028), (.005, .05, .05))                        # fenerin dibinin dayandığı temas
# Gösterge: kapağın üst ortasında küçük yuva
lamp = V((0.0, front, TOP - .045))
paint(tube([lamp + V((0, .003, 0)), lamp + V((0, -.006, 0))], .011, 14), .55, .52, .55)
glow = tube([lamp + V((0, -.004, 0)), lamp + V((0, -.0095, 0)), lamp + V((0, -.012, 0))], .0072, 14)
# Kablo: kutunun altından çıkar, duvara yaslanıp süpürgeliğe iner; üstten beşiğe ince kablo
low = TOP - .504 * SX
paint(tube([(.06, -.03, low + .004), (.06, -.03, low - .02)], .010), .55, .52, .55)
cable = tube([(.06, -.03, low - .015), (.061, -.026, low - .05), (.064, -.014, low - .09), (.066, -.008, low - .16), (.066, -.008, low - .34), (.066, -.008, low - .62)], .0055)
cable += tube([(-.095, mid + .03, TOP + .005), (-.118, mid + .035, TOP + .02), (-.125, mid + .035, TOP - .02), (-.119, mid + .035, TOP - .055)], .0032, 8)
for f in bm.faces:
    f.material_index = 0
for f in glow:
    f.material_index = 1
for f in cable:
    f.material_index = 2
me = bpy.data.meshes.new("SM_MLR_SarjIstasyonu")
bm.to_mesh(me)
for n in ("Kutu", "Gosterge", "Kablo"):
    me.materials.append(bpy.data.materials.new(n))
me.set_sharp_from_angle(angle=.7)
ob = bpy.data.objects.new("SM_MLR_SarjIstasyonu", me)
bpy.context.scene.collection.objects.link(ob)
bpy.ops.object.select_all(action="DESELECT")
ob.select_set(True)
bpy.context.view_layer.objects.active = ob
dec = ob.modifiers.new("d", "DECIMATE")                                # düz yüzlerdeki fazla bölünmeler
dec.decimate_type, dec.angle_limit, dec.delimit = "DISSOLVE", .035, {"UV", "MATERIAL", "SHARP"}
bpy.ops.object.modifier_apply(modifier="d")
bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, "SM_MLR_SarjIstasyonu.fbx"), use_selection=True, object_types={"MESH"},
                         apply_scale_options="FBX_SCALE_UNITS", mesh_smooth_type="FACE", add_leaf_bones=False, bake_anim=False)
c = [v.co for v in me.vertices]
print("SARJ yuz %d, sinir %s %s, gosterge %s" % (sum(len(p.vertices) - 2 for p in me.polygons), [round(min(a[i] for a in c), 3) for i in range(3)], [round(max(a[i] for a in c), 3) for i in range(3)], [round(x, 3) for x in lamp]))
if len(sys.argv) > sys.argv.index("--") + 3:                           # önizleme
    for o in (box, door):
        bpy.data.objects.remove(o)
    ob.data.materials[0] = bpy.data.materials["power_box_01"]
    s = bpy.context.scene
    for i, loc in enumerate(((.25, -.8, .25), (-.5, -.5, .4))):
        cam = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
        s.collection.objects.link(cam)
        cam.location = loc
        cam.rotation_euler = (V((0, -.05, -.12)) - V(loc)).to_track_quat("-Z", "Y").to_euler()
        s.camera, s.render.engine = cam, "BLENDER_WORKBENCH"
        s.display.shading.color_type, s.display.shading.show_cavity = "TEXTURE", True
        s.render.resolution_x = s.render.resolution_y = 700
        s.render.filepath = os.path.join(sys.argv[-1], "sarj%d.png" % i)
        bpy.ops.render.render(write_still=True)
