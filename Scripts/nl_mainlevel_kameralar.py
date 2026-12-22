# No Light After Midnight - MainLevel kameraları: elle koyduğun kameraları çalışan güvenlik kamerasına çevirir
#
# Kullanım: MainLevel'a SM_Kamera (ya da SM_NL_SecurityCam) modelini istediğin yere, istediğin yöne koy, level'ı kaydet, editörü kapat ve çalıştır:
#   UnrealEditor-Cmd.exe NoLightAfterMidnight.uproject -ExecutePythonScript="<tam yol>\Scripts\nl_mainlevel_kameralar.py" -unattended -nullrhi
# Her kamera aynı yerde, aynı yönde kalır; masadaki monitöre (en çok 5 kamera) ve Boğulmuş'a bağlanır.
# Yeni kamera ekleyip yeniden çalıştırabilirsin; eskiler korunur. Elle konmuş NLSecurityCamera aktörleri de bağlanır.
# Monitördeki ad: aktörün etiketi "KAM_ISKELE" gibi başlıyorsa "ISKELE", yoksa "CAMERA 1".
import math
import os
import sys
import traceback

import unreal

PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
sys.path.insert(0, os.path.join(PROJ, "Scripts"))
import nl_mainlevel_ortak as K  # noqa: E402

# Model: (merceğin baktığı eksen, merceğin modeldeki yeri). SM_Kamera +Y'ye bakar, SM_NL_SecurityCam +X'e
MODELS = {"SM_Kamera": ("Y", (0.0, 22.0, 26.0)), "SM_NL_SecurityCam": ("X", (0.0, 0.0, 0.0))}
FRONT = 650.0                   # Boğulmuş'un kameranın önünde belirdiği uzaklık (cm)
MAX = 5


def ground(x, y, z, ignore):
    """Noktanın altındaki zemin: arazi ışınla, iskele / sahanlık / ev döşemesi sınır kutusuyla (görüntüsüz editör model çarpışmasını yüklemez)."""
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    hit = unreal.SystemLibrary.line_trace_single(world, K.V(x, y, z + 50.0), K.V(x, y, z - 4000.0), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                 False, ignore, unreal.DrawDebugTrace.NONE, True)
    tops = [hit.to_tuple()[4].z] if hit else []
    for prefix in ("SM_ML_DockDeck", "SM_ML_Landing", "SM_Zemin"):
        for a, _ in K.with_mesh(prefix):
            o, e = a.get_actor_bounds(False)
            if abs(x - o.x) <= e.x and abs(y - o.y) <= e.y and o.z + e.z < z:
                tops.append(o.z + e.z)
    return max(tops) if tops else None


def convert(a, name):
    """Duran model -> NLSecurityCamera; modelin dünyadaki duruşu değişmez."""
    axis, lens = MODELS[name]
    t, mesh = a.get_actor_transform(), a.static_mesh_component.static_mesh
    f = a.get_actor_right_vector() if axis == "Y" else a.get_actor_forward_vector()
    pitch, yaw = math.degrees(math.asin(max(-1.0, min(1.0, f.z)))), math.degrees(math.atan2(f.y, f.x))
    c = K.spawn(unreal.NLSecurityCamera, a.get_actor_label(), "Mekanik/Kameralar", t.transform_location(K.V(*lens)).to_tuple(), K.rot(pitch, yaw, 0.0))
    m = K.comp(c, "CameraMesh")
    m.set_static_mesh(mesh)
    m.set_world_transform(t, False, False)
    K.eas.destroy_actor(a)
    return c


def link(quiet=False):
    acts = K.eas.get_all_level_actors()
    new = [(a, n) for n in MODELS for a, m in K.with_mesh(n) if m == n]
    cams = [a for a in acts if isinstance(a, unreal.NLSecurityCamera)]
    if not new and not cams:
        K.log("Level'da kamera yok: SM_Kamera koyup nl_mainlevel_kameralar.py'yi calistir")
        return 0
    cams.sort(key=lambda c: str(c.get_editor_property("camera_name")))
    cams += [convert(a, n) for a, n in sorted(new, key=lambda t: t[0].get_actor_label())]
    for i, c in enumerate(cams):
        c.set_editor_property("camera_name", "Cam%02d" % (i + 1))
        lb = c.get_actor_label()
        c.set_editor_property("location_label", lb[4:].replace("_", " ").upper() if lb.upper().startswith("KAM_") else "CAMERA %d" % (i + 1))
        p, f = c.get_actor_location(), c.get_actor_forward_vector()
        h = math.hypot(f.x, f.y) or 1.0
        for dist in (FRONT, 500.0, 350.0, 800.0):               # önü boşluğa / denize bakıyorsa daha yakın bir yer
            x, y = p.x + f.x / h * dist, p.y + f.y / h * dist
            z = ground(x, y, p.z, [c])
            if z is not None and z > 120.0:
                break
        else:
            K.log("UYARI: %s onunde zemin yok, Bogulmus bu kamerada belirmeyebilir" % lb)
            z = p.z - 250.0
        K.comp(c, "DrownedSpawnPoint").set_world_location_and_rotation(K.V(x, y, z + 90.0), K.rot(yaw=math.degrees(math.atan2(-f.y, -f.x))), False, False)
        K.log("%s -> Cam%02d (%s)" % (lb, i + 1, c.get_editor_property("location_label")))
    desk = next((a for a in acts if isinstance(a, unreal.NLSecurityDesk)), None)
    if not desk:
        raise RuntimeError("NLSecurityDesk yok: once nl_upgrade_mainlevel.py")
    desk.set_editor_property("cameras", cams[:MAX])
    if len(cams) > MAX:
        K.log("UYARI: masaya ilk %d kamera baglandi, %d kamera fazla" % (MAX, len(cams) - MAX))
    d = next((a for a in acts if isinstance(a, unreal.NLDrownedDirector)), None)
    if d:
        d.set_editor_property("desk", desk)                      # yönetici kameraları masadan okur
    return len(cams)


if __name__ == "__main__":
    try:
        if unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages():
            raise RuntimeError("acik level'da kaydedilmemis degisiklik var: once kaydet")
        if not K.les.load_level(K.MAP):
            raise RuntimeError("MainLevel acilamadi")
        if link():
            K.backup_level()
            link()
            K.log("Kaydedildi: %s" % K.les.save_current_level())
    except Exception:
        K.log("HATA:\n" + traceback.format_exc())
        unreal.log_error("[NLUP] kameralar baglanamadi, level kaydedilmedi")
    if "-unattended" in unreal.SystemLibrary.get_command_line().lower():
        unreal.SystemLibrary.quit_editor()
