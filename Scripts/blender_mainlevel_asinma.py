"""Aşınma maskeleri (Blender'da çalışır): her modelin kendi UV'sine R = açıkta kalan kenar, G = kuytu (1 açık, 0 kuytu).
  blender --background --factory-startup --python Scripts/blender_mainlevel_asinma.py -- <proje klasörü> <çıktı klasörü> [ad,ad...]
Dokunun kendisine dokunmaz; malzeme (nl_mainlevel_eskitme.py) kenarlarda boyayı döker, kuytuları kirletir."""
import os
import sys

import bpy

A = sys.argv[sys.argv.index("--") + 1:]
PROJ, OUT, ONLY = A[0], A[1], set(A[2].split(",")) if len(A) > 2 else None
FBX, MUT = os.path.join(PROJ, "Saved", "NLMainLevel", "FBX"), os.path.join(PROJ, "SourceArt", "MainLevel", "Mutfak")
# maske adı: (modeller, kenar yarıçapı m, kuytu uzaklığı m, çevre: oda = zemin + tavan + yan duvarlar)
SETS = {
    "Buzdolabi": (["m/SM_Mutfak_Buzdolabi"], .006, .06, ""),          # yalnız maske için: editörden dışa aktarılan V4 modeli
    "duvar1": (["SM_duvar1"], .02, .35, "duvar"), "duvar2": (["SM_duvar2", "m/SM_ML_duvar2_Dolu"], .02, .35, "duvar"),
    "Zemin": (["SM_Zemin"], .01, .45, "zemin"), "Tavan": (["SM_Tavan"], .01, .45, "tavan"),
    "kapi": (["SM_kapi_Kanat", "SM_kapi_Kasa"], .012, .08, ""), "pencere1_2": (["SM_pencere1_2"], .01, .08, ""), "pencere2_2": (["SM_pencere2_2"], .01, .08, ""),
    "Masa": (["SM_Masa", "SM_Masa_Cekmece"], .008, .08, ""), "Sandalye": (["SM_Sandalye"], .006, .06, ""), "YemekMASASI": (["SM_YemekMASASI"], .008, .08, ""),
    "MutfakSandalyesi": (["SM_MutfakSandalyesi"], .006, .06, ""), "Dolap1": (["SM_Dolap1"], .01, .12, ""), "Dolap1Kapak": (["SM_Dolap1Kapak_Mentese"], .01, .08, ""),
    "Dolap2Kapak": (["SM_Dolap2Kapak_Mentese"], .01, .08, ""), "cekmeceliraf": (["SM_cekmeceliraf"], .01, .1, ""), "cekmecelirafcekmece": (["SM_cekmecelirafcekmece"], .008, .06, ""),
    "raf": (["SM_raf"], .008, .12, ""), "tezgah2": (["SM_tezgah2"], .01, .12, ""), "yatak": (["SM_yatak"], .01, .1, ""), "lamba": (["SM_lamba"], .005, .05, ""),
    "TavanIsigi": (["SM_TavanIsigi"], .006, .05, ""), "CamMonitor": (["SM_CamMonitor"], .007, .05, ""), "Panel": (["SM_Panel"], .006, .05, ""),
    "Jenerator": (["SM_Jenerator"], .015, .15, ""), "FuelTank": (["SM_FuelTank"], .006, .04, ""),
    "MLK_painted_wooden_cabinet": (["m/SM_MLK_AltDolap"], .008, .08, ""), "MLK_electric_stove": (["m/SM_MLK_Firin"], .006, .06, ""),
    "MLK_scandinavian_masonry_heater": (["m/SM_MLK_Soba"], .012, .12, ""),
}


def box(lo, hi):
    bpy.ops.mesh.primitive_cube_add(size=1, location=[(a + b) / 2 for a, b in zip(lo, hi)])
    bpy.context.object.scale = [b - a for a, b in zip(lo, hi)]


def surround(kind, o):
    c = [o.matrix_world @ __import__("mathutils").Vector(b) for b in o.bound_box]
    lo, hi = [min(p[i] for p in c) for i in range(3)], [max(p[i] for p in c) for i in range(3)]
    t = .1
    if kind == "duvar":
        box((lo[0] - 2, lo[1] - 2, lo[2] - t), (hi[0] + 2, hi[1] + 2, lo[2]))
        box((lo[0] - 2, lo[1] - 2, hi[2]), (hi[0] + 2, hi[1] + 2, hi[2] + t))
        k = 0 if hi[0] - lo[0] > hi[1] - lo[1] else 1              # uçlarda dik duvarlar
        for s in (lo[k], hi[k]):
            a, b = [lo[0] - 2, lo[1] - 2, lo[2]], [hi[0] + 2, hi[1] + 2, hi[2]]
            a[k], b[k] = (s - t, s + .02) if s == lo[k] else (s - .02, s + t)
            box(a, b)
    else:
        z = (hi[2], hi[2] + 2) if kind == "zemin" else (lo[2] - 2, lo[2])
        for k in (0, 1):
            for s in (lo[k], hi[k]):
                a, b = [lo[0], lo[1], z[0]], [hi[0], hi[1], z[1]]
                a[k], b[k] = (s, s + .16) if s == lo[k] else (s - .16, s)
                box(a, b)


def bake(name, models, bevel, dist, room):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    s.render.engine = "CYCLES"
    s.cycles.device, s.cycles.samples = "CPU", 24
    s.render.threads_mode, s.render.threads = "FIXED", 4
    img = bpy.data.images.new("m", 1024, 1024, alpha=False)
    img.colorspace_settings.name = "Non-Color"
    m = bpy.data.materials.new("bake")
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    N = nt.nodes.new
    out, em, tex = N("ShaderNodeOutputMaterial"), N("ShaderNodeEmission"), N("ShaderNodeTexImage")
    tex.image = img
    nt.nodes.active = tex
    bv, geo, dot = N("ShaderNodeBevel"), N("ShaderNodeNewGeometry"), N("ShaderNodeVectorMath")
    bv.samples, bv.inputs["Radius"].default_value = 8, bevel
    dot.operation = "DOT_PRODUCT"
    ao, inside = N("ShaderNodeAmbientOcclusion"), N("ShaderNodeAmbientOcclusion")
    ao.samples = inside.samples = 8
    ao.inputs["Distance"].default_value, inside.inputs["Distance"].default_value, inside.inside = dist, bevel * 2, True
    sub, mul, conv, comb = N("ShaderNodeMath"), N("ShaderNodeMath"), N("ShaderNodeMath"), N("ShaderNodeCombineColor")
    sub.operation, sub.inputs[0].default_value = "SUBTRACT", 1.0
    mul.operation, mul.inputs[1].default_value, mul.use_clamp = "MULTIPLY", 4.0, True
    conv.operation, conv.use_clamp = "MULTIPLY", True
    ln = nt.links.new
    ln(bv.outputs[0], dot.inputs[0]); ln(geo.outputs["True Normal"], dot.inputs[1]); ln(dot.outputs["Value"], sub.inputs[1]); ln(sub.outputs[0], mul.inputs[0])
    ln(mul.outputs[0], conv.inputs[0]); ln(ao.outputs["AO"], conv.inputs[1])                # içe dönük köşeler kenar sayılmaz
    ln(conv.outputs[0], comb.inputs[0]); ln(ao.outputs["AO"], comb.inputs[1])
    ln(comb.outputs[0], em.inputs[0]); ln(em.outputs[0], out.inputs[0])
    obs = []
    for f in models:
        old = set(bpy.data.objects)
        bpy.ops.import_scene.fbx(filepath=os.path.join(MUT, f[2:] + ".fbx") if f.startswith("m/") else os.path.join(FBX, f + ".fbx"))
        o = next(o for o in bpy.data.objects if o not in old and o.type == "MESH")
        for i in range(len(o.data.materials)):
            o.data.materials[i] = m
        if len(o.data.uv_layers) > 1:
            o.data.uv_layers.active_index = 0
        obs.append(o)
    if room:
        surround(room, obs[0])
    s.render.bake.margin = 6
    for i, o in enumerate(obs):                                     # aynı görüntüye sırayla; birbirlerini gölgelemesinler
        for p in obs:
            p.hide_render = p != o
        bpy.ops.object.select_all(action="DESELECT")
        o.select_set(True)
        bpy.context.view_layer.objects.active = o
        s.render.bake.use_clear = i == 0
        bpy.ops.object.bake(type="EMIT")
    img.filepath_raw, img.file_format = os.path.join(OUT, "T_%s_W.png" % name), "PNG"
    img.save()
    print("MASKE", name, flush=True)


for n, v in SETS.items():
    if not ONLY or n in ONLY:
        bake(n, *v)
