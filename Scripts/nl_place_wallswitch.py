# No Light After Midnight - Duvar lamba anahtarı + duvarın dışındaki kovucu lamba
# Masanın yakınındaki duvarı bulur: anahtar iç yüzeye (odaya bakar, 115 cm yükseklik), lamba aynı duvarın dış yüzüne
# (dışarı bakar, 240 cm). Duvar yoksa (açık alan, ör. Showcase) masanın yanına küçük bir duvar parçası koyar.
# Tekrar çalıştırılırsa öncekileri (NLWallSwitch, NLRepelLamp, NL_WallSwitch_Wall) silip yeniden yerleştirir.
# Çalıştırma (editör kapalıyken): UnrealEditor-Cmd.exe <uproject> -ExecutePythonScript="<tam yol>\Scripts\nl_place_wallswitch.py" -unattended -nullrhi
import math
import os

import unreal

LEVELS = ["/Game/Levels/Lvl_Ada_Art", "/Game/Levels/MechanicsShowcase"]
SWITCH_Z = 115.0
LAMP_Z = 240.0

les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
sw_cls = unreal.load_class(None, "/Script/NoLightAfterMidnight.NLWallSwitch")
lamp_cls = unreal.load_class(None, "/Script/NoLightAfterMidnight.NLRepelLamp")
out = []


def V(x, y, z):
    return unreal.Vector(x, y, z)


def trace(world_actor, a, b, ignore):
    hit = unreal.SystemLibrary.line_trace_single(world_actor, a, b, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, ignore,
                                                 unreal.DrawDebugTrace.NONE, True)
    return hit


def hit_info(hit):
    if not hit:
        return None
    t = hit.to_tuple()
    # (blocking, initial_overlap, time, distance, location, impact_point, normal, impact_normal, phys_mat, hit_actor, hit_component, ...)
    if not t[0] or t[1]:
        return None
    return t[5], t[7], t[9], t[3]


def yaw_of(v):
    return math.degrees(math.atan2(v.y, v.x))


for level in LEVELS:
    if not unreal.EditorAssetLibrary.does_asset_exist(level):
        continue
    les.load_level(level)
    actors = eas.get_all_level_actors()
    for a in actors:
        if a.get_class().get_name() in ("NLWallSwitch", "NLRepelLamp") or a.get_actor_label() == "NL_WallSwitch_Wall":
            eas.destroy_actor(a)
    actors = eas.get_all_level_actors()
    desk = next((a for a in actors if a.get_class().get_name() == "NLSecurityDesk"), None)
    if not desk:
        out.append("%s: masa yok" % level)
        continue
    d = desk.get_actor_location()
    fwd = desk.get_actor_forward_vector()
    origin = V(d.x, d.y, d.z + 120.0)

    # Masanın çevresinde (sağ/sol/arka/ön) en yakın düz duvar
    best = None
    for ang in range(0, 360, 15):
        r = math.radians(ang)
        dirv = V(math.cos(r), math.sin(r), 0.0)
        h = hit_info(trace(desk, origin, origin + dirv * 450.0, [desk]))
        if not h:
            continue
        p, n, act, dist = h
        if abs(n.z) > 0.2 or dist < 60.0:
            continue
        # Önünde oyuncunun durabileceği boşluk olmalı (masa/monitör arkası değil): 90 cm boyunca engel yok
        blocked = False
        for hz in (60.0, 115.0, 165.0):
            a = V(p.x, p.y, d.z + hz) + n * 4.0
            if hit_info(trace(desk, a, a + V(n.x, n.y, 0.0) * 90.0, [])):
                blocked = True
        # Masanın kendisi (çarpışması görünürlük kanalında olmayabilir): kutusuna girmemeli
        # (aktör sınırı editördeki görünmez kamera çerçevesi yüzünden çok büyük: sadece masa/monitör/sandalye mesh'leri)
        for c in desk.get_components_by_class(unreal.StaticMeshComponent):
            if c.get_collision_enabled() == unreal.CollisionEnabled.NO_COLLISION:
                continue
            bo, be, _r = unreal.SystemLibrary.get_component_bounds(c)
            for k in range(0, 10):
                q = p + n * (5.0 + k * 10.0)
                if abs(q.x - bo.x) < be.x + 15.0 and abs(q.y - bo.y) < be.y + 15.0:
                    blocked = True
        if blocked:
            continue
        # Kalınlık: dışarıdan geri içeri doğru
        outer = None
        for depth in (40.0, 80.0, 140.0):
            o = hit_info(trace(desk, p - n * depth, p - n * 0.5, [desk]))
            if o and o[1].x * n.x + o[1].y * n.y < -0.8:
                outer = o
                break
        if not outer:
            continue
        if best is None or dist < best[3]:
            best = (p, n, outer, dist, act, dirv)

    ground_z = d.z

    def surface(z, start, dirv, ignore, back, span=7):
        # Yuvarlak kütük gibi dalgalı duvarlar: z±7 cm içinde en çok çıkıntı yapan nokta (plaka ona dayanır)
        bestd = None
        for dz in range(-span, span + 1, 1):
            a = V(start.x, start.y, z + dz)
            h = hit_info(trace(desk, a, a + dirv * 600.0, ignore))
            if h and (bestd is None or h[3] < bestd):
                bestd = h[3]
        return bestd

    if best:
        p, n, outer, dist, act, dirv = best
        nn = V(n.x, n.y, 0.0)
        nn = nn * (1.0 / max(nn.length(), 1e-3))
        # İç yüz: masadan duvara, anahtar yüksekliğinde
        # Anahtarın tam arkasındaki yüzey ve çevresindeki (±16 cm) en çıkıntılı nokta: fark varsa (kütük duvar)
        # anahtar çıkıntının önüne alınır, arkasına o kalınlıkta ahşap montaj tahtası konur
        # Yükseklik: SWITCH_Z ±15 cm içinde duvarın en çok çıktığı yer (kütüğün tepesi; iki kütüğün arasındaki oluk değil)
        sw_z = ground_z + SWITCH_Z
        best_d = None
        for dz in sorted(range(-15, 16), key=abs):   # eşitse hedef yüksekliğe en yakın
            h = surface(ground_z + SWITCH_Z + dz, origin, dirv, [desk], False, 0)
            if h is not None and (best_d is None or h < best_d - 0.05):
                best_d = h
                sw_z = ground_z + SWITCH_Z + dz
        di_center = surface(sw_z, origin, dirv, [desk], False, 0) or dist
        di_min = surface(sw_z, origin, dirv, [desk], False, 8) or di_center
        mount = 0.0
        di = di_center
        if di_center - di_min > 0.8:
            di = di_min - 0.8
            mount = di_center - di + 1.0
        sw_loc = V(origin.x, origin.y, sw_z) + dirv * di + nn * 0.05
        # Dış yüz: duvarın dışından içeri doğru, lamba yüksekliğinde
        out_start = V(sw_loc.x, sw_loc.y, 0.0) - nn * 160.0
        do = surface(ground_z + LAMP_Z, out_start, nn, [desk], True)
        lamp_xy = out_start + nn * do if do else V(outer[0].x, outer[0].y, 0.0)
        lamp_loc = V(lamp_xy.x, lamp_xy.y, ground_z + LAMP_Z) - nn * 0.05
        where = "duvar %s (uzaklik %.0f, kalinlik %.0f, montaj %.1f)" % (act.get_actor_label() if act else "?", dist, (p - outer[0]).length(), mount)
    else:
        # Açık alan: masanın sağ yanına 3 m x 2.8 m duvar parçası
        right = desk.get_actor_right_vector()
        wall_c = d + right * 260.0 + V(0, 0, 140.0)
        wall = eas.spawn_actor_from_class(unreal.StaticMeshActor, wall_c, unreal.Rotator(0, 0, yaw_of(right)))
        wall.set_actor_label("NL_WallSwitch_Wall")
        smc = wall.static_mesh_component
        smc.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"))
        smc.set_world_scale3d(V(0.2, 3.0, 2.8))
        mi = unreal.load_asset("/Game/Environment/Materials/MI_NL_World_Plaster")
        if mi:
            smc.set_material(0, mi)
        nn = V(-right.x, -right.y, 0.0)
        sw_loc = wall_c + nn * 10.05 + V(0, 0, SWITCH_Z - 140.0)
        lamp_loc = wall_c - nn * 10.05 + V(0, 0, LAMP_Z - 140.0)
        where = "yeni duvar parcasi"
        mount = 0.0

    lamp = eas.spawn_actor_from_class(lamp_cls, lamp_loc, unreal.Rotator(0, -12.0, yaw_of(V(-nn.x, -nn.y, 0))))
    lamp.set_actor_label("NLRepelLamp")
    sw = eas.spawn_actor_from_class(sw_cls, sw_loc, unreal.Rotator(0, 0, yaw_of(nn)))
    sw.set_actor_label("NLWallSwitch")
    sw.set_editor_property("lamps", [lamp])
    sw.set_editor_property("mount_depth", mount)
    out.append("%s: %s; anahtar %s, lamba %s, kaydedildi=%s" % (level, where, sw_loc, lamp_loc, les.save_current_level()))

open(os.path.join(unreal.Paths.project_saved_dir(), "NLPlaceWallSwitch.log"), "w", encoding="utf-8").write("\n".join(out))
unreal.SystemLibrary.quit_editor()
