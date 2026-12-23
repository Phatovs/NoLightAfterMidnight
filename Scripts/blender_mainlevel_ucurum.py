"""Uçurum modülleri (Blender'da çalışır): çatlaklı, katmanlı, doğal kaya duvarı.
  blender --background --factory-startup --python Scripts/blender_mainlevel_ucurum.py -- <çıktı klasörü> [önizleme.png]
Kit'teki SM_ML_Cliff_A/B ile aynı kapsama ve pivot: ön yüz -Y, taban z=0. Level'daki yerleşim değişmez."""
import math
import os
import sys

import bmesh
import bpy
from mathutils import Vector as V, noise

SIDE = 8                                 # yan yüzlerin sütun sayısı
ARGS = sys.argv[sys.argv.index("--") + 1:]
OUT = ARGS[0]
bpy.ops.wm.read_factory_settings(use_empty=True)


def cells(p, s):
    """Voronoi hücresi: (kenara uzaklık, hücreye özel sayı). Kırık kaya blokları bununla ayrılır."""
    d, pts = noise.voronoi(V((p.x * s[0], p.y * s[1], p.z * s[2])))
    return d[1] - d[0], noise.cell(pts[0] * 7.31), pts[0]


def cliff(name, width, height, depth, seed, nx, nz):
    o = V((seed * 17.3, seed * 5.1, seed * 9.7))
    bm = bmesh.new()
    rows = nz + 14                       # son 14 sıra üst düzlük: duvar arkaya döner, araziye gömülür
    grid = []
    for j in range(rows + 1):
        row = []
        for i in range(-SIDE, nx + 1 + SIDE):
            u = max(-1.0, min(1.0, i / nx * 2 - 1))
            back = max(0, -i, i - nx) / SIDE      # yan yüzler arkaya kapanır: modülün arası ve arkası boş görünmez
            ang = u * 1.45               # yandan bakınca yuvarlanan plan: komşu modüle yumuşak geçiş
            x = math.sin(ang) / math.sin(1.45) * width / 2
            y = -depth * (math.cos(ang) - math.cos(1.45)) / (1 - math.cos(1.45))
            y += depth * 0.9 * back
            if j <= nz:
                t = j / nz
                z = height * t
                y *= 1.0 if back else 1.0 - 0.34 * t ** 1.5
                k = 1.0
            else:
                t = (j - nz) / 14.0
                z = height + 0.10 * math.sin(t * math.pi / 2)
                y = y * (1.0 if back else 0.66) * (1 - t) + depth * 0.9 * t
                x *= 1 - 0.25 * t
                k = 1.0 - 0.8 * t
            p = V((x, y, z))
            q = p + o
            w = q + noise.noise_vector(q * 0.55) * 0.30
            big = noise.fractal(q * 0.22, 1.0, 2.0, 3) * 0.95
            e1, c1, _ = cells(w, (0.50, 0.50, 0.33))      # iri, dikey uzayan bloklar
            e2, c2, _ = cells(w, (1.25, 1.25, 0.85))      # ikincil kırıklar
            e3, c3, _ = cells(w, (3.1, 3.1, 2.6))
            lz = (w.z + 0.25 * noise.noise(q * 0.4)) * 0.75
            ledge = abs((lz % 1.0) - 0.5) * 2             # yatay katman basamakları
            out = big + (c1 - 0.5) * 0.75 + (c2 - 0.5) * 0.42 + (c3 - 0.5) * 0.10
            out -= 0.34 * math.exp(-(e1 / 0.10) ** 2) + 0.14 * math.exp(-(e2 / 0.09) ** 2)
            out += 0.26 * (ledge - 0.5) + 0.07 * noise.fractal(q * 3.2, 1.0, 2.1, 3)
            out *= k * (1 - 0.45 * min(1.0, z / height) ** 5)       # üst kenar sivri uç vermesin
            side = V((math.sin(ang), -math.cos(ang), 0.0))
            n = side if j <= nz else V((side.x * (1 - t), side.y * (1 - t), 0.7 * t + 0.3)).normalized()
            p += n * out * (0.35 + 0.65 * math.cos(u * math.pi / 2)) * (1 - 0.6 * back)
            if j <= nz:
                p.z += (0.60 * noise.noise(V((q.x * 0.45, q.y * 0.45, 3.0))) + 0.10 * (c1 - 0.5)) * (j / nz) ** 3
            else:
                p.z += (0.60 * noise.noise(V((q.x * 0.45, q.y * 0.45, 3.0))) + 0.10 * (c1 - 0.5)) * (1 - 0.6 * t)
            row.append(bm.verts.new(p))
        grid.append(row)
    for j in range(rows):
        for i in range(nx + 2 * SIDE):
            bm.faces.new((grid[j][i], grid[j][i + 1], grid[j + 1][i + 1], grid[j + 1][i]))
    for _ in range(2):                   # ızgara basamaklarını eğime çevir: kırık yüzler kalır, küp küp görünmez
        bmesh.ops.smooth_vert(bm, verts=[v for v in bm.verts if not v.is_boundary], factor=0.5, use_axis_x=True, use_axis_y=True, use_axis_z=True)
    bm.normal_update()
    uv = bm.loops.layers.uv.new("UVMap")
    for f in bm.faces:
        for lp in f.loops:
            lp[uv].uv = (lp.vert.co.x / 4.0, lp.vert.co.z / 4.0)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    me.materials.append(bpy.data.materials.new("M_ML_Rock"))
    me.set_sharp_from_angle(angle=math.radians(42))
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    co = [v.co for v in me.vertices]
    print("UCURUM", name, "ucgen", len(me.polygons) * 2, [tuple(round(f(c[i] for c in co), 2) for i in range(3)) for f in (min, max)])
    return ob


obs = [cliff("SM_MLR_Ucurum_A", 7.0, 8.8, 1.9, 1, 72, 80), cliff("SM_MLR_Ucurum_B", 7.0, 8.8, 1.9, 2, 72, 80), cliff("SM_MLR_Ucurum_C", 6.2, 6.7, 1.9, 3, 64, 62)]
for ob in obs:
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, ob.name + ".fbx"), use_selection=True, object_types={"MESH"},
                             apply_scale_options="FBX_SCALE_UNITS", mesh_smooth_type="FACE", add_leaf_bones=False, bake_anim=False)
if len(ARGS) > 1:
    sc = bpy.context.scene
    for i, ob in enumerate(obs):
        ob.location.x = (i - 1) * 5.0
    cam = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
    cam.location, cam.rotation_euler = (4, -19, 5.5), (math.radians(86), 0, math.radians(12))
    sun = bpy.data.objects.new("s", bpy.data.lights.new("s", "SUN"))
    sun.rotation_euler, sun.data.energy = (math.radians(50), 0, math.radians(-40)), 3
    for o in (cam, sun):
        sc.collection.objects.link(o)
    sc.camera = cam
    sc.render.engine = "BLENDER_WORKBENCH"
    sc.display.shading.light = "STUDIO"
    sc.display.shading.show_cavity = True
    sc.display.shading.show_shadows = True
    sc.render.resolution_x, sc.render.resolution_y, sc.render.filepath = 1100, 620, ARGS[1]
    bpy.ops.render.render(write_still=True)
