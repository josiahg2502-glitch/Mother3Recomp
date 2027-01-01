#ifndef REMASTER_EXTERIOR_PROPS_HPP
#define REMASTER_EXTERIOR_PROPS_HPP

#include "rom.hpp"
#include "materials.hpp"
#include "landmarks_ch2_8.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <vector>

// Root-cause exterior asset separation, clean backfill, seamless dense forest
// lifting, and subtle world-locked terrain polish for maps 1, 2, 71, and
// autostaged river/bridge maps (such as map 3).
namespace exterior_props {

inline bool isMap2Cobble(Color c) {
    if (!c) return false;
    const int r = static_cast<int>((c >> 16) & 255u);
    const int g = static_cast<int>((c >> 8) & 255u);
    const int b = static_cast<int>(c & 255u);
    return r > 195 && g > 210 && b > 205 && std::abs(r - b) < 36;
}

inline bool isCoolSteelRoof(Color c) {
    if (!c) return false;
    const int r = static_cast<int>((c >> 16) & 255u);
    const int g = static_cast<int>((c >> 8) & 255u);
    const int b = static_cast<int>(c & 255u);
    return r >= 78 && r <= 185 && g >= 88 && g <= 195 && std::abs(g - b) <= 18 && b - r <= 32;
}

inline bool isMap12Grass(Color c) {
    return c == 0xff83f6bdu || c == 0xff62d59cu;
}

inline bool isMap71Moss(Color c) {
    return c == 0xff299ca4u || c == 0xff10838bu || c == 0xff00625au;
}

inline bool isMap71Dirt(Color c) {
    if (!c) return false;
    const int r = static_cast<int>((c >> 16) & 255u);
    const int g = static_cast<int>((c >> 8) & 255u);
    const int b = static_cast<int>(c & 255u);
    return r >= 115 && r <= 220 && g >= 85 && g <= 165 && b >= 50 && b <= 105 && r > g + 16 && g > b + 12;
}

// Cleanly lifts a prop rectangle into stage.scenery using explicit background-skip
// and clean backfill callbacks. Callers defer shadows until AFTER material::meadow
// (or rely on Scene::render()'s smooth castShadow pass) so no raw swatch halos appear.
template <class StageType, class SkipFn, class BackfillFn>
inline void liftProp(StageType& stage, const FieldData& field,
                     int x0, int y0, int x1, int y1, int eave, float pitch,
                     bool isFoliage, SkipFn shouldSkip, BackfillFn backfillColor) {
    const int w = x1 - x0;
    const int h = y1 - y0;
    if (w <= 0 || h <= 0) return;

    using SurfaceT = typename std::decay_t<decltype(stage.scenery)>::value_type;
    SurfaceT s{x0, y0, y1, eave, pitch, Image(w, h), false, false, isFoliage};
    int copied = 0;

    for (int v = y0; v < y1; ++v) {
        for (int u = x0; u < x1; ++u) {
            const Color c = stage.original.get(u, v);
            if (!c || shouldSkip(u, v, c)) continue;
            s.art.put(u - x0, v - y0, c);
            ++copied;
            const Color fill = backfillColor(u, v, field.base.get(u, v), field.front.get(u, v));
            if (fill) stage.ground.put(u, v, fill);
        }
    }

    if (copied < 8) return;
    stage.scenery.push_back(std::move(s));
}

// Lifts a building whose interior walls share colors with the surrounding plaza
// (e.g. white plaster houses on Map 2's pale cobblestone square) by flood-filling
// background pixels strictly from the outer rectangle border.
template <class StageType, class BgFn, class BackfillFn>
inline void liftOuterMasked(StageType& stage, const FieldData& field,
                            int x0, int y0, int x1, int y1, int eave, float pitch,
                            BgFn isBgColor, BackfillFn backfillColor) {
    const int w = x1 - x0;
    const int h = y1 - y0;
    if (w <= 0 || h <= 0) return;

    const std::size_t n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    std::vector<std::uint8_t> outerBg(n, 0u);
    std::vector<int> q;
    q.reserve(static_cast<std::size_t>(w + h) * 2u);

    auto tryPush = [&](int lx, int ly) {
        if (lx < 0 || lx >= w || ly < 0 || ly >= h) return;
        const std::size_t idx = static_cast<std::size_t>(ly) * static_cast<std::size_t>(w) + static_cast<std::size_t>(lx);
        if (outerBg[idx]) return;
        const Color c = stage.original.get(x0 + lx, y0 + ly);
        if (!c || isBgColor(c)) {
            outerBg[idx] = 1u;
            q.push_back(static_cast<int>(idx));
        }
    };

    for (int lx = 0; lx < w; ++lx) { tryPush(lx, 0); tryPush(lx, h - 1); }
    for (int ly = 0; ly < h; ++ly) { tryPush(0, ly); tryPush(w - 1, ly); }

    for (std::size_t i = 0; i < q.size(); ++i) {
        const int idx = q[i];
        const int lx = idx % w;
        const int ly = idx / w;
        tryPush(lx - 1, ly);
        tryPush(lx + 1, ly);
        tryPush(lx, ly - 1);
        tryPush(lx, ly + 1);
    }

    using SurfaceT = typename std::decay_t<decltype(stage.scenery)>::value_type;
    SurfaceT s{x0, y0, y1, eave, pitch, Image(w, h), false, false, false};
    int copied = 0;
    for (int ly = 0; ly < h; ++ly) {
        for (int lx = 0; lx < w; ++lx) {
            const std::size_t idx = static_cast<std::size_t>(ly) * static_cast<std::size_t>(w) + static_cast<std::size_t>(lx);
            if (outerBg[idx]) continue;
            const int u = x0 + lx, v = y0 + ly;
            const Color c = stage.original.get(u, v);
            if (!c) continue;
            s.art.put(lx, ly, c);
            ++copied;
            const Color fill = backfillColor(u, v, field.base.get(u, v), field.front.get(u, v));
            if (fill) stage.ground.put(u, v, fill);
        }
    }
    if (copied >= 8) stage.scenery.push_back(std::move(s));
}

// Builds Map 71's pine forest with ZERO chessboard or T-shaped cutouts.
// Connected-component clustering groups any pines whose canopy rectangles overlap
// horizontally OR vertically into one seamless forest surface so every tree crown
// and trunk remains 100% intact and every pixel is lifted at most once.
template <class StageType>
inline void liftMap71Pines(StageType& stage, const FieldData& field) {
    const int cols = field.columns;
    const int rows = field.rows;
    const int fw = stage.original.w;
    const int fh = stage.original.h;
    if (cols <= 0 || rows <= 0 || fw <= 0 || fh <= 0) return;

    struct Pine {
        int tx;
        int foot;
        int x0, y0, x1, y1;
    };
    std::vector<Pine> pines;
    for (int j = 0; j < rows; ++j) {
        for (int i = 0; i < cols; ++i) {
            if ((field.tiles[static_cast<std::size_t>(j * cols + i)] & 1023u) == 713u) {
                const int tx = i * 16 + 8;
                const int foot = (j + 1) * 16;
                pines.push_back({tx, foot, std::max(0, tx - 32), std::max(0, foot - 80),
                                 std::min(fw, tx + 32), std::min(fh, foot)});
            }
        }
    }
    if (pines.empty()) return;

    // Group overlapping pines (horizontal OR vertical overlap) into cohesive grove components.
    const std::size_t np = pines.size();
    std::vector<std::uint8_t> visited(np, 0u);
    std::vector<std::uint8_t> claimed(static_cast<std::size_t>(fw) * static_cast<std::size_t>(fh), 0u);
    using SurfaceT = typename std::decay_t<decltype(stage.scenery)>::value_type;

    for (std::size_t seedIdx = 0; seedIdx < np; ++seedIdx) {
        if (visited[seedIdx]) continue;
        std::vector<std::size_t> comp;
        comp.push_back(seedIdx);
        visited[seedIdx] = 1u;
        for (std::size_t q = 0; q < comp.size(); ++q) {
            const Pine& a = pines[comp[q]];
            for (std::size_t bIdx = 0; bIdx < np; ++bIdx) {
                if (visited[bIdx]) continue;
                const Pine& b = pines[bIdx];
                // Merge if canopy bounds overlap (prevents any seam or T-cutout between pines).
                if (a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1) {
                    visited[bIdx] = 1u;
                    comp.push_back(bIdx);
                }
            }
        }

        // Compute tight bounding box & vertical foot span for this component.
        int gx0 = fw, gy0 = fh, gx1 = 0, gy1 = 0;
        int minFoot = fh, maxFoot = 0;
        for (std::size_t pi : comp) {
            gx0 = std::min(gx0, pines[pi].x0);
            gy0 = std::min(gy0, pines[pi].y0);
            gx1 = std::max(gx1, pines[pi].x1);
            gy1 = std::max(gy1, pines[pi].y1);
            minFoot = std::min(minFoot, pines[pi].foot);
            maxFoot = std::max(maxFoot, pines[pi].foot);
        }
        // Only lift single pines or strictly same-foot horizontal rows.
        // Multi-row overlapping dense forest walls stay 100% intact on stage.ground
        // (zero chessboard cuts, zero T-shaped cutouts, zero Y-shift, zero occluded signs!).
        if (maxFoot != minFoot) continue;
        const int gw = gx1 - gx0;
        const int gh = gy1 - gy0;
        if (gw <= 0 || gh <= 0) continue;

        SurfaceT s{gx0, gy0, gy1, std::max(gy0, gy1 - 48), 0.83f, Image(gw, gh), false, false, true};
        int copied = 0;

        // Gather every pixel belonging to ANY pine in this component (whole unbroken art!).
        for (std::size_t pi : comp) {
            const Pine& p = pines[pi];
            for (int v = p.y0; v < p.y1; ++v) {
                    const int dy = v - (p.foot - 80);
                    for (int u = p.x0; u < p.x1; ++u) {
                        if (stage.id == 84 && u >= 192 && u < 320 && v < 192) continue;
                        const std::size_t idx = static_cast<std::size_t>(v) * static_cast<std::size_t>(fw) + static_cast<std::size_t>(u);
                    if (claimed[idx]) continue;

                    const Color c = stage.original.get(u, v);
                    if (!c) continue;
                    const int r = static_cast<int>((c >> 16) & 255u);
                    const int g = static_cast<int>((c >> 8) & 255u);

                    if (dy < 64) {
                        if (!field.front.get(u, v)) continue;
                        const unsigned fg = field.tiles[static_cast<std::size_t>((v / 16) * cols + u / 16)] >> 16;
                        if (fg < 705u && !((fg >= 448u && fg <= 455u) || (fg >= 520u && fg <= 532u))) continue;
                    } else {
                        // Centered lower trunk row (preserve bark & outline, skip moss teal).
                        if (std::abs(u - p.tx) > 16) continue;
                        if (isMap71Moss(c) || (g > r + 18 && c != 0xff313131u)) continue;
                    }

                    s.art.put(u - gx0, v - gy0, c);
                    claimed[idx] = 1u;
                    ++copied;

                    Color behind = (dy < 64) ? field.base.get(u, v) : 0u;
                    if (!behind || behind == 0xff202020u) behind = 0xff299ca4u;
                    stage.ground.put(u, v, behind);
                }
            }
        }

        if (copied >= 16) {
            stage.scenery.push_back(std::move(s));
        }
    }
}

// Lifts Map 71's clean freestanding cut tree stumps. (The giant hollow east-trail
// stump archway spans base + front seamlessly across a wide curved doorway and meets
// surrounding forest tiles, so keeping it grounded preserves 100% intact original art.)
template <class StageType>
inline void liftMap71Props(StageType& stage, const FieldData& field) {
    auto skipMoss = [](int, int, Color c) { return isMap71Moss(c); };
    auto fillBaseOrMoss = [](int, int, Color base, Color) {
        return (base && !isMap71Moss(base) && base != 0xff202020u) ? base : 0xff299ca4u;
    };

    liftProp(stage, field, 146, 286, 188, 318, 294, 0.80f, false, skipMoss, fillBaseOrMoss);
    liftProp(stage, field, 360, 176, 398, 208, 184, 0.80f, false, skipMoss, fillBaseOrMoss);
}

// Lifts complete self-contained front-layer props/buildings (e.g. New Pork Arcade shops,
// columns, hotel, clock tower, bridge railings) while backfilling from field.base.
template <class StageType>
inline void liftFrontOnly(StageType& stage, const FieldData& field,
                          int x0, int y0, int x1, int y1, int eave, float pitch,
                          bool isFoliage, std::vector<std::array<int, 4>>& claimed) {
    x0 = std::max(0, x0); y0 = std::max(0, y0);
    x1 = std::min(field.base.w, x1); y1 = std::min(field.base.h, y1);
    const int w = x1 - x0;
    const int h = y1 - y0;
    if (w <= 0 || h <= 0) return;

    using SurfaceT = typename std::decay_t<decltype(stage.scenery)>::value_type;
    SurfaceT s{x0, y0, y1, eave, pitch, Image(w, h), false, false, isFoliage};
    int copied = 0;
    for (int v = y0; v < y1; ++v) {
        for (int u = x0; u < x1; ++u) {
            const Color f = field.front.get(u, v);
            const Color behind = field.base.get(u, v);
            // Preserve crisp charcoal ink outlines (0xFF202020) over solid base tiles.
            if (!f || (f == 0xFF202020u && (behind == 0u || behind == 0xFF202020u))) continue;
            s.art.put(u - x0, v - y0, f);
            ++copied;
            if (behind && behind != 0xFF202020u) {
                stage.ground.put(u, v, behind);
            }
        }
    }
    if (copied >= 16) {
        stage.scenery.push_back(std::move(s));
        claimed.push_back({x0, y0, x1, y1});
    }
}

struct PropFwd {
    template <class S, class Sk, class Bf>
    void operator()(S& st, const FieldData& fd, int x0, int y0, int x1, int y1,
                    int eave, float pitch, bool fol, Sk sk, Bf bf) const {
        liftProp(st, fd, x0, y0, x1, y1, eave, pitch, fol, sk, bf);
    }
};
struct FrontFwd {
    template <class S>
    void operator()(S& st, const FieldData& fd, int x0, int y0, int x1, int y1,
                    int eave, float pitch, bool fol, std::vector<std::array<int, 4>>& cl) const {
        liftFrontOnly(st, fd, x0, y0, x1, y1, eave, pitch, fol, cl);
    }
};

// Whole-landmark upright lifting for iconic showcase maps whose buildings/rails
// exceed generic 16x16 front-only heuristics or span base+front cleanly.
template <class StageType>
inline void liftShowcaseLandmarks(StageType& stage, const FieldData& field,
                                  std::vector<std::array<int, 4>>& claimed) {
    const int id = stage.id;
    auto isCeruleanWater = [](Color c) {
        const int r = static_cast<int>((c >> 16) & 255u);
        const int g = static_cast<int>((c >> 8) & 255u);
        const int b = static_cast<int>(c & 255u);
        return b >= 140 && b > r + 60 && b > g + 44 && r < 95;
    };

    if (id == 3) {
        auto skipMeadow = [](int, int, Color c) {
            return c == 0xFFDEF662u || c == 0xFF83F6BDu || c == 0xFF62D59Cu;
        };
        auto fillLime = [](int, int, Color, Color) { return 0xFFDEF662u; };
        // Complete wooden houses (roof + walls + door + chimney, zero severed roofs or cliff slivers!).
        auto skipTopHouse = [](int u, int v, Color c) {
            if (c == 0xFFDEF662u || c == 0xFF83F6BDu || c == 0xFF62D59Cu) return true;
            // Exclude sandstone cliff rock directly behind the upper roof outside the chimney.
            if (v < 60 && (u < 368 || u > 384)) return true;
            if (v < 60 && ((c >> 16) & 255u) > 190 && ((c >> 8) & 255u) > 145 && (c & 255u) < 160) return true;
            if (u >= 418 && v < 80) {
                const int r = static_cast<int>((c >> 16) & 255u);
                const int g = static_cast<int>((c >> 8) & 255u);
                if (r > 190 && g > 145) return true;
            }
            return false;
        };
        liftProp(stage, field, 316, 48, 434, 134, 92, 0.54f, false, skipTopHouse, fillLime);
        claimed.push_back({312, 40, 440, 136});
        liftProp(stage, field, 534, 468, 634, 578, 520, 0.54f, false, skipMeadow, fillLime);
        claimed.push_back({528, 460, 640, 584});
        // Keep the wooden arched bridge & railings joined to the deck posts on ground
        // so perspective projection never splits the top arch from its corner posts.
        claimed.push_back({168, 384, 264, 480});
    } else if (id == 5) {
        auto fillGrass = [](int, int, Color, Color) { return 0xFF83F6BDu; };
        // Complete Sheriff's Office (trim cliff stub above roof ridge y=191 and keep
        // the left wooden barrels intact on ground).
        auto skipSheriff = [&](int u, int v, Color c) {
            if (isMap12Grass(c)) return true;
            if (v < 191 && !field.front.get(u, v)) return true;
            return false;
        };
        liftProp(stage, field, 174, 178, 304, 298, 224, 0.54f, false, skipSheriff, fillGrass);
        claimed.push_back({170, 176, 312, 304});
        // Complete Teepee (exact full cone from peak y=164 to both skirts x=518..594, excluding cliff behind peak).
        auto skipTeepeeBg = [&](int u, int v, Color c) {
            if (isMap12Grass(c)) return true;
            if (v < 210 && u > 564 && !field.front.get(u, v)) return true;
            const int halfCone = 7 + std::max(0, (v - 166) * 32 / 86);
            if (v < 248 && !field.front.get(u, v) && std::abs(u - 556) > halfCone) return true;
            return false;
        };
        liftProp(stage, field, 518, 164, 596, 254, 198, 0.68f, false, skipTeepeeBg, fillGrass);
        claimed.push_back({512, 160, 608, 264});
    } else if (id == 13) {
        auto skipLagoon = [&](int, int, Color c) { return isCeruleanWater(c); };
        auto fillWater = [&](int, int, Color base, Color) {
            return (base && isCeruleanWater(base)) ? base : 0xFF299CF6u;
        };
        // Complete Magypsy Pink Shell House + twin urns standing upright in the lagoon.
        liftProp(stage, field, 384, 220, 466, 336, 272, 0.58f, false, skipLagoon, fillWater);
        claimed.push_back({380, 212, 470, 340});
    } else if (id == 84) {
        // Sunshine Forest cabin clearing (512x512): lift cabin, stump, and freestanding pines.
        auto skipMoss84 = [&](int u, int v, Color c) {
            if (isMap71Moss(c)) return true;
            // Exclude brown cliff ledges directly behind the pitched cabin roof peak.
            if (v < 82 && !field.front.get(u, v)) return true;
            return false;
        };
        auto fillMoss84 = [](int, int, Color, Color) { return 0xFF299CA4u; };
        auto fillBaseOrMoss84 = [](int, int, Color base, Color) {
            return (base && !isMap71Moss(base) && base != 0xFF202020u) ? base : 0xFF299CA4u;
        };
        liftProp(stage, field, 192, 48, 320, 192, 120, 0.54f, false, skipMoss84, fillMoss84);
        claimed.push_back({188, 44, 324, 196});
        liftProp(stage, field, 208, 209, 240, 238, 218, 0.80f, false, skipMoss84, fillBaseOrMoss84);
        claimed.push_back({204, 204, 244, 242});
        liftMap71Pines(stage, field);
    } else if (id == 256) {
        // New Pork Arcade landmarks: strictly non-overlapping self-contained field.front lifts.
        liftFrontOnly(stage, field, 64, 96, 112, 192, 116, 0.72f, false, claimed);   // Greek colonnade (clean of stair wall)
        liftFrontOnly(stage, field, 128, 144, 208, 224, 164, 0.62f, false, claimed); // Golden hotel
        liftFrontOnly(stage, field, 224, 134, 344, 204, 150, 0.76f, false, claimed); // Mask rack
        liftFrontOnly(stage, field, 200, 200, 272, 256, 216, 0.72f, false, claimed); // Stacked wooden crates
        liftFrontOnly(stage, field, 320, 176, 408, 240, 192, 0.72f, false, claimed); // Beetle showcase
        liftFrontOnly(stage, field, 400, 144, 468, 232, 176, 0.58f, false, claimed); // Blue house (flush at clock tower x=468)
        liftFrontOnly(stage, field, 468, 128, 496, 232, 152, 0.74f, false, claimed); // Clock tower
        liftFrontOnly(stage, field, 460, 32, 496, 80, 44, 0.80f, true, claimed);     // Holiday tree
        liftFrontOnly(stage, field, 212, 5, 380, 80, 38, 0.64f, false, claimed);     // Beauty & Tasty awning + totems
    } else {
        landmarks_ch2_8::apply(stage, field, claimed, PropFwd{}, FrontFwd{});
    }
}

// World-locked mossy floor & damp earth variation on Map 71 (preserves path classification
// for hd2d::bakeOutdoorGround so both layers complement each other harmoniously).
inline void polishMap71Ground(Image& ground) {
    const int w = ground.w;
    const int h = ground.h;
    if (w < 8 || h < 8) return;

    std::vector<std::uint8_t> kind(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0u);
    for (int y = 0; y < h; ++y) {
        const float waveY = std::sin(static_cast<float>(y) * 0.048f) * 0.6f + std::sin(static_cast<float>(y) * 0.13f) * 0.35f;
        for (int x = 0; x < w; ++x) {
            const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            Color& c = ground.pixel[idx];
            if (!c) continue;
            if (isMap71Moss(c)) {
                kind[idx] = 1u;
                const float sway = std::sin(static_cast<float>(x) * 0.033f + waveY) * 8.0f +
                                   std::cos(static_cast<float>(x) * 0.081f - static_cast<float>(y) * 0.067f) * 4.5f;
                const int grain = static_cast<int>(material::seed(x / 3, y / 2) % 7u) - 3;
                const int t = static_cast<int>(sway) + grain;
                c = material::add(c, t / 2, t, t * 2 / 3);
            } else if (isMap71Dirt(c)) {
                kind[idx] = 2u;
                const float drift = std::sin(static_cast<float>(x) * 0.025f + static_cast<float>(y) * 0.019f) * 6.5f;
                const int grain = static_cast<int>(material::seed(x / 2, y / 2) % 7u) - 3;
                const int t = static_cast<int>(drift) + grain;
                c = material::add(c, t, t * 4 / 5, t / 2);
            }
        }
    }

    auto isKind = [&](int x, int y, std::uint8_t k) {
        return x >= 0 && x < w && y >= 0 && y < h &&
               kind[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)] == k;
    };

    for (int y = 2; y < h - 2; ++y) {
        for (int x = 2; x < w - 2; ++x) {
            const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            const std::uint8_t k = kind[idx];
            if (!k) continue;
            Color& c = ground.pixel[idx];
            const std::uint32_t n = material::seed(x, y);

            if (k == 1u) {
                if (isKind(x - 1, y, 2u) || isKind(x + 1, y, 2u) || isKind(x, y - 1, 2u) || isKind(x, y + 1, 2u)) {
                    c = material::add(c, 5, -9, -11);
                } else if ((n & 511u) == 0u && isKind(x - 2, y, 1u) && isKind(x + 2, y, 1u) && isKind(x, y - 2, 1u) && isKind(x, y + 2, 1u)) {
                    c = material::add(c, -8, -14, -10);
                    ground.put(x, y - 1, material::add(c, 12, 20, 6));
                    ground.put(x + 1, y - 1, material::add(c, -6, 12, 2));
                }
            } else if (k == 2u) {
                if (isKind(x, y - 1, 1u)) {
                    c = material::add(c, -12, -10, -6);
                } else if ((n & 511u) == 13u && isKind(x - 2, y, 2u) && isKind(x + 2, y, 2u) && isKind(x, y + 2, 2u)) {
                    c = material::add(c, 14, 12, 10);
                    ground.put(x, y + 1, material::add(ground.get(x, y + 1), -16, -14, -10));
                }
            }
        }
    }
}

// World-locked multi-biome material variation, worn transitions, and sparing micro-details
// for autostaged exterior maps across the full game (meadows, sand/dirt, deep forest moss,
// canyon/mesa/rose plateaus, industrial concrete slabs, and volcanic/Tanetane soils).
// Leaves water, cliffs, bridges, buildings, outlines, and Map 21 completely untouched.
inline void polishAutoGround(Image& ground, const FieldData& field) {
    const int w = ground.w;
    const int h = ground.h;
    if (w < 8 || h < 8 || field.base.w != w || field.base.h != h) return;

    auto isWater = [](Color c) {
        return c == 0xFF299CF6u || c == 0xFF18839Cu || c == 0xFF41A4C5u ||
               c == 0xFF2083DEu || c == 0xFF41CDFFu || c == 0xFF8BFFFFu ||
               c == 0xFFE6FFFFu || c == 0xFFCDEEFFu;
    };
    auto isBrightMeadow = [](Color c) {
        if (!c) return false;
        const int r = static_cast<int>((c >> 16) & 255u);
        const int g = static_cast<int>((c >> 8) & 255u);
        const int b = static_cast<int>(c & 255u);
        return (c == 0xFFDEF662u || c == 0xFF83F6BDu || c == 0xFF8BE69Cu || c == 0xFF62D59Cu ||
                (g > r + 18 && g > b + 20 && g >= 185 && r >= 92));
    };
    auto isPaleSand = [](Color c) {
        if (!c) return false;
        return c == 0xFFF6E6ACu || c == 0xFFDEB47Bu || c == 0xFFFFBD6Au || c == 0xFFEEAC62u ||
               c == 0xFFFFE68Bu || c == 0xFFFFC58Bu || c == 0xFFE6BD73u || c == 0xFFFFCD7Bu;
    };
    auto isTealMoss = [](Color c) {
        return c == 0xFF299CA4u || c == 0xFF10838Bu || c == 0xFF00625Au ||
               c == 0xFF18839Cu || c == 0xFF41A4C5u || c == 0xFF4A9C5Au;
    };
    auto isPlateauRock = [](Color c) {
        return c == 0xFFC58341u || c == 0xFFD59C7Bu || c == 0xFFD59C83u || c == 0xFF83735Au ||
               c == 0xFF837383u || c == 0xFF7B738Bu || c == 0xFF83737Bu || c == 0xFFE68B5Au;
    };
    auto isConcreteSlab = [](Color c) {
        return c == 0xFF9C9C9Cu || c == 0xFF737B7Bu || c == 0xFFB4C5D5u;
    };
    auto isExoticSoil = [](Color c) {
        return c == 0xFF942039u || c == 0xFF831029u || c == 0xFF83629Cu || c == 0xFF296A62u ||
               c == 0xFF9C1062u || c == 0xFF5A3118u || c == 0xFF316A7Bu;
    };
    // Only treat pure white/ice-blue as alpine snow when cool glacial cliff swatches
    // are present on the map (protects title cards, white rooms, and buildings).
    int snowCue = 0;
    for (std::size_t i = 0; i < field.base.pixel.size(); i += 16u) {
        const Color bc = field.base.pixel[i];
        if (bc == 0xFF6A8BBDu || bc == 0xFF527B9Cu || bc == 0xFF5AC5EEu || bc == 0xFF7B9CCDu) {
            ++snowCue;
            if (snowCue >= 24) break;
        }
    }
    const bool hasSnowPalette = snowCue >= 24;
    auto isSnowGround = [&](Color c) {
        return hasSnowPalette && (c == 0xFFFFFFFFu || c == 0xFFF6F6FFu || c == 0xFFEEEFF6u ||
                                  c == 0xFFBDE6FFu || c == 0xFFD5F6FFu || c == 0xFFEEFFFFu || c == 0xFFCDFFFFu);
    };

    std::vector<std::uint8_t> kind(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0u);
    for (int y = 0; y < h; ++y) {
        const float fy = static_cast<float>(y);
        const float waveY = std::sin(fy * 0.045f) * 0.65f + std::sin(fy * 0.12f) * 0.35f;
        for (int x = 0; x < w; ++x) {
            const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            if (field.front.pixel[idx] != 0u) continue;
            Color& c = ground.pixel[idx];
            if (!c || isWater(c)) continue;
            const float fx = static_cast<float>(x);

            if (isBrightMeadow(c)) {
                kind[idx] = 1u;
                const float sway = std::sin(fx * 0.028f + waveY) * 6.5f +
                                   std::cos(fx * 0.072f - fy * 0.052f) * 3.5f;
                const int grain = static_cast<int>(material::seed(x / 3, y / 2) % 5u) - 2;
                const int t = static_cast<int>(sway) + grain;
                c = material::add(c, t / 2, t * 2 / 3, -t / 3);
            } else if (isPaleSand(c)) {
                kind[idx] = 2u;
                const float drift = std::sin(fx * 0.022f + fy * 0.015f) * 6.0f;
                const float ripple = std::sin(fx * 0.068f + fy * 0.14f + drift * 0.3f) * 2.5f;
                const int grain = static_cast<int>(material::seed(x / 2, y / 2) % 5u) - 2;
                const int t = static_cast<int>(drift + ripple) + grain;
                c = material::add(c, t, t * 4 / 5, t / 2);
            } else if (isTealMoss(c)) {
                kind[idx] = 3u;
                const float sway = std::sin(fx * 0.032f + waveY) * 5.5f +
                                   std::cos(fx * 0.078f - fy * 0.061f) * 3.0f;
                const int grain = static_cast<int>(material::seed(x / 3, y / 2) % 5u) - 2;
                const int t = static_cast<int>(sway) + grain;
                c = material::add(c, t / 2, t, t * 2 / 3);
            } else if (isPlateauRock(c)) {
                kind[idx] = 4u;
                const float strata = std::sin(fx * 0.019f + fy * 0.052f) * 5.0f +
                                     std::cos(fx * 0.058f - fy * 0.031f) * 2.8f;
                const int grain = static_cast<int>(material::seed(x / 2, y / 2) % 5u) - 2;
                const int t = static_cast<int>(strata) + grain;
                c = material::add(c, t, t * 4 / 5, t * 2 / 3);
            } else if (isConcreteSlab(c)) {
                kind[idx] = 5u;
                const float blotch = std::sin(fx * 0.029f + fy * 0.021f) * 4.5f +
                                     std::cos(fx * 0.083f - fy * 0.071f) * 2.2f;
                const int grain = static_cast<int>(material::seed(x / 2, y / 2) % 5u) - 2;
                const int t = static_cast<int>(blotch) + grain;
                c = material::add(c, t, t, t);
            } else if (isExoticSoil(c)) {
                kind[idx] = 6u;
                const float drift = std::sin(fx * 0.031f + waveY) * 5.0f +
                                    std::cos(fx * 0.074f - fy * 0.058f) * 3.0f;
                const int grain = static_cast<int>(material::seed(x / 2, y / 2) % 5u) - 2;
                const int t = static_cast<int>(drift) + grain;
                c = material::add(c, t, t * 2 / 3, t * 4 / 5);
            } else if (isSnowGround(c)) {
                kind[idx] = 7u;
                const float drift = std::sin(fx * 0.024f + fy * 0.019f + waveY) * 6.0f +
                                    std::cos(fx * 0.064f - fy * 0.048f) * 3.0f;
                const int grain = static_cast<int>(material::seed(x / 2, y / 2) % 3u) - 1;
                const int s = std::min(0, static_cast<int>(drift) - 4) + grain;
                c = material::add(c, s * 2, s, 0);
            }
        }
    }

    auto isKind = [&](int x, int y, std::uint8_t k) {
        return x >= 0 && x < w && y >= 0 && y < h &&
               kind[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)] == k;
    };

    for (int y = 2; y < h - 2; ++y) {
        for (int x = 2; x < w - 2; ++x) {
            const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            const std::uint8_t k = kind[idx];
            if (!k) continue;
            Color& c = ground.pixel[idx];
            const std::uint32_t n = material::seed(x, y);

            if (k == 1u) {
                if (isKind(x - 1, y, 2u) || isKind(x + 1, y, 2u) || isKind(x, y - 1, 2u) || isKind(x, y + 1, 2u) ||
                    isKind(x - 1, y, 4u) || isKind(x + 1, y, 4u) || isKind(x, y - 1, 4u) || isKind(x, y + 1, 4u)) {
                    c = material::add(c, 9, -11, -12);
                } else if ((n & 511u) == 0u && isKind(x - 2, y, 1u) && isKind(x + 2, y, 1u) && isKind(x, y - 2, 1u) && isKind(x, y + 2, 1u)) {
                    c = material::add(c, -12, -16, -6);
                    ground.put(x, y - 1, material::add(c, 18, 22, -4));
                    ground.put(x - 1, y - 1, material::add(c, 6, 12, -4));
                }
            } else if (k == 2u) {
                if (isKind(x, y - 1, 1u) || isKind(x, y - 1, 3u)) {
                    c = material::add(c, -12, -11, -7);
                } else if (isKind(x - 1, y, 1u) || isKind(x + 1, y, 1u) || isKind(x, y + 1, 1u) ||
                           isKind(x - 1, y, 3u) || isKind(x + 1, y, 3u) || isKind(x, y + 1, 3u)) {
                    c = material::add(c, -7, -6, -4);
                } else if ((n & 1023u) == 0u && isKind(x - 2, y, 2u) && isKind(x + 2, y, 2u) && isKind(x, y + 2, 2u)) {
                    c = material::add(c, 12, 10, 8);
                    ground.put(x, y + 1, material::add(ground.get(x, y + 1), -15, -13, -10));
                }
            } else if (k == 3u) {
                if (isKind(x - 1, y, 2u) || isKind(x + 1, y, 2u) || isKind(x, y - 1, 2u) || isKind(x, y + 1, 2u)) {
                    c = material::add(c, 5, -9, -10);
                } else if ((n & 511u) == 5u && isKind(x - 2, y, 3u) && isKind(x + 2, y, 3u) && isKind(x, y - 2, 3u) && isKind(x, y + 2, 3u)) {
                    c = material::add(c, -8, -13, -9);
                    ground.put(x, y - 1, material::add(c, 10, 18, 6));
                }
            } else if (k == 4u) {
                if (isKind(x, y - 1, 1u)) {
                    c = material::add(c, -10, -9, -7);
                } else if ((n & 1023u) == 11u && isKind(x - 2, y, 4u) && isKind(x + 2, y, 4u) && isKind(x, y + 2, 4u)) {
                    c = material::add(c, 11, 9, 7);
                    ground.put(x, y + 1, material::add(ground.get(x, y + 1), -14, -12, -9));
                }
            } else if (k == 5u) {
                // Only score concrete expansion seams on open courtyard slabs (never on corrugated walls/roofs).
                const bool openSlab = isKind(x - 4, y, 5u) && isKind(x + 4, y, 5u) &&
                                      isKind(x, y - 4, 5u) && isKind(x, y + 4, 5u) &&
                                      isKind(x - 3, y - 3, 5u) && isKind(x + 3, y + 3, 5u);
                if (openSlab) {
                    bool nearDark = false;
                    for (int dy = -3; dy <= 3 && !nearDark; ++dy) {
                        for (int dx = -3; dx <= 3; ++dx) {
                            const Color nb = field.base.get(x + dx, y + dy);
                            if (nb && (((nb >> 16) & 255u) * 77u + ((nb >> 8) & 255u) * 150u + (nb & 255u) * 29u) < 64u * 256u) {
                                nearDark = true;
                                break;
                            }
                        }
                    }
                    if (!nearDark) {
                        if ((x & 31) == 0 || (y & 31) == 0) c = material::add(c, -6, -6, -6);
                        else if ((x & 31) == 1 || (y & 31) == 1) c = material::add(c, 2, 2, 2);
                    }
                }
                if ((n & 1023u) == 17u && isKind(x - 2, y, 5u) && isKind(x + 2, y, 5u) && isKind(x, y + 2, 5u)) {
                    c = material::add(c, 9, 9, 10);
                    ground.put(x, y + 1, material::add(ground.get(x, y + 1), -11, -11, -10));
                }
            } else if (k == 6u) {
                if ((n & 511u) == 23u && isKind(x - 2, y, 6u) && isKind(x + 2, y, 6u) && isKind(x, y + 2, 6u)) {
                    c = material::add(c, 12, 8, 10);
                    ground.put(x, y + 1, material::add(ground.get(x, y + 1), -12, -10, -10));
                }
            } else if (k == 7u) {
                if ((n & 1023u) == 7u && isKind(x - 2, y, 7u) && isKind(x + 2, y, 7u) && isKind(x, y - 2, 7u)) {
                    c = 0xFFFFFFFFu;
                }
            }
        }
    }
}

} // namespace exterior_props

#endif // REMASTER_EXTERIOR_PROPS_HPP
