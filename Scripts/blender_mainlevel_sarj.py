"""El feneri şarj istasyonu (Blender'da çalışır): duvara monte metal kutu, üstünde fenerin yattığı iki beşik.
  blender --background --factory-startup --python Scripts/blender_mainlevel_sarj.py -- <çıktı klasörü>
Orijin duvar yüzünde, ön yüz -Y (UE'de +Y)."""
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector as V

OUT = sys.argv[sys.argv.index("--") + 1]
bpy.ops.wm.read_factory_settings(use_empty=True)
bm = bmesh.new()


def box(c, s, mat, bevel=0.004):
    r = bmesh.ops.create_cube(bm, size=1.0, matrix=Matrix.Translation(V(c)) @ Matrix.Diagonal(V((*s, 1.0))))
    vs = r["verts"]
    fs = {f for v in vs for f in v.link_faces}
    for f in fs:
        f.material_index = mat
    if bevel:
        r = bmesh.ops.bevel(bm, geom=list({e for v in vs for e in v.link_edges}), offset=bevel, segments=2, affect="EDGES", profile=0.6)
        for f in r["faces"]:
            f.material_index = mat


def tube(c, r, h, mat, rot=None):
    m = Matrix.Translation(V(c)) @ (rot or Matrix.Identity(4))
    for f in {f for v in bmesh.ops.create_cone(bm, cap_ends=True, segments=16, radius1=r, radius2=r, depth=h, matrix=m)["verts"] for f in v.link_faces}:
        f.material_index = mat


X90 = Matrix.Rotation(1.5708, 4, "X")
box((0, -0.008, -0.01), (0.30, 0.016, 0.20), 0)                     # duvar plakası
box((0, -0.075, -0.02), (0.26, 0.13, 0.13), 0, 0.008)               # gövde
box((0, -0.141, -0.03), (0.20, 0.004, 0.075), 1, 0.001)             # ön panel
for x in (-0.09, 0.09):                                             # beşikler: ortası alçak
    for y in (-0.115, -0.035):
        box((x, y, 0.062), (0.03, 0.022, 0.045), 1, 0.005)
    box((x, -0.075, 0.049), (0.03, 0.07, 0.014), 1, 0.003)
for x in (-0.07, -0.045):
    tube((x, -0.146, -0.03), 0.007, 0.008, 1, X90)                  # düğmeler
for x in (-0.13, 0.13):
    for z in (-0.095, 0.075):
        tube((x, -0.018, z), 0.006, 0.006, 1, X90)                  # vidalar
tube((0.10, -0.05, -0.20), 0.007, 0.24, 1)                          # kablo
uv = bm.loops.layers.uv.new("UVMap")
for f in bm.faces:
    k = max(range(3), key=lambda i: abs(f.normal[i]))
    a, b = [i for i in range(3) if i != k]
    for lp in f.loops:
        lp[uv].uv = (lp.vert.co[a] * 2, lp.vert.co[b] * 2)
me = bpy.data.meshes.new("SM_MLR_SarjAleti")
bm.to_mesh(me)
for n in ("Govde", "Metal"):
    me.materials.append(bpy.data.materials.new(n))
me.set_sharp_from_angle(angle=0.6)
ob = bpy.data.objects.new("SM_MLR_SarjAleti", me)
bpy.context.scene.collection.objects.link(ob)
ob.select_set(True)
bpy.context.view_layer.objects.active = ob
bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, "SM_MLR_SarjAleti.fbx"), use_selection=True, object_types={"MESH"},
                         apply_scale_options="FBX_SCALE_UNITS", mesh_smooth_type="FACE", add_leaf_bones=False, bake_anim=False)
print("SARJ yuz:", len(me.polygons))
