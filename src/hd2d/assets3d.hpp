#ifndef REMASTER_ASSETS3D_HPP
#define REMASTER_ASSETS3D_HPP

#include "rom.hpp"
#include "parallel.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

// Volumetric HD-2D shading, material modeling, thickness extrusion,
// directional cast silhouette shadows, and DQ3-style character rim/dome lighting.
//
// Preserves exact sprite silhouettes & dark ink outlines, and keeps Scene::paint()
// untouched so verify.cpp's integral texel-grid checks stay 100% exact.
namespace assets3d {

enum class Material : std::uint8_t {
    Generic,
    Foliage,
    Conifer,
    Cactus,
    Flower,
    Wood,
    Roof,
    Stone,
    PotMetal,
    Furniture,
    Actor
};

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

inline bool isOutline(Color c) {
    const int r = static_cast<int>((c >> 16) & 255u);
    const int g = static_cast<int>((c >> 8) & 255u);
    const int b = static_cast<int>(c & 255u);
    return (r < 46 && g < 46 && b < 46) || ((77 * r + 150 * g + 29 * b) >> 8) < 38;
}

inline int luma(Color c) {
    const int r = static_cast<int>((c >> 16) & 255u);
    const int g = static_cast<int>((c >> 8) & 255u);
    const int b = static_cast<int>(c & 255u);
    return (77 * r + 150 * g + 29 * b + 128) >> 8;
}

// Fast 2-pass Chamfer distance transform inside opaque regions (distance to silhouette edge).
inline void computeDistance(const Image& art, std::vector<float>& dist) {
    const int w = art.w;
    const int h = art.h;
    const std::size_t n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    dist.assign(n, 0.0f);
    for (std::size_t i = 0; i < n; ++i) {
        if (art.pixel[i] != 0u) dist[i] = 1000.0f;
    }
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const std::size_t i = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            if (dist[i] <= 0.0f) continue;
            float d = (x == 0 || y == 0 || x == w - 1 || y == h - 1) ? 1.0f : dist[i];
            if (x > 0) d = std::min(d, dist[i - 1u] + 1.0f);
            if (y > 0) d = std::min(d, dist[i - static_cast<std::size_t>(w)] + 1.0f);
            if (x > 0 && y > 0) d = std::min(d, dist[i - static_cast<std::size_t>(w) - 1u] + 1.41f);
            if (x + 1 < w && y > 0) d = std::min(d, dist[i - static_cast<std::size_t>(w) + 1u] + 1.41f);
            dist[i] = d;
        }
    }
    for (int y = h - 1; y >= 0; --y) {
        for (int x = w - 1; x >= 0; --x) {
            const std::size_t i = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            if (dist[i] <= 0.0f) continue;
            float d = dist[i];
            if (x + 1 < w) d = std::min(d, dist[i + 1u] + 1.0f);
            if (y + 1 < h) d = std::min(d, dist[i + static_cast<std::size_t>(w)] + 1.0f);
            if (x + 1 < w && y + 1 < h) d = std::min(d, dist[i + static_cast<std::size_t>(w) + 1u] + 1.41f);
            if (x > 0 && y + 1 < h) d = std::min(d, dist[i + static_cast<std::size_t>(w) - 1u] + 1.41f);
            dist[i] = d;
        }
    }
}

// Automatically classifies any scenery surface across all maps (handcrafted + autostaged).
inline Material classify(const Image& art, int mapId, bool isRoom) {
    if (isRoom) return Material::Furniture;
    const int w = art.w;
    const int h = art.h;
    int opaque = 0, green = 0, brightFlower = 0, warmWood = 0, coolGray = 0, cactusGreen = 0;
    for (Color c : art.pixel) {
        if (!c || isOutline(c)) continue;
        ++opaque;
        const int r = static_cast<int>((c >> 16) & 255u);
        const int g = static_cast<int>((c >> 8) & 255u);
        const int b = static_cast<int>(c & 255u);
        if (c == 0xFF6A9452u || c == 0xFF83C56Au || c == 0xFF396239u) ++cactusGreen;
        if (g > r + 10 && g > b) ++green;
        if ((r > 210 && g > 175 && b < 110) || (r > 215 && g < 130 && b < 110) ||
            (r > 180 && b > 170 && g < 160)) ++brightFlower;
        if (r > g + 10 && g > b + 6 && r >= 90) ++warmWood;
        if (std::abs(r - g) < 22 && std::abs(g - b) < 22 && r >= 65 && r <= 215) ++coolGray;
    }
    if (opaque < 8) return Material::Generic;
    if (cactusGreen * 3 >= opaque && w <= 34 && h <= 36) return Material::Cactus;
    if (mapId == 71 && w >= 48 && h >= 64 && green * 5 >= opaque * 2) return Material::Conifer;
    if (green * 5 >= opaque * 2 && w >= 28 && h >= 32) return Material::Foliage;
    if (w <= 20 && h <= 24 && (brightFlower * 5 >= opaque || (green * 3 >= opaque && brightFlower >= 3))) return Material::Flower;
    if (w <= 24 && h <= 26 && coolGray * 2 >= opaque) return Material::PotMetal;
    if (w <= 48 && h <= 48 && coolGray * 5 >= opaque * 2) return Material::Stone;
    if (w >= 48 && h >= 48 && warmWood * 2 >= opaque) return Material::Roof;
    if (warmWood * 2 >= opaque) return Material::Wood;
    if (coolGray * 2 >= opaque) return Material::Stone;
    if (green * 2 >= opaque) return Material::Foliage;
    return Material::Generic;
}

// Volumetric normal-based shading baked once per scenery asset (zero per-frame cost!).
inline void shadeVolumetric(Image& art, Material mat, int light, std::vector<float>& scratchDist) {
    const int w = art.w;
    const int h = art.h;
    if (w < 4 || h < 4) return;

    computeDistance(art, scratchDist);
    float maxD = 1.0f;
    for (float d : scratchDist) if (d > maxD) maxD = d;

    // Direction of key light (normalized upper-left-front vector matching DQ3 HD-2D sun/moon).
    const float lx = (light == 1) ? -0.62f : -0.48f;
    const float ly = (light == 1) ? -0.50f : -0.64f;
    const float lz = 0.60f;

    const Color rimCol = (light == 2) ? 0xFFAAD2FFu : (light == 1 ? 0xFFFFE29Cu : 0xFFFFFBE8u);
    const Color coolShd = (light == 2) ? 0xFF101C38u : 0xFF222A46u;

    for (int y = 0; y < h; ++y) {
        const float yn = (static_cast<float>(y) + 0.5f) / static_cast<float>(h);
        for (int x = 0; x < w; ++x) {
            const std::size_t i = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            const Color c = art.pixel[i];
            if (!c || isOutline(c)) continue;

            // Smooth surface normal from distance-field gradient.
            const float dl = (x > 0) ? scratchDist[i - 1u] : 0.0f;
            const float dr = (x + 1 < w) ? scratchDist[i + 1u] : 0.0f;
            const float du = (y > 0) ? scratchDist[i - static_cast<std::size_t>(w)] : 0.0f;
            const float dd = (y + 1 < h) ? scratchDist[i + static_cast<std::size_t>(w)] : 0.0f;
            float nx = (dl - dr) * 0.55f;
            float ny = (du - dd) * 0.55f;
            const float dNorm = std::clamp(scratchDist[i] / std::min(maxD, 14.0f), 0.0f, 1.0f);
            float nz = 0.35f + dNorm * 0.90f;

            // Per-material micro-geometry normal sculpting!
            int specBoost = 0;
            int grainDelta = 0;
            int seamAO = 0;

            if (mat == Material::Foliage || mat == Material::Conifer) {
                const int r = static_cast<int>((c >> 16) & 255u);
                const int g = static_cast<int>((c >> 8) & 255u);
                const bool isTrunk = (r > g + 8 && yn > 0.62f);
                if (isTrunk) {
                    // Cylindrical trunk rounding + subtle vertical bark ridges.
                    const float tx = (static_cast<float>(x) - static_cast<float>(w) * 0.5f) / std::max(4.0f, static_cast<float>(w) * 0.16f);
                    nx = std::clamp(tx, -0.85f, 0.85f);
                    ny = -0.08f;
                    nz = std::sqrt(std::max(0.15f, 1.0f - nx * nx));
                    grainDelta = (static_cast<int>(hash2(x, y / 3) % 13u) - 6);
                    if (yn > 0.85f) seamAO += 14;
                } else {
                    // Multi-lobe leaf cluster dome shading (rich 3D foliage clumps!).
                    const float cx = static_cast<float>(x) * 0.30f;
                    const float cy = static_cast<float>(y) * 0.28f;
                    nx += std::sin(cx) * 0.42f + std::cos(cy * 1.3f + cx * 0.6f) * 0.18f;
                    ny += std::cos(cy) * 0.38f + (yn - 0.35f) * 0.65f;
                    const std::uint32_t hv = hash2(x / 2, y / 2);
                    grainDelta = static_cast<int>(hv % 15u) - 7;
                    // Underside bough occlusion & sunlit crown pop!
                    if (yn > 0.58f) seamAO += static_cast<int>((yn - 0.58f) * 62.0f);
                    if (yn < 0.34f && (hv & 7u) == 0u) specBoost = 16;
                }
            } else if (mat == Material::Cactus) {
                // Cylindrical vertical ribbing on cactus stems & arms!
                const float rib = std::sin(static_cast<float>(x) * 1.05f);
                const float ribDx = std::cos(static_cast<float>(x) * 1.05f);
                nx = nx * 0.5f + ribDx * 0.68f + ((static_cast<float>(x) / static_cast<float>(w)) - 0.5f) * 0.55f;
                ny = ny * 0.45f + (yn - 0.35f) * 0.45f;
                nz = 0.65f + rib * 0.25f;
                const int r = static_cast<int>((c >> 16) & 255u);
                const int g = static_cast<int>((c >> 8) & 255u);
                if (g > 180 && r > 115) specBoost = 24; // Crisp sunlit spine ridge highlight!
                if (yn > 0.72f) seamAO += static_cast<int>((yn - 0.72f) * 78.0f);
            } else if (mat == Material::Flower) {
                // Sunlit dome flower petals + shaded base stems.
                ny -= (1.0f - yn) * 0.35f;
                if (yn < 0.55f && luma(c) > 155) specBoost = 22;
                if (yn > 0.72f) seamAO += 18;
            } else if (mat == Material::PotMetal || mat == Material::Stone) {
                // True rounded spherical/cylindrical normal shading with crisp rim glint!
                const float cx = (static_cast<float>(x) + 0.5f - static_cast<float>(w) * 0.5f) / std::max(2.0f, static_cast<float>(w) * 0.5f);
                const float cy = (static_cast<float>(y) + 0.5f - static_cast<float>(h) * 0.46f) / std::max(2.0f, static_cast<float>(h) * 0.5f);
                nx = nx * 0.35f + cx * 0.78f;
                ny = ny * 0.35f + cy * 0.60f;
                nz = std::sqrt(std::max(0.18f, 1.0f - std::min(0.82f, nx * nx + ny * ny)));
                if (mat == Material::PotMetal) {
                    const float hx = nx - lx * 0.6f, hy = ny - ly * 0.6f;
                    const float spec = std::max(0.0f, 1.0f - (hx * hx + hy * hy) * 2.8f);
                    specBoost = static_cast<int>(spec * spec * 36.0f);
                } else {
                    grainDelta = static_cast<int>(hash2(x / 2, y / 2) % 13u) - 6;
                }
                if (yn > 0.76f) seamAO += static_cast<int>((yn - 0.76f) * 68.0f);
            } else if (mat == Material::Roof || mat == Material::Wood || mat == Material::Furniture) {
                // Horizontal shingle/plank bevel shading & automatic seam/eave overhang AO!
                const Color up = (y > 0) ? art.pixel[i - static_cast<std::size_t>(w)] : 0u;
                const Color dn = (y + 1 < h) ? art.pixel[i + static_cast<std::size_t>(w)] : 0u;
                if (up && isOutline(up)) {
                    // Shadow cast directly beneath every dark horizontal plank/eave line!
                    seamAO += (mat == Material::Roof) ? 26 : 18;
                } else if (dn && isOutline(dn)) {
                    // Crisp sunlit top bevel right above dark seams!
                    specBoost += (mat == Material::Roof) ? 14 : 9;
                }
                if (mat == Material::Roof && yn < 0.55f) {
                    const int cr = static_cast<int>((c >> 16) & 255u);
                    const int cg = static_cast<int>((c >> 8) & 255u);
                    const int cb = static_cast<int>(c & 255u);
                    // Only texture darker terracotta/wooden shingle hues; keep cream/yellow plaster smooth.
                    if (cr > cg + 18 && cg > cb + 10 && cr < 225) {
                        const int course = y / 6;
                        const int col = (x + (course & 1) * 5) / 10;
                        const int tileShift = static_cast<int>(hash2(col, course) % 11u) - 5;
                        grainDelta += tileShift;
                        if (y % 6 == 0) seamAO += 16;
                        else if (y % 6 == 1) specBoost += 10;
                    }
                }
                // Round out pillows/vessels/furniture edges softly.
                if (mat == Material::Furniture) {
                    if (yn < 0.25f) specBoost += 6;
                    if (yn > 0.80f) seamAO += 14;
                }
            }

            // Normalize normal vector & compute directional diffuse + hemisphere wrap!
            const float invLen = 1.0f / std::max(0.001f, std::sqrt(nx * nx + ny * ny + nz * nz));
            nx *= invLen; ny *= invLen; nz *= invLen;
            const float ndotl = std::clamp(nx * lx + ny * ly + nz * lz, -1.0f, 1.0f);
            const float wrap = (ndotl + 0.35f) / 1.35f; // Soft Disney-style wrap diffuse

            // Exposed silhouette top-left rim catchlight for crisp HD-2D figure-ground pop!
            const bool openUp = (y == 0) || (art.pixel[i - static_cast<std::size_t>(w)] == 0u);
            const bool openLeft = (x == 0) || (art.pixel[i - 1u] == 0u);
            const bool innerTopEdge = (y > 0) && isOutline(art.pixel[i - static_cast<std::size_t>(w)]) &&
                                      (y > 1 && art.pixel[i - static_cast<std::size_t>(w) * 2u] == 0u);

            const float shadeStrength = (mat == Material::Roof || mat == Material::Wood) ? 20.0f : 32.0f;
            int lightDelta = static_cast<int>((wrap - 0.54f) * shadeStrength) + grainDelta - seamAO;

            Color out = addRgb(c, lightDelta, (lightDelta * 11) / 12, (lightDelta * 5) / 6);
            if (specBoost > 0) {
                out = mixRgb(out, rimCol, specBoost * 2);
            }
            if ((openUp || innerTopEdge || (openLeft && yn < 0.62f)) && mat != Material::Generic) {
                out = mixRgb(out, rimCol, (mat == Material::Foliage || mat == Material::Conifer || mat == Material::Cactus) ? 46 : 28);
            }
            if (ndotl < -0.25f) {
                out = mixRgb(out, coolShd, static_cast<int>((-ndotl - 0.25f) * 34.0f));
            }
            art.pixel[i] = out;
        }
    }
}

// Physical thickness depth in native pixels — subtle, refined diorama solidity
// without chunky black borders!
inline int extrusionDepth(const Image& art, bool isActor, bool isRoom, int mapId) {
    if (isActor) return 1;
    if (isRoom) return 2;
    const int w = art.w, h = art.h;
    if (h <= 18 && w >= 36) return 1; // Thin low fences & rails stay razor-crisp!
    if (w >= 96 || h >= 96) return (mapId == 21 || mapId == 1 || mapId == 2) ? 3 : 2;
    if (w >= 48 || h >= 48) return 2;
    return 1;
}

inline void paintExtrusion(Image& frame, const Image& art, int x0, int y0, int k,
                           int depthPx, float screenOffsetX, int light, int res) {
    if (depthPx <= 0 || k <= 0) return;
    const int fw = frame.w, fh = frame.h;
    if (x0 + art.w * k <= -16 || y0 + art.h * k <= -16 || x0 >= fw + 16 || y0 >= fh + 16) return;

    const int dirX = (screenOffsetX > 0.14f) ? -1 : ((screenOffsetX < -0.14f) ? 1 : 0);
    const Color backTint = (light == 2) ? 0xFF1A2844u : (light == 1 ? 0xFF42302Cu : 0xFF343844u);
    const bool thinProp = (art.h <= 18 && art.w >= 32);

    // Estimate dominant non-outline material color so extruded sides match wood/foliage/stone!
    int sr = 0, sg = 0, sb = 0, scnt = 0;
    for (int j = 0; j < art.h; j += 2) for (int i = 0; i < art.w; i += 2) {
        const Color c = art.pixel[static_cast<std::size_t>(j) * static_cast<std::size_t>(art.w) + static_cast<std::size_t>(i)];
        if (!c || isOutline(c)) continue;
        sr += static_cast<int>((c >> 16) & 255u);
        sg += static_cast<int>((c >> 8) & 255u);
        sb += static_cast<int>(c & 255u);
        ++scnt;
    }
    const Color avgCol = (scnt > 0) ? clampRgb(sr / scnt, sg / scnt, sb / scnt) : backTint;
    const Color sideCol = mixRgb(avgCol, backTint, 128);

    for (int step = depthPx; step >= 1; --step) {
        const float frac = static_cast<float>(step) / static_cast<float>(depthPx);
        const int ox = dirX * step * res;
        const int oy = thinProp ? 0 : -(step / 2) * res; // No thick black bars above low fences!
        if (ox == 0 && oy == 0) continue;
        const Color ec = mixRgb(sideCol, backTint, static_cast<int>(frac * 96.0f));

        for (int j = 0; j < art.h; ++j) {
            const int py0 = y0 + j * k + oy;
            if (py0 + k <= 0 || py0 >= fh) continue;
            for (int i = 0; i < art.w; ++i) {
                const Color c = art.pixel[static_cast<std::size_t>(j) * static_cast<std::size_t>(art.w) + static_cast<std::size_t>(i)];
                if (!c) continue;
                const bool edge = (i == 0 || i == art.w - 1 || j == 0 || j == art.h - 1 ||
                                   !art.pixel[static_cast<std::size_t>(j) * static_cast<std::size_t>(art.w) + static_cast<std::size_t>(i - 1)] ||
                                   !art.pixel[static_cast<std::size_t>(j) * static_cast<std::size_t>(art.w) + static_cast<std::size_t>(i + 1)] ||
                                   !art.pixel[static_cast<std::size_t>(j - 1) * static_cast<std::size_t>(art.w) + static_cast<std::size_t>(i)] ||
                                   !art.pixel[static_cast<std::size_t>(j + 1) * static_cast<std::size_t>(art.w) + static_cast<std::size_t>(i)]);
                if (!edge) continue;

                const int px0 = x0 + i * k + ox;
                const int loX = std::max(0, px0);
                const int hiX = std::min(fw, px0 + k);
                if (loX >= hiX) continue;
                for (int r = std::max(0, py0); r < std::min(fh, py0 + k); ++r) {
                    std::fill_n(&frame.pixel[static_cast<std::size_t>(r) * static_cast<std::size_t>(fw) + static_cast<std::size_t>(loX)],
                                hiX - loX, ec);
                }
            }
        }
    }
}

// Smooth, gap-free directional silhouette cast shadow projected diagonally onto the ground
// plane for lifted scenery objects and characters, with height-aware soft penumbra and
// optional ground-mask clipping so shadows never spill across sky or valley void.
template <typename CanShade>
inline void castShadowMasked(Image& frame, const Image& art, float anchorX, float anchorY,
                             int k, int light, bool isRoom, bool isFoliage,
                             float liftPx, CanShade canShade) {
    (void)isFoliage;
    if (k <= 0 || art.w < 4 || art.h < 4) return;
    const float slant = (light == 1) ? 0.56f : ((light == 2) ? 0.44f : 0.40f);
    const float squash = isRoom ? 0.16f : ((light == 1) ? 0.28f : 0.22f);
    const Color shdColor = (light == 2) ? 0xFF101C36u : (light == 1 ? 0xFF32223Eu : 0xFF223044u);
    const int baseAlpha = isRoom ? 30 : ((light == 2) ? 46 : (light == 1 ? 48 : 40));
    const int tipAlpha = isRoom ? 14 : ((light == 2) ? 20 : (light == 1 ? 22 : 18));

    const int fw = frame.w, fh = frame.h;
    const float halfW = static_cast<float>(art.w) * 0.5f;
    const float lift = std::max(0.0f, liftPx);
    const float maxRise = static_cast<float>(art.h) + lift;
    const int bw = k;
    const int bh = std::max(1, static_cast<int>(std::ceil(static_cast<float>(k) * squash)) + 1);
    const int pad = 3;

    const int minPy = std::max(0, static_cast<int>(std::floor(anchorY + lift * static_cast<float>(k) * squash)) - pad);
    const int maxPy = std::min(fh, static_cast<int>(std::ceil(anchorY + maxRise * static_cast<float>(k) * squash)) + bh + pad);
    const int minPx = std::max(0, static_cast<int>(std::floor(anchorX + (-halfW + lift * slant) * static_cast<float>(k))) - pad);
    const int maxPx = std::min(fw, static_cast<int>(std::ceil(anchorX + (halfW + maxRise * slant) * static_cast<float>(k))) + bw + pad);
    if (minPx >= maxPx || minPy >= maxPy) return;

    const int mw = maxPx - minPx;
    const int mh = maxPy - minPy;
    static thread_local std::vector<std::uint8_t> shdMask;
    static thread_local std::vector<std::uint8_t> blurTmp;
    const std::size_t msize = static_cast<std::size_t>(mw) * static_cast<std::size_t>(mh);
    shdMask.assign(msize, 0u);
    blurTmp.assign(msize, 0u);

    // Airborne shadows fade slightly with altitude and broaden naturally.
    const float altFade = 1.0f / (1.0f + lift * 0.025f);
    const float invH = 1.0f / static_cast<float>(art.h);

    for (int j = 0; j < art.h; ++j) {
        const float localRise = static_cast<float>(art.h - 1 - j);
        const float rise = localRise + lift;
        const int py = static_cast<int>(anchorY + rise * static_cast<float>(k) * squash) - minPy;
        if (py + bh <= 0 || py >= mh) continue;
        const float t = localRise * invH;
        const int rawA = baseAlpha - static_cast<int>((baseAlpha - tipAlpha) * t);
        const std::uint8_t rowAlpha = static_cast<std::uint8_t>(std::max(10, static_cast<int>(rawA * altFade)));
        const int r0 = std::max(0, py);
        const int r1 = std::min(mh, py + bh);
        const int rowOff = j * art.w;
        for (int i = 0; i < art.w; ++i) {
            if (!art.pixel[static_cast<std::size_t>(rowOff + i)]) continue;
            const int px = static_cast<int>(anchorX + (static_cast<float>(i) - halfW + rise * slant) * static_cast<float>(k)) - minPx;
            const int c0 = std::max(0, px);
            const int c1 = std::min(mw, px + bw);
            if (c0 >= c1) continue;
            for (int r = r0; r < r1; ++r) {
                std::uint8_t* mrow = &shdMask[static_cast<std::size_t>(r) * static_cast<std::size_t>(mw)];
                for (int c = c0; c < c1; ++c) {
                    if (rowAlpha > mrow[c]) mrow[c] = rowAlpha;
                }
            }
        }
    }

    // Gentle separable tent blur softens hard stair-stepped edges into a smooth penumbra
    // without detaching the contact base.
    for (int r = 0; r < mh; ++r) {
        const std::uint8_t* src = &shdMask[static_cast<std::size_t>(r) * static_cast<std::size_t>(mw)];
        std::uint8_t* dst = &blurTmp[static_cast<std::size_t>(r) * static_cast<std::size_t>(mw)];
        for (int c = 0; c < mw; ++c) {
            const int l = (c > 0) ? src[c - 1] : 0;
            const int m = src[c];
            const int rt = (c + 1 < mw) ? src[c + 1] : 0;
            dst[c] = static_cast<std::uint8_t>((l + m * 2 + rt + 2) >> 2);
        }
    }
    // Named by reference: a worker's own thread_local copy would be empty.
    const auto& soft = blurTmp;
    parallel::rows(mh, [&](int from, int to) {
    for (int r = from; r < to; ++r) {
        const int gy = minPy + r;
        Color* dst = &frame.pixel[static_cast<std::size_t>(gy) * static_cast<std::size_t>(fw) + static_cast<std::size_t>(minPx)];
        const std::uint8_t* up = &soft[static_cast<std::size_t>(std::max(0, r - 1)) * static_cast<std::size_t>(mw)];
        const std::uint8_t* mid = &soft[static_cast<std::size_t>(r) * static_cast<std::size_t>(mw)];
        const std::uint8_t* dn = &soft[static_cast<std::size_t>(std::min(mh - 1, r + 1)) * static_cast<std::size_t>(mw)];
        for (int c = 0; c < mw; ++c) {
            const int a = (up[c] + mid[c] * 2 + dn[c] + 2) >> 2;
            if (a > 0 && canShade(minPx + c, gy)) {
                dst[c] = mixRgb(dst[c], shdColor, a);
            }
        }
    }
    });
}

inline void castShadow(Image& frame, const Image& art, float anchorX, float anchorY,
                       int k, int light, bool isRoom, bool isFoliage) {
    castShadowMasked(frame, art, anchorX, anchorY, k, light, isRoom, isFoliage, 0.0f,
                     [](int, int) { return true; });
}

} // namespace assets3d

#endif // REMASTER_ASSETS3D_HPP
