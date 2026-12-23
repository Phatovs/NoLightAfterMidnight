# No Light After Midnight - Meshy elektrik panosundan sigorta kutusu (SM_NL_FuseCabinet)
# Çalıştırma: blender.exe -b --factory-startup --python Scripts/blender_meshy_fusebox.py -- <Saved/NLMeshy>
# Girdi: blender_meshy_models.py'nin ürettiği SM_NL_ElectricPanel.fbx (Unreal yerleşimine oturtulmuş pano)
# Çıktı: SM_NL_FuseCabinet.fbx + fusebox_check.png
#
# Yapılanlar: açık kapak ve panonun kendi şalter kolu silinir (oyundaki kol SM_NL_FuseLever), pano ortalanıp 1.25 büyütülür,
# göstergelerin üstüne CAM sigorta plakası, uyarı levhasının üstüne FLASH sigorta plakası eklenir (doku: panonun kendi kapak metali).
# Unreal yerel koordinatları (cm): arka yüz duvarda (Y=0), ön +Y, X sağa, Z yukarı. Blender = (x, -y, z) / 100.
# Yerleşim C++ NLFuseLayout (NLFuseBox.cpp) ile aynı olmalı:
#   CAM yuvaları X -13.5 / -1.5 / 10.5, Z 83.5 (dikey); FLASH X 1, Z 6.5 (yatay); sigorta merkezi Y 13.6, plaka önü Y 12
#   LED'ler: CAM Z 96.5, FLASH X 14; şalter mafsalı X 3, Y 19, Z 38
import math
import os
import sys

import bmesh
import bpy
from mathutils import Vector

OUT = sys.argv[sys.argv.index("--") + 1]
SCALE = 1.25
PLATE_FRONT = 12.0
FUSE_Y = 13.6
CAM_X = (-13.5, -1.5, 10.5)
CAM_Z = 83.5
FLASH = (1.0, 6.5)
LED_CAM_Z = 96.5
LED_FLASH_X = 14.0
LEVER = (3.0, 19.0, 38.0)

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=os.path.join(OUT, "SM_NL_ElectricPanel.fbx"))
ob = [o for o in bpy.context.scene.objects if o.type == "MESH"][0]
bpy.ops.object.select_all(action="DESELECT")
ob.select_set(True)
bpy.context.view_layer.objects.active = ob
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)


def U(v):
    return Vector((v.x * 100.0, -v.y * 100.0, v.z * 100.0))


def B(x, y, z):
    return Vector((x * 0.01, -y * 0.01, z * 0.01))


bm = bmesh.new()
bm.from_mesh(ob.data)
uvl = bm.loops.layers.uv.active


def centroid(f):
    return U(f.calc_center_median())


# Kapak metalinin dokusu (yeni plakalar için): kapağın orta bölgesindeki yüzlerin UV ortalaması
door_uvs = []
for f in bm.faces:
    c = centroid(f)
    if -32 < c.x < -14 and 15 < c.z < 55:
        door_uvs += [l[uvl].uv.copy() for l in f.loops]
door_uvs.sort(key=lambda u: u.x)
UV0 = door_uvs[len(door_uvs) // 2] if door_uvs else Vector((0.5, 0.5))

# Kapak (gövdenin solunda / önünde) ve panonun kendi şalter kolu silinir
kill = []
for f in bm.faces:
    c = centroid(f)
    if c.x < -5.3 or min(U(v.co).x for v in f.verts) < -8.0 or c.y > 26.0:
        kill.append(f)
    elif 4.0 < c.x < 28.0 and 35.0 < c.z < 47.0 and c.y > 18.5:
        kill.append(f)
bmesh.ops.delete(bm, geom=kill, context="FACES")
loose = [v for v in bm.verts if not v.link_faces]
bmesh.ops.delete(bm, geom=loose, context="VERTS")

# Ortala (X), büyüt (taban Z -12'de kalır)
# Gövdenin dış kenarı X -5..33 (kapak silinince sol yan duvar aşağıda eklenir)
cx = 14.0
for v in bm.verts:
    u = U(v.co)
    v.co = B((u.x - cx) * SCALE, u.y * SCALE, (u.z + 12.0) * SCALE - 12.0)
# Gövdenin dışında kalan menteşe parçaları
bmesh.ops.delete(bm, geom=[f for f in bm.faces if min(U(v.co).x for v in f.verts) < -24.3], context="FACES")
bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
print("NLMeshyFuse: cx=%.2f doorUV=%s silinen=%d" % (cx, tuple(UV0), len(kill)))


def box(x0, x1, y0, y1, z0, z1, k=0.0004):
    """Kutu ekler; UV'ler kapak metalinin küçük bir alanına düzlemsel yansıtılır."""
    vs = [bm.verts.new(B(x, y, z)) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)]
    idx = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    for q in idx:
        f = bm.faces.new([vs[i] for i in q])
        f.normal_update()
        n = f.normal
        for l in f.loops:
            u = U(l.vert.co)
            a, b = (u.y, u.z) if abs(n.x) > 0.5 else ((u.x, u.y) if abs(n.z) > 0.5 else (u.x, u.z))
            l[uvl].uv = (UV0.x + a * k, UV0.y + b * k)
    # Y aynalandığı (Blender = -Y) için sarım ters döner: normaller dışa çevrilir
    bmesh.ops.recalc_face_normals(bm, faces=list({f for v in vs for f in v.link_faces}))
    return vs


# Sol yan duvar (kapak menteşesinin olduğu taraf açık kalıyordu)
box(-23.75, -21.0, 0.0, 30.0, -12.0, 103.0)
# Üst ve alt kenar (kapakla birlikte silinen parçaların yerine; var olan çerçevenin biraz içinde kalır)
box(-23.75, 23.0, 0.0, 29.0, 99.0, 102.5)
box(-23.75, 23.0, 0.0, 29.0, -11.5, -8.5)

# CAM plakası (göstergelerin üstü) ve yuvaları
box(-20.5, 17.5, 6.0, PLATE_FRONT, 68.0, 99.0)
for x in CAM_X:
    for s in (-1, 1):
        box(x - 2.2, x + 2.2, PLATE_FRONT, FUSE_Y + 0.4, CAM_Z + s * 7.5 - 1.4, CAM_Z + s * 7.5 + 1.4)
    box(x - 1.4, x + 1.4, PLATE_FRONT, PLATE_FRONT + 0.8, LED_CAM_Z - 1.6, LED_CAM_Z + 1.6)
# FLASH plakası (uyarı levhasının üstü) ve yuvası
fx, fz = FLASH
box(-11.0, 17.5, 6.0, PLATE_FRONT, -4.0, 17.0)
for s in (-1, 1):
    box(fx + s * 7.5 - 1.4, fx + s * 7.5 + 1.4, PLATE_FRONT, FUSE_Y + 0.4, fz - 2.2, fz + 2.2)
box(LED_FLASH_X - 1.6, LED_FLASH_X + 1.6, PLATE_FRONT, PLATE_FRONT + 0.8, fz - 1.4, fz + 1.4)

bm.normal_update()
bm.to_mesh(ob.data)
bm.free()
ob.name = "SM_NL_FuseCabinet"
ob.data.name = "SM_NL_FuseCabinet"
ob.data.materials[0].name = "MI_NL_Meshy_Panel"

us = [U(v.co) for v in ob.data.vertices]
print("NLMeshyFuse: min(%.1f %.1f %.1f) max(%.1f %.1f %.1f)" % (min(u.x for u in us), min(u.y for u in us), min(u.z for u in us),
                                                                  max(u.x for u in us), max(u.y for u in us), max(u.z for u in us)))
bpy.ops.object.select_all(action="DESELECT")
ob.select_set(True)
bpy.context.view_layer.objects.active = ob
bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, "SM_NL_FuseCabinet.fbx"), use_selection=True, apply_unit_scale=True,
                         apply_scale_options="FBX_SCALE_UNITS", object_types={"MESH"}, use_mesh_modifiers=True,
                         mesh_smooth_type="FACE", add_leaf_bones=False, bake_anim=False, axis_forward="-Z", axis_up="Y")

# ------------------------------------------------------------------ kontrol görüntüsü (yuvalara renkli işaretler)
sc = bpy.context.scene
m = ob.data.materials[0]
m.use_nodes = True
tex = os.path.join(OUT, "T_NL_Meshy_Panel_C.png")
if os.path.exists(tex):
    t = m.node_tree.nodes.new("ShaderNodeTexImage")
    t.image = bpy.data.images.load(tex)
    m.node_tree.links.new(t.outputs["Color"], m.node_tree.nodes["Principled BSDF"].inputs["Base Color"])


def marker(loc, size, col, horiz=False):
    bpy.ops.mesh.primitive_cylinder_add(radius=size[0] * 0.01, depth=size[1] * 0.01, location=B(*loc))
    o = bpy.context.active_object
    if horiz:
        o.rotation_euler = (0, math.radians(90), 0)
    mm = bpy.data.materials.new("m%d" % len(bpy.data.materials))
    mm.diffuse_color = col
    o.data.materials.append(mm)


for i, x in enumerate(CAM_X):
    marker((x, FUSE_Y, CAM_Z), (1.5, 18.0), (0.9, 0.2 + 0.3 * i, 0.2, 1))
    marker((x, PLATE_FRONT + 0.5, LED_CAM_Z), (0.9, 1.0), (0.1, 1, 0.2, 1))
marker((fx, FUSE_Y, fz), (1.5, 18.0), (0.95, 0.8, 0.1, 1), horiz=True)
marker((LED_FLASH_X, PLATE_FRONT + 0.5, fz), (0.9, 1.0), (0.1, 1, 0.2, 1))
lx, ly, lz = LEVER
a = math.radians(55)
marker((lx, ly + math.cos(a) * 7, lz + math.sin(a) * 7), (1.0, 14.0), (0.2, 0.2, 0.9, 1))
bpy.context.active_object.rotation_euler = (math.radians(90) - a, 0, 0)

sc.render.engine = "BLENDER_WORKBENCH"
sc.display.shading.color_type = "TEXTURE"
sc.display.shading.light = "STUDIO"
sc.render.resolution_x, sc.render.resolution_y = 900, 900
cd = bpy.data.cameras.new("c")
cam = bpy.data.objects.new("c", cd)
sc.collection.objects.link(cam)
sc.camera = cam
cd.lens = 50
cam.location = B(-35, 260, 75)
cam.rotation_euler = (math.radians(84), 0, math.radians(-8))
sc.render.filepath = os.path.join(OUT, "fusebox_check.png")
bpy.ops.render.render(write_still=True)
print("NLMeshyFuse: done")
