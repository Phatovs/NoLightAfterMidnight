# MainLevel mekanikleri: var olan C++ sınıfları kullanıcının modelleriyle, kendi ölçülerinde yerleşir. Kod değişmez.
# nl_upgrade_mainlevel.py çağırır. Yer desenleri: nl_setup_ada.py, nl_build_showcase.py
import math
import os

import unreal

import nl_mainlevel_ortak as K
from nl_mainlevel_ortak import V, log, put, rot, spawn

MESH = K.DATA + "/Mesh/"
FLOOR = 1422.0                  # ev zemini
DECK = 188.0                    # iskele ve depo zemini
F = "Mekanik"


def set_mesh(c, mesh, loc=(0, 0, 0), r=None, scale=(1, 1, 1)):
    c.set_static_mesh(K.load(mesh) if isinstance(mesh, str) else mesh)
    c.set_editor_property("override_materials", [])
    c.set_relative_location_and_rotation(V(*loc), r or rot(), False, False)
    c.set_relative_scale3d(V(*scale))


def swap(label):
    """Yerine mekanik gelen duran kopya: yeri okunur, kaldırılır."""
    a = K.by_label(label)
    if not a:
        raise RuntimeError("beklenen aktor yok: " + label)
    p, yaw, mesh = a.get_actor_location(), a.get_actor_rotation().yaw, a.static_mesh_component.static_mesh if hasattr(a, "static_mesh_component") else None
    K.eas.destroy_actor(a)
    return p, yaw, mesh


def desk():
    """Masa batıdaki büyük pencerenin önünde. Oturan kişi batıya (pencereye) bakar: aktörün +X'i batı."""
    dp, dyaw, dm = swap("ML_Masa_001")
    cp, cyaw, cm = swap("ML_Sandalye_001")
    mon = K.by_label("ML_CamMonitor_001").get_actor_location()
    o = V(dp.x, mon.y, FLOOR)                                    # oturma ekseni monitörün ortası
    d = spawn(unreal.NLSecurityDesk, "NLSecurityDesk", F, (o.x, o.y, o.z), rot(yaw=180.0))
    loc = lambda p: (o.x - p.x, o.y - p.y, p.z - FLOOR)          # dünya -> aktör (180 derece dönük)
    set_mesh(K.comp(d, "DeskMesh"), dm, loc(dp), rot(yaw=dyaw - 180.0))
    # Monitör kasasının ekran yeri boş (modelde yüz yok): görüntü oraya oturan ince levhada
    screen = (mon.x + 23.4, mon.y, mon.z + 43.4)
    m = K.comp(d, "MonitorMesh")
    set_mesh(m, "/Engine/BasicShapes/Cube", loc(V(*screen)), None, (0.006, 0.475, 0.355))
    m.set_material(0, K.load("/Game/Mechanics/M_NLCameraMonitor"))
    m.set_editor_property("cast_shadow", False)
    set_mesh(K.comp(d, "ChairSeat"), cm, (o.x - cp.x, 0.0, 0.0), rot(yaw=cyaw - 180.0))
    K.comp(d, "ChairBack").set_editor_property("visible", False)
    K.comp(d, "SeatPoint").set_relative_location(V(o.x - cp.x + 8.0, 0.0, 90.0), False, False)
    K.comp(d, "ViewCamera").set_relative_location(V(o.x - screen[0] - 62.0, 0.0, screen[2] - FLOOR), False, False)
    d.set_editor_property("feed_render_target", K.load("/Game/Mechanics/RT_CameraFeed"))
    d.set_editor_property("desk_surface_height", 86.0)
    log("Guvenlik masasi: senin masan, sandalyen ve monitorun")
    return d


def charger():
    dst = K.DATA + "/Kit/SM_MLR_SarjAleti"
    from nl_mainlevel_ev import fbx_options
    m = K.run_import(os.path.join(K.SRC_DIR, "SM_MLR_SarjAleti.fbx"), K.DATA + "/Kit", "SM_MLR_SarjAleti", fbx_options())
    metal = K.load(K.DATA + "/Materials/MI_ML_Metal")
    for i in range(len(m.get_editor_property("static_materials"))):
        m.set_material(i, metal)
    K.eal.save_loaded_asset(m)
    # Kuzey duvarı, dolap ile kitap rafı arası; ön yüz (+Y) odaya, yani -Y'ye bakar
    c = spawn(unreal.NLFlashlightCharger, "NLFlashlightCharger", F, (281.0, -51.0, FLOOR + 118.0), rot(yaw=180.0))
    set_mesh(K.comp(c, "Mesh"), dst)
    c.set_actor_location_and_rotation(V(281.0, -51.0, FLOOR + 118.0), rot(yaw=180.0), False, False)
    K.comp(c, "IndicatorLight").set_relative_location(V(6.0, 17.0, -2.0), False, False)


def generator():
    p, yaw, mesh = swap("ML_Jenerator_001")
    g = spawn(unreal.NLGenerator, "NLGenerator", F, (p.x, p.y, p.z), rot(yaw=yaw))
    c = K.comp(g, "Mesh")
    c.set_static_mesh(mesh)
    c.set_editor_property("override_materials", [])
    g.set_actor_location_and_rotation(V(p.x, p.y, p.z), rot(yaw=yaw), False, False)
    g.set_actor_scale3d(V(1, 1, 1))
    g.set_editor_property("fuel_inlet_offset", V(80.0, 100.0, 98.0))        # öndeki açık kapağın üstü, el hizası
    lamp = K.comp(g, "LampLight")
    if lamp:
        lamp.set_relative_location(V(45.0, 92.0, 150.0), False, False)       # kumanda panelinin önü
    return g


def shed():
    K.destroy(["ML_Depo_Kapi"])
    d = spawn(unreal.NLHideDoor, "NLHideDoor_Depo", F, (721.5, 3485.0, DECK), rot(yaw=0.0))
    for k, v in (("opening_width", 99.0), ("opening_height", 210.0), ("wall_thickness", 13.0), ("door_width", 93.0), ("door_height", 206.0), ("door_thickness", 5.0), ("handle_height", 95.0)):
        d.set_editor_property(k, v)
    # Sigorta kutusu arka duvarda, önü (+Y) kapıya bakar. Senin pano modelin evin arka duvarına taşınır (mekaniğin kolu, sigortası kendi dolabında)
    spawn(unreal.NLFuseBox, "NLFuseBox", F, (1013.0, 3485.0, DECK + 100.0), rot(yaw=90.0))
    p = K.by_label("ML_Panel_Sigorta")
    p.set_actor_location_and_rotation(V(480.0, -828.5, FLOOR + 62.0), rot(yaw=180.0), False, False)
    p.set_folder_path("Ev")
    tp, tyaw, tm = swap("ML_FuelTank_001")
    can = spawn(unreal.NLFuelCan, "NLFuelCan", F, (tp.x, tp.y, tp.z), rot(yaw=tyaw))
    K.comp(can, "Mesh").set_static_mesh(tm)
    can.set_actor_location_and_rotation(V(tp.x, tp.y, tp.z), rot(yaw=tyaw), False, False)
    z = spawn(unreal.NLRunnerAmbushZone, "NLRunnerAmbush_Depo", F, (872.0, 3485.0, DECK))
    z.set_editor_property("radius", 600.0)      # oyuncu iskelede doğuyor (806 cm): pusu doğar doğmaz değil, depoya yaklaşınca


def creatures(LD, the_desk):
    C = "/Game/Characters/Mannequins/"
    out = []
    for cls, label, mesh, (x, y) in ((unreal.NLDrowned, "NLDrowned", "SKM_Manny_Simple", (-2100.0, -1300.0)), (unreal.NLRunner, "NLRunner", "SKM_Quinn_Simple", (2300.0, -900.0))):
        a = spawn(cls, label, F, (x, y, LD.z(x, y) + 92.0))
        sk = a.get_components_by_class(unreal.SkeletalMeshComponent)[0]
        if not sk.get_editor_property("skeletal_mesh_asset"):
            sk.set_editor_property("skeletal_mesh_asset", K.load(C + "Meshes/" + mesh))
        sk.set_editor_property("anim_class", K.eal.load_blueprint_class(C + "Anims/Unarmed/ABP_Unarmed"))
        out.append(a)
    d = spawn(unreal.NLDrownedDirector, "NLDrownedDirector", F, (0.0, 0.0, 1700.0))
    d.set_editor_property("placed_drowned", out[0])
    d.set_editor_property("desk", the_desk)


def mother():
    c = V(800.0, -400.0, FLOOR + 2.0)
    m = spawn(unreal.NLMotherHouse, "NLMotherHouse", F, (c.x, c.y, c.z), rot(yaw=90.0))      # +X ön kapıya bakar
    m.get_component_by_class(unreal.BoxComponent).set_box_extent(V(335.0, 625.0, 140.0), False)
    spots = [(425.0, -672.0), (225.0, -455.0), (870.0, -722.0), (1140.0, -700.0), (1075.0, -270.0), (505.0, -150.0), (1395.0, -180.0), (270.0, -205.0)]
    t = m.get_actor_transform()
    m.set_editor_property("hide_spots", [t.inverse_transform_location(V(x, y, c.z)) for x, y in spots])


def window_lamp():
    """Büyük pencerenin dışına kovucu ışık, içeride perdeyle dolap arasına anahtarı."""
    lamp = spawn(unreal.NLRepelLamp, "NLRepelLamp_Pencere", F, (112.0, -400.0, 1676.0), rot(pitch=-14.0, yaw=180.0))
    s = spawn(unreal.NLWallSwitch, "NLWallSwitch_Pencere", F, (160.0, -171.0, FLOOR + 122.0), rot(yaw=0.0))
    s.set_editor_property("lamps", [lamp])
    s.set_editor_property("mount_depth", 0.0)


def lights():
    """Evin kendi tavan ışıkları ve masa lambası loş yanar: ev dışarıdan pencereden görünür."""
    for i, x in enumerate((655.0, 1175.0)):
        a = spawn(unreal.RectLight, "ML_TavanIsigi_Isik_%d" % (i + 1), "Ev/Isik", (x, -353.0, 1662.0), rot(pitch=-90.0))
        c = a.get_component_by_class(unreal.RectLightComponent)
        for k, v in (("intensity_units", unreal.LightUnits.LUMENS), ("intensity", 270.0), ("source_width", 22.0), ("source_height", 190.0), ("attenuation_radius", 900.0),
                     ("cast_shadows", True), ("use_temperature", True), ("temperature", 4600.0)):
            c.set_editor_property(k, v)
        c.set_mobility(unreal.ComponentMobility.STATIONARY)
    a = spawn(unreal.PointLight, "ML_MasaLambasi_Isik", "Ev/Isik", (203.0, -474.0, 1552.0))
    c = a.get_component_by_class(unreal.PointLightComponent)
    for k, v in (("intensity_units", unreal.LightUnits.LUMENS), ("intensity", 60.0), ("attenuation_radius", 320.0), ("cast_shadows", False), ("use_temperature", True), ("temperature", 2900.0)):
        c.set_editor_property(k, v)
    c.set_mobility(unreal.ComponentMobility.STATIONARY)


def navmesh():
    """Ada, iskele ve merdivenler. Alt sınır iskelenin hemen altında: deniz tabanı dışarıda kalır."""
    n = K.by_label("ML_NavMesh")
    n.set_actor_location(V(0.0, 0.0, 1770.0), False, False)
    n.set_actor_scale3d(V(55.0, 55.0, 16.3))                  # z 140..3400
    for a, _ in K.with_mesh("SM_MLR_Ucurum"):                 # uçurum çıkıntılarında kopuk yürüme adacığı olmasın (Anne ve Koşucu oraya doğmasın)
        a.static_mesh_component.set_editor_property("can_ever_affect_navigation", False)


def run(L):
    from nl_mainlevel_doga import Land
    d = desk()
    charger()
    generator()
    shed()
    creatures(Land(L), d)
    mother()
    window_lamp()
    lights()
    navmesh()
    import nl_mainlevel_kameralar as KAM
    KAM.link(quiet=True)
    log("Mekanikler yerlesti")
