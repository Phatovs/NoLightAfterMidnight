# No Light After Midnight - kullanıcının Meshy modellerini MainLevel için hazırlar
# GEOMETRİ VE ÖLÇÜ DEĞİŞMEZ: köşe sayısı, yüzler, UV ve boyut aynı kalır. Yapılan tek şeyler:
#   - pivot, modelin alt ortasına alınır (dosyalarda model orijinden metrelerce uzakta duruyor)
#   - dosya adı Unreal'a uygun hale getirilir (Türkçe harf yok)
#   - kapı kanadı ile kasası, masanın açık çekmecesi ile gövdesi ayrı dosyaya çıkar (zaten ayrı parçalar; kapı açılsın diye)
#   - dokular: eşya 1024, büyük yüzey 2048; pürüz + metal tek ORM dokusunda birleşir
# Çalıştırma: blender.exe -b --factory-startup --python Scripts/blender_mainlevel_models.py -- <zip'lerin açıldığı klasör> <çıktı klasörü>
# (Dokular için Blender'ın Python'unda Pillow gerekir; yoksa: <blender python> -m pip install pillow)
import glob
import json
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector
from PIL import Image

SRC, OUT = sys.argv[sys.argv.index("--") + 1:][:2]
os.makedirs(os.path.join(OUT, "FBX"), exist_ok=True)
os.makedirs(os.path.join(OUT, "Tex"), exist_ok=True)
ASCII = str.maketrans("ıİşŞğĞüÜöÖçÇ", "iIsSgGuUoOcC")
BIG = {"duvar1", "duvar2", "Zemin", "Tavan", "cati", "kapi", "Jenerator", "tezgah2"}      # 2048 kalan büyük yüzeyler
RENAME = {"isik": "TavanIsigi", "Wounded_Innocence": "Ayicik"}
INFO = {}


def bounds(ob):
    P = [ob.matrix_world @ v.co for v in ob.data.vertices]
    return Vector([min(p[i] for p in P) for i in range(3)]), Vector([max(p[i] for p in P) for i in range(3)])


def export(ob, name, pivot, turn=0.0):
    """Pivotu taşıyıp dışa aktarır; ölçü değişirse durur."""
    lo, hi = bounds(ob)
    ob.data.transform(Matrix.Rotation(math.radians(turn), 4, "Z") @ Matrix.Translation(-pivot) @ ob.matrix_world)
    ob.matrix_world = Matrix.Identity(4)
    a, b = bounds(ob)
    d0, d1 = sorted(hi - lo), sorted(b - a)
    assert max(abs(x - y) for x, y in zip(d0, d1)) < 1e-4, name
    ob.name = ob.data.name = "SM_" + name
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, "FBX", "SM_%s.fbx" % name), use_selection=True, object_types={"MESH"},
                             apply_scale_options="FBX_SCALE_UNITS", mesh_smooth_type="FACE", add_leaf_bones=False, bake_anim=False)
    INFO[name] = {"pivot": [round(q, 5) for q in pivot], "lo": [round(q, 4) for q in a], "hi": [round(q, 4) for q in b],
                  "faces": len(ob.data.polygons)}


def glass(ob, test):
    """Cam yüzleri ayrı malzeme yuvasına alır (M_ML_Glass); geometri aynı kalır."""
    ob.data.materials.append(bpy.data.materials.new("M_ML_Glass"))
    hit = [f for f in ob.data.polygons if test(f)]
    assert hit, ob.name
    for f in hit:
        f.material_index = len(ob.data.materials) - 1


def inner_handle(leaf, lo, hi):
    """Dış yüzdeki kapı kolunu aynalayıp iç yüze de koyar (dosyada iç tarafta kol yok)."""
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(leaf.data)
    mw, inv = leaf.matrix_world.copy(), leaf.matrix_world.inverted()
    mid = 0.247 / 2                                            # kanat kalınlığının ortası (menteşe yüzünden)
    part = [f for f in bm.faces if all(0.20 < hi.x - (mw @ v.co).x and 1.05 < (mw @ v.co).z - lo.z < 1.20
                                       and 0.90 < (mw @ v.co).y - lo.y < 1.35 for v in f.verts)]
    assert part, "kapı kolu bulunamadı"
    dup = [g for g in bmesh.ops.duplicate(bm, geom=part)["geom"]]
    for v in (g for g in dup if isinstance(g, bmesh.types.BMVert)):
        w = mw @ v.co
        w.x = 2 * (hi.x - mid) - w.x
        v.co = inv @ w
    bmesh.ops.reverse_faces(bm, faces=[g for g in dup if isinstance(g, bmesh.types.BMFace)])
    bm.to_mesh(leaf.data)
    bm.free()


def split(ob, test):
    """Birbirine değmeyen parçalardan test(lo, hi) sağlayanları ayrı nesneye alır (köşeler olduğu gibi)."""
    before = len(ob.data.polygons)
    me = ob.data
    key = [tuple(round(c, 4) for c in ob.matrix_world @ v.co) for v in me.vertices]
    par = {k: k for k in key}

    def find(a):
        while par[a] != a:
            par[a] = par[par[a]]
            a = par[a]
        return a

    for f in me.polygons:
        r = find(key[f.vertices[0]])
        for v in f.vertices[1:]:
            par[find(key[v])] = r
    groups = {}
    for k in par:
        groups.setdefault(find(k), []).append(k)
    pick = {g for g, P in groups.items() if test([min(p[i] for p in P) for i in range(3)], [max(p[i] for p in P) for i in range(3)])}
    dup = ob.copy()
    dup.data = me.copy()
    bpy.context.scene.collection.objects.link(dup)
    import bmesh
    for o, keep in ((ob, False), (dup, True)):
        bm = bmesh.new()
        bm.from_mesh(o.data)
        bm.verts.ensure_lookup_table()
        kill = [f for f in bm.faces if (find(key[f.verts[0].index]) in pick) != keep]
        bmesh.ops.delete(bm, geom=kill, context="FACES")
        bm.to_mesh(o.data)
        bm.free()
    assert len(ob.data.polygons) + len(dup.data.polygons) == before
    return dup


def textures(folder, name):
    base = [p for p in glob.glob(os.path.join(glob.escape(folder), "*.png")) if p.endswith("_texture.png")][0]
    size = 2048 if name in BIG else 1024
    get = lambda suffix: Image.open(base[:-4] + suffix + ".png")
    fit = lambda im: im if im.width <= size else im.resize((size, size), Image.LANCZOS)
    fit(Image.open(base).convert("RGB")).save(os.path.join(OUT, "Tex", "T_%s_C.png" % name))
    fit(get("_normal").convert("RGB")).save(os.path.join(OUT, "Tex", "T_%s_N.png" % name))
    r, m = fit(get("_roughness").convert("L")), fit(get("_metallic").convert("L"))
    Image.merge("RGB", (Image.new("L", r.size, 255), r, m)).save(os.path.join(OUT, "Tex", "T_%s_ORM.png" % name))


done = set()
for fbx in sorted(glob.glob(os.path.join(SRC, "*", "*.fbx"))):
    name = os.path.basename(fbx)[len("Meshy_AI_"):].split("_2026")[0].translate(ASCII).replace("\u0307", "")
    name = RENAME.get(name, name)
    if name in done:      # aynı model iki zip'te de varsa bir kez
        continue
    done.add(name)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=fbx)
    obs = [o for o in bpy.data.objects if o.type == "MESH"]
    assert len(obs) == 1, name
    ob = obs[0]
    ob.parent = None
    textures(os.path.dirname(fbx), name)
    if name == "tezgah2":
        ob.data.flip_normals()                     # dosyada yüzler içe bakıyor: tek yüzlü malzemede dışı görünmez, içi görünürdü
    elif name == "pencere2_2":
        glass(ob, lambda f: f.area > 0.3)          # iki kanadın cam yüzleri
    if name == "kapi":
        leaf = split(ob, lambda lo, hi: lo[1] > -4.5 and hi[1] < -2.9 and hi[2] < 2.0 and lo[0] > 11.9)
        lo, hi = bounds(leaf)
        glass(leaf, lambda f: all(0.115 < hi.x - v.x < 0.14 and 1.74 < v.z - lo.z < 2.09                  # kapıdaki küçük cam
                                  for v in (leaf.matrix_world @ leaf.data.vertices[i].co for i in f.vertices)))
        inner_handle(leaf, lo, hi)
        # Kanat: menteşe orijinde, +X'e uzanır, iç yüz y = 0 (ANLSwingDoor düzeni)
        export(leaf, "kapi_Kanat", Vector((max(v.co.x for v in leaf.data.vertices) if leaf.matrix_world.is_identity else hi.x, lo.y, lo.z)), -90.0)
        ob_name = "kapi_Kasa"
    elif name == "Masa":
        drawer = split(ob, lambda lo, hi: hi[1] < 1.6)
        lo, hi = bounds(drawer)
        export(drawer, "Masa_Cekmece", Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, lo.z)))
        ob_name = "Masa"
    else:
        ob_name = name
    lo, hi = bounds(ob)
    export(ob, ob_name, Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, lo.z)))
    if ob_name in ("Dolap1Kapak", "Dolap2Kapak"):
        # Aynı kapak, orijini menteşede (kolun karşı kenarı, gövdeye değen yüz): ANLSwingDoor bunun etrafında döner
        lo, hi = bounds(ob)
        export(ob, ob_name + "_Mentese", Vector((lo.x if ob_name == "Dolap1Kapak" else hi.x, hi.y, lo.z)))
    print("MODEL", ob_name, INFO[ob_name]["faces"], [round(q, 3) for q in hi - lo])
with open(os.path.join(OUT, "models.json"), "w") as f:
    json.dump(INFO, f, indent=1)
print("MODEL toplam", len(INFO))
