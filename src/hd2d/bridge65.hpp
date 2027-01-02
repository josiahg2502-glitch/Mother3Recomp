#ifndef REMASTER_BRIDGE65_HPP
#define REMASTER_BRIDGE65_HPP

#include "look.hpp"
#include "rom.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

// Dedicated depth, silhouette, material, and alignment pass for Map 65
// (112x32, 1792x512 highway suspension bridge across the sandstone gorge).
//
// Preserves 100% of original cartridge geometry (both cliff approaches, portal
// arches, all 5 towers, 5 concrete river piers, 6 cable saddle anchors, cables,
// vertical hangers, truss railings, and asphalt deck + white center stripe) in
// one seam-free ground coordinate frame so zero perspective tearing, horizontal
// drift, cliff-overhang clipping, or bakeOutdoorGround ghost halos occur across
// zooms 2x-7x, vertical pans, and camera lean.
//
// Keeps stage.original untouched so live GBA sprite/frame registration remains exact.
namespace bridge65 {

inline std::uint32_t hash2(int x, int y) {
    std::uint32_t n = static_cast<std::uint32_t>(x) * 0x9E3779B1u ^
                      static_cast<std::uint32_t>(y) * 0x85EBCA77u;
    n ^= n >> 15;
    n *= 0x7FEB352Du;
    n ^= n >> 16;
    return n;
}

inline Color clampRgb(int r, int g, int b) {
    return 0xFF000000u |
           (static_cast<unsigned>(std::clamp(r, 0, 255)) << 16) |
           (static_cast<unsigned>(std::clamp(g, 0, 255)) << 8) |
           static_cast<unsigned>(std::clamp(b, 0, 255));
}

inline Color addRgb(Color c, int dr, int dg, int db) {
    return clampRgb(static_cast<int>((c >> 16) & 255u) + dr,
                    static_cast<int>((c >> 8) & 255u) + dg,
                    static_cast<int>(c & 255u) + db);
}

inline Color mixRgb(Color a, Color b, int t256) {
    t256 = std::clamp(t256, 0, 256);
    const int inv = 256 - t256;
    return clampRgb(
        (static_cast<int>((a >> 16) & 255u) * inv + static_cast<int>((b >> 16) & 255u) * t256 + 128) >> 8,
        (static_cast<int>((a >> 8) & 255u) * inv + static_cast<int>((b >> 8) & 255u) * t256 + 128) >> 8,
        (static_cast<int>(a & 255u) * inv + static_cast<int>(b & 255u) * t256 + 128) >> 8);
}

inline bool isWater(Color c) {
    const Color m = c & 0xFFFFFFu;
    return m == 0x299CF6u || m == 0x2083DEu;
}

inline bool isOutline(Color c) {
    const Color m = c & 0xFFFFFFu;
    return m == 0x101010u || m == 0x202020u || m == 0x000000u;
}

inline bool isPurpleSteel(Color c) {
    const Color m = c & 0xFFFFFFu;
    return m == 0xB47BCDu || m == 0x6A5AB4u || m == 0xD583FFu;
}

inline bool isRedCable(Color c) {
    return (c & 0xFFFFFFu) == 0xAC0029u;
}

inline bool isConcrete(Color c) {
    const Color m = c & 0xFFFFFFu;
    return m == 0x9C9C9Cu || m == 0x737B7Bu || m == 0xD5CDBDu;
}

inline bool isDeckPaint(Color c) {
    const Color m = c & 0xFFFFFFu;
    return m == 0x9C9C9Cu || m == 0x737B7Bu || m == 0xE6E6F6u;
}

inline bool isRock(Color c) {
    const Color m = c & 0xFFFFFFu;
    return m == 0xE68B5Au || m == 0x834120u || m == 0x521000u || m == 0xB46241u ||
           m == 0x6A2908u || m == 0x4A1800u || m == 0x623118u || m == 0x9C5231u ||
           m == 0xCD7341u || m == 0xAC6231u || m == 0x7B4A31u;
}

// Nearest tower x-center among the 5 exact cartridge pylons (period 304 px).
inline int nearestTowerX(int x) {
    static constexpr int kTowers[5] = {232, 536, 840, 1144, 1448};
    int best = kTowers[0];
    int bestDist = std::abs(x - kTowers[0]);
    for (int i = 1; i < 5; ++i) {
        const int d = std::abs(x - kTowers[i]);
        if (d < bestDist) {
            bestDist = d;
            best = kTowers[i];
        }
    }
    return best;
}

template <class StageType>
inline void apply(StageType& stage, const FieldData& field,
                  std::vector<std::array<int, 4>>& claimed) {
    const int w = field.base.w;
    const int h = field.base.h;
    if (w != 1792 || h != 512 || stage.ground.w != w || stage.ground.h != h) {
        return;
    }

    // Prevent generic autostage tile/pixel lifting from detaching slices of the bridge or cliffs.
    claimed.push_back({0, 0, w, h});

    const int light = stage.lighting;
    const float sunSlant = (light == 1) ? 0.56f : (light == 2 ? 0.44f : 0.42f);
    const Color coolShadow = (light == 2) ? 0xFF1A2246u : (light == 1 ? 0xFF3E2A48u : 0xFF2B3552u);
    const Color rimSun = (light == 2) ? 0xFFC2DCFFu : (light == 1 ? 0xFFFFE4A8u : 0xFFF2EEFFu);
    const Color waterBounce = 0xFF429EE8u;

    static constexpr int kTowers[5] = {232, 536, 840, 1144, 1448};
    static constexpr int kAnchors[6] = {80, 384, 688, 992, 1296, 1600};

    // 1. Repair all 20 1-pixel base void holes (tile corners beneath the red diagonal cables),
    //    ensure zero transparent holes remain anywhere in the 1792x512 map, and unify the raw
    //    rectangular 0x2083de/0x299cf6 water swatch split so the hard y=399->400 seam vanishes.
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            const Color cur = stage.ground.pixel[idx];
            if (!cur || cur == 0xFF202020u || isWater(cur)) {
                stage.ground.pixel[idx] = 0xFF2792ECu;
            }
        }
    }

    if (look::own()) return;          // steel, road and river as they are drawn

    // 2. Sculpt 3D cylindrical volume on all 5 north towers, 5 south towers, 5 river piers,
    //    taut red suspension cables, vertical hangers, saddle anchors, truss rails, and canyon cliffs.
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            const Color orig = stage.original.pixel[idx];
            if (isOutline(orig) || isWater(orig)) continue;

            const Color b = field.base.pixel[idx];
            const Color fr = field.front.pixel[idx];
            Color c = stage.ground.pixel[idx];

            // --- A. Purple steel suspension towers, piers, hangers, anchors & truss railings ---
            if (isPurpleSteel(orig)) {
                const int tx = nearestTowerX(x);
                const int dxT = x - tx;
                const bool inNorthTower = (std::abs(dxT) <= 8 && y >= 72 && y <= 224 && fr == 0u);
                const bool inSouthTower = (std::abs(dxT) <= 8 && y >= 152 && y <= 303 && fr != 0u);
                const bool inPier = (std::abs(dxT) <= 8 && y >= 304 && y <= 372);

                if (inNorthTower || inSouthTower || inPier) {
                    // Cylindrical column lighting (NW key light -> bright sunlit left edge, rich violet right).
                    const float nx = static_cast<float>(dxT) / 8.0f;
                    int d = static_cast<int>(-nx * 24.0f);
                    // Vertical height catchlight on upper tower shafts + grounded AO near road/water.
                    if (inNorthTower) {
                        const float yn = static_cast<float>(224 - y) / 152.0f;
                        d += static_cast<int>(yn * 16.0f) - 4;
                        if (y <= 82) c = mixRgb(c, rimSun, 64); // Finial peak glint
                        else if (y >= 216) d -= 14;
                    } else if (inSouthTower) {
                        const float yn = static_cast<float>(303 - y) / 151.0f;
                        d += static_cast<int>(yn * 18.0f) - 4;
                        if (y <= 162) c = mixRgb(c, rimSun, 70); // Foreground peak glint
                        if (y >= 292 && y <= 302) d -= 12;       // Under-deck girder AO
                    } else {
                        // Lower river pier: darker beneath deck overhang, subtle cool bounce near waterline.
                        const float pierT = static_cast<float>(y - 304) / 68.0f;
                        d -= static_cast<int>((1.0f - pierT) * 24.0f);
                        if (y >= 362) d -= (y - 361) * 2;
                    }
                    // Crisp horizontal steel plate collar seams every 24 px.
                    const int seamY = inPier ? (y - 304) : (inSouthTower ? (y - 152) : (y - 72));
                    if (seamY > 12 && (seamY % 24 == 0)) d -= 11;
                    else if (seamY > 12 && (seamY % 24 == 1)) d += 8;

                    c = addRgb(c, d, d * 5 / 6, d + 2);
                    if (nx < -0.55f && !inPier) {
                        c = mixRgb(c, rimSun, 34);
                    } else if (nx > 0.35f) {
                        c = mixRgb(c, coolShadow, inPier ? 52 : 34);
                    }
                    if (inPier && y >= 352) {
                        c = mixRgb(c, waterBounce, 24);
                    }
                } else {
                    // Horizontal truss girders, railings, vertical hangers & cable saddle anchors.
                    const bool openAbove = (y > 0) && (isWater(stage.original.get(x, y - 1)) ||
                                                       isDeckPaint(stage.original.get(x, y - 1)));
                    const bool openBelow = (y + 1 < h) && (isWater(stage.original.get(x, y + 1)) ||
                                                           isDeckPaint(stage.original.get(x, y + 1)));
                    const bool openLeft = (x > 0) && (isWater(stage.original.get(x - 1, y)) ||
                                                      isDeckPaint(stage.original.get(x - 1, y)));
                    int d = 0;
                    // Recessed truss depth inside north (209..217) & south (289..297) open girders.
                    if ((y >= 209 && y <= 216 && fr == 0u) || (y >= 289 && y <= 296)) {
                        d -= 18;
                    } else if ((y >= 200 && y <= 204 && fr == 0u) || (y >= 280 && y <= 284)) {
                        d += 12; // Sunlit upper rail cap
                    } else if (y >= 298 && y <= 302) {
                        d -= 12; // Underside flange shadow
                    }
                    // Sunlit vertical hanger left bevel vs shaded right edge.
                    if (openLeft) d += 12;
                    if (openAbove) c = mixRgb(c, rimSun, 42);
                    else if (openBelow) c = mixRgb(c, coolShadow, 36);
                    // Gentle highlight on rounded mid-span anchor saddles.
                    for (int a = 0; a < 6; ++a) {
                        const int dax = x - kAnchors[a];
                        if (std::abs(dax) <= 10 && ((y >= 174 && y <= 206 && fr == 0u) || (y >= 254 && y <= 286 && fr != 0u))) {
                            d += (dax < 0 ? 10 : -10);
                            break;
                        }
                    }
                    c = addRgb(c, d, d * 5 / 6, d);
                }
                stage.ground.pixel[idx] = c;
                continue;
            }

            // --- B. Red main suspension cables (cylindrical upper sheen / dark maroon underside) ---
            if (isRedCable(orig)) {
                const Color up = (y > 0) ? stage.original.get(x, y - 1) : 0u;
                const Color dn = (y + 1 < h) ? stage.original.get(x, y + 1) : 0u;
                if (isOutline(up) || isWater(up) || isDeckPaint(up)) {
                    c = addRgb(c, 34, 16, 12);
                    c = mixRgb(c, rimSun, 26);
                } else if (isOutline(dn) || isWater(dn) || isDeckPaint(dn)) {
                    c = addRgb(c, -28, -10, -8);
                }
                stage.ground.pixel[idx] = c;
                continue;
            }

            // --- C. Concrete river pier footings (y=366..381) ---
            if (y >= 364 && y <= 382 && isConcrete(b)) {
                const int tx = nearestTowerX(x);
                if (std::abs(x - tx) <= 9) {
                    const float nx = static_cast<float>(x - tx) / 8.0f;
                    int d = static_cast<int>(-nx * 16.0f);
                    if (y >= 373) d -= (y - 372) * 4; // Wet darkened waterline zone
                    else if (y <= 368) d += 12;       // Sunlit chamfer rim
                    c = addRgb(c, d, d, d + 2);
                    if (y >= 375) c = mixRgb(c, 0xFF14426Cu, 56);
                    stage.ground.pixel[idx] = c;
                    continue;
                }
            }

            // --- D. Canyon sandstone cliffs & mesas (strata relief, sunlit top rims, deep undercut AO) ---
            if (isRock(orig)) {
                const Color up = (y > 0) ? stage.original.get(x, y - 1) : orig;
                const Color dn = (y + 1 < h) ? stage.original.get(x, y + 1) : orig;
                const bool cliffTop = ((orig & 0xFFFFFFu) == 0xE68B5Au || (orig & 0xFFFFFFu) == 0xCD7341u);
                const int gNoise = static_cast<int>(hash2(x / 3, y / 2) % 7u) - 3;
                if (cliffTop) {
                    const float wave = std::sin(static_cast<float>(x) * 0.036f + static_cast<float>(y) * 0.025f) * 5.0f +
                                       std::cos(static_cast<float>(x) * 0.091f - static_cast<float>(y) * 0.072f) * 2.5f;
                    const int d = static_cast<int>(wave) + gNoise;
                    c = addRgb(c, d, d * 4 / 5, d * 2 / 3);
                    if (isOutline(up)) c = addRgb(c, 12, 9, 4);     // Warm sunlit mesa rim
                    else if (isOutline(dn)) c = addRgb(c, -16, -12, -8); // Lip undercut shade
                } else {
                    // Vertical stratified canyon rock walls.
                    const float strata = std::sin(static_cast<float>(y) * 0.31f +
                                                  std::sin(static_cast<float>(x) * 0.07f) * 1.3f) * 8.0f;
                    const int crack = ((hash2(x / 2, y / 7) & 47u) == 0u) ? -14 : 0;
                    const int d = static_cast<int>(strata) + gNoise + crack;
                    c = addRgb(c, d, d * 4 / 5, d * 2 / 3);
                    // Deepen interior of both arched road-tunnel portals (x=28..64 and x=1616..1652).
                    if ((x <= 66 || x >= 1614) && y >= 176 && y <= 228) {
                        const int distEdge = (x <= 66) ? std::max(0, 66 - x) : std::max(0, x - 1614);
                        c = mixRgb(c, 0xFF28100Cu, std::min(148, 36 + distEdge * 3));
                    }
                    // Darken rock overhangs near deep river waterline and right beneath cliff-side bridge girder.
                    if (y >= 340) {
                        c = mixRgb(c, 0xFF261C24u, std::min(68, (y - 340) / 2));
                    }
                    if (y >= 303 && y <= 311 && (x < 96 || x > 1584)) {
                        c = mixRgb(c, 0xFF241418u, (312 - y) * 10);
                    }
                }
                stage.ground.pixel[idx] = c;
            }
        }
    }

    // 3. Build crisp alpha-deduped directional cast shadow mask for the asphalt highway deck
    //    (projects north tower shafts, red diagonal cables, vertical hangers & anchors onto y=225..287).
    constexpr int deckY0 = 224;
    constexpr int deckY1 = 288;
    constexpr int deckH = deckY1 - deckY0;
    std::vector<std::uint8_t> deckShd(static_cast<std::size_t>(w) * static_cast<std::size_t>(deckH), 0u);
    auto markDeckShd = [&](int sx, int sy, std::uint8_t alpha) {
        if (sx < 0 || sx >= w || sy < deckY0 || sy >= deckY1) return;
        std::uint8_t& dst = deckShd[static_cast<std::size_t>(sy - deckY0) * static_cast<std::size_t>(w) + static_cast<std::size_t>(sx)];
        if (alpha > dst) dst = alpha;
    };

    const float squashDeck = (light == 1) ? 0.44f : 0.36f;
    for (int v = 72; v < 224; ++v) {
        const float rise = static_cast<float>(224 - v);
        const int sy = 224 + static_cast<int>(std::round(rise * squashDeck));
        if (sy < deckY0 || sy >= deckY1) continue;
        const int shiftX = static_cast<int>(std::round(rise * sunSlant));
        const std::uint8_t alpha = static_cast<std::uint8_t>(std::max(24, 52 - static_cast<int>(rise * 0.14f)));
        for (int u = 26; u < 1654; ++u) {
            const Color b = field.base.get(u, v);
            if (!b || isWater(b) || isRock(b)) continue;
            markDeckShd(u + shiftX, sy, alpha);
            // Soft 1-pixel penumbra eliminates stairstep shimmer on diagonal cables while panning.
            markDeckShd(u + shiftX + 1, sy, static_cast<std::uint8_t>(alpha * 3 / 5));
            markDeckShd(u + shiftX, std::min(deckY1 - 1, sy + 1), static_cast<std::uint8_t>(alpha * 3 / 4));
        }
    }

    // Soft cast shadows from both left & right canyon tunnel cliffs across the highway portals.
    for (int y = deckY0; y < deckY1; ++y) {
        for (int d = 0; d < 36; ++d) {
            const std::uint8_t a = static_cast<std::uint8_t>((36 - d) * 2);
            markDeckShd(26 + d, y, std::min<std::uint8_t>(72u, a));
            markDeckShd(1654 - d, y, std::min<std::uint8_t>(72u, a));
        }
    }

    // 4. Shade flat highway asphalt deck (only where field.front == 0 so foreground cables/towers stay crisp!).
    for (int y = deckY0; y < deckY1; ++y) {
        for (int x = 0; x < w; ++x) {
            const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            if (field.front.pixel[idx] != 0u) continue;
            Color c = stage.ground.pixel[idx];
            if (!isDeckPaint(c)) continue;

            const bool isStripe = ((c & 0xFFFFFFu) == 0xE6E6F6u);
            // Subtle asphalt aggregate micro-grain & longitudinal tonal drift (no blocky tiling!).
            const float drift = std::sin(static_cast<float>(x) * 0.017f) * 3.0f +
                                std::cos(static_cast<float>(x) * 0.053f + static_cast<float>(y) * 0.08f) * 1.8f;
            const int grain = static_cast<int>(hash2(x, y) % 5u) - 2;
            int d = static_cast<int>(drift) + grain;

            if (!isStripe) {
                // Worn tire-track bands along both travel lanes.
                if ((y >= 235 && y <= 243) || (y >= 265 && y <= 273)) {
                    d -= 5;
                }
                // Crisp north curb recessed AO beneath north truss & rail (y=224..231).
                if (y <= 231) {
                    d -= (232 - y) * 3;
                }
                // Subtle south curb lip shadow approaching foreground parapet (y=276..287).
                if (y >= 277) {
                    d -= (y - 276) * 2;
                }
                // Engineered steel deck expansion joints aligned cleanly to tower & anchor axes.
                for (int i = 0; i < 5; ++i) {
                    if (x == kTowers[i] - 9 || x == kTowers[i] + 9) d -= 20;
                    else if (x == kTowers[i] - 8 || x == kTowers[i] + 10) d += 8;
                }
                for (int i = 0; i < 6; ++i) {
                    if (x == kAnchors[i]) d -= 14;
                    else if (x == kAnchors[i] + 1) d += 6;
                }
                // Avoid polishAutoGround stamping conflicting 32x32 sidewalk grid lines across the highway.
                c = addRgb(c, d, d, d + 1);
                if ((c & 0xFFFFFFu) == 0x9C9C9Cu) c = 0xFF9B9B9Du;
                else if ((c & 0xFFFFFFu) == 0x737B7Bu) c = 0xFF727A7Cu;
            } else {
                // Subtle top-edge highlight & road-grit texture on center painted lane stripe.
                if (y == 253) d += 6;
                else if (y == 259 || y == 258) d -= 6;
                c = addRgb(c, d / 2, d / 2, d / 2);
            }

            // Apply deduplicated tower/cable/portal cast shadow mask cleanly across road & stripe!
            const std::uint8_t sa = deckShd[static_cast<std::size_t>(y - deckY0) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)];
            if (sa > 0u) {
                c = mixRgb(c, coolShadow, sa);
            }
            stage.ground.pixel[idx] = c;
        }
    }

    // 5. Continuous gorge river depth, bridge deck shadow band, cliff-base contact AO,
    //    diagonal pier shadows, footing waterline contact ring & rippled pier reflections.
    for (int y = 0; y < h; ++y) {
        const float vDepth = std::clamp(static_cast<float>(y) / static_cast<float>(h), 0.0f, 1.0f);
        for (int x = 0; x < w; ++x) {
            const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            if (!isWater(stage.original.pixel[idx]) && stage.original.pixel[idx] != 0u) continue;
            Color c = stage.ground.pixel[idx];

            // Gentle north-to-south canyon depth gradient (slightly deeper cerulean toward river center/south).
            c = mixRgb(0xFF278FE8u, 0xFF1766B8u, static_cast<int>(vDepth * 192.0f));

            // Soft feathered shadow cast from sheer sandstone cliffs onto the river directly south/east.
            if (y >= 304 && (x < 130 || x > 1560)) {
                int minCliffDist = 18;
                for (int dy = 1; dy <= 14; ++dy) {
                    const int sy = y - dy;
                    const int sx = std::clamp(x - dy / 3, 0, w - 1);
                    if (sy >= 0 && isRock(stage.original.get(sx, sy))) {
                        minCliffDist = dy;
                        break;
                    }
                }
                if (minCliffDist <= 14) {
                    const float cf = 1.0f - static_cast<float>(minCliffDist) / 15.0f;
                    c = mixRgb(c, 0xFF0A244Cu, static_cast<int>(cf * 92.0f));
                }
            }

            // Shadow band cast downward from the suspended highway deck & south girder (smooth to y=392, zero seam!).
            const bool underSpan = (x >= 24 && x <= 1656);
            if (underSpan && y >= 304 && y < 392) {
                const float t = 1.0f - static_cast<float>(y - 304) / 88.0f;
                const int a = static_cast<int>(t * t * ((light == 1) ? 104.0f : 92.0f));
                c = mixRgb(c, 0xFF0B2452u, a);
            }

            // Diagonal cast shadows, tight footing waterline contact crease & rippled inverted pier reflections.
            if (y >= 304 && y <= 462) {
                const float pierRiseMax = 88.0f;
                for (int i = 0; i < 5; ++i) {
                    const int dy = y - 304;
                    if (dy >= 0 && dy <= 122) {
                        const int cxShd = kTowers[i] + static_cast<int>(dy * sunSlant * 0.65f);
                        const int dist = std::abs(x - cxShd);
                        if (dist <= 11) {
                            const float edge = (dist <= 7) ? 1.0f : (1.0f - static_cast<float>(dist - 7) / 5.0f);
                            const float fade = 1.0f - static_cast<float>(dy) / (pierRiseMax + 36.0f);
                            c = mixRgb(c, 0xFF091B40u, std::max(0, static_cast<int>(fade * edge * 88.0f)));
                        }
                    }
                    // Tight 2-px dark contact crease & delicate waterline ripple right beneath each footing bottom (y=382..384).
                    if (y >= 382 && y <= 384 && std::abs(x - kTowers[i]) <= 10) {
                        const int d = std::abs(x - kTowers[i]);
                        if (y == 382) c = mixRgb(c, 0xFF0B2246u, d <= 8 ? 116 : 64);
                        else if (y == 383 && d <= 9) c = mixRgb(c, 0xFF9CD4F4u, ((x + i) & 3) == 0 ? 52 : 20);
                        else if (y == 384 && d <= 10) c = mixRgb(c, 0xFF0F3260u, 38);
                    }
                    // Rippled inverted concrete footing & purple pier reflection descending below footing y=382.
                    if (y >= 384 && y <= 460) {
                        const int ry = y - 384;
                        const int wobble = static_cast<int>(std::round(
                            std::sin(static_cast<float>(ry) * 0.34f + static_cast<float>(i) * 1.3f) +
                            0.45f * std::cos(static_cast<float>(ry) * 0.82f)));
                        if (std::abs(x - (kTowers[i] + wobble)) <= 8 && ((ry % 3) != 1)) {
                            const float fade = 1.0f - static_cast<float>(ry) / 76.0f;
                            const Color reflCol = (ry < 11) ? 0xFFA2B6CEu : 0xFF6E62B0u;
                            c = mixRgb(c, reflCol, std::max(0, static_cast<int>(fade * 84.0f)));
                        }
                    }
                }
            }
            stage.ground.pixel[idx] = c;
        }
    }
}

} // namespace bridge65

#endif // REMASTER_BRIDGE65_HPP