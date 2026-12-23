# No Light After Midnight - Meshy modellerini oyundaki modellerin ölçü/yön/pivot düzenine oturtur ve FBX olarak dışa aktarır.
# Kaynak: C:\Users\<kullanıcı>\OneDrive\Desktop\Modeller\Meshy_AI_*_fbx (FBX + 4 doku)
# Çalıştırma: blender.exe -b --factory-startup --python Scripts/blender_meshy_models.py -- <kaynak klasör> <çıktı klasörü>
# Çıktı: <çıktı>/<SM adı>.fbx, dokular (<SM adı>_C/_N/_R/_M.png), kontrol görüntüleri (<SM adı>_view*.png), meshy_models.txt
# Sonra Unreal'da: Scripts/nl_import_meshy.py
#
# Hepsi Unreal yerel koordinatında (cm) düşünülür; Blender'da -Y önde (FBX içe aktarma Y'yi çevirir): U(x, y, z) = B(x, -y, z).
# Meshy modellerinin önü Blender'da -Y'ye, yani Unreal'da +Y'ye bakar.
import glob
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector

args = sys.argv[sys.argv.index("--") + 1:]
SRC, OUT = args[0], args[1]
os.makedirs(OUT, exist_ok=True)
C = 0.01  # cm -> m
F = Matrix.Diagonal((1.0, -1.0, 1.0, 1.0))
LOG = []

# (Meshy adı, SM adı, Unreal'da Z çevresinde dönüş (derece, +X'ten +Y'ye), ölçek kuralı, yerleşim kuralı)
#   ölçek: ("h", cm) yükseklik, ("x", cm) X boyu, ("k", çarpan) m -> cm çarpanı
#   yerleşim: sözlük; x/y/z: "min:<cm>", "max:<cm>", "mid:<cm>"
MODELS = [
    # Tüplü monitör: ekran -X'e bakar, orijin ekran yüzünün ortası, yuva 1 = ekran (kamera görüntüsü)
    ("CamMonitor", "SM_NL_CRT", 90.0, ("h", 62.0), "crt"),
    # 20 L bidon: taban z=0, ince eksen X, ağız -Y
    ("FuelTank", "SM_NL_JerryCan", 0.0, ("h", 52.5), {"x": "mid:0", "y": "mid:0", "z": "min:0"}),
    # Masa: orijin ortada, uzun eksen Y, oturan -X'te
    ("Masa", "SM_NL_Desk", 90.0, ("h", 76.0), {"x": "mid:0", "y": "mid:0", "z": "min:-38.5"}),
    # Sandalye: önü +X (sırt -X), ayaklar z -44
    ("Sandalye", "SM_NL_Chair", 90.0, ("h", 94.0), {"x": "mid:0", "y": "mid:0", "z": "min:-44"}),
    # Jeneratör: taban ortası, uzun eksen X, kontrol tarafı -Y (oyuncu)
    ("Jenerator", "SM_NL_OldGenerator", 180.0, ("x", 295.0), {"x": "mid:2.75", "y": "mid:0", "z": "min:0"}),
    # Sigorta kutusu: arka yüz duvarda (y=0), ön +Y, kutu x -33..33, z -12..80
    # Ara çıktı: Scripts/blender_meshy_fusebox.py bunu kapaksız sigorta kutusuna (SM_NL_FuseCabinet) çevirir
    ("Panel", "SM_NL_ElectricPanel", 0.0, ("h", 92.0), {"x": "max:33", "y": "min:0", "z": "min:-12"}),
    # Balıkçı teknesi: +X pruva, orijin su çizgisinde
    ("Gemi", "SM_NL_Trawler", 0.0, ("x", 920.0), {"x": "min:-470", "y": "mid:0", "z": "min:-122.5"}),
    # Güvenlik kamerası (yeni): mercek +X, orijin merceğin önü
    ("Kamera", "SM_NL_SecurityCam", -90.0, ("k", 100.0), "lens"),
    # Fener direği (yeni): direğin dibi orijinde, kol +X
    ("Lightpole", "SM_NL_LightPole", 0.0, ("k", 100.0), "base"),
    # Asılı lamba (yeni): orijin üst orta, aşağı sarkar
    ("Light", "SM_NL_HangingLamp", 0.0, ("k", 100.0), {"x": "mid:0", "y": "mid:0", "z": "max:0"}),
]
only = [s for s in os.environ.get("NL_MESHY", "").split(",") if s]


def log(m):
    LOG.append(m)
    print("NLMeshy: " + m)


def u_verts(ob):
    """Nesnenin köşeleri Unreal koordinatında (cm)."""
    mw = ob.matrix_world
    return [Vector(((mw @ v.co).x / C, -(mw @ v.co).y / C, (mw @ v.co).z / C)) for v in ob.data.vertices]


def bounds(vs):
    return (Vector((min(v.x for v in vs), min(v.y for v in vs), min(v.z for v in vs))),
            Vector((max(v.x for v in vs), max(v.y for v in vs), max(v.z for v in vs))))


def apply_u(ob, m_u):
    """Unreal uzayında verilen dönüşümü Blender nesnesine uygular (cm ölçeğine dikkat: m_u cm cinsinden)."""
    to_cm = Matrix.Scale(1.0 / C, 4)
    to_m = Matrix.Scale(C, 4)
    bpy.ops.object.select_all(action="DESELECT")
    ob.matrix_world = F @ to_m @ m_u @ to_cm @ F @ ob.matrix_world
    bpy.context.view_layer.objects.active = ob
    ob.select_set(True)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)


def keep_main_parts(ob):
    """Ana gövdeden kopuk uzak parçaları (ör. masanın yanında yüzen çekmece) atar."""
    bpy.context.view_layer.objects.active = ob
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.separate(type="LOOSE")
    bpy.ops.object.mode_set(mode="OBJECT")
    parts = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    info = []
    for p in parts:
        lo, hi = bounds(u_verts(p))
        info.append((p, lo, hi, (hi - lo).x * (hi - lo).y * (hi - lo).z))
    # Kutuları birbirine değen (2 cm pay) parçalar aynı öbek; en büyük öbek kalır
    n = len(info)
    group = list(range(n))

    def find(i):
        while group[i] != i:
            group[i] = group[group[i]]
            i = group[i]
        return i

    for i in range(n):
        for j in range(i + 1, n):
            a, b = info[i], info[j]
            if all(a[1][k] - 2 <= b[2][k] and b[1][k] - 2 <= a[2][k] for k in range(3)):
                group[find(i)] = find(j)
    sizes = {}
    for i in range(n):
        sizes[find(i)] = sizes.get(find(i), 0.0) + info[i][3]
    best = max(sizes, key=sizes.get)
    keep, drop = [], []
    for i in range(n):
        (keep if find(i) == best else drop).append(info[i][0])
    for p in drop:
        lo, hi = bounds(u_verts(p))
        log("  atilan parca: %s..%s" % (tuple(round(v) for v in lo), tuple(round(v) for v in hi)))
        bpy.data.objects.remove(p)
    for o in bpy.context.scene.objects:
        o.select_set(o in keep)
    bpy.context.view_layer.objects.active = keep[0]
    if len(keep) > 1:
        bpy.ops.object.join()
    return bpy.context.view_layer.objects.active


def ray_depth(ob, y, z, x0):
    """Unreal (y, z) noktasından +X yönünde ışın; ilk yüzeyin x'i (cm)."""
    inv = ob.matrix_world.inverted()
    o = inv @ Vector((x0 * C, -y * C, z * C))
    d = (inv.to_3x3() @ Vector((1, 0, 0))).normalized()
    ok, loc, _, _ = ob.ray_cast(o, d)
    if not ok:
        return None
    w = ob.matrix_world @ loc
    return w.x / C


def crt_screen(ob):
    """Ekran camının dikdörtgeni: çerçeveden geride kalan, ortaya bağlı bölge."""
    lo, hi = bounds(u_verts(ob))
    x0 = lo.x - 50.0
    cy, cz = (lo.y + hi.y) / 2, lo.z + (hi.z - lo.z) * 0.58
    bezel = min(d for d in (ray_depth(ob, lo.y + (hi.y - lo.y) * t, lo.z + (hi.z - lo.z) * 0.95, x0) for t in (0.3, 0.5, 0.7)) if d is not None)

    def recessed(y, z):
        d = ray_depth(ob, y, z, x0)
        return d is not None and d > bezel + 0.4

    def walk(dy, dz):
        y, z = cy, cz
        while lo.y < y < hi.y and lo.z < z < hi.z and recessed(y + dy, z + dz):
            y, z = y + dy, z + dz
        return y, z

    step = 0.25
    ymin = walk(-step, 0)[0]
    ymax = walk(step, 0)[0]
    zmin = walk(0, -step)[1]
    zmax = walk(0, step)[1]
    # Camın en önü (kavisli cam): ekran düzlemi onun biraz önünde
    front = min(d for d in (ray_depth(ob, ymin + (ymax - ymin) * a, zmin + (zmax - zmin) * b, x0)
                            for a in (0.1, 0.5, 0.9) for b in (0.1, 0.5, 0.9)) if d is not None)
    # Cam yok (ekran yeri delik): ekran çerçevenin hemen arkasına, kenarları çerçevenin arkasında kalacak kadar geniş
    return ymin, ymax, zmin, zmax, bezel + 1.5, bezel


def add_screen(ob, rect):
    ymin, ymax, zmin, zmax, x, _ = rect
    sh = -0.025
    dy, dz = (ymax - ymin) * sh, (zmax - zmin) * sh
    ymin, ymax, zmin, zmax = ymin + dy, ymax - dy, zmin + dz, zmax - dz
    # Unreal'da -X'e bakan dörtgen; Unreal UV: sol üst (0,0)
    pts = [(x, ymin, zmax), (x, ymax, zmax), (x, ymax, zmin), (x, ymin, zmin)]
    me = bpy.data.meshes.new("screen")
    me.from_pydata([Vector((p[0] * C, -p[1] * C, p[2] * C)) for p in pts], [], [(0, 3, 2, 1)])
    me.update()
    uv = me.uv_layers.new(name="UVMap")
    # Blender V yukarı doğru artar, FBX -> Unreal V çevrilir: üst kenar V=1 olmalı (yoksa görüntü ters çıkar)
    loop_uv = {0: (0.0, 1.0), 3: (0.0, 0.0), 2: (1.0, 0.0), 1: (1.0, 1.0)}
    for loop in me.polygons[0].loop_indices:
        vi = me.loops[loop].vertex_index
        uv.data[loop].uv = loop_uv[vi]
    scr = bpy.data.objects.new("screen", me)
    bpy.context.scene.collection.objects.link(scr)
    # İlk UV kanalının adı ana mesh'le aynı olmalı
    if ob.data.uv_layers:
        uv.name = ob.data.uv_layers[0].name
    mat = bpy.data.materials.new("M_NLCameraMonitor")
    scr.data.materials.append(mat)
    return scr


def render_views(ob, name):
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_WORKBENCH"
    sc.display.shading.color_type = "TEXTURE"
    sc.display.shading.light = "STUDIO"
    sc.render.resolution_x, sc.render.resolution_y = 300, 300
    lo, hi = bounds(u_verts(ob))
    c = (lo + hi) / 2
    r = max(hi - lo) * 1.15 * C
    cd = bpy.data.cameras.new("cam")
    cd.type = "ORTHO"
    cd.ortho_scale = r
    cd.clip_end = 100.0
    cam = bpy.data.objects.new("cam", cd)
    sc.collection.objects.link(cam)
    sc.camera = cam
    cb = Vector((c.x * C, -c.y * C, c.z * C))
    # Unreal -X'ten (önden), Unreal +Y'den, üstten
    for tag, off, eul in (("fromNegX", Vector((-1, 0, 0)), (math.radians(90), 0, math.radians(-90))),
                          ("fromPosY", Vector((0, -1, 0)), (math.radians(90), 0, 0)),
                          ("top", Vector((0, 0, 1)), (0, 0, 0))):
        cam.location = cb + off * 10.0
        cam.rotation_euler = eul
        sc.render.filepath = os.path.join(OUT, "%s_view_%s.png" % (name, tag))
        bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(cam)


for meshy, name, yaw, scale_rule, place in MODELS:
    if only and meshy not in only and name not in only:
        continue
    d = glob.glob(os.path.join(SRC, "Meshy_AI_%s_*_fbx" % meshy))
    if not d:
        log("HATA: kaynak yok: " + meshy)
        continue
    d = d[0]
    fbx = glob.glob(os.path.join(d, "*.fbx"))[0]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=fbx)
    objs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    for o in bpy.context.scene.objects:
        o.select_set(o in objs)
    bpy.context.view_layer.objects.active = objs[0]
    if len(objs) > 1:
        bpy.ops.object.join()
    ob = bpy.context.view_layer.objects.active
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    if meshy == "Masa":
        ob = keep_main_parts(ob)

    # 1) dönüş (orijin etrafında) 2) ölçek
    apply_u(ob, Matrix.Rotation(math.radians(yaw), 4, "Z"))
    lo, hi = bounds(u_verts(ob))
    kind, val = scale_rule
    s = val / (hi.z - lo.z) if kind == "h" else val / (hi.x - lo.x) if kind == "x" else val
    if kind == "k":
        s = 1.0  # Meshy metre ölçüsü zaten doğru (u_verts cm verir)
    apply_u(ob, Matrix.Scale(s, 4))
    lo, hi = bounds(u_verts(ob))

    # 3) yerleşim
    t = Vector((0, 0, 0))
    screen = None
    if place == "crt":
        rect = crt_screen(ob)
        ymin, ymax, zmin, zmax, x, bez = rect
        log("  ekran: y %.1f..%.1f z %.1f..%.1f x %.1f (cerceve %.1f)" % (ymin, ymax, zmin, zmax, x, bez))
        screen = add_screen(ob, rect)
        t = Vector((-x, -(ymin + ymax) / 2, -(zmin + zmax) / 2))
    elif place == "lens":
        vs = u_verts(ob)
        front = [v for v in vs if v.x > hi.x - 3.0]
        flo, fhi = bounds(front)
        t = Vector((-hi.x, -(flo.y + fhi.y) / 2, -(flo.z + fhi.z) / 2))
    elif place == "base":
        vs = u_verts(ob)
        base = [v for v in vs if v.z < lo.z + (hi.z - lo.z) * 0.08]
        blo, bhi = bounds(base)
        t = Vector((-(blo.x + bhi.x) / 2, -(blo.y + bhi.y) / 2, -lo.z))
    else:
        for i, ax in enumerate("xyz"):
            mode, v = place[ax].split(":")
            v = float(v)
            cur = lo[i] if mode == "min" else hi[i] if mode == "max" else (lo[i] + hi[i]) / 2
            t[i] = v - cur
    m_t = Matrix.Translation(t)
    apply_u(ob, m_t)
    if screen:
        bpy.ops.object.select_all(action="DESELECT")
        apply_u(screen, m_t)

    # Malzeme yuvası adı: MI_NL_Meshy_<ad> (Unreal tarafı buna göre atar)
    mat = bpy.data.materials.new("MI_NL_Meshy_" + meshy)
    ob.data.materials.clear()
    ob.data.materials.append(mat)
    if screen:
        bpy.ops.object.select_all(action="DESELECT")
        ob.select_set(True)
        screen.select_set(True)
        bpy.context.view_layer.objects.active = ob
        bpy.ops.object.join()
        ob = bpy.context.view_layer.objects.active
    ob.name = name

    lo, hi = bounds(u_verts(ob))
    tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
    log("%s <- %s: %d tris  X %.1f..%.1f  Y %.1f..%.1f  Z %.1f..%.1f  olcek %.2f  yuvalar %s" % (
        name, meshy, tris, lo.x, hi.x, lo.y, hi.y, lo.z, hi.z, s, [m.name for m in ob.data.materials]))

    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, name + ".fbx"), use_selection=True, apply_unit_scale=True,
                             apply_scale_options="FBX_SCALE_UNITS", object_types={"MESH"}, use_mesh_modifiers=True,
                             mesh_smooth_type="FACE", add_leaf_bones=False, bake_anim=False, axis_forward="-Z", axis_up="Y")

    # Dokular: temel renk, normal, pürüzlülük, metalik
    import shutil
    base = os.path.splitext(fbx)[0]
    for suf, tag in (("", "C"), ("_normal", "N"), ("_roughness", "R"), ("_metallic", "M")):
        p = base + suf + ".png"
        if os.path.exists(p):
            shutil.copyfile(p, os.path.join(OUT, "T_NL_Meshy_%s_%s.png" % (meshy, tag)))

    # Kontrol görüntüleri (dokulu): kaynak dokuyu malzemeye bağla
    m = ob.data.materials[0]
    m.use_nodes = True
    img = bpy.data.images.load(base + ".png")
    tex = m.node_tree.nodes.new("ShaderNodeTexImage")
    tex.image = img
    m.node_tree.links.new(tex.outputs["Color"], m.node_tree.nodes["Principled BSDF"].inputs["Base Color"])
    render_views(ob, name)

with open(os.path.join(OUT, "meshy_models.txt"), "w", encoding="utf-8") as f:
    f.write("\n".join(LOG))
