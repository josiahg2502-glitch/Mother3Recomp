#ifndef REMASTER_HD2D_HPP
#define REMASTER_HD2D_HPP

#include "look.hpp"
#include "rom.hpp"
#include "parallel.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace hd2d {

inline std::uint32_t hash2(int x, int y) {
    std::uint32_t n = static_cast<std::uint32_t>(x) * 0x9E3779B1u ^
                      static_cast<std::uint32_t>(y) * 0x85EBCA77u;
    n ^= n >> 15;
    n *= 0x7FEB352Du;
    n ^= n >> 16;
    return n;
}

inline int luma(Color c) {
    const int r = static_cast<int>((c >> 16) & 255u);
    const int g = static_cast<int>((c >> 8) & 255u);
    const int b = static_cast<int>(c & 255u);
    return (77 * r + 150 * g + 29 * b + 128) >> 8;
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
    const int r = (static_cast<int>((a >> 16) & 255u) * inv + static_cast<int>((b >> 16) & 255u) * t256 + 128) >> 8;
    const int g = (static_cast<int>((a >> 8) & 255u) * inv + static_cast<int>((b >> 8) & 255u) * t256 + 128) >> 8;
    const int bl = (static_cast<int>(a & 255u) * inv + static_cast<int>(b & 255u) * t256 + 128) >> 8;
    return clampRgb(r, g, bl);
}

inline Color screenBlend(Color dst, Color src, int t256) {
    if (t256 <= 0) return dst;
    t256 = std::min(t256, 256);
    const int dr = static_cast<int>((dst >> 16) & 255u);
    const int dg = static_cast<int>((dst >> 8) & 255u);
    const int db = static_cast<int>(dst & 255u);
    const int sr = static_cast<int>((src >> 16) & 255u);
    const int sg = static_cast<int>((src >> 8) & 255u);
    const int sb = static_cast<int>(src & 255u);
    const int tr = 255 - ((255 - dr) * (255 - sr) + 127) / 255;
    const int tg = 255 - ((255 - dg) * (255 - sg) + 127) / 255;
    const int tb = 255 - ((255 - db) * (255 - sb) + 127) / 255;
    const int inv = 256 - t256;
    return clampRgb((dr * inv + tr * t256 + 128) >> 8,
                    (dg * inv + tg * t256 + 128) >> 8,
                    (db * inv + tb * t256 + 128) >> 8);
}

inline bool isWaterColor(Color c) {
    const int r = static_cast<int>((c >> 16) & 255u);
    const int g = static_cast<int>((c >> 8) & 255u);
    const int b = static_cast<int>(c & 255u);
    // Distinct cerulean/blue surface water tones (g>=118, b>=212 excludes dark night-shaded
    // forest grass on m12/m207/m248 and deep navy walls on m330; b-g>44 excludes teal moss).
    return b >= 212 && g >= 118 && b > r + 60 && b > g + 44 && r < 95;
}

// The pale water of a hot spring.
inline bool isSpringColor(Color c) {
    const int r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
    return g >= 236 && b >= 236 && std::abs(b - g) < 12 && b - r > 40 && b - r < 110;
}

// Bakes rich grounded ambient occlusion creases along cliffs, wall bases, rocks, and
// shorelines, sculpted vertical cliff strata & moss lips, water depth gradients + cliff
// shadows on water, tactile cobblestone bevel relief, and soft grass-to-dirt transitions.
// Runs once per map load (zero per-frame cost).
inline void bakeOutdoorGround(Image& ground, const Image& original, int mapId) {
    const int w = ground.w;
    const int h = ground.h;
    if (w <= 2 || h <= 2 || original.w != w || original.h != h) return;

    const std::size_t n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    std::vector<std::uint8_t> edge(n, 0u);
    std::vector<std::uint8_t> shore(n, 0u);
    std::vector<std::uint8_t> cliffRim(n, 0u);

    auto isWarmDirt = [](Color q) {
        if (!q) return false;
        const int qr = static_cast<int>((q >> 16) & 255u);
        const int qg = static_cast<int>((q >> 8) & 255u);
        const int qb = static_cast<int>(q & 255u);
        return qr > qg + 22 && qg > qb + 12 && qr > 115;
    };
    auto isGrassColor = [](Color q) {
        if (!q) return false;
        const int qr = static_cast<int>((q >> 16) & 255u);
        const int qg = static_cast<int>((q >> 8) & 255u);
        const int qb = static_cast<int>(q & 255u);
        return qg > qr + 14 && qg > qb + 4 && qr < 188;
    };
    auto isCobbleColor = [](Color q) {
        if (!q) return false;
        const int qr = static_cast<int>((q >> 16) & 255u);
        const int qg = static_cast<int>((q >> 8) & 255u);
        const int qb = static_cast<int>(q & 255u);
        return qr > 195 && qg > 210 && qb > 205 && std::abs(qr - qb) < 36;
    };

    // 1. Identify structural edges, shorelines, and transparent plateau cliff dropoffs.
    std::vector<std::uint8_t> waterDist(n, 255u);
    const bool isBridge65 = (mapId == 65);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            const Color c = ground.pixel[idx];
            // Continue the depth field beneath elevated bridge decks, rails, towers, and cables
            // so hanging steel/timber never triggers beach-foam shoreline halos.
            const bool underBridge =
                (mapId == 3  && x >= 184 && x < 248 && y >= 385 && y < 498) ||
                (mapId == 32 && x >= 184 && x < 248 && y >= 396 && y < 520) ||
                (mapId == 44 && x >= 688 && x < 800 && y >= 90  && y < 184) ||
                isBridge65;
            if ((isWaterColor(original.pixel[idx]) || underBridge) && c != 0u) {
                waterDist[idx] = 255u;
            } else {
                waterDist[idx] = 0u;
            }
            if (x == 0 || y == 0 || x == w - 1 || y == h - 1 || c == 0u) continue;
            // On Map 65, bridge65.hpp paints exact cast shadows across the deck, cliffs, and river;
            // skip generic 6-px AO blur so floating cables/hangers stay crisp against the gorge water.
            const bool skipEdgeAo65 = isBridge65 && (isWaterColor(original.pixel[idx]) || (y >= 224 && y < 288));
            if (!skipEdgeAo65) {
                const int lum = luma(c);
                const Color up = ground.pixel[idx - static_cast<std::size_t>(w)];
                const Color lt = ground.pixel[idx - 1u];
                if (lum < 58 && ((up && luma(up) > lum + 28) || (lt && luma(lt) > lum + 28))) {
                    edge[idx] = 1u;
                }
            }
            const Color dn = ground.pixel[idx + static_cast<std::size_t>(w)];
            if (!isBridge65 && isWaterColor(original.pixel[idx]) && !underBridge) {
                const bool nearSpanEdge =
                    (mapId == 44 && x >= 686 && x <= 802 && y >= 88 && y <= 186) ||
                    (mapId == 32 && x >= 182 && x <= 250 && y >= 394 && y <= 522);
                if (!nearSpanEdge &&
                    (!isWaterColor(original.pixel[idx - static_cast<std::size_t>(w)]) ||
                     !isWaterColor(original.pixel[idx + static_cast<std::size_t>(w)]) ||
                     !isWaterColor(original.pixel[idx - 1u]) ||
                     !isWaterColor(original.pixel[idx + 1u]))) {
                    shore[idx] = 1u;
                }
            }
            // Plateau edge facing transparent valley void directly below.
            if (dn == 0u) {
                cliffRim[idx] = 1u;
            }
        }
    }

    // 2. Fast 2-pass Chamfer distance inside water for smooth depth shading (shallow->deep).
    for (int y = 1; y < h - 1; ++y) {
        for (int x = 1; x < w - 1; ++x) {
            const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            if (!waterDist[idx]) continue;
            std::uint8_t d = std::min<std::uint8_t>(waterDist[idx - 1u], waterDist[idx - static_cast<std::size_t>(w)]);
            waterDist[idx] = (d < 254u) ? static_cast<std::uint8_t>(d + 1u) : 254u;
        }
    }
    for (int y = h - 2; y >= 1; --y) {
        for (int x = w - 2; x >= 1; --x) {
            const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            if (!waterDist[idx]) continue;
            std::uint8_t d = std::min<std::uint8_t>(waterDist[idx + 1u], waterDist[idx + static_cast<std::size_t>(w)]);
            if (d + 1u < waterDist[idx]) waterDist[idx] = static_cast<std::uint8_t>(d + 1u);
        }
    }

    // 3. Build crisp 6-pixel downward-right directional AO map from structural edges (cliffs/walls/rocks).
    std::vector<std::uint8_t> ao(n, 0u);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            if (!edge[idx]) continue;
            for (int dy = 1; dy <= 6; ++dy) {
                const int py = y + dy;
                if (py >= h) break;
                const int px = x + dy / 2;
                if (px >= w) break;
                const std::size_t dst = static_cast<std::size_t>(py) * static_cast<std::size_t>(w) + static_cast<std::size_t>(px);
                const std::uint8_t v = static_cast<std::uint8_t>((7 - dy) * 6); // 36..6
                if (v > ao[dst]) ao[dst] = v;
            }
        }
    }

    // 4. Sculpt terrain materials: dirt grit, grass seam moss, cliff rock strata, cobble bevels,
    //    water shallow-to-deep gradients, foam rims, and grounded AO.
    for (int y = 1; y < h - 1; ++y) {
        const float wave = std::sin(static_cast<float>(y) * 0.047f) * 0.6f;
        for (int x = 1; x < w - 1; ++x) {
            const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            Color c = ground.pixel[idx];
            if (c == 0u) continue;

            const int r = static_cast<int>((c >> 16) & 255u);
            const int g = static_cast<int>((c >> 8) & 255u);
            const int b = static_cast<int>(c & 255u);

            const std::uint32_t h1 = hash2(x / 3, y / 3);
            const int grit = static_cast<int>(h1 % 7u) - 3;
            const bool isDirt = isWarmDirt(c);
            const bool isGrass = isGrassColor(c);
            const bool isWater = isWaterColor(c);
            const bool isCobble = isCobbleColor(c);
            const bool isPathBrown = (r >= 95 && r <= 185 && g >= 78 && g <= 150 && b >= 62 && b <= 125 && r >= g && g >= b);

            if (isDirt && !isBridge65) {
                // Detect vertical rock cliff faces (smooth warm tan walls directly beneath grass or rock overhang).
                const bool cliffWall = (y > 4 && (isGrassColor(original.pixel[idx - static_cast<std::size_t>(w) * 3u]) ||
                                                  isWarmDirt(original.pixel[idx - static_cast<std::size_t>(w) * 2u])) &&
                                        std::abs(r - 190) < 55 && g > 125 && b < 165);
                if (cliffWall && y > 6) {
                    const float strata = std::sin(static_cast<float>(y) * 0.34f + std::sin(static_cast<float>(x) * 0.08f) * 1.4f) * 6.0f;
                    const int crack = ((hash2(x / 2, y / 6) & 63u) == 0u) ? -14 : 0;
                    const int d = static_cast<int>(strata) + grit + crack;
                    c = addRgb(c, d, d * 4 / 5, d * 2 / 3);
                } else {
                    const float dapple = std::sin(static_cast<float>(x) * 0.031f + wave) * 6.0f;
                    const int speck = ((hash2(x, y) & 127u) == 0u) ? -14 : (grit * 2);
                    const int d = static_cast<int>(dapple) + speck;
                    c = addRgb(c, d, d * 4 / 5, d / 2);
                }
            } else if (isPathBrown) {
                // Forest dirt paths (Map 71): damp earth tones, tiny pebbles, mossy grass borders!
                const Color n1 = original.pixel[idx - 1u];
                const Color n2 = original.pixel[idx + 1u];
                const Color n3 = original.pixel[idx - static_cast<std::size_t>(w)];
                const Color n4 = original.pixel[idx + static_cast<std::size_t>(w)];
                const bool nearGrass = isGrassColor(n1) || isGrassColor(n2) || isGrassColor(n3) || isGrassColor(n4);
                const float patch = std::sin(static_cast<float>(x) * 0.055f + static_cast<float>(y) * 0.041f) * 7.0f;
                const int pebble = ((hash2(x, y) & 95u) == 0u) ? 14 : (((hash2(x, y) & 95u) == 1u) ? -12 : grit);
                c = addRgb(c, static_cast<int>(patch) + pebble, static_cast<int>(patch * 0.9f) + pebble, static_cast<int>(patch * 0.7f) + pebble / 2);
                if (nearGrass) {
                    c = mixRgb(c, 0xFF3E6846u, 52);
                }
            } else if (isCobble) {
                // Tactile beveled stone plaza (Map 2 Tazmily Square, inspired by DQ3 HD-2D ref #2!).
                const Color up = original.pixel[idx - static_cast<std::size_t>(w)];
                const Color dn = original.pixel[idx + static_cast<std::size_t>(w)];
                const Color lt = original.pixel[idx - 1u];
                const Color rt = original.pixel[idx + 1u];
                const bool mortarUp = luma(up) < luma(c) - 10;
                const bool mortarDn = luma(dn) < luma(c) - 10;
                const bool mortarLt = luma(lt) < luma(c) - 10;
                const bool mortarRt = luma(rt) < luma(c) - 10;
                int d = static_cast<int>(hash2(x / 5, y / 4) % 11u) - 5 - 6;
                if (mortarUp || mortarLt) d += 18; // Crisp sunlit upper-left bevel catchlight!
                if (mortarDn || mortarRt) d -= 20; // Recessed lower-right mortar shadow!
                c = addRgb(c, d - 3, d - 2, d + 1);
                if (isGrassColor(up) || isGrassColor(dn) || isGrassColor(lt) || isGrassColor(rt)) {
                    c = mixRgb(c, 0xFF4A7E54u, 72); // Soft mossy edge blending against well grass!
                }
            } else if (isGrass) {
                const Color n1 = ground.pixel[idx - 1u];
                const Color n2 = ground.pixel[idx + 1u];
                const Color n3 = ground.pixel[idx - static_cast<std::size_t>(w)];
                const Color n4 = ground.pixel[idx + static_cast<std::size_t>(w)];
                if (isWarmDirt(n1) || isWarmDirt(n2) || isWarmDirt(n3) || isWarmDirt(n4)) {
                    c = addRgb(c, -12, -16, -12);
                } else {
                    const float patch = std::sin(static_cast<float>(x) * 0.025f + wave) * 5.0f;
                    const int d = static_cast<int>(patch) + grit;
                    c = addRgb(c, d / 2, d, -d / 4);
                }
            } else if (isWater) {
                if (isBridge65) {
                    // Preserve bridge65.hpp's unified river depth, cast shadows & pier reflections
                    // without turquoise beach-halo washout or 45-degree diagonal striping.
                    const float fx = static_cast<float>(x);
                    const float fy = static_cast<float>(y);
                    const float cur = std::sin(fy * 0.20f + std::sin(fx * 0.024f) * 1.35f) * 2.8f +
                                      std::cos(fy * 0.095f - fx * 0.015f) * 1.6f;
                    const int sw = static_cast<int>(std::round(cur));
                    c = addRgb(c, sw / 3, sw * 2 / 3, sw);
                } else {
                    // Replace rectangular water swatches with continuous depth shading
                    // and preserve smooth shadow bands directly beneath bridges.
                    if ((mapId == 1 || mapId == 3) && (c == 0xff299cf6u || c == 0xff2083deu)) {
                        c = 0xff2796edu;
                        if (mapId == 3 && x >= 178 && x <= 254 && y >= 378 && y < 520) {
                            const int sh = std::clamp(std::min(y - 378, 520 - y), 0, 19);
                            c = addRgb(c, -sh / 2, -sh * 2, -sh);
                        }
                    } else if (mapId == 44 && (c == 0xff299cf6u || c == 0xff2083deu)) {
                        c = 0xff2796edu;
                        if (x >= 686 && x <= 802 && y >= 152 && y < 208) {
                            const float t = 1.0f - static_cast<float>(y - 152) / 56.0f;
                            c = mixRgb(c, 0xFF0E2C5Cu, static_cast<int>(t * t * 76.0f));
                        }
                    }
                    // Depth gradient: luminous shallow turquoise along banks -> rich deep cerulean center.
                    const int wd = static_cast<int>(waterDist[idx]);
                    const float depthT = std::clamp(static_cast<float>(wd) / 22.0f, 0.0f, 1.0f);
                    c = mixRgb(mixRgb(c, 0xFF68D6F0u, 76), mixRgb(c, 0xFF165BA4u, 72), static_cast<int>(depthT * 256.0f));
                    // Natural horizontal-flowing river/lake swells (replaces diagonal zebra sine stripes).
                    const float fx = static_cast<float>(x);
                    const float fy = static_cast<float>(y);
                    const float rip = std::sin(fy * 0.21f + std::sin(fx * 0.032f) * 1.35f) * 3.8f +
                                      std::cos(fy * 0.095f - fx * 0.021f) * 2.4f;
                    c = addRgb(c, static_cast<int>(rip / 3.0f), static_cast<int>(rip * 0.8f), static_cast<int>(rip));
                    if (shore[idx]) {
                        c = mixRgb(c, 0xFFEAF8FFu, 96); // Crisp refined shoreline foam crest.
                    } else if (wd <= 3) {
                        c = mixRgb(c, 0xFFC2ECFCu, 32);
                    }
                }
            }

            // Grounded cool-indigo contact AO beneath cliffs, walls, and water banks.
            const int aoAmt = ao[idx];
            if (aoAmt > 0) {
                c = mixRgb(c, isWater ? 0xFF0E2C54u : 0xFF1C2038u, isWater ? aoAmt : (aoAmt * 2));
            }
            ground.pixel[idx] = c;
        }
    }

    // 5. Extrude a solid 3D rocky cliff-face lip downward wherever a plateau drops into
    //    transparent valley void (Map 21 floating/mesa edge overlooking the alpine gorge!).
    for (int y = h - 2; y >= 1; --y) {
        for (int x = 1; x < w - 1; ++x) {
            const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            if (!cliffRim[idx]) continue;
            const int lipH = 12 + static_cast<int>(hash2(x / 4, y / 4) % 5u);
            for (int dy = 1; dy <= lipH; ++dy) {
                const int py = y + dy;
                if (py >= h) break;
                const std::size_t dst = static_cast<std::size_t>(py) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
                if (ground.pixel[dst] != 0u) break;
                const float yn = static_cast<float>(dy) / static_cast<float>(lipH);
                const int strata = static_cast<int>(std::sin(static_cast<float>(dy) * 1.15f + static_cast<float>(x) * 0.14f) * 12.0f);
                const int cr = (hash2(x / 3, dy / 3) & 15u) == 0u ? -18 : 0;
                Color rock = (dy == 1) ? 0xFF42342Cu
                           : (dy == lipH) ? 0xFF28303Cu
                           : addRgb(mixRgb(0xFF9E6E46u, 0xFF3E404Cu, static_cast<int>(yn * 180.0f)), strata + cr, strata * 3 / 4 + cr, strata / 2 + cr);
                ground.pixel[dst] = rock;
            }
        }
    }
}

// Adds subtle DQ3-style sculpted upper-left sunlit rim catchlight & cool lower shade
// to lifted outdoor scenery cards (trees, roofs, fences, rocks) without altering silhouettes.
inline void sculptSurface(Image& art, bool isFoliage) {
    const int w = art.w;
    const int h = art.h;
    if (w < 8 || h < 8) return;

    for (int y = 0; y < h; ++y) {
        const float vNorm = static_cast<float>(y) / static_cast<float>(h);
        for (int x = 0; x < w; ++x) {
            const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            const Color c = art.pixel[idx];
            if (c == 0u) continue;
            const int r = static_cast<int>((c >> 16) & 255u);
            const int g = static_cast<int>((c >> 8) & 255u);
            const int b = static_cast<int>(c & 255u);
            if (r < 42 && g < 42 && b < 42) continue; // Keep crisp dark outlines pure!

            // Soft sunlit crown rim when near the top/left exposed silhouette.
            const bool openUp = (y == 0) || (art.pixel[idx - static_cast<std::size_t>(w)] == 0u);
            const bool openUp2 = (y <= 1) || (art.pixel[idx - static_cast<std::size_t>(w) * 2u] == 0u);
            const bool openLeft = (x == 0) || (art.pixel[idx - 1u] == 0u);

            int dr = 0, dg = 0, db = 0;
            if (openUp || (openUp2 && isFoliage) || (openLeft && vNorm < 0.55f)) {
                dr += isFoliage ? 14 : 10;
                dg += isFoliage ? 16 : 8;
                db += isFoliage ? 4 : 3;
            }
            if (vNorm > 0.62f) {
                const int depth = static_cast<int>((vNorm - 0.62f) * (isFoliage ? 42.0f : 26.0f));
                dr -= depth;
                dg -= depth * 4 / 5;
                db -= depth / 3; // Slightly cooler shadow underside.
            }
            if (dr != 0 || dg != 0 || db != 0) {
                art.pixel[idx] = addRgb(c, dr, dg, db);
            }
        }
    }
}

// Fast reusable per-frame multi-layered sky buffer (half-res clouds/cirrus with bilinear
// upsampling, exact full-res mountain silhouettes, stars & moon glow).
// Eliminates per-pixel sin/cos/fmod overhead on sky-heavy fields like Map 68 & Map 69.
struct SkyLayer {
    int w = 0, h = 0, cw = 0, ch = 0, light = -1;
    float lastTime = -1e9f, lastCamX = -1e9f;
    Color top = 0, mid = 0, hor = 0;
    Color cloud = 0, cloudShade = 0, mtnFar = 0, mtnNear = 0;
    Color mtnFarMix = 0, mtnNearMix = 0;
    std::vector<Color> bgRow;
    std::vector<float> r1, r2;
    std::vector<std::uint8_t> cirrusA;
    std::vector<std::uint8_t> cloudMask;
    std::vector<std::uint8_t> cloudShd;
    std::vector<float> maskF, shdSum, shdW;

    void prepare(int width, int height, int l, float time, float camX) {
        if (width <= 0 || height <= 0) return;
        if (w == width && h == height && light == l &&
            std::abs(lastTime - time) < 1e-4f && std::abs(lastCamX - camX) < 1e-3f) {
            return;
        }
        w = width; h = height; light = l; lastTime = time; lastCamX = camX;
        cw = std::max(2, (w + 3) / 4);
        ch = std::max(2, ((h / 2) + 7) / 4);

        top = 0xFF3E84DBu; mid = 0xFF88C4F2u; hor = 0xFFDCEEF8u;
        cloud = 0xFFFFFDF6u; cloudShade = 0xFFB8D6EEu;
        mtnFar = 0xFF7CA4C4u; mtnNear = 0xFF4C806Cu;
        if (light == 1) {
            top = 0xFF465A96u; mid = 0xFFD08C6Au; hor = 0xFFFCD8A0u;
            cloud = 0xFFFFECD0u; cloudShade = 0xFFB8888Au;
            mtnFar = 0xFF887292u; mtnNear = 0xFF566258u;
        } else if (light == 2) {
            top = 0xFF0A1126u; mid = 0xFF1A2D54u; hor = 0xFF334E7Eu;
            cloud = 0xFF4E6894u; cloudShade = 0xFF223458u;
            mtnFar = 0xFF1E2F54u; mtnNear = 0xFF14243Cu;
        }
        mtnFarMix = mixRgb(mtnFar, hor, 72);
        mtnNearMix = mixRgb(mtnNear, hor, 26);

        const float invW = 1.0f / static_cast<float>(std::max(1, w));
        const float invH = 1.0f / static_cast<float>(std::max(1, h));

        bgRow.resize(static_cast<std::size_t>(h));
        for (int py = 0; py < h; ++py) {
            const float v = static_cast<float>(py) * invH;
            bgRow[static_cast<std::size_t>(py)] = (v < 0.45f)
                ? mixRgb(top, mid, static_cast<int>((v / 0.45f) * 256.0f))
                : mixRgb(mid, hor, static_cast<int>(std::min(1.0f, (v - 0.45f) / 0.45f) * 256.0f));
        }

        r1.resize(static_cast<std::size_t>(w));
        r2.resize(static_cast<std::size_t>(w));
        const float fh = static_cast<float>(h);
        for (int px = 0; px < w; ++px) {
            const float u = static_cast<float>(px) * invW;
            r1[static_cast<std::size_t>(px)] = (0.56f - (std::sin(u * 9.0f + camX * 0.001f) * 0.08f +
                                                         std::sin(u * 23.0f + 1.3f) * 0.03f)) * fh;
            r2[static_cast<std::size_t>(px)] = (0.65f - (std::sin(u * 13.0f + camX * 0.002f + 2.1f) * 0.06f +
                                                         std::sin(u * 31.0f + 0.7f) * 0.02f)) * fh;
        }

        const std::size_t cn = static_cast<std::size_t>(cw) * static_cast<std::size_t>(ch);
        cirrusA.assign(cn, 0u);
        cloudMask.assign(cn, 0u);
        cloudShd.assign(cn, 0u);
        maskF.assign(cn, 0.0f);
        shdSum.assign(cn, 0.0f);
        shdW.assign(cn, 0.0f);

        const float drift = camX * 0.00035f + time * 0.006f;
        const float invCW = 1.0f / static_cast<float>(cw);

        if (light != 2) {
            const int cyLo = std::max(0, static_cast<int>(0.08f * fh * 0.25f));
            const int cyHi = std::min(ch, static_cast<int>(0.28f * fh * 0.25f) + 1);
            for (int y = cyLo; y < cyHi; ++y) {
                const float v = static_cast<float>(y * 4) * invH;
                const float band = 1.0f - std::abs(v - 0.17f) / 0.10f;
                if (band <= 0.0f) continue;
                const std::size_t row = static_cast<std::size_t>(y) * static_cast<std::size_t>(cw);
                for (int x = 0; x < cw; ++x) {
                    const float u = static_cast<float>(x * 4) * invW;
                    const float cx1 = u * 4.5f + drift * 0.7f;
                    const float wisp = std::sin(cx1 * 2.3f + v * 14.0f) * 0.5f +
                                       std::sin(cx1 * 5.7f - v * 22.0f) * 0.5f;
                    const int wa = static_cast<int>(std::clamp((wisp - 0.15f) * band * 68.0f, 0.0f, 44.0f));
                    cirrusA[row + static_cast<std::size_t>(x)] = static_cast<std::uint8_t>(wa);
                }
            }
        }

        static constexpr float kCloudCenters[7][4] = {
            {0.08f, 0.38f, 0.13f, 0.11f},
            {0.23f, 0.35f, 0.16f, 0.14f},
            {0.40f, 0.40f, 0.14f, 0.10f},
            {0.56f, 0.33f, 0.18f, 0.15f},
            {0.72f, 0.39f, 0.15f, 0.11f},
            {0.86f, 0.35f, 0.15f, 0.13f},
            {1.02f, 0.38f, 0.13f, 0.11f},
        };
        const int maxVRow = std::min(ch, static_cast<int>(0.50f * fh * 0.25f) + 1);
        for (int ci = 0; ci < 7; ++ci) {
            float ox = std::fmod(kCloudCenters[ci][0] - drift * (0.65f + 0.08f * (ci & 3)), 1.24f);
            if (ox < -0.12f) ox += 1.24f;
            ox -= 0.06f;
            const float oy = kCloudCenters[ci][1];
            const float rx = kCloudCenters[ci][2];
            const float ry = kCloudCenters[ci][3];
            const float invRx = 1.0f / rx;
            const float invRy = 1.0f / ry;
            const float ph1 = static_cast<float>(ci) * 1.9f;
            const float ph2 = static_cast<float>(ci) * 0.7f;

            const int xLo = std::max(0, static_cast<int>(std::floor((ox - 1.35f * rx) * static_cast<float>(cw))));
            const int xHi = std::min(cw, static_cast<int>(std::ceil((ox + 1.35f * rx) * static_cast<float>(cw))) + 1);
            const int yLo = std::max(0, static_cast<int>(std::floor((oy - 1.35f * ry) * fh * 0.25f)));
            const int yHi = std::min(maxVRow, static_cast<int>(std::ceil((oy + 0.72f * ry) * fh * 0.25f)) + 1);
            if (xLo >= xHi || yLo >= yHi) continue;

            for (int y = yLo; y < yHi; ++y) {
                const float v = static_cast<float>(y * 4) * invH;
                const float dy = (v - oy) * invRy;
                if (dy < -1.35f || dy > 0.72f) continue;
                const float botFade = std::clamp((0.72f - dy) / 0.42f, 0.0f, 1.0f);
                const float bfSmooth = botFade * botFade * (3.0f - 2.0f * botFade);
                const float localShade = std::clamp((dy + 0.55f) / 1.15f, 0.0f, 1.0f);
                const std::size_t row = static_cast<std::size_t>(y) * static_cast<std::size_t>(cw);
                for (int x = xLo; x < xHi; ++x) {
                    const float u = static_cast<float>(x) * invCW;
                    const float dx = (u - ox) * invRx;
                    if (std::abs(dx) > 1.35f) continue;
                    const float lobe = 0.20f * std::sin(dx * 3.1f + ph1) +
                                       0.10f * std::cos(dx * 6.3f - ph2);
                    const float dyAdj = dy - lobe * 0.5f;
                    const float d2 = dx * dx + dyAdj * dyAdj;
                    if (d2 < 1.0f) {
                        const float edge = std::clamp((1.0f - d2) * 1.9f, 0.0f, 1.0f) * bfSmooth;
                        const std::size_t idx = row + static_cast<std::size_t>(x);
                        maskF[idx] = 1.0f - (1.0f - maskF[idx]) * (1.0f - edge);
                        shdSum[idx] += localShade * edge;
                        shdW[idx] += edge;
                    }
                }
            }
        }
        const float cloudOpacity = (light == 2) ? 78.0f : 196.0f;
        for (std::size_t i = 0; i < cn; ++i) {
            if (maskF[i] > 0.01f) {
                cloudMask[i] = static_cast<std::uint8_t>(std::clamp(maskF[i] * cloudOpacity, 0.0f, 255.0f));
                const float shadeT = (shdW[i] > 0.001f) ? (shdSum[i] / shdW[i]) : 0.0f;
                cloudShd[i] = static_cast<std::uint8_t>(std::clamp(shadeT * shadeT * 175.0f, 0.0f, 255.0f));
            }
        }
    }

    Color sample(int px, int py) const {
        if (w <= 0 || h <= 0) return 0xFF3E84DBu;
        const int cy = std::clamp(py, 0, h - 1);
        const int cx = std::clamp(px, 0, w - 1);
        Color c = bgRow[static_cast<std::size_t>(cy)];

        if (light == 2 && cy * 2 < h) {
            const std::uint32_t s = hash2(cx + static_cast<int>(lastCamX * 0.05f), cy);
            if ((s & 0x3FFu) == 0u) c = mixRgb(c, 0xFFD8E8FFu, 210);
            const float u = static_cast<float>(cx) / static_cast<float>(w);
            const float v = static_cast<float>(cy) / static_cast<float>(h);
            const float mx = (u - 0.78f) * 4.0f;
            const float my = (v - 0.22f) * 4.0f;
            const float md = mx * mx + my * my;
            if (md < 1.0f) c = screenBlend(c, 0xFF9AC0F0u, static_cast<int>((1.0f - md) * (1.0f - md) * 110.0f));
        }

        const int hy = cy >> 2;
        if (hy < ch) {
            const int hx = std::min(cw - 1, cx >> 2);
            const int hx1 = std::min(cw - 1, hx + 1);
            const int hy1 = std::min(ch - 1, hy + 1);
            const int wx = (cx & 3) * 64;
            const int wy = (cy & 3) * 64;
            const std::size_t r0 = static_cast<std::size_t>(hy) * static_cast<std::size_t>(cw);
            const std::size_t r1i = static_cast<std::size_t>(hy1) * static_cast<std::size_t>(cw);
            auto bilerpU8 = [&](const std::vector<std::uint8_t>& buf) -> int {
                const int a = buf[r0 + static_cast<std::size_t>(hx)];
                if (wx == 0 && wy == 0) return a;
                const int b = buf[r0 + static_cast<std::size_t>(hx1)];
                const int cc = buf[r1i + static_cast<std::size_t>(hx)];
                const int d = buf[r1i + static_cast<std::size_t>(hx1)];
                if ((a | b | cc | d) == 0) return 0;
                const int t0 = a + (((b - a) * wx) >> 8);
                const int t1 = cc + (((d - cc) * wx) >> 8);
                return t0 + (((t1 - t0) * wy) >> 8);
            };
            const int wa = bilerpU8(cirrusA);
            if (wa > 0) c = mixRgb(c, cloud, wa);
            const int cm = bilerpU8(cloudMask);
            if (cm > 0) {
                const int cs = bilerpU8(cloudShd);
                c = mixRgb(c, mixRgb(cloud, cloudShade, cs), cm);
            }
        }

        const float fy = static_cast<float>(cy);
        const float rv1 = r1[static_cast<std::size_t>(cx)];
        if (fy > rv1) {
            const float hFade = std::clamp((fy - rv1) * (4.0f / static_cast<float>(h)), 0.0f, 1.0f);
            c = mixRgb(mtnFarMix, mtnNear, static_cast<int>(hFade * 110.0f));
        }
        if (fy > r2[static_cast<std::size_t>(cx)]) {
            c = mtnNearMix;
        }
        return c;
    }
};

// Painterly multi-layered sky, drifting sunlit clouds, and hazy mountain ridges shown
// whenever an outdoor camera looks past the northern edge of a map.
inline Color skyHorizon(int px, int py, int w, int h, int light, float time, float camX) {
    const float u = static_cast<float>(px) / static_cast<float>(std::max(1, w));
    const float v = static_cast<float>(py) / static_cast<float>(std::max(1, h));

    Color top = 0xFF3E84DBu, mid = 0xFF88C4F2u, hor = 0xFFDCEEF8u;
    Color cloud = 0xFFFFFDF6u, cloudShade = 0xFFB8D6EEu;
    Color mtnFar = 0xFF7CA4C4u, mtnNear = 0xFF4C806Cu;
    if (light == 1) {
        top = 0xFF465A96u; mid = 0xFFD08C6Au; hor = 0xFFFCD8A0u;
        cloud = 0xFFFFECD0u; cloudShade = 0xFFB8888Au;
        mtnFar = 0xFF887292u; mtnNear = 0xFF566258u;
    } else if (light == 2) {
        top = 0xFF0A1126u; mid = 0xFF1A2D54u; hor = 0xFF334E7Eu;
        cloud = 0xFF4E6894u; cloudShade = 0xFF223458u;
        mtnFar = 0xFF1E2F54u; mtnNear = 0xFF14243Cu;
    }

    Color c = (v < 0.45f)
        ? mixRgb(top, mid, static_cast<int>((v / 0.45f) * 256.0f))
        : mixRgb(mid, hor, static_cast<int>(std::min(1.0f, (v - 0.45f) / 0.45f) * 256.0f));

    // Subtle stars & soft moon glow on moonlit sky.
    if (light == 2 && v < 0.50f) {
        const std::uint32_t s = hash2(px + static_cast<int>(camX * 0.05f), py);
        if ((s & 0x3FFu) == 0u) {
            c = mixRgb(c, 0xFFD8E8FFu, 210);
        }
        const float mx = (u - 0.78f) * 4.0f;
        const float my = (v - 0.22f) * 4.0f;
        const float md = mx * mx + my * my;
        if (md < 1.0f) {
            c = screenBlend(c, 0xFF9AC0F0u, static_cast<int>((1.0f - md) * (1.0f - md) * 110.0f));
        }
    }

    // Layered painterly cumulus puffs & faint high cirrus streaks drifting slowly across the sky.
    const float drift = camX * 0.00035f + time * 0.006f;
    // Soft high wispy cirrus band (day & sunset only).
    if (light != 2 && v > 0.08f && v < 0.28f) {
        const float cx1 = u * 4.5f + drift * 0.7f;
        const float wisp = std::sin(cx1 * 2.3f + v * 14.0f) * 0.5f + std::sin(cx1 * 5.7f - v * 22.0f) * 0.5f;
        const float band = 1.0f - std::abs(v - 0.17f) / 0.10f;
        const int wa = static_cast<int>(std::clamp((wisp - 0.15f) * band * 68.0f, 0.0f, 44.0f));
        if (wa > 0) c = mixRgb(c, cloud, wa);
    }
    // Overlapping rounded cumulus domes with sunlit crowns and gentle cool/lavender bellies.
    static constexpr float kCloudCenters[7][4] = {
        {0.08f, 0.38f, 0.13f, 0.11f},
        {0.23f, 0.35f, 0.16f, 0.14f},
        {0.40f, 0.40f, 0.14f, 0.10f},
        {0.56f, 0.33f, 0.18f, 0.15f},
        {0.72f, 0.39f, 0.15f, 0.11f},
        {0.86f, 0.35f, 0.15f, 0.13f},
        {1.02f, 0.38f, 0.13f, 0.11f},
    };
    float cloudMask = 0.0f;
    float cloudShadeSum = 0.0f;
    float cloudW = 0.0f;
    for (int ci = 0; ci < 7; ++ci) {
        float ox = std::fmod(kCloudCenters[ci][0] - drift * (0.65f + 0.08f * (ci & 3)), 1.24f);
        if (ox < -0.12f) ox += 1.24f;
        ox -= 0.06f;
        const float oy = kCloudCenters[ci][1];
        const float rx = kCloudCenters[ci][2];
        const float ry = kCloudCenters[ci][3];
        const float dx = (u - ox) / rx;
        const float dy = (v - oy) / ry;
        if (std::abs(dx) > 1.35f || dy < -1.35f || dy > 0.72f) continue;
        // Soft belly fade and smooth sub-lobes avoid clipped overlap seams.
        const float lobe = 0.20f * std::sin(dx * 3.1f + static_cast<float>(ci) * 1.9f) +
                           0.10f * std::cos(dx * 6.3f - static_cast<float>(ci) * 0.7f);
        const float d2 = dx * dx + (dy - lobe * 0.5f) * (dy - lobe * 0.5f);
        if (d2 < 1.0f) {
            const float botFade = std::clamp((0.72f - dy) / 0.42f, 0.0f, 1.0f);
            const float edge = std::clamp((1.0f - d2) * 1.9f, 0.0f, 1.0f) * botFade * botFade * (3.0f - 2.0f * botFade);
            const float localShade = std::clamp((dy + 0.55f) / 1.15f, 0.0f, 1.0f);
            cloudMask = 1.0f - (1.0f - cloudMask) * (1.0f - edge);
            cloudShadeSum += localShade * edge;
            cloudW += edge;
        }
    }
    if (cloudMask > 0.01f && v < 0.50f) {
        const float shadeT = (cloudW > 0.001f) ? (cloudShadeSum / cloudW) : 0.0f;
        const Color cc = mixRgb(cloud, cloudShade, static_cast<int>(shadeT * shadeT * 175.0f));
        const int a = static_cast<int>(cloudMask * (light == 2 ? 78.0f : 196.0f));
        c = mixRgb(c, cc, a);
    }

    // Distant layered mountain ridges fading into horizon mist.
    const float r1 = 0.56f - (std::sin(u * 9.0f + camX * 0.001f) * 0.08f +
                              std::sin(u * 23.0f + 1.3f) * 0.03f);
    if (v > r1) {
        const float hFade = std::clamp((v - r1) * 4.0f, 0.0f, 1.0f);
        c = mixRgb(mixRgb(mtnFar, hor, 72), mtnNear, static_cast<int>(hFade * 110.0f));
    }
    const float r2 = 0.65f - (std::sin(u * 13.0f + camX * 0.002f + 2.1f) * 0.06f +
                              std::sin(u * 31.0f + 0.7f) * 0.02f);
    if (v > r2) {
        c = mixRgb(mtnNear, hor, 26);
    }
    return c;
}

// Fast tilt-shift depth-of-field blur applied to the ground plane BEFORE drawing crisp
// upright actors/scenery so characters stay 100% razor-sharp while distant terrain softens.
// res is the number of output pixels per 540-line pixel; radii follow it.
inline void applyTiltShift(Image& frame, std::vector<Color>& scratch, int res) {
    const int w = frame.w;
    const int h = frame.h;
    if (w <= 8 || h <= 16) return;
    scratch.resize(frame.pixel.size());

    auto blurRow = [&](int y, int radius) {
        const std::size_t row = static_cast<std::size_t>(y) * static_cast<std::size_t>(w);
        int sumR = 0, sumG = 0, sumB = 0;
        const int span = radius * 2 + 1;
        for (int k = -radius; k <= radius; ++k) {
            const Color c = frame.pixel[row + static_cast<std::size_t>(std::clamp(k, 0, w - 1))];
            sumR += static_cast<int>((c >> 16) & 255u);
            sumG += static_cast<int>((c >> 8) & 255u);
            sumB += static_cast<int>(c & 255u);
        }
        for (int x = 0; x < w; ++x) {
            scratch[row + static_cast<std::size_t>(x)] = clampRgb(sumR / span, sumG / span, sumB / span);
            const Color outC = frame.pixel[row + static_cast<std::size_t>(std::clamp(x - radius, 0, w - 1))];
            const Color inC  = frame.pixel[row + static_cast<std::size_t>(std::clamp(x + radius + 1, 0, w - 1))];
            sumR += static_cast<int>((inC >> 16) & 255u) - static_cast<int>((outC >> 16) & 255u);
            sumG += static_cast<int>((inC >> 8) & 255u) - static_cast<int>((outC >> 8) & 255u);
            sumB += static_cast<int>(inC & 255u) - static_cast<int>(outC & 255u);
        }
    };

    const int topEnd = (h * 30) / 100;
    const int botStart = (h * 78) / 100;
    scratch = frame.pixel;

    parallel::rows(topEnd, [&](int from, int to) {
        for (int y = from; y < to; ++y) {
            const float t = 1.0f - static_cast<float>(y) / static_cast<float>(topEnd);
            blurRow(y, res * (t > 0.65f ? 3 : (t > 0.30f ? 2 : 1)));
        }
    });
    parallel::rows(h - botStart, [&](int from, int to) {
        for (int y = botStart + from; y < botStart + to; ++y) {
            const float t = static_cast<float>(y - botStart) / static_cast<float>(std::max(1, h - botStart));
            blurRow(y, res * (t > 0.55f ? 2 : 1));
        }
    });

    // Fast O(W*H) vertical running-sum blend weighted by distance from the sharp focus band.
    auto blendVertRange = [&](int yStart, int yEnd, int radius, auto alphaFn) {
        if (yStart >= yEnd) return;
        const int span = radius * 2 + 1;
        parallel::rows(w, [&](int from, int to) {
        for (int x = from; x < to; ++x) {
            int sumR = 0, sumG = 0, sumB = 0;
            for (int k = -radius; k <= radius; ++k) {
                const int sy = std::clamp(yStart + k, 0, h - 1);
                const Color c = scratch[static_cast<std::size_t>(sy) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)];
                sumR += static_cast<int>((c >> 16) & 255u);
                sumG += static_cast<int>((c >> 8) & 255u);
                sumB += static_cast<int>(c & 255u);
            }
            for (int y = yStart; y < yEnd; ++y) {
                const int a = alphaFn(y);
                if (a > 0) {
                    const std::size_t dst = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
                    const Color blurred = clampRgb(sumR / span, sumG / span, sumB / span);
                    frame.pixel[dst] = mixRgb(frame.pixel[dst], blurred, a);
                }
                const int outY = std::clamp(y - radius, 0, h - 1);
                const int inY  = std::clamp(y + radius + 1, 0, h - 1);
                const Color outC = scratch[static_cast<std::size_t>(outY) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)];
                const Color inC  = scratch[static_cast<std::size_t>(inY) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)];
                sumR += static_cast<int>((inC >> 16) & 255u) - static_cast<int>((outC >> 16) & 255u);
                sumG += static_cast<int>((inC >> 8) & 255u) - static_cast<int>((outC >> 8) & 255u);
                sumB += static_cast<int>(inC & 255u) - static_cast<int>(outC & 255u);
            }
        }
        });
    };

    const int topMid = static_cast<int>(std::floor(static_cast<float>(topEnd) * 0.35f));
    blendVertRange(0, topMid, 2 * res, [&](int y) {
        const float t = 1.0f - static_cast<float>(y) / static_cast<float>(topEnd);
        return std::min(220, static_cast<int>(t * t * 180.0f) + static_cast<int>(t * 60.0f));
    });
    blendVertRange(topMid, topEnd, res, [&](int y) {
        const float t = 1.0f - static_cast<float>(y) / static_cast<float>(topEnd);
        return std::min(220, static_cast<int>(t * t * 180.0f) + static_cast<int>(t * 60.0f));
    });
    blendVertRange(botStart, h, res, [&](int y) {
        const float t = static_cast<float>(y - botStart) / static_cast<float>(std::max(1, h - botStart));
        return static_cast<int>(t * t * 140.0f);
    });
}

// Animated sunlit/moonlit water sparkles matching the projected terrain coordinates.
template <class SampleGroundFn>
inline void waterSparkles(Image& frame, int light, float time, int res, SampleGroundFn isWaterAtScreen) {
    if (look::style() == look::original) return;
    const Color glint = (light == 2) ? 0xFFCBE4FFu : (light == 1 ? 0xFFFFF0C4u : 0xFFFFFFFFu);
    const int baseA = (light == 2) ? 148 : 196;
    const int fw = frame.w / res, fh = frame.h / res;
    auto glow = [&](int x, int y, int a) {
        for (int j = y * res; j < (y + 1) * res; ++j)
            for (int i = x * res; i < (x + 1) * res; ++i)
                frame.put(i, j, screenBlend(frame.get(i, j), glint, a));
    };
    for (int y = 6; y < fh - 6; y += 6) {
        for (int x = 8; x < fw - 8; x += 12) {
            const std::uint32_t h = hash2(x / 12, y / 6);
            if ((h & 7u) != 0u) continue;
            const int px = x + static_cast<int>((h >> 3) % 7u) - 3;
            const int py = y + static_cast<int>((h >> 6) % 5u) - 2;
            if (!isWaterAtScreen(px * res, py * res)) continue;
            const float phase = static_cast<float>((h >> 9) & 255u) * 0.0246f;
            const float pulse = std::sin(time * (1.8f + static_cast<float>((h >> 17) & 7u) * 0.25f) + phase);
            if (pulse < 0.55f) continue;
            const int a = static_cast<int>(((pulse - 0.55f) / 0.45f) * static_cast<float>(baseA));
            const int span = pulse > 0.85f ? 3 : 2;
            for (int dx = -span; dx <= span; ++dx) {
                const int ux = px + dx;
                if (static_cast<unsigned>(ux) >= static_cast<unsigned>(fw)) continue;
                // Protect cliffs, towers, cables, hangers, railings, piers, and coral from sparkle bleed.
                if (dx != 0 && !isWaterAtScreen(ux * res, py * res)) continue;
                const int fall = (dx == 0) ? a : (a * (span + 1 - std::abs(dx))) / (span + 2);
                glow(ux, py, fall);
            }
            if (pulse > 0.88f) {
                for (int dy = -2; dy <= 2; ++dy) {
                    if (dy == 0) continue;
                    const int uy = py + dy;
                    if (static_cast<unsigned>(uy) >= static_cast<unsigned>(fh)) continue;
                    if (!isWaterAtScreen(px * res, uy * res)) continue;
                    glow(px, uy, a / 2);
                }
            }
        }
    }
}

// Quarter-resolution soft HD-2D bloom that lifts bright lamps, candles, sunlit roofs,
// highlights, and water sparkles with a gentle atmospheric glow.
struct BloomBuffers {
    int bw = 0, bh = 0;
    std::vector<int> r, g, b;
    std::vector<int> tr, tg, tb;

    void ensure(int w, int h) {
        if (bw == w && bh == h) return;
        bw = w; bh = h;
        const std::size_t n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
        r.assign(n, 0); g.assign(n, 0); b.assign(n, 0);
        tr.assign(n, 0); tg.assign(n, 0); tb.assign(n, 0);
    }
};

inline void applyBloom(Image& frame, int light, BloomBuffers& buf, int res) {
    const int w = frame.w;
    const int h = frame.h;
    const int cell = 4 * res;
    // Round up: a 675-line frame does not divide evenly.
    const int bw = std::max(1, (w + cell - 1) / cell);
    const int bh = std::max(1, (h + cell - 1) / cell);
    buf.ensure(bw, bh);

    // Threshold depends on lighting mood so lamps pop at night without washing daylight.
    const int thresh = (light == 2) ? 132 : (light == 1 ? 186 : 204);
    const int strength = (light == 2) ? 88 : (light == 1 ? 76 : 62);

    // 1. Bright-pass downsample 4x4 (2x2 stratified taps, identical after wide blur).
    parallel::rows(bh, [&](int from, int to) {
    for (int by = from; by < to; ++by) {
        for (int bx = 0; bx < bw; ++bx) {
            int sr = 0, sg = 0, sb = 0;
            for (int dy = 0; dy < cell; dy += cell / 2) {
                const int sy = std::min(h - 1, by * cell + dy);
                const std::size_t row = static_cast<std::size_t>(sy) * static_cast<std::size_t>(w);
                for (int dx = 0; dx < cell; dx += cell / 2) {
                    const int sx = std::min(w - 1, bx * cell + dx);
                    const Color c = frame.pixel[row + static_cast<std::size_t>(sx)];
                    const int cr = static_cast<int>((c >> 16) & 255u);
                    const int cg = static_cast<int>((c >> 8) & 255u);
                    const int cb = static_cast<int>(c & 255u);
                    const int lum = (77 * cr + 150 * cg + 29 * cb) >> 8;
                    if (lum > thresh) {
                        const int k = std::min(256, (lum - thresh) * 4);
                        sr += (cr * k) >> 8;
                        sg += (cg * k) >> 8;
                        sb += (cb * k) >> 8;
                    }
                }
            }
            const std::size_t idx = static_cast<std::size_t>(by) * static_cast<std::size_t>(bw) + static_cast<std::size_t>(bx);
            buf.r[idx] = sr >> 2;
            buf.g[idx] = sg >> 2;
            buf.b[idx] = sb >> 2;
        }
    }
    });

    // 2. Two-pass separable running-sum box blur for silky bloom.
    auto pass = [&](int radius) {
        const int span = radius * 2 + 1;
        for (int y = 0; y < bh; ++y) {
            const std::size_t row = static_cast<std::size_t>(y) * static_cast<std::size_t>(bw);
            int ar = 0, ag = 0, ab = 0;
            for (int k = -radius; k <= radius; ++k) {
                const std::size_t idx = row + static_cast<std::size_t>(std::clamp(k, 0, bw - 1));
                ar += buf.r[idx]; ag += buf.g[idx]; ab += buf.b[idx];
            }
            for (int x = 0; x < bw; ++x) {
                const std::size_t dst = row + static_cast<std::size_t>(x);
                buf.tr[dst] = ar / span; buf.tg[dst] = ag / span; buf.tb[dst] = ab / span;
                const std::size_t outIdx = row + static_cast<std::size_t>(std::clamp(x - radius, 0, bw - 1));
                const std::size_t inIdx  = row + static_cast<std::size_t>(std::clamp(x + radius + 1, 0, bw - 1));
                ar += buf.r[inIdx] - buf.r[outIdx];
                ag += buf.g[inIdx] - buf.g[outIdx];
                ab += buf.b[inIdx] - buf.b[outIdx];
            }
        }
        for (int x = 0; x < bw; ++x) {
            int ar = 0, ag = 0, ab = 0;
            for (int k = -radius; k <= radius; ++k) {
                const std::size_t idx = static_cast<std::size_t>(std::clamp(k, 0, bh - 1)) * static_cast<std::size_t>(bw) + static_cast<std::size_t>(x);
                ar += buf.tr[idx]; ag += buf.tg[idx]; ab += buf.tb[idx];
            }
            for (int y = 0; y < bh; ++y) {
                const std::size_t dst = static_cast<std::size_t>(y) * static_cast<std::size_t>(bw) + static_cast<std::size_t>(x);
                buf.r[dst] = ar / span; buf.g[dst] = ag / span; buf.b[dst] = ab / span;
                const std::size_t outIdx = static_cast<std::size_t>(std::clamp(y - radius, 0, bh - 1)) * static_cast<std::size_t>(bw) + static_cast<std::size_t>(x);
                const std::size_t inIdx  = static_cast<std::size_t>(std::clamp(y + radius + 1, 0, bh - 1)) * static_cast<std::size_t>(bw) + static_cast<std::size_t>(x);
                ar += buf.tr[inIdx] - buf.tr[outIdx];
                ag += buf.tg[inIdx] - buf.tg[outIdx];
                ab += buf.tb[inIdx] - buf.tb[outIdx];
            }
        }
    };
    pass(3);
    pass(2);

    // 3. Fast integer bilinear upsample + soft screen-blend onto main framebuffer.
    parallel::rows(h, [&](int from, int to) {
    for (int y = from; y < to; ++y) {
        const int y0 = y / cell;
        const int y1 = std::min(bh - 1, y0 + 1);
        const int wy = (y % cell) * 256 / cell;
        const int iwy = 256 - wy;
        const std::size_t row0 = static_cast<std::size_t>(y0) * static_cast<std::size_t>(bw);
        const std::size_t row1 = static_cast<std::size_t>(y1) * static_cast<std::size_t>(bw);
        const std::size_t outRow = static_cast<std::size_t>(y) * static_cast<std::size_t>(w);

        for (int x = 0; x < w; ++x) {
            const int x0 = x / cell;
            const int x1 = std::min(bw - 1, x0 + 1);
            const int wx = (x % cell) * 256 / cell;
            const int iwx = 256 - wx;

            const std::size_t i00 = row0 + static_cast<std::size_t>(x0);
            const std::size_t i10 = row0 + static_cast<std::size_t>(x1);
            const std::size_t i01 = row1 + static_cast<std::size_t>(x0);
            const std::size_t i11 = row1 + static_cast<std::size_t>(x1);

            const int r0 = (buf.r[i00] * iwx + buf.r[i10] * wx) >> 8;
            const int r1 = (buf.r[i01] * iwx + buf.r[i11] * wx) >> 8;
            const int br = (r0 * iwy + r1 * wy) >> 8;

            const int g0 = (buf.g[i00] * iwx + buf.g[i10] * wx) >> 8;
            const int g1 = (buf.g[i01] * iwx + buf.g[i11] * wx) >> 8;
            const int bg = (g0 * iwy + g1 * wy) >> 8;

            const int b0 = (buf.b[i00] * iwx + buf.b[i10] * wx) >> 8;
            const int b1 = (buf.b[i01] * iwx + buf.b[i11] * wx) >> 8;
            const int bb = (b0 * iwy + b1 * wy) >> 8;
            if (br + bg + bb <= 6) continue;

            const Color bc = clampRgb(br, bg, bb);
            auto& dst = frame.pixel[outRow + static_cast<std::size_t>(x)];
            dst = screenBlend(dst, bc, strength);
        }
    }
    });
}

// Soft floating out-of-focus bokeh light discs (like DQ3 HD-2D's sunlit air orbs).
inline void bokehOrbs(Image& frame, int light, float time, float camX, float camY, int res) {
    const Color orbCol = (light == 2) ? 0xFFAAD0FFu : (light == 1 ? 0xFFFFEAB8u : 0xFFFFFBF0u);
    const int baseAlpha = (light == 2) ? 26 : (light == 1 ? 30 : 22);
    const float fw = static_cast<float>(frame.w / res), fh = static_cast<float>(frame.h / res);

    for (int i = 0; i < 8; ++i) {
        const std::uint32_t h = hash2(i * 17 + 3, 91);
        float radius = 10.0f + static_cast<float>(h & 15u) * 1.15f;
        const float speedX = 5.0f + static_cast<float>((h >> 4) & 7u) * 1.2f;
        const float speedY = 2.0f + static_cast<float>((h >> 7) & 3u) * 0.9f;
        const float baseX = static_cast<float>((h >> 9) & 511u) * (fw / 512.0f);
        const float baseY = static_cast<float>((h >> 18) & 511u) * (fh / 512.0f);

        float cx = std::fmod(baseX - camX * 0.25f + time * speedX, fw + 64.0f);
        if (cx < 0.0f) cx += fw + 64.0f;
        cx -= 32.0f;

        float cy = std::fmod(baseY - camY * 0.20f + std::sin(time * 0.55f + static_cast<float>(i)) * 18.0f + time * speedY,
                             fh + 64.0f);
        if (cy < 0.0f) cy += fh + 64.0f;
        cy -= 32.0f;
        cx *= res; cy *= res; radius *= res;

        const float pulse = 0.65f + 0.35f * std::sin(time * (0.9f + static_cast<float>(i) * 0.13f) + static_cast<float>(i));
        const int aMax = static_cast<int>(static_cast<float>(baseAlpha) * pulse);
        if (aMax <= 2) continue;

        const int x0 = std::max(0, static_cast<int>(std::floor(cx - radius)));
        const int x1 = std::min(frame.w, static_cast<int>(std::ceil(cx + radius)) + 1);
        const int y0 = std::max(0, static_cast<int>(std::floor(cy - radius)));
        const int y1 = std::min(frame.h, static_cast<int>(std::ceil(cy + radius)) + 1);
        const float invR2 = 1.0f / (radius * radius);

        for (int y = y0; y < y1; ++y) {
            const float dy = static_cast<float>(y) + 0.5f - cy;
            const float dy2 = dy * dy * invR2;
            if (dy2 >= 1.0f) continue;
            for (int x = x0; x < x1; ++x) {
                const float dx = static_cast<float>(x) + 0.5f - cx;
                const float d = dx * dx * invR2 + dy2;
                if (d >= 1.0f) continue;
                // Soft ring-weighted bokeh disc profile.
                const float edge = 1.0f - d;
                const float disc = (d > 0.65f) ? (edge * 2.1f) : (0.72f + d * 0.16f);
                const int a = static_cast<int>(std::clamp(disc, 0.0f, 1.0f) * static_cast<float>(aMax));
                if (a > 0) {
                    auto& dst = frame.pixel[static_cast<std::size_t>(y) * static_cast<std::size_t>(frame.w) +
                                            static_cast<std::size_t>(x)];
                    dst = screenBlend(dst, orbCol, a);
                }
            }
        }
    }
}

} // namespace hd2d

#endif // REMASTER_HD2D_HPP
