# No Light After Midnight - MainLevel evi: düzeltilmiş modeller, cam, perdeler, mutfak (nl_upgrade_mainlevel.py çağırır)
import os

import unreal

import nl_mainlevel_ortak as K
from nl_mainlevel_ortak import V, log, put, rot

EVICI = "/Game/IslandBlockout/V4/Modeller/EvIci/"
F = "Ev/Esya"


def make_glass():
    """Pencere camı: karşıdan bakınca saydam, yandan bakınca gökyüzünü yansıtır; dışarıdan evin içi görünür."""
    m = K.new_material("M_ML_Glass")
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("two_sided", True)
    K.soft("cam aydinlatmasi", lambda: m.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING))
    fr = K.expr(m, unreal.MaterialExpressionFresnel, -700, 200, exponent=4.0, base_reflect_fraction=0.04)
    op = K.expr(m, unreal.MaterialExpressionLinearInterpolate, -400, 200)
    K.link(K.scalar(m, "Opaklik", 0.05, -700, 330), "", op, "A")
    K.link(K.scalar(m, "KenarOpaklik", 0.45, -700, 430), "", op, "B")
    K.link(fr, "", op, "Alpha")
    K.link_out(K.vector(m, "Renk", (0.020, 0.028, 0.028), -400, -100), "", K.MP.MP_BASE_COLOR)
    K.link_out(K.scalar(m, "Puruz", 0.04, -400, 0), "", K.MP.MP_ROUGHNESS)
    K.link_out(K.expr(m, unreal.MaterialExpressionConstant, -400, 80, r=0.5), "", K.MP.MP_SPECULAR)
    K.link_out(op, "", K.MP.MP_OPACITY)
    return K.finish(m)


def fbx_options():
    ui = unreal.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("import_materials", False), ("import_textures", False),
                 ("import_animations", False), ("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)):
        ui.set_editor_property(k, v)
    sm = ui.get_editor_property("static_mesh_import_data")
    for k, v in (("combine_meshes", True), ("auto_generate_collision", False), ("generate_lightmap_u_vs", False),
                 ("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)):
        sm.set_editor_property(k, v)
    return ui


def reimport(L, glass):
    """Yüzeyleri ters olan tezgah ve camı ayrılan pencere / kapı: aynı asset'in üstüne gelir, ölçüsü değişmez."""
    for name, mi in (("SM_tezgah2", "MI_tezgah2"), ("SM_pencere2_2", "MI_pencere2_2"), ("SM_kapi_Kanat", "MI_kapi"), ("SM_ML_WindowPane", None)):
        dest = K.DATA + ("/Kit" if name.startswith("SM_ML_") else "/Mesh")
        own = K.load(K.DATA + "/Materials/" + mi) if mi else None
        mesh = K.run_import(os.path.join(K.ART_DIR, "FBX", name + ".fbx"), dest, name, fbx_options())
        slots, has_glass = [], False
        for s in mesh.get_editor_property("static_materials"):
            g = str(s.get_editor_property("material_slot_name")) == "M_ML_Glass"
            has_glass = has_glass or g
            s.set_editor_property("material_interface", glass if g else own)
            slots.append(s)
        mesh.set_editor_property("static_materials", slots)
        ns = K.sms.get_nanite_settings(mesh)
        ns.set_editor_property("enabled", not has_glass)
        K.soft("Nanite yedek mesh", lambda: ns.set_editor_property("fallback_target", unreal.NaniteFallbackTarget.PERCENT_TRIANGLES))
        K.soft("Nanite yedek mesh", lambda: ns.set_editor_property("fallback_percent_triangles", 1.0))
        K.sms.set_nanite_settings(mesh, ns, True)
        K.sms.remove_collisions(mesh)
        mesh.get_editor_property("body_setup").set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        K.eal.save_loaded_asset(mesh)
        b, want = mesh.get_bounding_box(), L["bounds"].get(name)
        have = (b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z)
        if want and max(abs(p - q) for p, q in zip(have, want)) > 1.5:
            raise RuntimeError("%s olcusu tutmuyor: beklenen %s, gelen %s" % (name, want, [round(q, 1) for q in have]))
        log("Yeniden alindi: %s, %d ucgen, cam: %s" % (name, mesh.get_num_triangles(0), has_glass))


def windows():
    pane = K.load(K.DATA + "/Kit/SM_ML_WindowPane")
    for i, (x, y, yaw) in enumerate(((145.1, -400.5, 270.0), (1454.9, -399.5, 90.0))):
        a = put(pane, "ML_Cam_Buyuk_%d" % (i + 1), "Ev", (x, y, 1525.6), rot(yaw=yaw), shadow=False)
        K.add_tag(a, "NLWindowGlass")
    # Perdeler V4 evindeki gibi: pencerenin iki yanında, açık. Ev ortası V4'te (0, 0), burada (800, -400)
    P, n = "/Game/IslandBlockout/V4/Modeller/Ada/Perde/SM_Perde", 0
    spots = [(x, -400.0 + s * 162.0, 1580.0, yaw, 1.7332) for x, yaw in ((159.0, -90.0), (1441.0, 90.0)) for s in (-1, 1)]
    spots += [(x + s * 80.0, y, 1597.0, yaw, 1.5756) for x, y, yaw in ((563.5, -54.0, 180.0), (1365.3, -49.0, 180.0), (1036.5, -746.0, 0.0), (234.7, -746.0, 0.0))
              for s in (-1, 1)]
    for x, y, z, yaw, s in spots:
        n += 1
        x = min(max(x, 159.0), 1441.0)
        put(P, "ML_Perde_%02d" % n, "Ev/Perde", (x, y, z), rot(yaw=yaw), s, collide=False)
    log("Pencere cami 2, perde %d" % n)


def kitchen():
    """Kullanıcının üst dolabının (tezgah2) altındaki boşluk: buzdolabı, tezgah, ocak, evye (V4 modelleri)."""
    y, Z = -78.0, 122.0
    for nm, x, z, s in (("Mutfak_Buzdolabi", 1008.0, 1385.2 - 9.0, (1.5, 1.35, 1.58)), ("Mutfak_AltDolap", 1079.0, 1344.93, (1.0, 0.65, 1.075)),
                        ("Mutfak_Ocak", 1147.0, 1345.22, (1.07, 0.85, 0.95)), ("Mutfak_EvyeDolap", 1219.0, 1345.22, (1.0, 1.05, 0.95)),
                        ("Mutfak_AltDolap", 1297.0, 1344.93, (1.0, 0.65, 1.075)), ("Mutfak_AltDolap", 1370.0, 1344.93, (1.0, 0.65, 1.075))):
        put(EVICI + nm + "/SM_" + nm, "ML_%s_%d" % (nm, x), F, (x, y - (4.0 if nm == "Mutfak_Buzdolabi" else 0), z + Z), rot(yaw=180.0), s)
    # Üst dolabın odaya uzanan kolunun altı: aynı hizada alt dolaplar (mutfağı ayıran ada)
    for i, yy in enumerate((-155.0, -227.0, -299.0)):
        put(EVICI + "Mutfak_AltDolap/SM_Mutfak_AltDolap", "ML_Mutfak_AltDolap_Ada%d" % i, F, (992.0, yy, 1344.93 + Z), rot(yaw=-90.0), (1.0, 0.65, 1.075))
    put(EVICI + "Tencereler/SM_Tencereler", "ML_Tencereler", F, (1300.0, -80.0, 1401.18 + Z), rot(yaw=180.0), 0.52)
    # Soba, borusu ve odun sepeti: arka duvarda, küçük pencere ile yatak arasında
    put(EVICI + "Soba/SM_Soba", "ML_Soba", F, (936.0, -712.0, 1339.98 + Z), rot(), 0.84)
    a = put("/Engine/BasicShapes/Cylinder", "ML_Soba_Borusu", F, (936.0, -720.0, 1472.0 + Z), rot(), (0.13, 0.13, 1.86))
    a.static_mesh_component.set_material(0, K.load(K.DATA + "/Materials/MI_ML_Metal"))
    # Halılar
    for lb, mat, x, yy, sx, sy in (("Salon", "M_V4_Hali_Salon", 700.0, -400.0, 2.8, 2.0), ("Yatak", "M_V4_Hali_Yatak", 1255.0, -545.0, 1.8, 0.6)):
        a = put("/Engine/BasicShapes/Cube", "ML_Hali_" + lb, F, (x, yy, 1422.6), rot(), (sx, sy, 0.01), collide=False, shadow=False)
        a.static_mesh_component.set_material(0, K.load("/Game/IslandBlockout/V4/Materials/EvIci/" + mat))
    log("Mutfak, soba ve halilar yerlesti")


def run(L):
    glass = make_glass()
    reimport(L, glass)
    bed = K.by_label("ML_yatak_001")
    bed.set_actor_location(V(1300.57, -666.7, 1421.13), False, False)
    windows()
    kitchen()
    for mi, rgb in (("MI_Tavan", (0.42, 0.50, 0.66)), ("MI_kapi", (0.62, 0.62, 0.66)), ("MI_pencere1_2", (0.62, 0.62, 0.66)), ("MI_pencere2_2", (0.62, 0.62, 0.66)),
                    ("MI_duvar1", (0.82, 0.83, 0.86)), ("MI_duvar2", (0.82, 0.83, 0.86))):
        K.tint_instance(mi, rgb)
