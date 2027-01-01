#ifndef REMASTER_LANDMARKS_CH2_8_HPP
#define REMASTER_LANDMARKS_CH2_8_HPP

#include "rom.hpp"
#include "bridge65.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// Pixel-exact whole-landmark upright lifting for iconic Chapters 2-8 areas
// whose complete buildings, rides, bridges, or shell houses span multiple 16x16 tiles
// or sit cleanly across base+front layers. Called from exterior_props::liftShowcaseLandmarks.
namespace landmarks_ch2_8 {

template <class StageType, class LiftPropFn, class LiftFrontFn>
inline void apply(StageType& stage, const FieldData& field,
                  std::vector<std::array<int, 4>>& claimed,
                  LiftPropFn liftProp, LiftFrontFn liftFrontOnly) {
    const int id = stage.id;
    auto isTazGrass = [](Color c) {
        return c == 0xFF83F6BDu || c == 0xFF62D59Cu || c == 0xFFCDF6CDu ||
               c == 0xFFE6F6E6u || c == 0xFFDEFFEEu;
    };
    auto fillMint = [](int, int, Color, Color) { return 0xFF83F6BDu; };
    auto isTealMoss = [](Color c) {
        return c == 0xFF299CA4u || c == 0xFF10838Bu || c == 0xFF00625Au ||
               c == 0xFF41A4C5u || c == 0xFF18839Cu;
    };

    if (id == 6) {
        // Keep curved grass cliff overhang flush with the river bluff (no orange seam).
        claimed.push_back({304, 212, 364, 244});
    } else if (id == 16) {
        // Keep interlocking desert cacti on the rock pillar anchored cleanly without slicing.
        claimed.push_back({252, 220, 308, 260});
    } else if (id == 18 || id == 20 || id == 218) {
        // Keep forest cliff edge & pine seamless without lifting teal cliff shadow behind it.
        claimed.push_back({396, 412, 484, 500});
    } else if (id == 30) {
        // Keep grass overhang rim above the dirt crater anchored seamlessly on ground.
        claimed.push_back({348, 388, 416, 420});
    } else if (id == 31) {
        // Chapter 4+ Tazmily Town Square: lift all 7 complete buildings cleanly off the lawn.
        auto skipGrass = [&](int, int, Color c) { return isTazGrass(c); };
        liftProp(stage, field, 60, 128, 160, 224, 176, 0.54f, false, skipGrass, fillMint);
        claimed.push_back({56, 120, 160, 228});
        liftProp(stage, field, 160, 130, 248, 224, 176, 0.54f, false, skipGrass, fillMint);
        claimed.push_back({160, 124, 252, 228});
        liftProp(stage, field, 544, 94, 692, 258, 184, 0.52f, false,
            [&](int u, int v, Color c) {
                if (isTazGrass(c)) return true;
                // Exclude cliff rock directly left of the upper mansion gable.
                return u < 560 && v < 162;
            }, fillMint);
        claimed.push_back({536, 90, 696, 264});
        liftProp(stage, field, 114, 254, 214, 356, 304, 0.52f, false, skipGrass, fillMint);
        claimed.push_back({110, 248, 220, 360});
        // Wait for exact outer grass border on lower-row green & yellow shops (never slice roofs/awnings).
        auto skipShopGrass = [](int, int, Color c) {
            return c == 0xFF83F6BDu || c == 0xFF62D59Cu;
        };
        liftProp(stage, field, 100, 480, 206, 610, 540, 0.52f, false, skipShopGrass, fillMint);
        claimed.push_back({96, 476, 208, 614});
        liftProp(stage, field, 212, 480, 316, 610, 540, 0.52f, false, skipShopGrass, fillMint);
        claimed.push_back({208, 476, 320, 614});
        liftProp(stage, field, 462, 466, 686, 628, 540, 0.50f, false,
            [&](int u, int v, Color c) {
                if (isTazGrass(c)) return true;
                if (v < 484 && (u < 492 || u > 664)) return true;
                if (v < 480 && (c == 0xFFFFFFFFu || c == 0xFFF6F6E6u || c == 0xFFE6F6E6u || c == 0xFFFFFFEEu)) return true;
                return false;
            }, fillMint);
        claimed.push_back({456, 460, 692, 636});
    } else if (id == 37) {
        // Tazmily Train Station building (complete on field.front).
        liftFrontOnly(stage, field, 520, 312, 688, 400, 344, 0.58f, false, claimed);
    } else if (id == 44) {
        // Red steel railroad truss bridge over canyon river (complete on field.front).
        liftFrontOnly(stage, field, 608, 112, 880, 176, 128, 0.80f, false, claimed);
    } else if (id == 24) {
        // Overgrown Jungle Temple Gate sits recessed flush inside the cliff wall; keep it
        // anchored seamlessly on stage.ground so no vertical cut line splits the left cliff.
        claimed.push_back({136, 0, 564, 182});
    } else if (id == 47) {
        // Clayman Factory yard: lift freestanding TITIBOO signs and lower dump truck;
        // keep interlocking dirt mounds & excavators seamless on stage.ground (zero sliced skirts).
        auto isConc47 = [](Color c) {
            const int r = static_cast<int>((c >> 16) & 255u);
            const int g = static_cast<int>((c >> 8) & 255u);
            const int b = static_cast<int>(c & 255u);
            return std::abs(r - g) <= 14 && std::abs(b - g) <= 18 && r >= 132 && r <= 182;
        };
        auto skipConc47 = [&](int, int, Color c) { return isConc47(c); };
        auto fillConc47 = [](int, int, Color base, Color) {
            return (base && base != 0xFF202020u) ? base : 0xFF9C9C9Cu;
        };
        liftProp(stage, field, 296, 0, 376, 56, 26, 0.72f, false, skipConc47, fillConc47);
        claimed.push_back({292, 0, 380, 60});
        liftProp(stage, field, 514, 0, 594, 56, 26, 0.72f, false, skipConc47, fillConc47);
        claimed.push_back({510, 0, 598, 60});
        claimed.push_back({472, 56, 692, 244});
        liftProp(stage, field, 602, 316, 678, 386, 346, 0.62f, false, skipConc47, fillConc47);
        claimed.push_back({598, 312, 682, 390});
    } else if (id == 48) {
        // Club Titiboo exterior: ROPEWAY station + neon Club TITIBOO sign (strip cliff moss
        // under the sign posts so no rectangular moss slab lifts with it; pines use splitter).
        liftFrontOnly(stage, field, 144, 0, 320, 178, 100, 0.56f, false, claimed);
        {
            const int x0 = 322, y0 = 260, x1 = 412, y1 = 358;
            const int w = x1 - x0, h = y1 - y0;
            using SurfaceT = typename std::decay_t<decltype(stage.scenery)>::value_type;
            SurfaceT s{x0, y0, y1, 294, 0.78f, Image(w, h), false, false, false};
            int copied = 0;
            for (int v = y0; v < y1; ++v) for (int u = x0; u < x1; ++u) {
                const Color f = field.front.get(u, v);
                const Color behind = field.base.get(u, v);
                if (!f || (f == 0xFF202020u && (behind == 0u || behind == 0xFF202020u))) continue;
                if (isTealMoss(f) || f == 0xFF10628Bu) continue;
                s.art.put(u - x0, v - y0, f);
                ++copied;
                if (behind && behind != 0xFF202020u) stage.ground.put(u, v, behind);
            }
            if (copied >= 16) {
                stage.scenery.push_back(std::move(s));
                claimed.push_back({x0, y0, x1, y1});
            }
        }
    } else if (id == 49) {
        // Chapter 4 ROPEWAY Cliffs: outer flood-fill keeps white ROPEWAY doors, statue
        // highlights & temple arches 100% solid while cliff backfill prevents cyan sky seams
        // beneath the temple steps, chimneys, elephants, and ropeway station.
        auto isSkyOrRock49 = [](Color c) {
            if (!c) return true;
            const int r = static_cast<int>((c >> 16) & 255u);
            const int g = static_cast<int>((c >> 8) & 255u);
            const int b = static_cast<int>(c & 255u);
            const bool sky = (b >= 220 && g >= 215 && r >= 120) || c == 0xFF73F6FFu ||
                             c == 0xFF83F6FFu || c == 0xFF8BFFFFu;
            const bool dirt = (r >= 195 && r <= 235 && g >= 140 && g <= 185 && b >= 100 && b <= 150);
            return sky || dirt;
        };
        auto liftOuter49 = [&](int x0, int y0, int x1, int y1, int eave, float pitch, auto fillFn) {
            const int w = x1 - x0, h = y1 - y0;
            if (w <= 0 || h <= 0) return;
            const std::size_t n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
            std::vector<std::uint8_t> outBg(n, 0u);
            std::vector<int> q;
            q.reserve(static_cast<std::size_t>(w + h) * 2u);
            auto push = [&](int lx, int ly) {
                if (lx < 0 || lx >= w || ly < 0 || ly >= h) return;
                const std::size_t i = static_cast<std::size_t>(ly) * static_cast<std::size_t>(w) + static_cast<std::size_t>(lx);
                if (outBg[i]) return;
                if (isSkyOrRock49(stage.original.get(x0 + lx, y0 + ly))) {
                    outBg[i] = 1u;
                    q.push_back(static_cast<int>(i));
                }
            };
            for (int lx = 0; lx < w; ++lx) { push(lx, 0); push(lx, h - 1); }
            for (int ly = 0; ly < h; ++ly) { push(0, ly); push(w - 1, ly); }
            for (std::size_t qi = 0; qi < q.size(); ++qi) {
                const int lx = q[qi] % w, ly = q[qi] / w;
                push(lx - 1, ly); push(lx + 1, ly); push(lx, ly - 1); push(lx, ly + 1);
            }
            using SurfaceT = typename std::decay_t<decltype(stage.scenery)>::value_type;
            SurfaceT s{x0, y0, y1, eave, pitch, Image(w, h), false, false, false};
            int copied = 0;
            for (int ly = 0; ly < h; ++ly) for (int lx = 0; lx < w; ++lx) {
                if (outBg[static_cast<std::size_t>(ly) * static_cast<std::size_t>(w) + static_cast<std::size_t>(lx)]) continue;
                const int u = x0 + lx, v = y0 + ly;
                const Color c = stage.original.get(u, v);
                if (!c) continue;
                s.art.put(lx, ly, c);
                ++copied;
                const Color f = fillFn(u, v, field.base.get(u, v));
                if (f) stage.ground.put(u, v, f);
            }
            if (copied >= 8) {
                stage.scenery.push_back(std::move(s));
                claimed.push_back({x0 - 4, y0 - 4, x1 + 4, y1 + 4});
            }
        };
        auto fillTemple = [](int u, int v, Color base) {
            // Keep sky behind upper roof & outer tower edges; fill cliff plateau strictly beneath
            // the building & flared chimney bases with tan dirt so no brown bar bleeds into sky.
            const bool insideBody = (v >= 134 && v < 198 && u >= 112 && u <= 380) ||
                                    (v >= 198 && u >= 82 && u <= 408);
            return insideBody ? 0xFFD59C83u : (base && base != 0xFF202020u ? base : 0xFF8BFFFFu);
        };
        auto fillElephant = [](int, int, Color) { return 0xFFD59C83u; };
        // Keep the rope bridge & ropeway station+cable attached seamlessly to the cliff face
        // (zero snapped cables or clipped cloud rims); lift the full temple (including flared
        // stone spire bases at x=80..415) and twin elephants cleanly.
        liftOuter49(74, 14, 418, 232, 128, 0.56f, fillTemple);
        liftOuter49(136, 250, 214, 318, 272, 0.76f, fillElephant);
        liftOuter49(280, 250, 358, 318, 272, 0.76f, fillElephant);
        claimed.push_back({404, 316, 540, 412});
        claimed.push_back({536, 142, 768, 368});
    } else if (id == 51) {
        // Pigmask / Chimera Lab HQ spans continuously across front/base; keep anchored seamlessly
        // on stage.ground so drills, vents, towers, and golden crest have zero sliced edges.
        claimed.push_back({220, 0, 668, 348});
    } else if (id == 56) {
        // Thunder Tower spans base+front continuously across ~496px vertically with intertwined
        // red steel braces, white wall plates, lightning emblem & neighboring purple pines;
        // keep the tower anchored seamlessly on stage.ground while claiming its footprint so
        // autostage still lifts every freestanding purple pine cleanly around it.
        claimed.push_back({196, 0, 448, 496});
    } else if (id == 65) {
        bridge65::apply(stage, field, claimed);
    } else if (id == 57 || id == 72) {
        // Highway Construction warehouse roof & parked dump trucks span continuously; keep
        // them anchored seamlessly on stage.ground (no floating roof slab or cut truck beds)
        // while freestanding courtyard crates & purple pines still lift cleanly.
        claimed.push_back({476, 236, 722, 372});
        auto skipConc = [](int, int, Color c) {
            const int r = static_cast<int>((c >> 16) & 255u);
            const int g = static_cast<int>((c >> 8) & 255u);
            const int b = static_cast<int>(c & 255u);
            // Skip cool blue-grey concrete slab (0x9cacb4) and pale curb/asphalt lines.
            return (std::abs(r - g) <= 22 && std::abs(b - g) <= 26 && b >= r - 6 && r >= 110 && r <= 230);
        };
        auto fillConc = [](int, int, Color base, Color) {
            return (base && base != 0xFF202020u) ? base : 0xFF9CACB4u;
        };
        claimed.push_back({340, 340, 452, 422});
        liftProp(stage, field, 370, 211, 398, 238, 218, 0.80f, false, skipConc, fillConc);
        claimed.push_back({368, 208, 400, 240});
        liftProp(stage, field, 354, 243, 382, 270, 250, 0.80f, false, skipConc, fillConc);
        claimed.push_back({352, 240, 384, 272});
        liftProp(stage, field, 386, 243, 414, 270, 250, 0.80f, false, skipConc, fillConc);
        claimed.push_back({384, 240, 416, 272});
        liftProp(stage, field, 466, 435, 494, 462, 442, 0.80f, false, skipConc, fillConc);
        claimed.push_back({464, 432, 496, 464});
    } else if (id == 74) {
        // Crashed forest cabin (roof + walls + broken timber, clean of left/top cliff rock).
        auto skipMoss = [&](int u, int v, Color c) {
            if (isTealMoss(c)) return true;
            if (u < 188 && v < 120 && !field.front.get(u, v)) return true;
            if (v < 82 && !field.front.get(u, v)) return true;
            return false;
        };
        auto fillMoss = [](int, int, Color base, Color) {
            return (base && base != 0xFF202020u) ? base : 0xFF299CA4u;
        };
        liftProp(stage, field, 174, 76, 336, 180, 124, 0.54f, false, skipMoss, fillMoss);
        claimed.push_back({168, 72, 340, 184});
    } else if (id == 78 || id == 173 || id == 174 || id == 176) {
        // Magypsy Pink Shell House + complete twin urns (y=413) across all 4 story variants.
        auto skipMoss = [&](int, int v, Color c) {
            if (isTealMoss(c) || c == 0xFFF6E641u || c == 0xFFFFE641u) return true;
            if (v < 342) {
                const int r = static_cast<int>((c >> 16) & 255u);
                const int g = static_cast<int>((c >> 8) & 255u);
                const int b = static_cast<int>(c & 255u);
                const bool isDark = (r < 62 && g < 62 && b < 62);
                const bool isShell = (r > 180 && b > 155 && r > g + 8);
                if (!isDark && !isShell) return true;
            }
            return false;
        };
        auto fillTeal = [](int, int, Color, Color) { return 0xFF41A4C5u; };
        liftProp(stage, field, 256, 298, 338, 416, 336, 0.58f, false, skipMoss, fillTeal);
        claimed.push_back({250, 292, 344, 420});
    } else if (id == 79) {
        // Snow-covered Magypsy shell house sits over base lagoon water along y=384..396;
        // keep it anchored flush on stage.ground so no blue horizontal bars appear at its base.
        claimed.push_back({124, 340, 212, 430});
    } else if (id == 80 || id == 210) {
        // Later-chapter Tazmily Square variants: lift well, planters, and bench cleanly.
        auto isCobble = [](Color c) {
            const int r = static_cast<int>((c >> 16) & 255u);
            const int g = static_cast<int>((c >> 8) & 255u);
            const int b = static_cast<int>(c & 255u);
            return r > 195 && g > 210 && b > 205 && std::abs(r - b) < 36;
        };
        auto skipSq = [&](int, int, Color c) { return isTazGrass(c) || isCobble(c) || c == 0xFFFFBD6Au; };
        auto fillCobble = [](int, int, Color, Color) { return 0xFFDEFFEEu; };
        auto fillGrass = [](int, int, Color, Color) { return 0xFF83F6BDu; };
        liftProp(stage, field, 354, 371, 414, 428, 400, 0.42f, false, skipSq, fillGrass);
        claimed.push_back({350, 366, 418, 434});
        liftProp(stage, field, 274, 446, 310, 464, 450, 0.78f, false, skipSq, fillCobble);
        claimed.push_back({270, 440, 314, 468});
        liftProp(stage, field, 460, 446, 496, 464, 450, 0.78f, false, skipSq, fillCobble);
        claimed.push_back({456, 440, 500, 468});
        liftProp(stage, field, 420, 302, 466, 322, 306, 0.78f, false, skipSq, fillCobble);
        claimed.push_back({416, 298, 470, 326});
    } else if (id == 187 || id == 188 || id == 189) {
        // Snowcap Mountain: lift every freestanding snow pine, igloo, and snowman cleanly via
        // exterior flood-fill (keeps crisp white snow caps INSIDE tree outlines while skipping flat snow!).
        const int fw = stage.original.w;
        const int fh = stage.original.h;
        auto isSnowOrCliff = [](Color c) {
            if (!c) return true;
            const int r = static_cast<int>((c >> 16) & 255u);
            const int g = static_cast<int>((c >> 8) & 255u);
            const int b = static_cast<int>(c & 255u);
            if (r >= 224 && g >= 228 && b >= 232) return true; // Snow white/cool tint
            if (c == 0xFF5AC5EEu || c == 0xFF6A8BBDu || c == 0xFF527B9Cu || c == 0xFF41628Bu ||
                c == 0xFF527BA4u || c == 0xFF4A6A9Cu || c == 0xFFBDE6FFu || c == 0xFF7B9CCDu) return true;
            return false;
        };
        std::vector<std::uint8_t> vis(static_cast<std::size_t>(fw) * static_cast<std::size_t>(fh), 0u);
        std::vector<int> q;
        for (int y = 0; y < fh; ++y) {
            for (int x = 0; x < fw; ++x) {
                const std::size_t start = static_cast<std::size_t>(y) * static_cast<std::size_t>(fw) + static_cast<std::size_t>(x);
                if (vis[start]) continue;
                const Color sc0 = stage.original.pixel[start];
                if (isSnowOrCliff(sc0)) continue;
                q.clear();
                q.push_back(static_cast<int>(start));
                vis[start] = 1u;
                int x0 = x, x1 = x + 1, y0 = y, y1 = y + 1;
                int greenOrBark = 0;
                for (std::size_t qi = 0; qi < q.size(); ++qi) {
                    const int idx = q[qi];
                    const int cx = idx % fw, cy = idx / fw;
                    if (cx < x0) x0 = cx;
                    if (cx + 1 > x1) x1 = cx + 1;
                    if (cy < y0) y0 = cy;
                    if (cy + 1 > y1) y1 = cy + 1;
                    const Color cc = stage.original.pixel[static_cast<std::size_t>(idx)];
                    const int r = static_cast<int>((cc >> 16) & 255u);
                    const int g = static_cast<int>((cc >> 8) & 255u);
                    const int b = static_cast<int>(cc & 255u);
                    if ((g > r + 14 && g > b + 6) || (r > 120 && g > 70 && b < 70)) ++greenOrBark;
                    for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
                        const int nx = cx + dx, ny = cy + dy;
                        if (static_cast<unsigned>(nx) >= static_cast<unsigned>(fw) ||
                            static_cast<unsigned>(ny) >= static_cast<unsigned>(fh)) continue;
                        const std::size_t ni = static_cast<std::size_t>(ny) * static_cast<std::size_t>(fw) + static_cast<std::size_t>(nx);
                        if (!vis[ni] && !isSnowOrCliff(stage.original.pixel[ni])) {
                            vis[ni] = 1u;
                            q.push_back(static_cast<int>(ni));
                        }
                    }
                }
                const int pw = x1 - x0, ph = y1 - y0;
                if (static_cast<int>(q.size()) < 140 || pw < 18 || ph < 26 || pw > 64 || ph > 92) continue;
                if (greenOrBark < 24) continue; // Only lift snow pines (ignore cliff shadow stripes).
                if (x0 <= 1 || y0 <= 1 || x1 >= fw - 1 || y1 >= fh - 1) continue;
                // Expand by 1 px so exterior white snow floods cleanly around the closed pine outline.
                const int bx0 = x0 - 1, by0 = y0 - 1, bx1 = x1 + 1, by1 = y1 + 1;
                const int bw = bx1 - bx0, bh = by1 - by0;
                std::vector<std::uint8_t> outBg(static_cast<std::size_t>(bw) * static_cast<std::size_t>(bh), 0u);
                std::vector<int> bq;
                auto pushBg = [&](int lx, int ly) {
                    if (lx < 0 || lx >= bw || ly < 0 || ly >= bh) return;
                    const std::size_t bi = static_cast<std::size_t>(ly) * static_cast<std::size_t>(bw) + static_cast<std::size_t>(lx);
                    if (outBg[bi]) return;
                    if (isSnowOrCliff(stage.original.get(bx0 + lx, by0 + ly))) {
                        outBg[bi] = 1u;
                        bq.push_back(static_cast<int>(bi));
                    }
                };
                for (int lx = 0; lx < bw; ++lx) { pushBg(lx, 0); pushBg(lx, bh - 1); }
                for (int ly = 0; ly < bh; ++ly) { pushBg(0, ly); pushBg(bw - 1, ly); }
                for (std::size_t qi = 0; qi < bq.size(); ++qi) {
                    const int bi = bq[qi];
                    const int lx = bi % bw, ly = bi / bw;
                    pushBg(lx - 1, ly); pushBg(lx + 1, ly); pushBg(lx, ly - 1); pushBg(lx, ly + 1);
                }
                using SurfaceT = typename std::decay_t<decltype(stage.scenery)>::value_type;
                SurfaceT s{bx0, by0, by1, by0 + bh / 4, 0.83f, Image(bw, bh), false, false, true};
                int copied = 0;
                for (int ly = 0; ly < bh; ++ly) for (int lx = 0; lx < bw; ++lx) {
                    const std::size_t bi = static_cast<std::size_t>(ly) * static_cast<std::size_t>(bw) + static_cast<std::size_t>(lx);
                    if (outBg[bi]) continue;
                    s.art.put(lx, ly, stage.original.get(bx0 + lx, by0 + ly));
                    stage.ground.put(bx0 + lx, by0 + ly, 0xFFFFFFFFu);
                    ++copied;
                }
                if (copied >= 140) {
                    stage.scenery.push_back(std::move(s));
                    claimed.push_back({bx0, by0, bx1, by1});
                }
            }
        }
    } else if (id == 206) {
        // Interlocking canyon trees whose front canopy sits without trunks; keep anchored on ground.
        claimed.push_back({248, 520, 328, 584});
    } else if (id == 228) {
        // Jungle Temple Gate (limo variant): keep recessed temple flush on stage.ground
        // (zero left-cliff notch) and lift the white stretch limousine with full ink outlines.
        claimed.push_back({136, 0, 564, 182});
        liftFrontOnly(stage, field, 140, 244, 380, 304, 266, 0.72f, false, claimed);
    } else if (id == 255) {
        // New Pork City — Empire Porky Street: keep upper balcony/trusses/sign flush on
        // stage.ground (zero detached steel truss corner); lift grand golden pig gate with full ink.
        claimed.push_back({0, 0, 512, 102});
        liftFrontOnly(stage, field, 216, 134, 356, 256, 180, 0.56f, false, claimed);
    } else if (id == 260) {
        // Empire Porky Building Exterior: keep all 12 bone-white tower horns anchored to the shaft.
        claimed.push_back({0, 0, 512, 512});
    } else if (id == 257) {
        // Empire Porky Lobby: tower, horns, green balconies, doorway, and twin dragon statues
        // interlock seamlessly on field.front; keep anchored on stage.ground (zero shear or holes).
        claimed.push_back({0, 0, 512, 336});
    } else if (id == 262) {
        // New Pork City — Porky Plaza: entire park deck, rides, arches, carousel, escalators,
        // and PORKY balloons share continuous silhouettes; keep unified on stage.ground so
        // zero vertical cuts, holes, or offset balloon banners appear.
        claimed.push_back({0, 0, 512, 512});
    } else if (id == 403) {
        // Highway Cliff Excavators (replaces the 3 horizontal sliver slices with full vehicles).
        auto skipSand403 = [](int, int, Color c) {
            const int r = static_cast<int>((c >> 16) & 255u);
            const int g = static_cast<int>((c >> 8) & 255u);
            const int b = static_cast<int>(c & 255u);
            return (r >= 200 && g >= 115 && g <= 165 && b >= 65 && b <= 115 && r > g + 55) ||
                   (std::abs(r - g) <= 12 && std::abs(b - g) <= 12 && r >= 135 && r <= 220);
        };
        auto fillSand403 = [](int, int, Color base, Color) {
            return (base && base != 0xFF202020u) ? base : 0xFFE68B5Au;
        };
        liftProp(stage, field, 506, 336, 564, 412, 360, 0.74f, false, skipSand403, fillSand403);
        claimed.push_back({502, 332, 568, 416});
        liftProp(stage, field, 858, 352, 916, 428, 376, 0.74f, false, skipSand403, fillSand403);
        claimed.push_back({854, 348, 920, 432});
        liftProp(stage, field, 826, 512, 884, 588, 536, 0.74f, false, skipSand403, fillSand403);
        claimed.push_back({822, 508, 888, 592});
    } else if (id == 473) {
        // Highway Rest Stop Cafe roof/signfront + 3 parked cars + P CHARGE sign + 2 green bins.
        liftFrontOnly(stage, field, 565, 60, 816, 176, 108, 0.56f, false, claimed);
        auto skipLot = [](int, int, Color c) {
            const int r = static_cast<int>((c >> 16) & 255u);
            const int g = static_cast<int>((c >> 8) & 255u);
            const int b = static_cast<int>(c & 255u);
            // Skip neutral asphalt/curb slabs (0x9c9c9c, 0x8b949c, 0xd5cdc5).
            return std::abs(r - g) <= 16 && std::abs(b - g) <= 18 && r >= 115 && r <= 220;
        };
        auto fillLot = [](int, int, Color base, Color) {
            return (base && base != 0xFF202020u) ? base : 0xFF9C9C9Cu;
        };
        liftProp(stage, field, 476, 86, 514, 146, 104, 0.74f, false, skipLot, fillLot);
        claimed.push_back({472, 82, 518, 150});
        liftProp(stage, field, 526, 86, 564, 146, 104, 0.74f, false, skipLot, fillLot);
        claimed.push_back({522, 82, 568, 150});
        liftProp(stage, field, 434, 182, 496, 236, 198, 0.74f, false, skipLot, fillLot);
        claimed.push_back({430, 178, 500, 240});
        liftProp(stage, field, 448, 252, 514, 304, 266, 0.78f, false, skipLot, fillLot);
        claimed.push_back({444, 248, 518, 308});
        liftProp(stage, field, 652, 250, 696, 286, 260, 0.80f, false, skipLot, fillLot);
        claimed.push_back({648, 246, 700, 290});
        liftProp(stage, field, 748, 250, 792, 286, 260, 0.80f, false, skipLot, fillLot);
        claimed.push_back({744, 246, 796, 290});
        liftProp(stage, field, 196, 408, 226, 464, 424, 0.82f, false, skipLot, fillLot);
        claimed.push_back({192, 404, 230, 468});
    }
}

} // namespace landmarks_ch2_8

#endif // REMASTER_LANDMARKS_CH2_8_HPP
