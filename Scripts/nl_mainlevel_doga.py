# No Light After Midnight - MainLevel doğası: zemin, deniz, kaya, ağaç, çim, deniz feneri, iskele eşyaları
# (nl_upgrade_mainlevel.py çağırır). V4 ve PN_interactiveSpruceForest asset'lerine yalnız başvurulur.
import json
import math
import os
import random
import struct
import zlib

import unreal

import nl_mainlevel_ortak as K
from nl_mainlevel_ortak import MP, V, expr, link, link_out, log, put, rot, turn

ADA = "/Game/IslandBlockout/V4/Modeller/Ada/"
BITKI = "/Game/IslandBlockout/V4/Bitki/"
PN = "/Game/PN_interactiveSpruceForest/Meshes/"
HOUSE = (800.0, -400.0)
LH = (-1350.0, -850.0)
LH_FLOOR = 1424.0                      # fenerin giriş zemini


# ------------------------------------------------------------------ arazi yüksekliği ve patikalar

class Land:
    def __init__(self, L):
        S = L["landscape"]
        self.n, self.step, (self.x0, self.y0) = S["size"], S["step_cm"], S["origin"]
        raw = open(os.path.join(K.SRC_DIR, "ML_Height.r16"), "rb").read()
        self.h = [(v - 32768) / 128.0 * S["z_scale"] for v in struct.unpack("<%dH" % (self.n * self.n), raw)]
        self.paths = [(p[0], p[1]) for c in L["paths"].values() for p in c]
        fine = []
        for c in L["paths"].values():
            for a, b in zip(c, c[1:]):
                fine += [(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t) for t in (0, 0.5)]
        self.cells = {}
        for x, y in fine:
            self.cells.setdefault((int(x // 400), int(y // 400)), []).append((x, y))

    def z(self, x, y):
        u, v = (x - self.x0) / self.step, (y - self.y0) / self.step
        i, j = max(0, min(self.n - 2, int(u))), max(0, min(self.n - 2, int(v)))
        a, b, h, n = u - i, v - j, self.h, self.n
        return (h[j * n + i] * (1 - a) + h[j * n + i + 1] * a) * (1 - b) + (h[(j + 1) * n + i] * (1 - a) + h[(j + 1) * n + i + 1] * a) * b

    def slope(self, x, y, d=60.0):
        return max(abs(self.z(x + d, y) - self.z(x - d, y)), abs(self.z(x, y + d) - self.z(x, y - d))) / (2 * d)

    def path_dist(self, x, y):
        cx, cy, best = int(x // 400), int(y // 400), 1e9
        for i in (-1, 0, 1):
            for j in (-1, 0, 1):
                for px, py in self.cells.get((cx + i, cy + j), ()):
                    best = min(best, (px - x) ** 2 + (py - y) ** 2)
        return math.sqrt(best)

    def top(self, x, y, pad=0.0):
        """Plato üstü, ev / fener / jeneratör dışında."""
        if self.z(x, y) < 1080 or self.slope(x, y) > 0.55:
            return False
        if abs(x - HOUSE[0]) < 690 + pad and abs(y - HOUSE[1]) < 400 + pad:
            return False
        if abs(x - 800) < 150 and -1010 < y < 210:                 # kapı basamakları
            return False
        if math.hypot(x - LH[0], y - LH[1]) < 370 + pad:
            return False
        return not (abs(x - 950) < 330 + pad and abs(y + 2750) < 260 + pad)


# ------------------------------------------------------------------ malzemeler

LAND_W = """
N = normalize(cross(ddy(WP), ddx(WP))); N.z = abs(N.z);
float2 uvm = (WP.xy - Origin) / Size;
float n1 = Texture2DSample(Orman, OrmanSampler, WP.xy / 2300.0).g;
float n2 = Texture2DSample(Toprak, ToprakSampler, WP.xy / 900.0).r;
float path = Texture2DSample(Mask, MaskSampler, uvm).r;
path = smoothstep(0.30, 0.62, path + (n2 - 0.13) * 1.6);
float forest = saturate(Texture2DSample(Golge, GolgeSampler, uvm).r * 1.5 - 0.18 + (n1 - 0.05) * 5.0);
float rock = saturate(max((0.80 - N.z) / 0.12, (985.0 - WP.z) / 120.0) + (n2 - 0.13) * 1.5);
return float3(path * (1.0 - rock), forest, rock);
"""
LAND_C = """
float2 p = WP.xy;
float2 q = float2(p.x * 0.7986 - p.y * 0.6018, p.x * 0.6018 + p.y * 0.7986);
float far = saturate((Dist - 1200.0) / 5000.0);
float3 g1 = Texture2DSample(Cim, CimSampler, p / 270.0).rgb;
float3 g2 = Texture2DSample(Cim, CimSampler, q / 830.0).rgb;
float3 o1 = Texture2DSample(Orman, OrmanSampler, q / 420.0).rgb;
float macro = Texture2DSample(Toprak, ToprakSampler, q / 3100.0).g / 0.095;
float3 grass = lerp(g1, g2, 0.35 + 0.4 * far) * lerp(0.70, 1.12, saturate(macro * 0.6));
grass = lerp(grass, grass * float3(1.12, 1.0, 0.80), saturate(macro - 0.75) * 0.8);
float3 soil = lerp(Texture2DSample(Toprak, ToprakSampler, p / 260.0).rgb, Texture2DSample(Toprak, ToprakSampler, q / 710.0).rgb, 0.4) * 0.82;
float3 c = lerp(grass, o1 * 0.92, W.y * 0.85);
c = lerp(c, soil, W.x);
if (W.z > 0.001) {
  N = cross(ddy(WP), ddx(WP)); N /= max(length(N), 1e-6);
  float3 an = abs(N); an = pow(an, 4.0); an /= (an.x + an.y + an.z);
  float3 r = Texture2DSample(Kaya, KayaSampler, WP.yz / 520.0).rgb * an.x + Texture2DSample(Kaya, KayaSampler, WP.xz / 520.0).rgb * an.y + Texture2DSample(Kaya, KayaSampler, p / 520.0).rgb * an.z;
  c = lerp(c, r * lerp(0.45, 1.0, saturate((WP.z - 20.0) / 160.0)), W.z);
}
return c * 0.66;
"""
LAND_N = """
float2 p = WP.xy;
float2 g = Texture2DSample(CimN, CimNSampler, p / 270.0).rg * 2.0 - 1.0;
float2 s = Texture2DSample(ToprakN, ToprakNSampler, p / 260.0).rg * 2.0 - 1.0;
float3 fn = cross(ddy(WP), ddx(WP)); float3 an = abs(fn / max(length(fn), 1e-6)); an = pow(an, 4.0); an /= (an.x + an.y + an.z);
float2 r = (Texture2DSample(KayaN, KayaNSampler, WP.yz / 520.0).rg * an.x + Texture2DSample(KayaN, KayaNSampler, WP.xz / 520.0).rg * an.y + Texture2DSample(KayaN, KayaNSampler, p / 520.0).rg * an.z) * 2.0 - 1.0;
float2 xy = lerp(lerp(g, s, W.x), r, W.z);
return float3(xy, sqrt(saturate(1.0 - dot(xy, xy))));
"""
TRI_C = """
float3 q = WP / Tile;
float3 an = abs(N); an = pow(an, 4.0); an /= (an.x + an.y + an.z);
float3 r = Texture2DSample(Kaya, KayaSampler, q.yz).rgb * an.x + Texture2DSample(Kaya, KayaSampler, q.xz).rgb * an.y + Texture2DSample(Kaya, KayaSampler, q.xy).rgb * an.z;
float3 b = Texture2DSample(Kaya, KayaSampler, q.yz * 0.23 + 0.37).rgb * an.x + Texture2DSample(Kaya, KayaSampler, q.xz * 0.23 + 0.37).rgb * an.y + Texture2DSample(Kaya, KayaSampler, q.xy * 0.23).rgb * an.z;
r = r * lerp(0.62, 1.25, saturate(b.g / 0.16)) * Tint;
float wet = saturate((WP.z - 20.0) / 160.0);
r *= lerp(0.40, 1.0, wet);
float moss = Yosun * saturate((N.z - 0.62) / 0.2 + (b.g - 0.09) * 3.0) * wet;
return lerp(r, Texture2DSample(Cim, CimSampler, WP.xy / 270.0).rgb * float3(0.42, 0.46, 0.40), saturate(moss));
"""
TRI_N = """
float3 q = WP / Tile;
float3 an = abs(N); an = pow(an, 4.0); an /= (an.x + an.y + an.z);
float2 a = Texture2DSample(KayaN, KayaNSampler, q.yz).rg * 2.0 - 1.0;
float2 b = Texture2DSample(KayaN, KayaNSampler, q.xz).rg * 2.0 - 1.0;
float2 c = Texture2DSample(KayaN, KayaNSampler, q.xy).rg * 2.0 - 1.0;
return normalize(N + float3(0, a.x, a.y) * an.x * 1.3 + float3(b.x, 0, b.y) * an.y * 1.3 + float3(c.x, c.y, 0) * an.z * 1.3);
"""
SEA_N = """
float2 p = WP.xy; float t = T;
float f = saturate(1.0 - Dist / 22000.0);
float2 a = Texture2DSample(Dalga, DalgaSampler, p / 640.0 + float2(0.018, 0.011) * t).rg * 2.0 - 1.0;
float2 q = float2(p.x * 0.7986 - p.y * 0.6018, p.x * 0.6018 + p.y * 0.7986);
float2 b = Texture2DSample(Dalga, DalgaSampler, q / 1730.0 - float2(0.009, 0.012) * t).rg * 2.0 - 1.0;
float2 r = float2(p.x * 0.3420 - p.y * 0.9397, p.x * 0.9397 + p.y * 0.3420);
float2 c = Texture2DSample(Dalga, DalgaSampler, r / 7100.0 + float2(0.003, 0.004) * t).rg * 2.0 - 1.0;
float2 xy = a * 0.28 * f * f * f + b * 0.34 * f * f + c * 0.38 * (0.12 + 0.88 * f);
return float3(xy, sqrt(saturate(1.0 - dot(xy, xy))));
"""


def write_gray_png(path, n, data):
    def chunk(k, d):
        return struct.pack(">I", len(d)) + k + d + struct.pack(">I", zlib.crc32(k + d))
    rows = b"".join(b"\0" + bytes(data[i * n:(i + 1) * n]) for i in range(n))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", n, n, 8, 0, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def forest_mask(L, trees):
    """Ağaç altları orman tabanı olsun: ağaçların çevresinde yumuşak leke."""
    n, S = 256, L["landscape"]
    size = (S["size"] - 1) * S["step_cm"]
    a = [0.0] * (n * n)
    for x, y, r in trees:
        u, v, q = (x - S["origin"][0]) / size * n, (y - S["origin"][1]) / size * n, r / size * n
        for j in range(max(0, int(v - 3 * q)), min(n, int(v + 3 * q) + 1)):
            for i in range(max(0, int(u - 3 * q)), min(n, int(u + 3 * q) + 1)):
                a[j * n + i] += math.exp(-((i + .5 - u) ** 2 + (j + .5 - v) ** 2) / (q * q))
    p = os.path.join(K.ART_DIR, "TexGercek", "T_MLR_OrmanMaske.png")
    write_gray_png(p, n, [min(255, int(255 * (1 - math.exp(-1.1 * v)))) for v in a])
    t = K.run_import(p, K.DATA + "/Textures", "T_MLR_OrmanMaske")
    t.set_editor_property("srgb", False)
    t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
    t.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    t.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    K.eal.save_loaded_asset(t)
    return t


def common(m):
    wp = expr(m, unreal.MaterialExpressionWorldPosition, -2000, 0)
    n = expr(m, unreal.MaterialExpressionVertexNormalWS, -2000, 120)
    return wp, n, expr(m, unreal.MaterialExpressionPixelDepth, -2000, 240)


def gray(m, t, y):
    return expr(m, unreal.MaterialExpressionTextureObject, -1500, y, texture=t, sampler_type=K.ST.SAMPLERTYPE_LINEAR_GRAYSCALE)


def landscape_material(L, tex, shade):
    S = L["landscape"]
    m = K.new_material("M_MLR_Zemin")
    wp, n, dist = common(m)
    mask = K.load(K.DATA + "/Textures/T_ML_PathMask")
    org = expr(m, unreal.MaterialExpressionConstant2Vector, -2000, 360, r=S["origin"][0], g=S["origin"][1])
    size = expr(m, unreal.MaterialExpressionConstant, -2000, 460, r=(S["size"] - 1) * S["step_cm"])
    w = K.custom(m, LAND_W, [("WP", wp), ("N", n), ("Origin", org), ("Size", size), ("Mask", gray(m, mask, 500)), ("Golge", gray(m, shade, 600)),
                             ("Orman", K.texobj(m, tex["Orman_C"], 700)), ("Toprak", K.texobj(m, tex["Toprak_C"], 800))], -1000, 500)
    c = K.custom(m, LAND_C, [("WP", wp), ("N", n), ("W", w), ("Dist", dist)] + [(k, K.texobj(m, tex[k + "_C"], y)) for k, y in
                             (("Cim", -600), ("Orman", -500), ("Toprak", -400), ("Kaya", -300))], -500, -200)
    nm = K.custom(m, LAND_N, [("WP", wp), ("N", n), ("W", w)] + [(k + "N", K.texobj(m, tex[k + "_N"], y)) for k, y in (("Cim", 1000), ("Toprak", 1100), ("Kaya", 1200))], -500, 300)
    link_out(c, "", MP.MP_BASE_COLOR)
    link_out(nm, "", MP.MP_NORMAL)
    link_out(expr(m, unreal.MaterialExpressionConstant, -300, 500, r=0.97), "", MP.MP_ROUGHNESS)
    link_out(expr(m, unreal.MaterialExpressionConstant, -300, 580, r=0.06), "", MP.MP_SPECULAR)
    return K.finish(m, False)


def rock_material(tex):
    m = K.new_material("M_MLR_Kaya")
    m.set_editor_property("two_sided", True)
    m.set_editor_property("tangent_space_normal", False)
    wp, n, _ = common(m)
    tile, moss, tint = K.scalar(m, "Tile", 420.0, -2000, 400), K.scalar(m, "Yosun", 0.0, -2000, 500), K.vector(m, "Tint", (1, 1, 1), -2000, 600)
    c = K.custom(m, TRI_C, [("WP", wp), ("N", n), ("Tile", tile), ("Tint", tint), ("Yosun", moss), ("Kaya", K.texobj(m, tex["Kaya_C"], -300)),
                            ("Cim", K.texobj(m, tex["Cim_C"], -200))], -500, -200)
    nm = K.custom(m, TRI_N, [("WP", wp), ("N", n), ("Tile", tile), ("KayaN", K.texobj(m, tex["Kaya_N"], 300))], -500, 300)
    link_out(c, "", MP.MP_BASE_COLOR)
    link_out(nm, "", MP.MP_NORMAL)
    link_out(expr(m, unreal.MaterialExpressionConstant, -300, 500, r=0.86), "", MP.MP_ROUGHNESS)
    link_out(expr(m, unreal.MaterialExpressionConstant, -300, 580, r=0.35), "", MP.MP_SPECULAR)
    return K.finish(m)


def kit_material(tex):
    """Ahşap / taş kit parçaları: UV'li doku, parça başına hafif ton farkı."""
    m = K.new_material("M_MLR_Kit")
    tp = unreal.MaterialExpressionTextureSampleParameter2D
    uv = expr(m, unreal.MaterialExpressionTextureCoordinate, -1300, 0)
    uvm = expr(m, unreal.MaterialExpressionMultiply, -1100, 0)
    link(uv, "", uvm, "A")
    link(K.scalar(m, "Doseme", 1.0, -1300, 120), "", uvm, "B")
    c = expr(m, tp, -800, -200, parameter_name="BaseColor", texture=tex["Ahsap_C"], sampler_type=K.ST.SAMPLERTYPE_COLOR)
    n = expr(m, tp, -800, 100, parameter_name="Normal", texture=tex["Ahsap_N"], sampler_type=K.ST.SAMPLERTYPE_NORMAL)
    link(uvm, "", c, "UVs")
    link(uvm, "", n, "UVs")
    op = expr(m, unreal.MaterialExpressionObjectPositionWS, -1100, -500)
    var = K.custom(m, "float h = frac(sin(dot(floor(OP / 7.0), float3(12.9898, 78.233, 37.719))) * 43758.5453); return C * Tint * lerp(0.80, 1.12, h);",
                   [("C", c), ("OP", op), ("Tint", K.vector(m, "Tint", (1, 1, 1), -800, -450))], -400, -250)
    link_out(var, "", MP.MP_BASE_COLOR)
    link_out(n, "RGB", MP.MP_NORMAL)
    link_out(K.scalar(m, "Puruz", 0.82, -400, 200), "", MP.MP_ROUGHNESS)
    link_out(K.scalar(m, "Metal", 0.0, -400, 300), "", MP.MP_METALLIC)
    link_out(expr(m, unreal.MaterialExpressionConstant, -400, 380, r=0.35), "", MP.MP_SPECULAR)
    return K.finish(m)


def sea_material(tex):
    m = K.new_material("M_MLR_Deniz")
    wp, _, dist = common(m)
    t = expr(m, unreal.MaterialExpressionTime, -2000, 400)
    nm = K.custom(m, SEA_N, [("WP", wp), ("Dist", dist), ("T", t), ("Dalga", K.texobj(m, tex["Dalga_N"], 300))], -500, 300)
    link_out(K.vector(m, "Renk", (0.0035, 0.0115, 0.0140), -400, -100), "", MP.MP_BASE_COLOR)
    link_out(nm, "", MP.MP_NORMAL)
    link_out(K.custom(m, "return lerp(0.13, 0.42, saturate(Dist / 16000.0));", [("Dist", dist)], -400, 100, 1), "", MP.MP_ROUGHNESS)
    link_out(expr(m, unreal.MaterialExpressionConstant, -400, 200, r=0.5), "", MP.MP_SPECULAR)
    return K.finish(m, False)


def materials(L, trees):
    tex = {k: K.import_tex("T_MLR_" + k, 2048 if k == "Cim_C" else 1024) for k in
           ("Cim_C", "Cim_N", "Orman_C", "Orman_N", "Toprak_C", "Toprak_N", "Kaya_C", "Kaya_N", "Ahsap_C", "Ahsap_N", "AhsapKoyu_C", "AhsapKoyu_N", "Tas_C", "Tas_N", "Dalga_N")}
    land = landscape_material(L, tex, forest_mask(L, trees))
    rock, kit = rock_material(tex), kit_material(tex)
    # Kit mesh'lerinin instance'ları yeni ana malzemeye bağlanır: kullanan bütün parçalar birden değişir
    K.instance("MI_ML_Rock", rock, vec={"Tint": (0.56, 0.58, 0.61)}, sca={"Tile": 460.0, "Yosun": 1.0})
    K.instance("MI_MLR_KayaDuz", rock, vec={"Tint": (0.80, 0.80, 0.80)}, sca={"Tile": 230.0, "Yosun": 0.0})
    K.instance("MI_MLR_KayaKutle", rock, vec={"Tint": (0.52, 0.54, 0.57)}, sca={"Tile": 330.0, "Yosun": 0.55})
    for a, _ in K.with_mesh("SM_ML_StepStone"):
        a.static_mesh_component.set_material(0, K.load(K.DATA + "/Materials/MI_MLR_KayaDuz"))

    def k(name, t, tint, tile, rough, metal=0.0):
        K.instance(name, kit, {"BaseColor": tex[t + "_C"], "Normal": tex[t + "_N"]}, {"Tint": tint}, {"Doseme": tile, "Puruz": rough, "Metal": metal})
    k("MI_ML_Wood", "Ahsap", (0.44, 0.42, 0.40), 1.0, 0.84)
    k("MI_ML_WoodDark", "AhsapKoyu", (1.0, 0.97, 0.94), 1.0, 0.86)
    k("MI_ML_Stone", "Tas", (0.95, 0.95, 0.95), 1.0, 0.9)
    k("MI_ML_Rope", "AhsapKoyu", (2.2, 1.9, 1.5), 2.0, 0.95)
    k("MI_ML_Metal", "Kaya", (0.45, 0.42, 0.40), 1.0, 0.55, 0.85)
    K.by_label("ML_Landscape").set_editor_property("landscape_material", land)
    K.by_label("ML_Deniz").static_mesh_component.set_material(0, sea_material(tex))
    log("Zemin, kaya, ahsap, tas ve deniz malzemeleri hazir")


# ------------------------------------------------------------------ ağaçlar

SIGHT = ((120.0, -400.0, LH[0], LH[1]), (500.0, 1300.0, LH[0], LH[1]))


def trees(LD, rng):
    """Ladinler yerinde kalır, mesh'i gerçekçi olanla değişir. Pencere önündekiler kenara çekilir."""
    full = [PN + "full/low/spruce_full_0%d_low" % i for i in (1, 2, 3)]
    half = [PN + "half/low/spruce_half_0%d_low" % i for i in (1, 2, 3, 4)]
    small = [PN + "small/spruce_small_0%d" % i for i in (5, 6, 7)]
    height = {"SM_ML_Spruce_A": 1133.0, "SM_ML_Spruce_B": 886.0, "SM_ML_Spruce_C": 640.0, "SM_ML_Spruce_Sapling": 236.0}
    size = {}
    out, moved, sight = [], 0, 0
    for a, name in K.with_mesh("SM_ML_Spruce"):
        p, s = a.get_actor_location(), a.get_actor_scale3d().z
        want = height[name] * s
        # Evin çevresi: dallar duvara ve pencerelere girmesin
        dx, dy = p.x - HOUSE[0], p.y - HOUSE[1]
        ex, ey = 690.0 + 430.0, 400.0 + 400.0
        if abs(dx) < ex and abs(dy) < ey:
            if abs(dx) / ex > abs(dy) / ey:
                p.x = HOUSE[0] + math.copysign(ex + rng.uniform(0, 80), dx)
            else:
                p.y = HOUSE[1] + math.copysign(ey + rng.uniform(0, 80), dy)
            moved += 1
        for ax, ay, bx, by in SIGHT:                     # ev penceresi / kapı önü -> fener görüş hattı açık kalsın
            ux, uy = bx - ax, by - ay
            n = math.hypot(ux, uy)
            s, q = ((p.x - ax) * ux + (p.y - ay) * uy) / n, ((p.x - ax) * uy - (p.y - ay) * ux) / n
            if 0 < s < n - 250 and abs(q) < 330:
                k = (330 if q >= 0 else -330) - q
                p = V(p.x + uy / n * k, p.y - ux / n * k, p.z)
                sight += 1
        d = LD.path_dist(p.x, p.y)
        if name == "SM_ML_Spruce_Sapling":
            pick, h0 = small[0], 453.0
            want *= 1.15
        elif d < 330 and want > 700:                     # patika kenarı: alt gövdesi çıplak ağaç, dallar yolu kapatmaz
            pick, h0 = half[rng.randrange(4)], 1600.0
            want = max(want * 1.15, 1050.0)
        elif want > 720:
            pick, h0 = full[rng.randrange(3)], 1170.0
        else:
            pick, h0 = small[rng.choice((1, 2))], 700.0
        k = want / h0
        c = a.static_mesh_component
        c.set_static_mesh(tree_mesh(pick) if os.environ.get("NLUP_AGAC") != "normal" else K.load(pick))
        c.set_editor_property("override_materials", [])
        a.set_actor_scale3d(V(k * rng.uniform(0.94, 1.06), k * rng.uniform(0.94, 1.06), k))
        a.set_actor_location(V(p.x, p.y, LD.z(p.x, p.y) - 8.0 - 25.0 * LD.slope(p.x, p.y)), False, False)
        a.set_actor_rotation(rot(yaw=rng.uniform(0, 360)), False)
        cull(c, pick)
        c.set_editor_property("evaluate_world_position_offset", d < 260)   # rüzgâr yalnız patika kenarındaki ağaçlarda: kare süresinin büyük kalemi
        r = 170.0 if name == "SM_ML_Spruce_Sapling" else 380.0 if want > 720 else 280.0
        out.append((p.x, p.y, r))
        size[pick.split("/")[-1]] = size.get(pick.split("/")[-1], 0) + 1
    log("Agac: %d (ev cevresinden cekilen %d, fener gorusunden cekilen %d) %s" % (len(out), moved, sight, size))
    return out


GREEN = {}


def tree_material(m):
    """Paketin malzemesinin MainLevel'a ait kopyası: Nanite'a açık ana malzeme, sarıya çalan yapraklar koyu ladin yeşili."""
    n = m.get_name()
    if n in GREEN:
        return GREEN[n]
    dst = K.DATA + "/Agac/" + n
    if isinstance(m, unreal.MaterialInstance):
        parent = tree_material(m.get_editor_property("parent"))
        c = K.load(dst) if K.eal.does_asset_exist(dst) else K.eal.duplicate_asset(m.get_path_name().split(".")[0], dst)
        K.mel.set_material_instance_parent(c, parent)
        if n.endswith("_leaf"):
            for k, v in (("Leaf Brightness", 0.80), ("Leaf Saturation", 0.72), ("Leaf SS Saturation", 0.45)):
                K.mel.set_material_instance_scalar_parameter_value(c, k, v)
            K.mel.set_material_instance_vector_parameter_value(c, "Leaf Tint", unreal.LinearColor(0.50, 0.70, 0.60, 1))
        K.mel.update_material_instance(c)
        K.eal.save_loaded_asset(c)
    else:
        c = K.load(dst) if K.eal.does_asset_exist(dst) else K.eal.duplicate_asset(m.get_path_name().split(".")[0], dst)
        K.finish(c)
    GREEN[n] = c
    return c


def tree_mesh(path):
    """Ladinin MainLevel kopyası, Nanite açık: uzaktaki kart görüntüsü yok, gölgesi ucuz. Paketteki model değişmez."""
    n = path.split("/")[-1]
    if n in GREEN:
        return GREEN[n]
    dst = K.DATA + "/Agac/SM_MLR_" + n
    if K.eal.does_asset_exist(dst) and K.sms.get_nanite_settings(K.load(dst)).get_editor_property("enabled"):
        GREEN[n] = K.load(dst)
        return GREEN[n]
    m = K.load(dst) if K.eal.does_asset_exist(dst) else K.eal.duplicate_asset(path, dst)
    slots = []
    for s in m.get_editor_property("static_materials"):
        if not s.get_editor_property("material_interface").get_name().endswith("_imposter"):
            s.set_editor_property("material_interface", tree_material(s.get_editor_property("material_interface")))
        slots.append(s)
    K.sms.remove_lods(m)
    for s in slots:
        if s.get_editor_property("material_interface").get_name().endswith("_imposter"):
            s.set_editor_property("material_interface", slots[0].get_editor_property("material_interface"))
    m.set_editor_property("static_materials", slots)
    ns = K.sms.get_nanite_settings(m)
    ns.set_editor_property("enabled", True)
    K.soft("Nanite yaprak", lambda: ns.set_editor_property("shape_preservation", unreal.NaniteShapePreservation.PRESERVE_AREA))
    K.sms.set_nanite_settings(m, ns, True)
    K.eal.save_loaded_asset(m)
    GREEN[n] = m
    return m


def cull(c, pick):
    """Rüzgâr yalnız yakında hesaplanır; gölge önbelleği her karede bozulmaz."""
    c.set_editor_property("world_position_offset_disable_distance", 1000)
    K.soft("golge onbellegi", lambda: c.set_editor_property("shadow_cache_invalidation_behavior", unreal.ShadowCacheInvalidationBehavior.STATIC))


# ------------------------------------------------------------------ çim ve bitkiler

class Fbm:
    def __init__(self, rng):
        self.t = [[rng.random() for _ in range(64)] for _ in range(64)]

    def __call__(self, x, y, size):
        u, v = x / size, y / size
        i, j = math.floor(u), math.floor(v)
        a, b = u - i, v - j
        a, b = a * a * (3 - 2 * a), b * b * (3 - 2 * b)
        t = self.t
        g = lambda p, q: t[(j + q) % 64][(i + p) % 64]
        return (g(0, 0) * (1 - a) + g(1, 0) * a) * (1 - b) + (g(0, 1) * (1 - a) + g(1, 1) * a) * b


def scatter(label, slots):
    """NLEnvScatter aktörü (HISM): slots = [(yuva, mesh, örnekler, çizim uzaklığı, gölge)]."""
    a = K.by_label(label) or K.spawn(unreal.NLEnvScatter, label, "Orman")
    for n in ("pine_a", "pine_b", "pine_c", "dead_pine", "rock_a", "rock_b", "rock_c", "barrels", "crates", "stumps"):
        c = a.get_editor_property(n)
        c.clear_instances()
        c.set_static_mesh(None)
    for slot, mesh, items, far, shadow in slots:
        c = a.get_editor_property(slot)
        c.set_static_mesh(K.load(mesh))
        c.set_editor_property("override_materials", [])
        c.set_collision_profile_name("NoCollision")
        c.set_editor_property("cast_shadow", shadow)
        c.set_editor_property("can_ever_affect_navigation", False)
        K.soft("cim GI", lambda: c.set_editor_property("affect_distance_field_lighting", False))
        c.set_cull_distances(int(far * 0.7), int(far))
        c.set_editor_property("world_position_offset_disable_distance", 1500)
        c.add_instances([unreal.Transform(V(x, y, z), rot(p, w, r), V(s, s, s)) for x, y, z, p, w, r, s in items], False, True)
        log("  %s %s: %d" % (label, mesh.split("/")[-1], c.get_instance_count()))


def plant_mesh(folder, name):
    """V4 bitkisinin MainLevel kopyası. V4'ün bitki malzemeleri derlenmiyor (gri görünüyor), bu yüzden kopya kendi
    malzemesini kullanır; Nanite uzakta yaprakları seyreltmesin diye alan korunur. V4 asset'i değişmez."""
    dst = K.DATA + "/Bitki/SM_MLR_" + name.replace("_LOD0", "").replace("_2k", "")
    if dst in PLANT:
        return dst
    if K.eal.does_asset_exist(dst):
        m = K.load(dst)
    else:
        m = K.eal.duplicate_asset(BITKI + folder + "/" + name, dst)
    solid = folder in ("tree_stump_01", "dead_tree_trunk", "dry_branches_medium_01")
    mi = PLANT.get(folder)
    if not mi:
        T = lambda k: K.load("%s%s/Doku/T_%s_%s_2k" % (BITKI, folder, folder, k))
        tex = {"BaseColor": T("diff"), "Normal": T("nor_gl")}
        if not solid:
            tex["Alpha"] = T("alpha")
        mi = PLANT[folder] = K.instance("MI_MLR_" + folder, PLANT["odun" if solid else "yaprak"], tex, {"Tint": TINT.get(folder, (1, 1, 1))})
    for i in range(len(m.get_editor_property("static_materials"))):
        m.set_material(i, mi)          # static_materials listesini yazmak kopyanın sınırlarını (bounds) bozuyor
    if not solid:
        ns = K.sms.get_nanite_settings(m)
        if hasattr(unreal, "NaniteShapePreservation"):
            K.soft("Nanite yaprak", lambda: ns.set_editor_property("shape_preservation", unreal.NaniteShapePreservation.PRESERVE_AREA))
        else:
            K.soft("Nanite yaprak", lambda: ns.set_editor_property("preserve_area", True))
        K.sms.set_nanite_settings(m, ns, True)
    src, got = K.load(BITKI + folder + "/" + name).get_bounds().sphere_radius, m.get_bounds().sphere_radius
    if not abs(src - got) < 0.05 * src:
        raise RuntimeError("%s sinirlari bozuk: %s yerine %s" % (dst, src, got))
    K.eal.save_loaded_asset(m)
    PLANT[dst] = True
    return dst


PLANT = {}
TINT = {"grass_medium_01": (0.80, 0.92, 0.66), "grass_medium_02": (0.80, 0.90, 0.68), "fern_02": (0.72, 0.85, 0.66), "shrub_02": (0.80, 0.90, 0.75),
        "dead_tree_trunk": (0.8, 0.78, 0.75), "tree_stump_01": (0.8, 0.78, 0.75)}


def sampler(t):
    c, st = t.get_editor_property("compression_settings"), K.ST
    if c == unreal.TextureCompressionSettings.TC_NORMALMAP:
        return st.SAMPLERTYPE_NORMAL
    srgb = t.get_editor_property("srgb")
    if c == unreal.TextureCompressionSettings.TC_MASKS:
        return st.SAMPLERTYPE_MASKS
    if c in (unreal.TextureCompressionSettings.TC_GRAYSCALE, unreal.TextureCompressionSettings.TC_ALPHA):
        return st.SAMPLERTYPE_GRAYSCALE if srgb else st.SAMPLERTYPE_LINEAR_GRAYSCALE
    return st.SAMPLERTYPE_COLOR if srgb else st.SAMPLERTYPE_LINEAR_COLOR


def plant_materials():
    """Yaprak (maskeli, iki yüzlü, ışık geçiren, hafif rüzgârlı) ve odun ana malzemeleri."""
    tp = unreal.MaterialExpressionTextureSampleParameter2D
    for key, leaf, folder in (("yaprak", True, "grass_medium_01"), ("odun", False, "tree_stump_01")):
        T = lambda k: K.load("%s%s/Doku/T_%s_%s_2k" % (BITKI, folder, folder, k))
        m = K.new_material("M_MLR_Bitki" if leaf else "M_MLR_Odun")
        m.set_editor_property("two_sided", leaf)
        c = expr(m, tp, -900, -200, parameter_name="BaseColor", texture=T("diff"), sampler_type=sampler(T("diff")))
        n = expr(m, tp, -900, 100, parameter_name="Normal", texture=T("nor_gl"), sampler_type=sampler(T("nor_gl")))
        op = expr(m, unreal.MaterialExpressionObjectPositionWS, -900, -450)
        col = K.custom(m, "float h = frac(sin(dot(floor(OP / 5.0), float3(12.9898, 78.233, 37.719))) * 43758.5453); return C * Tint * lerp(float3(0.70, 0.74, 0.72), float3(1.10, 1.02, 0.92), h);",
                       [("C", c), ("OP", op), ("Tint", K.vector(m, "Tint", (1, 1, 1), -900, -600))], -500, -250)
        link_out(col, "", MP.MP_BASE_COLOR)
        link_out(K.custom(m, "return float3(N.r, -N.g, N.b);", [("N", n)], -500, 60), "", MP.MP_NORMAL)      # dokular OpenGL (Y+)
        link_out(expr(m, unreal.MaterialExpressionConstant, -500, 200, r=0.85), "", MP.MP_ROUGHNESS)
        link_out(expr(m, unreal.MaterialExpressionConstant, -500, 280, r=0.2), "", MP.MP_SPECULAR)
        if leaf:
            m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
            m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
            m.set_editor_property("opacity_mask_clip_value", 0.35)
            al = expr(m, tp, -900, 400, parameter_name="Alpha", texture=T("alpha"), sampler_type=sampler(T("alpha")))
            link_out(al, "R", MP.MP_OPACITY_MASK)
            ss = K.custom(m, "return C * float3(0.36, 0.44, 0.20);", [("C", col)], -250, -100)
            link_out(ss, "", MP.MP_SUBSURFACE_COLOR)
            wp = expr(m, unreal.MaterialExpressionWorldPosition, -900, 700)
            t = expr(m, unreal.MaterialExpressionTime, -900, 800)
            w = K.custom(m, "float h = max(WP.z - OP.z, 0.0) / 40.0; float a = sin(T * 1.9 + WP.x * 0.011 + WP.y * 0.007) + 0.5 * sin(T * 4.3 + WP.y * 0.05); return float3(a * 1.7, a * 1.1, 0.0) * min(h * h, 3.0);",
                         [("WP", wp), ("OP", op), ("T", t)], -500, 700)
            link_out(w, "", MP.MP_WORLD_POSITION_OFFSET)
        PLANT[key] = K.finish(m)


def plants(LD, treelist, rng):
    noise = Fbm(rng)
    kinds = {k: [] for k in ("tall_a", "tall_b", "mid_b", "g2d", "g2e", "g2a", "small_b", "fernb", "ferna", "shruba", "shrubb", "shrubc", "shrubd", "s3a", "s3c", "s4a", "dal_a", "dal_b", "moss")}

    def add(k, x, y, lo, hi, tilt=6.0, sink=1.0):
        kinds[k].append((x, y, LD.z(x, y) - sink, rng.uniform(-tilt, tilt), rng.uniform(0, 360), rng.uniform(-tilt, tilt), rng.uniform(lo, hi)))

    # Çim öbekleri: açık alanda sık, ağaç altında seyrek, patikada yok
    near = {}
    for x, y, r in treelist:
        near.setdefault((int(x // 600), int(y // 600)), []).append((x, y, r))

    def shade(x, y):
        cx, cy, s = int(x // 600), int(y // 600), 0.0
        for i in (-1, 0, 1):
            for j in (-1, 0, 1):
                for tx, ty, r in near.get((cx + i, cy + j), ()):
                    s += math.exp(-((tx - x) ** 2 + (ty - y) ** 2) / (r * r))
        return min(1.0, s)

    n = 0
    while n < 13000:
        x, y = rng.uniform(-3900, 3900), rng.uniform(-3900, 2700)
        if not LD.top(x, y):
            continue
        d = LD.path_dist(x, y)
        if d < 78 + 50 * noise(x, y, 130):
            continue
        dens = noise(x, y, 420) * 0.65 + noise(x + 900, y, 150) * 0.5
        dens = dens * (1 - 0.72 * shade(x, y)) + (0.25 if d < 220 else 0)
        if rng.random() > dens * dens * 1.7:
            continue
        n += 1
        q = rng.random()
        if q < 0.17:
            add("tall_a", x, y, 1.8, 2.7)
        elif q < 0.32:
            add("tall_b", x, y, 1.8, 2.7)
        elif q < 0.52:
            add("mid_b", x, y, 1.7, 2.6)
        elif q < 0.80:
            add("g2e", x, y, 0.85, 1.45)
        else:
            add("g2d", x, y, 1.2, 2.0)

    def scatter_some(count, ks, lo, hi, want_shade, dmin, pad=0.0, tilt=6.0, sink=1.0):
        got = tries = 0
        while got < count and tries < count * 400:
            tries += 1
            x, y = rng.uniform(-3800, 3800), rng.uniform(-3800, 2600)
            if LD.top(x, y, pad) and LD.path_dist(x, y) > dmin and rng.random() < (shade(x, y) if want_shade else 0.4 + 0.6 * noise(x, y, 500)):
                add(rng.choice(ks), x, y, lo, hi, tilt, sink)
                got += 1
    scatter_some(420, ("fernb", "ferna"), 0.9, 1.7, True, 110)
    scatter_some(120, ("shruba", "shrubb", "shrubc", "shrubd"), 0.8, 1.35, False, 190, 130.0, 4.0, 4.0)
    scatter_some(420, ("s3a", "s3c", "s4a"), 1.0, 1.7, False, 95)
    scatter_some(150, ("dal_a", "dal_b"), 0.8, 1.4, True, 60, tilt=3.0, sink=0.0)
    plant_materials()
    G1, G2 = (lambda k: plant_mesh("grass_medium_01", "grass_medium_01_%s_LOD0" % k)), (lambda k: plant_mesh("grass_medium_02", "grass_medium_02_" + k))
    FERN, DAL = (lambda k: plant_mesh("fern_02", "fern_02_" + k)), (lambda k: plant_mesh("dry_branches_medium_01", "dry_branches_medium_01_" + k))
    SH = lambda n, k: plant_mesh("shrub_0%d" % n, "shrub_0%d_%s_LOD0" % (n, k))
    scatter("ML_Cimler", [("pine_a", G1("tall_b"), kinds["tall_a"], 3600, False), ("pine_b", G1("tall_b"), kinds["tall_b"], 3600, False),
                          ("pine_c", G1("mid_b"), kinds["mid_b"], 2800, False), ("dead_pine", G2("e"), kinds["g2e"], 3800, False),
                          ("rock_a", G2("d"), kinds["g2d"], 3000, False), ("rock_c", FERN("b"), kinds["fernb"], 4500, False),
                          ("barrels", FERN("a"), kinds["ferna"], 4000, False), ("crates", DAL("a"), kinds["dal_a"], 3000, False),
                          ("stumps", DAL("c"), kinds["dal_b"], 3000, False)])
    scatter("ML_Calilar", [("pine_a", SH(2, "a"), kinds["shruba"], 7000, True), ("pine_b", SH(2, "b"), kinds["shrubb"], 7000, True),
                           ("pine_c", SH(2, "c"), kinds["shrubc"], 7000, True), ("dead_pine", SH(2, "d"), kinds["shrubd"], 7000, True),
                           ("rock_a", SH(3, "a"), kinds["s3a"], 2600, False), ("rock_b", SH(3, "c"), kinds["s3c"], 2600, False),
                           ("rock_c", SH(4, "a"), kinds["s4a"], 2600, False)])

    # Kütük ve devrik gövdeler
    for a, _ in K.with_mesh("SM_ML_Stump"):
        p = a.get_actor_location()
        c = a.static_mesh_component
        c.set_static_mesh(K.load(plant_mesh("tree_stump_01", "tree_stump_01_2k")))
        c.set_editor_property("override_materials", [])
        a.set_actor_scale3d(V(0.75, 0.75, 0.9))
        a.set_actor_location(V(p.x, p.y, LD.z(p.x, p.y) - 6.0), False, False)
    got = 0
    while got < 6:
        x, y = rng.uniform(-3300, 3300), rng.uniform(-3300, 2200)
        if LD.top(x, y, 200) and 220 < LD.path_dist(x, y) < 800 and shade(x, y) > 0.35 and LD.slope(x, y) < 0.15:
            got += 1
            put(plant_mesh("dead_tree_trunk", "dead_tree_trunk_2k"), "ML_DevrikGovde_%d" % got, "Orman", (x, y, LD.z(x, y) - 4.0), rot(yaw=rng.uniform(0, 360)), rng.uniform(1.1, 1.5))


# ------------------------------------------------------------------ kayalar

def cliff_mesh(name):
    dst = K.DATA + "/Kit/" + name
    fbx = os.path.join(K.SRC_DIR, "Ucurum", name + ".fbx")
    from nl_mainlevel_ev import fbx_options
    m = K.run_import(fbx, K.DATA + "/Kit", name, fbx_options())
    m.set_material(0, K.load(K.DATA + "/Materials/MI_ML_Rock"))
    ns = K.sms.get_nanite_settings(m)
    ns.set_editor_property("enabled", True)
    K.soft("Nanite yedek mesh", lambda: ns.set_editor_property("fallback_target", unreal.NaniteFallbackTarget.PERCENT_TRIANGLES))
    K.soft("Nanite yedek mesh", lambda: ns.set_editor_property("fallback_percent_triangles", 0.25))
    K.sms.set_nanite_settings(m, ns, True)
    K.sms.remove_collisions(m)
    m.get_editor_property("body_setup").set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    K.eal.save_loaded_asset(m)
    b = m.get_bounding_box()
    log("Ucurum modulu %s: %d ucgen, %.0f x %.0f x %.0f cm" % (name, m.get_num_triangles(0), b.max.x - b.min.x, b.max.y - b.min.y, b.max.z - b.min.z))
    return m


def rocks(LD, rng):
    ext = {"KayaYassi": (74, 96, 48), "KayaGrup": (96, 86, 54), "KayaSutun": (33, 34, 96), "KayaUcurum": (96, 73, 64)}
    n = 0
    for a, name in K.with_mesh("SM_ML_Rock") + K.with_mesh("SM_ML_SeaStack"):
        p, s, c = a.get_actor_location(), a.get_actor_scale3d().x, a.static_mesh_component
        if "SeaStack" in name:
            tall = name.endswith("_A")
            k = "KayaSutun" if tall else "KayaUcurum"
            sc = V(13.5 * s, 11.5 * s, 9.0 * s) if tall else V(4.6 * s, 4.4 * s, 8.2 * s)
            z = p.z + ext[k][2] * sc.z * 0.46
        else:
            k = "KayaYassi" if rng.random() < 0.72 else "KayaGrup"
            w = {"A": 215.0, "B": 150.0, "C": 68.0}[name[-1]] * s
            f = w / max(ext[k][:2])
            sc = V(f, f, f)
            z = (p.z if p.z < 300 else LD.z(p.x, p.y)) + ext[k][2] * f * (0.26 if name[-1] != "C" else 0.2)
        c.set_static_mesh(K.load(ADA + k + "/SM_" + k))
        c.set_editor_property("override_materials", [])
        c.set_material(0, K.load(K.DATA + "/Materials/MI_MLR_KayaKutle"))
        a.set_actor_scale3d(sc)
        a.set_actor_location(V(p.x, p.y, z), False, False)
        a.set_actor_rotation(rot(rng.uniform(-6, 6), rng.uniform(0, 360), rng.uniform(-6, 6)), False)
        n += 1
    # Uçurum: kit'in düzgün sütunları yerine çatlaklı doğal duvar (blender_mainlevel_ucurum.py). Yer, yön ve kapsama aynı
    cl, m = {k: cliff_mesh("SM_MLR_Ucurum_" + k) for k in "ABC"}, 0
    for a, nm in K.with_mesh("SM_ML_Cliff"):
        s, kind = a.get_actor_scale3d(), nm[-1]
        a.static_mesh_component.set_static_mesh(cl[("AB"[m % 2]) if kind == "A" else "C"])
        a.static_mesh_component.set_editor_property("override_materials", [])
        if kind == "C":
            a.set_actor_scale3d(V(s.x * 0.74, s.y * 0.74, s.z * 0.54))
        m += 1
    log("Kaya: %d degisti, %d ucurum modulu yenilendi" % (n, m))


# ------------------------------------------------------------------ deniz feneri

def lighthouse():
    """Kullanıcının V4 deniz feneri (Modeller/Fener): kule, sarmal merdiven, ışık odası, korkuluk, kapı."""
    n = K.destroy([a.get_actor_label() for a in K.actors() if str(a.get_folder_path()).startswith("DenizFeneri")])
    D = json.load(open(os.path.join(K.SRC_DIR, "fener_carpisma.json"), encoding="utf-8"))
    cx, cy = D["merkez"]
    turn_by, dz = 50.8, LH_FLOOR - 1305.0

    def T(x, y, z):
        a, b = turn(x - cx, y - cy, turn_by)
        return LH[0] + a, LH[1] + b, z + dz
    FE, yaw = "/Game/IslandBlockout/V4/Modeller/Fener/", 130.6 + turn_by
    for part, mesh in (("Kaide", "feneralt/SM_feneralt"), ("Govde", "fener/SM_fener"), ("Merdiven", "merdiven/SM_merdiven"), ("Korkuluk", "korkulk/SM_korkulk_Ambar"),
                       ("IsikOdasi", "isikoda/SM_isikoda_Ambar"), ("Giris", "fenerkapi/SM_fenerkapi_Kasa"), ("Isik", "fenerisik/SM_fenerisik")):
        a = put(FE + mesh, "ML_Fener_" + part, "DenizFeneri", T(595.42, 842.97, 1055.0), rot(yaw=yaw))
        if part in ("Govde", "IsikOdasi"):
            K.add_tag(a, "NLWindowGlass")
        if part not in ("Giris",):                          # yürünen yüzeyler ayrı çarpışma parçalarında (V4'teki gibi)
            a.static_mesh_component.set_collision_profile_name("NoCollision")
            a.static_mesh_component.set_editor_property("can_ever_affect_navigation", False)
    d = K.spawn(unreal.NLSwingDoor, "ML_Fener_Kapi", "DenizFeneri", T(-1259.78, 764.63, 1289.13), rot(yaw=yaw))
    d.set_editor_property("open_angle", 100.0)
    d.get_component_by_class(unreal.StaticMeshComponent).set_static_mesh(K.load(FE + "fenerkapi/SM_fenerkapi_Kanat"))
    # Çarpışma: görünmez parçalar iki örnekli bileşende
    a = K.spawn(unreal.NLEnvScatter, "ML_Fener_Carpisma", "DenizFeneri")
    for slot, kind, mesh in (("pine_a", "Cub", "Cube"), ("pine_b", "Cyl", "Cylinder")):
        c = a.get_editor_property(slot)
        c.set_static_mesh(K.load("/Engine/BasicShapes/" + mesh))
        c.set_collision_profile_name("BlockAll")
        c.set_visibility(False)
        c.set_editor_property("cast_shadow", False)
        c.set_editor_property("can_ever_affect_navigation", True)
        c.set_cull_distances(0, 0)
        c.add_instances([unreal.Transform(V(*T(*l)), rot(r[0], r[1] + turn_by, r[2]), V(*s)) for k, l, r, s in D["parcalar"] if k == kind], False, True)
        log("  fener carpismasi %s: %d" % (mesh, c.get_instance_count()))
    for s in ("pine_c", "dead_pine", "rock_a", "rock_b", "rock_c", "barrels", "crates", "stumps"):
        a.get_editor_property(s).set_static_mesh(None)
    log("Deniz feneri degisti (%d eski parca kalkti)" % n)


# ------------------------------------------------------------------ iskele ve bahçe eşyaları

def props(LD, rng):
    def swap(label, mesh, scale, zoff, yaw=None):
        a = K.by_label(label)
        p = a.get_actor_location()
        a.static_mesh_component.set_static_mesh(K.load(mesh))
        a.static_mesh_component.set_editor_property("override_materials", [])
        a.set_actor_scale3d(V(*((scale,) * 3 if not isinstance(scale, tuple) else scale)))
        a.set_actor_location(V(p.x, p.y, p.z + zoff), False, False)
        if yaw is not None:
            a.set_actor_rotation(rot(yaw=yaw), False)
        return a
    VS = ADA + "VarilSandik/SM_VarilSandik"
    a = swap("ML_Crane_001", ADA + "Vinc/SM_Vinc", 3.3, 153.0, 0.0)
    a.set_actor_location(V(930.0, 4395.0, 341.0), False, False)
    K.destroy(["ML_Crate_001", "ML_Crate_003", "ML_Barrel_002"])
    for lb, s, yaw in (("ML_Barrel_001", 1.25, 0.0), ("ML_Barrel_003", 1.25, 90.0), ("ML_Crate_002", 1.3, -90.0), ("ML_Crate_004", 1.25, 20.0),
                       ("ML_Barrel_004", 1.35, -20.0), ("ML_Crate_006", 1.3, 160.0)):
        swap(lb, VS, s, 31.0 * s, yaw)
    K.by_label("ML_Barrel_001").set_actor_location(V(760.0, 4430.0, 188.0 + 39.0), False, False)
    a = swap("ML_WoodPile_001", ADA + "Odunluk/SM_Odunluk", (2.1, 1.5, 2.0), 0.0, 180.0)
    p = a.get_actor_location()
    a.set_actor_location(V(1290.0, -890.0, LD.z(1290.0, -890.0) + 85.0), False, False)
    for i, (x, y, yaw) in enumerate(((262.0, 3960.0, -90.0), (262.0, 4270.0, -90.0), (1015.0, 3760.0, 90.0), (1015.0, 4120.0, 90.0))):
        put(ADA + "Babalik/SM_Babalik", "ML_Babalik_%d" % (i + 1), "Iskele", (x, y, 188.0 + 19.0), rot(yaw=yaw), 0.68)
    log("Iskele ve bahce esyalari degisti")


def run(L):
    rng = random.Random(77)
    LD = Land(L)
    t = trees(LD, rng)
    materials(L, t)
    plants(LD, t, rng)
    rocks(LD, rng)
    lighthouse()
    props(LD, rng)
