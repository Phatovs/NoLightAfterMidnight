"""MainLevel buzdolabı: V4 modelinin kopyasından sağdaki dikey kulpu siler (yatay kulp kalır). V4 modeline dokunulmaz.
  blender -b --factory-startup --python Scripts/blender_mainlevel_buzdolabi.py -- <editörden dışa aktarılan SM_Mutfak_Buzdolabi.fbx> <SourceArt/MainLevel/SM_ML_Buzdolabi.fbx>
Kulp ayrı bir parça: kapının yüzü altında bütündür, delik kalmaz."""
import sys

import bmesh
import bpy

SRC, OUT = sys.argv[sys.argv.index("--") + 1:][:2]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=SRC)
ob = bpy.data.objects["SM_Mutfak_Buzdolabi"]
for o in [o for o in bpy.data.objects if o != ob]:
    bpy.data.objects.remove(o)
M = ob.matrix_world.copy()
bm = bmesh.new()
bm.from_mesh(ob.data)


def handle(v):
    p = M @ v.co
    return 0.005 < p.x < 0.035 and -0.25 < p.y < -0.2115 and -0.065 < p.z < 0.13


dead = [f for f in bm.faces if all(handle(v) for v in f.verts)]
print("silinen yuz:", len(dead), "kalan:", len(bm.faces) - len(dead))
assert len(dead) == 58
bmesh.ops.delete(bm, geom=dead, context="FACES")
bm.to_mesh(ob.data)
bm.free()
ob.name = ob.data.name = "SM_ML_Buzdolabi"
ob.select_set(True)
bpy.context.view_layer.objects.active = ob
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
bpy.ops.export_scene.fbx(filepath=OUT, use_selection=True, object_types={"MESH"}, apply_scale_options="FBX_SCALE_UNITS", mesh_smooth_type="FACE", add_leaf_bones=False, bake_anim=False)
