# No Light After Midnight - MainLevel evi, ikinci düzenleme (yerinde; level yeniden KURULMAZ)
#   - kapılarda iç kol, tavan 50 cm yukarıda, mutfak duvarındaki penceresiz boşluk kapalı
#   - büyük soba ve tezgah boyu gerçek mutfak (SourceArt/MainLevel/Mutfak, blender_mainlevel_mutfak.py)
#   - çekmeceler ANLDrawer, dolap kapakları ANLSwingDoor (E ile açılır), masanın altına dört çekmece
#   - ayıcık çekmecelerin ve dolapların içine saklanır (NLMotherHouse > Teddy Containers)
# Aktörlerin yeri level'dan okunur: elle taşınanlar olduğu yerden devam eder.
#
# Çalıştırma (editör KAPALIYKEN):
#   UnrealEditor-Cmd.exe NoLightAfterMidnight.uproject -ExecutePythonScript="<tam yol>/Scripts/nl_mainlevel_ev2.py" -unattended -nullrhi
# Önce MainLevel_Yedek_<tarih> alır. İşi bitmiş level'da hiçbir şey yapmadan durur. Kayıt: Saved/NLMainLevelEv2.log
import os
import sys
import traceback

import unreal

PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
sys.path.insert(0, os.path.join(PROJ, "Scripts"))
import nl_mainlevel_ortak as K  # noqa: E402
from nl_mainlevel_ortak import V, comp, log, put, rot, spawn  # noqa: E402
from nl_mainlevel_ev import fbx_options  # noqa: E402

DONE = "NL_MainLevel_Ev2"
ART = os.path.join(K.SRC_DIR, "Mutfak")
MESH, KIT = K.DATA + "/Mesh/", K.DATA + "/Kit/"
MAT, TEX, MUT = K.DATA + "/Materials", K.DATA + "/Textures", K.DATA + "/Mutfak"
FLOOR = 1422.0
BASE, S = 1417.96, 1.18                       # duvarların altı ve yeni boy oranı (280 -> 330 cm)
DZ = 280.0 * (S - 1)                          # çatı ve tavan bu kadar yükselir
CAB_W, CAB_D, CAB_H = 86.5, 75.0, 105.0       # alt dolap (blender_mainlevel_mutfak.py CAB)
F = "Ev/Esya"


def need(label):
    a = K.by_label(label)
    if not a:
        raise RuntimeError("beklenen aktor yok: " + label)
    return a


# ------------------------------------------------------------------ modeller

def import_mesh(folder, name, dest, mats):
    """mats: yuva adı -> malzeme; None anahtarı kalan yuvalar için."""
    m = K.run_import(os.path.join(folder, name + ".fbx"), dest, name, fbx_options())
    slots, see = [], False
    for s in m.get_editor_property("static_materials"):
        mi = mats.get(str(s.get_editor_property("material_slot_name")), mats.get(None))
        if not mi:
            raise RuntimeError("%s: bilinmeyen yuva %s" % (name, s.get_editor_property("material_slot_name")))
        see = see or mi.get_name() == "M_ML_Glass"
        s.set_editor_property("material_interface", mi)
        slots.append(s)
    m.set_editor_property("static_materials", slots)
    ns = K.sms.get_nanite_settings(m)
    ns.set_editor_property("enabled", not see)
    K.soft("Nanite yedek mesh", lambda: ns.set_editor_property("fallback_target", unreal.NaniteFallbackTarget.PERCENT_TRIANGLES))
    K.soft("Nanite yedek mesh", lambda: ns.set_editor_property("fallback_percent_triangles", 1.0))
    K.sms.set_nanite_settings(m, ns, True)
    K.sms.remove_collisions(m)
    m.get_editor_property("body_setup").set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    K.eal.save_loaded_asset(m)
    b = m.get_bounding_box()
    log("Model %s: %d ucgen, %s .. %s" % (name, m.get_num_triangles(0), [round(q, 1) for q in (b.min.x, b.min.y, b.min.z)], [round(q, 1) for q in (b.max.x, b.max.y, b.max.z)]))
    return m


def models():
    pbr, glass = K.load(MAT + "/M_ML_PBR"), K.load(MAT + "/M_ML_Glass")
    mi = {}
    for n in ("scandinavian_masonry_heater", "electric_stove", "painted_wooden_cabinet", "pot_enamel_01", "vintage_electric_kettle", "wooden_cutting_board", "brass_pan_01"):
        t = {}
        for kind, par in (("C", "BaseColor"), ("N", "Normal"), ("ORM", "ORM")):
            nm = "T_MLK_%s_%s" % (n, kind)
            x = K.run_import(os.path.join(ART, nm + ".jpg"), TEX, nm)
            if kind == "N":
                x.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
                x.set_editor_property("srgb", False)
                x.set_editor_property("flip_green_channel", True)        # Poly Haven glTF normali OpenGL (Y+)
            elif kind == "ORM":
                x.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
                x.set_editor_property("srgb", False)
            K.eal.save_loaded_asset(x)
            t[par] = x
        mi[n] = K.instance("MI_MLK_" + n, pbr, t, {"Tint": (1.0, 1.0, 1.0)})
    dark = K.instance("MI_MLK_FirinCami", pbr, {p: K.load(TEX + "/T_MLK_electric_stove_" + k) for p, k in (("BaseColor", "C"), ("Normal", "N"), ("ORM", "ORM"))}, {"Tint": (0.03, 0.03, 0.03)})
    steel = K.new_material("M_MLK_Celik")                                  # evye ve musluk: mat paslanmaz çelik
    K.link_out(K.vector(steel, "Renk", (0.52, 0.53, 0.54), -400, -100), "", K.MP.MP_BASE_COLOR)
    K.link_out(K.scalar(steel, "Metal", 1.0, -400, 0), "", K.MP.MP_METALLIC)
    K.link_out(K.scalar(steel, "Puruz", 0.34, -400, 100), "", K.MP.MP_ROUGHNESS)
    K.finish(steel, instanced=False)
    for nm, key in (("AltDolap", "painted_wooden_cabinet"), ("Evye", "painted_wooden_cabinet"), ("Firin", "electric_stove"), ("Soba", "scandinavian_masonry_heater"),
                    ("Tencere", "pot_enamel_01"), ("Caydanlik", "vintage_electric_kettle"), ("KesmeTahtasi", "wooden_cutting_board"), ("Tava", "brass_pan_01")):
        import_mesh(ART, "SM_MLK_" + nm, MUT, {None: mi[key], "Celik": steel, "electric_stove_glass": dark, "vintage_electric_kettle_glass": mi[key]})
    wall = K.load(MAT + "/MI_duvar2")
    import_mesh(ART, "SM_ML_duvar2_Dolu", K.DATA + "/Mesh", {None: wall})
    import_mesh(ART, "SM_ML_KapiUstu", K.DATA + "/Kit", {None: wall})
    fbx = os.path.join(K.ART_DIR, "FBX")
    import_mesh(fbx, "SM_kapi_Kanat", K.DATA + "/Mesh", {None: K.load(MAT + "/MI_kapi"), "M_ML_Glass": glass})
    for i in (1, 2):
        import_mesh(fbx, "SM_Dolap%dKapak_Mentese" % i, K.DATA + "/Mesh", {None: K.load(MAT + "/MI_Dolap%dKapak" % i)})


# ------------------------------------------------------------------ yapı

def stretch(a):
    """Duvarla birlikte uzayan parça: tabana göre yeri ve boyu aynı oranda."""
    p, s = a.get_actor_location(), a.get_actor_scale3d()
    a.set_actor_location(V(p.x, p.y, BASE + (p.z - BASE) * S), False, False)
    a.set_actor_scale3d(V(s.x, s.y, s.z * S))


def lift(a, dz):
    p = a.get_actor_location()
    a.set_actor_location(V(p.x, p.y, p.z + dz), False, False)


def shell():
    # Mutfak duvarı: kullanıcı penceresini kaldırdı. Dolu duvar, komşu duvarla aynı yönde ve hizada.
    a, left = need("ML_duvar2_003"), need("ML_duvar2_001")
    a.static_mesh_component.set_static_mesh(K.load(MESH + "SM_ML_duvar2_Dolu"))
    a.set_actor_location_and_rotation(V(1200.95, left.get_actor_location().y, BASE), left.get_actor_rotation(), False, False)
    n = 0
    for pre in ("SM_duvar1", "SM_duvar2", "SM_ML_duvar2_Dolu", "SM_pencere1_2", "SM_pencere2_2", "SM_ML_WindowPane", "SM_Perde"):
        for x, _ in K.with_mesh(pre):
            stretch(x)
            n += 1
    for lb in ("ML_Tavan_001", "ML_cati_001", "ML_Chimney_001", "ML_TavanIsigi_001", "ML_TavanIsigi_002", "ML_TavanIsigi_Isik_1", "ML_TavanIsigi_Isik_2"):
        lift(need(lb), DZ)
    for i in (1, 2):                                                      # tavan yükseldi: zemindeki aydınlık aynı kalsın
        c = need("ML_TavanIsigi_Isik_%d" % i).get_component_by_class(unreal.RectLightComponent)
        c.set_editor_property("intensity", c.get_editor_property("intensity") * 1.4)
    lamp = need("NLRepelLamp_Pencere")
    lift(lamp, (lamp.get_actor_location().z - BASE) * (S - 1))
    for lb, wall in (("On", "ML_duvar2_001"), ("Arka", "ML_duvar2_002")):   # kapı kasası aynı boyda, üstü duvarla dolar
        k, w = need("ML_kapi_Kasa_" + lb), need(wall)
        put(KIT + "SM_ML_KapiUstu", "ML_KapiUstu_" + lb, "Ev", (k.get_actor_location().x, w.get_actor_location().y, BASE + 280.0), w.get_actor_rotation())
    ceil = need("ML_Tavan_001").get_actor_location().z
    t = need("ML_tezgah2_001")                                            # üst dolap yine tavana dayanır
    p = t.get_actor_location()
    t.set_actor_location(V(p.x, p.y, ceil + 1.0 - 113.22), False, False)
    m = need("NLMotherHouse").get_component_by_class(unreal.BoxComponent)
    e, r = m.get_editor_property("box_extent"), m.get_editor_property("relative_location")
    m.set_box_extent(V(e.x, e.y, e.z + DZ / 2), False)
    m.set_relative_location(V(r.x, r.y, r.z + DZ / 2), False, False)
    log("Duvar, pencere, cam, perde: %d parca uzadi; tavan alti %.1f (zeminden %.0f cm)" % (n, ceil, ceil - FLOOR))


# ------------------------------------------------------------------ mutfak ve soba

def kitchen():
    old = [a.get_actor_label() for a in K.actors() if a.get_actor_label().startswith("ML_Mutfak_") or a.get_actor_label() in ("ML_Soba", "ML_Soba_Borusu", "ML_Tencereler")]
    K.destroy(old)
    log("Kaldirilan eski mutfak: " + ", ".join(old))
    M = MUT + "/SM_MLK_"
    wall, x0 = -51.0, 960.0                                               # ön duvarın iç yüzü; adanın salona bakan arkası (üst dolabın ucu)
    for i in range(3):                                                    # salonla mutfağı ayıran kol, önü mutfağa bakar
        put(M + "AltDolap", "ML_Mutfak_Ada_%d" % (i + 1), F, (x0, wall - CAB_W * (i + 0.5), FLOOR), rot(yaw=-90.0))
    x = x0 + CAB_D + 1.0
    for nm, w in (("AltDolap", CAB_W), ("Evye", CAB_W), ("Firin", 62.0), ("AltDolap", CAB_W)):
        put(M + nm, "ML_Mutfak_%s_%d" % (nm, x), F, (x + w / 2, wall, FLOOR), rot(yaw=180.0))
        x += w
    put("/Game/IslandBlockout/V4/Modeller/EvIci/Mutfak_Buzdolabi/SM_Mutfak_Buzdolabi", "ML_Mutfak_Buzdolabi", F, (x + 40.5, wall - 39.5, FLOOR + 47.6 * 2.1), rot(yaw=180.0), (1.8, 1.6, 2.1))
    top = FLOOR + CAB_H
    stove = x0 + CAB_D + 1.0 + 2 * CAB_W + 31.0
    for nm, px, py, yaw in (("Tencere", stove - 14.0, wall - 50.0, 200.0), ("Caydanlik", stove + 14.0, wall - 22.0, 35.0), ("KesmeTahtasi", stove + 76.0, wall - 40.0, 6.0),
                            ("Tava", x0 + 118.0, wall - 38.0, 150.0)):
        put(M + nm, "ML_Mutfak_" + nm, F, (px, py, top), rot(yaw=yaw))
    # Soba mutfak kolunun ucunda: eski yerinde büyük bir soba küçük pencereyi kapatırdı. Kapağı salona bakar.
    put(M + "Soba", "ML_Soba", F, (992.0, wall - 3 * CAB_W - 47.0, FLOOR), rot(yaw=90.0))
    log("Yeni mutfak ve soba yerlesti")


# ------------------------------------------------------------------ çekmeceler, dolaplar, ayıcık

def drawer(label, mesh, loc, yaw, slide):
    d = spawn(unreal.NLDrawer, label, "Mekanik/Dolap", (loc.x, loc.y, loc.z), rot(yaw=yaw))
    d.set_actor_location_and_rotation(loc, rot(yaw=yaw), False, False)
    comp(d, "Body").set_static_mesh(mesh)
    d.set_editor_property("slide_offset", V(*slide))
    return d


def furniture():
    spots = []

    def hide(actor, off, yaw, pitch=0.0):
        c = unreal.NLTeddyContainer()
        for k, v in (("container", actor), ("offset", V(*off)), ("yaw", yaw), ("pitch", pitch)):
            c.set_editor_property(k, v)
        spots.append(c)

    # Çekmeceli dolap: duran çekmeceler aynı yerde ANLDrawer olur (kulp +X'te). Çekmecenin içi 15 cm: ayıcık sırtüstü yatar (ön yüzün arkasında kalmasın diye ortada)
    for i, (a, _) in enumerate(sorted(K.with_mesh("SM_cekmecelirafcekmece"), key=lambda q: -q[0].get_actor_location().z)):
        p, yaw, m = a.get_actor_location(), a.get_actor_rotation().yaw, a.static_mesh_component.static_mesh
        K.eas.destroy_actor(a)
        d = drawer("NLDrawer_Cekmece_%d" % (i + 1), m, p, yaw, (38.0, 0.0, 0.0))
        hide(d, (5.0, (-24.0, 20.0, -4.0)[i % 3], 23.4), (12.0, -10.0, 5.0)[i % 3], 90.0)
    # Gardıroplar: kapak menteşesi duvardan uzak tarafta (açılınca duvardaki şarj aletine ve anahtara çarpmasın)
    leaves = [a for a, _ in K.with_mesh("SM_Dolap1Kapak") + K.with_mesh("SM_Dolap2Kapak")]
    bodies = [a for a, n in K.with_mesh("SM_Dolap1") if n == "SM_Dolap1"]
    for i, b in enumerate(sorted(bodies, key=lambda q: -q.get_actor_location().y)):
        p, t = b.get_actor_location(), b.get_actor_transform()
        old = min(leaves, key=lambda q: (q.get_actor_location() - p).length())
        leaves.remove(old)
        lp, yaw = old.get_actor_location(), old.get_actor_rotation().yaw
        K.eas.destroy_actor(old)
        k, side = (2, 43.0) if p.y > -400.0 else (1, -43.0)
        dx, dy = K.turn(side, -6.458, yaw)
        d = spawn(unreal.NLSwingDoor, "NLSwingDoor_Dolap_%d" % (i + 1), "Mekanik/Dolap", (lp.x + dx, lp.y + dy, lp.z), rot(yaw=yaw))
        d.set_actor_location_and_rotation(V(lp.x + dx, lp.y + dy, lp.z), rot(yaw=yaw), False, False)
        comp(d, "Leaf").set_static_mesh(K.load(MESH + "SM_Dolap%dKapak_Mentese" % k))
        for n, v in (("open_angle", -95.0 if k == 2 else 95.0), ("auto_open_radius", 0.0), ("cabinet_door", True), ("swing_time", 0.6)):
            d.set_editor_property(n, v)
        shelf = t.transform_location(V(0.0, 23.0, (123.2, 163.2)[i % 2]))        # göz hizasına yakın raf, öne yakın
        o = d.get_actor_transform().inverse_transform_location(shelf)
        hide(d, (o.x, o.y, o.z), 90.0)                                            # yüzü odaya
    if leaves:
        log("UYARI: dolabi bulunamayan kapak: " + ", ".join(a.get_actor_label() for a in leaves))
    m = need("NLMotherHouse")
    m.set_editor_property("teddy_containers", spots)
    log("Ayicik yeri: %d (cekmece ve gardirop)" % len(spots))


def desk():
    d = need("NLSecurityDesk")
    c, chair, seat = comp(d, "DeskMesh"), comp(d, "ChairSeat"), comp(d, "SeatPoint")
    K.destroy(["ML_Masa_Cekmece_001"])
    for x in (chair, seat):                                               # açılan çekmece sandalyeye değmesin: 12 cm geri
        r = x.get_editor_property("relative_location")
        x.set_relative_location(V(r.x - 12.0, r.y, r.z), False, False)
    t, m, cy = c.get_world_transform(), K.load(MESH + "SM_Masa_Cekmece"), chair.get_world_location().y
    yaw = t.rotation.rotator().yaw
    for i, (x, z) in enumerate(((-60.7, 59.9), (60.7, 59.9), (-60.7, 42.6), (60.7, 42.6))):
        p = t.transform_location(V(x, 9.7, z))
        near = abs(p.y - cy) < 34.0 + 36.0 - 6.0                          # sandalyenin hizasındaki göz daha az açılır
        drawer("NLDrawer_Masa_%d" % (i + 1), m, p, yaw, (0.0, 29.0 if near else 42.0, 0.0))
        log("Masa cekmecesi %d: %s, %s" % (i + 1, [round(q, 1) for q in (p.x, p.y, p.z)], "29 cm (sandalye)" if near else "42 cm"))


def main():
    if unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages():
        raise RuntimeError("acik level'da kaydedilmemis degisiklik var: once kaydet")
    if not K.les.load_level(K.MAP):
        raise RuntimeError("MainLevel acilamadi")
    if K.has_tag(DONE):
        log("Ev duzenlemesi zaten yapilmis, dokunulmadi")
        return
    K.backup_level()
    models()
    shell()
    kitchen()
    furniture()
    desk()
    K.tag_start(DONE)
    if not K.les.save_current_level():
        raise RuntimeError("level kaydedilemedi")
    log("TAMAM")


if __name__ == "__main__":
    try:
        main()
    except Exception:
        log("HATA:\n" + traceback.format_exc())
        unreal.log_error("[NLUP] basarisiz, level kaydedilmedi")
    with open(os.path.join(PROJ, "Saved", "NLMainLevelEv2.log"), "w", encoding="utf-8") as f:
        f.write("\n".join(K.LOG))
    if "-unattended" in unreal.SystemLibrary.get_command_line().lower():
        unreal.SystemLibrary.quit_editor()
