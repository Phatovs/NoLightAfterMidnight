"""Sigorta kutusu (SM_Panel) kapağı: kol serbest kenarda, menteşe karşı kenarda. Blender'da çalışır:
  blender --background --factory-startup --python Scripts/blender_mainlevel_panel.py -- <SM_Panel.fbx> <çıktı klasörü>
Modelin şekli, boyu ve UV'si değişmez; yalnız kapak kapatılıp öbür kenarından aynı açıyla açılır."""
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector as V

SRC, OUT = sys.argv[sys.argv.index("--") + 1:][:2]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=SRC)
ob = next(o for o in bpy.data.objects if o.type == "MESH")
bpy.context.view_layer.objects.active = ob
ob.select_set(True)
bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
me = ob.data
# Parçalar: aynı yerdeki köşeler birleşik sayılır
par, at = list(range(len(me.vertices))), {}


def root(a):
    while par[a] != a:
        par[a] = par[par[a]]
        a = par[a]
    return a


for v in me.vertices:
    k = tuple(round(c, 4) for c in v.co)
    par[root(v.index)] = root(at.setdefault(k, v.index))
for e in me.edges:
    par[root(e.vertices[0])] = root(e.vertices[1])
r = root(min(me.vertices, key=lambda v: v.co.y).index)               # en öne uzanan parça kapak
lid = {v.index for v in me.vertices if root(v.index) == r}
rest = [v.co for v in me.vertices if v.index not in lid]
cx = (min(c.x for c in rest) + max(c.x for c in rest)) / 2
pts = [me.vertices[i].co.copy() for i in lid]
# Kapağın düzlemdeki yönü: menteşe ucundan (y büyük) serbest uca (y küçük), köşe ortalamaları
far = min(pts, key=lambda c: c.y)
hinge = min(pts, key=lambda c: c.x)
ends = [max((c for c in pts), key=lambda c: c.y), far]
d = V((far.x - hinge.x, far.y - hinge.y)).normalized()
angle = -math.atan2(d.y, d.x)                                         # kapalıyken +X boyunca uzanır
ax = V((hinge.x, hinge.y, 0))
# Aynalama yerine iki dönüş: önce kapat, sonra karşı kenardan aynı açıyla aç
close = Matrix.Translation(ax) @ Matrix.Rotation(angle, 4, "Z") @ Matrix.Translation(-ax)
closed = [close @ c for c in pts]
w = (min(c.x for c in closed) + max(c.x for c in closed)) / 2
closed_shift = Matrix.Translation((cx - w, 0, 0))                     # kutuya ortala
ax2 = V((2 * cx - hinge.x, hinge.y, 0))
T = Matrix.Translation(ax2) @ Matrix.Rotation(angle, 4, "Z") @ Matrix.Translation(-ax2) @ closed_shift @ close
for i in lid:
    me.vertices[i].co = T @ me.vertices[i].co
new = [me.vertices[i].co for i in lid]
print("PANEL aci %.1f kapak x %.3f..%.3f y %.3f..%.3f (once x %.3f..%.3f)" % (math.degrees(angle), min(c.x for c in new), max(c.x for c in new), min(c.y for c in new), max(c.y for c in new), min(c.x for c in pts), max(c.x for c in pts)))
me.update()
ob.name = me.name = "SM_Panel_Kapak"
bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, "SM_Panel_Kapak.fbx"), use_selection=True, object_types={"MESH"}, apply_scale_options="FBX_SCALE_UNITS",
                         mesh_smooth_type="FACE", add_leaf_bones=False, bake_anim=False)
