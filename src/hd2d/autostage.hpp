#ifndef REMASTER_AUTOSTAGE_HPP
#define REMASTER_AUTOSTAGE_HPP

#include "rom.hpp"
#include "exterior_props.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <unordered_map>
#include <vector>

namespace autostage {

struct Box {
    int left = 0;
    int top = 0;
    int end = 0;
    int foot = 0;
    int eave = 0;
    float pitch = 0.7f;
    bool extendTrunk = false;
    bool shadow = true;
};

struct Result {
    bool likelyIndoor = false;
    std::vector<Box> lifts;
    std::vector<std::uint8_t> borderVoid;
};

inline bool isVoidColor(Color c) {
    return c == 0u || c == 0xFF202020u || c == 0xFF000000u;
}

// Mother 3 uses 0xFF202020 as BOTH dark charcoal sprite ink on field.front (m87, m255, m256)
// and empty room-padding void. Treat it as drawn foreground art whenever field.base is solid.
inline bool isFrontArt(Color f, Color b) {
    return f != 0u && !(f == 0xFF202020u && isVoidColor(b));
}

inline int colorDist(Color a, Color b) {
    const int dr = static_cast<int>((a >> 16) & 255u) - static_cast<int>((b >> 16) & 255u);
    const int dg = static_cast<int>((a >> 8) & 255u) - static_cast<int>((b >> 8) & 255u);
    const int db = static_cast<int>(a & 255u) - static_cast<int>(b & 255u);
    return (dr < 0 ? -dr : dr) + (dg < 0 ? -dg : dg) + (db < 0 ? -db : db);
}

// Estimates the dominant nearby ground swatch around a tile row so trunks sitting on
// field.base can be attached to their lifted canopies without dragging flat grass/sand up.
inline Color sampleGroundSwatch(const FieldData& field, int left, int end, int y) {
    // Prefer the most frequent color directly inside the outer flanks of the tile row
    // itself (prevents orange cliff/dune borders 4px outside a palm from mismatching
    // the bright sand directly beneath the tree!).
    Color best = 0u;
    int bestCount = 0;
    const int y0 = std::max(0, y - 4);
    const int y1 = std::min(field.base.h, y + 4);
    const int flank = std::min(6, std::max(2, (end - left) / 6));
    std::vector<Color> samples;
    samples.reserve(128);
    for (int v = y0; v < y1; v += 2) {
        for (int u = left; u < std::min(end, left + flank); ++u) {
            const Color c = field.base.get(u, v);
            if (!isVoidColor(c)) samples.push_back(c);
        }
        for (int u = std::max(left, end - flank); u < end; ++u) {
            const Color c = field.base.get(u, v);
            if (!isVoidColor(c)) samples.push_back(c);
        }
    }
    if (!samples.empty()) {
        for (std::size_t i = 0; i < samples.size(); ++i) {
            int cnt = 0;
            for (std::size_t j = 0; j < samples.size(); ++j) {
                if (samples[j] == samples[i]) ++cnt;
            }
            if (cnt > bestCount) {
                bestCount = cnt;
                best = samples[i];
            }
        }
        if (best != 0u && bestCount * 3 >= static_cast<int>(samples.size())) return best;
    }
    const int sxL = left > 4 ? left - 4 : 0;
    const int sxR = end + 4 < field.base.w ? end + 4 : field.base.w - 1;
    const Color cL = field.base.get(sxL, y);
    const Color cR = field.base.get(sxR, y);
    if (!isVoidColor(cL)) return cL;
    if (!isVoidColor(cR)) return cR;
    return 0u;
}

// Rejects "hollow U-shaped" cliff-pillar lips & coral shelves where field.front holds only
// a top rim + side outlines while the interior cliff face or coral body sits on field.base
// (e.g. m18/m20/m218 sandstone pillar caps, m326..m331 coral disks & rock pinnacles).
inline bool isHollowTerrainCap(const FieldData& field, int x0, int y0, int x1, int y1) {
    const int pw = x1 - x0;
    const int ph = y1 - y0;
    if (pw < 32 || ph < 32) return false;
    const Color swatch = sampleGroundSwatch(field, x0, x1, y0 + ph / 2);
    if (!swatch) return false;
    int hollowRows = 0;
    const int vStart = y0 + (ph * 2) / 5;
    for (int v = vStart; v < y1; ++v) {
        int firstOpaque = -1, lastOpaque = -1;
        for (int u = x0; u < x1; ++u) {
            if (isFrontArt(field.front.get(u, v), field.base.get(u, v))) {
                if (firstOpaque < 0) firstOpaque = u;
                lastOpaque = u;
            }
        }
        if (firstOpaque < 0 || lastOpaque - firstOpaque < 24) continue;
        int gap = 0, nonGroundGap = 0;
        const int innerL = firstOpaque + 4;
        const int innerR = lastOpaque - 4;
        for (int u = innerL; u <= innerR; ++u) {
            const Color b = field.base.get(u, v);
            if (!isFrontArt(field.front.get(u, v), b)) {
                ++gap;
                if (!isVoidColor(b) && colorDist(b, swatch) > 44) ++nonGroundGap;
            }
        }
        if (gap >= 12 && nonGroundGap * 100 >= gap * 60 && gap * 100 >= (innerR - innerL + 1) * 35) {
            ++hollowRows;
        }
    }
    return hollowRows >= 6;
}

inline bool isRoomVoidColor(Color c) {
    if (!c) return true;
    const int r = static_cast<int>((c >> 16) & 255u);
    const int g = static_cast<int>((c >> 8) & 255u);
    const int b = static_cast<int>(c & 255u);
    const int mx = std::max({r, g, b});
    const int mn = std::min({r, g, b});
    // Flat dark padding colors used around Mother 3 cutaway rooms, underground caves,
    // and subterranean purple/mauve chasms (0x000000, 0x101010, 0x181818, 0x202020,
    // 0x202008, 0x292929, 0x313131, 0x413139, 0x39394a, 0x5a4a62).
    return (mx <= 54 && (mx - mn) <= 26) ||
           c == 0xFF413139u || c == 0xFF39394Au || c == 0xFF5A4A62u;
}

// Analyzes field.front vs field.base across 16x16 metatiles to automatically lift
// standalone foreground scenery (trees, signs, fences, posts, props) into cohesive
// upright surfaces on maps without handcrafted rules.
inline Result analyze(const FieldData& field) {
    Result out{};
    const int cols = field.columns;
    const int rows = field.rows;
    if (cols <= 0 || rows <= 0 || field.front.w != cols * 16 || field.front.h != rows * 16) {
        return out;
    }

    const int fw = field.base.w;
    const int fh = field.base.h;
    const std::size_t totalPx = field.base.pixel.size();
    std::size_t voidCount = 0;
    std::size_t frontCount = 0;
    for (std::size_t i = 0; i < totalPx; ++i) {
        const Color b = field.base.pixel[i];
        const Color f = field.front.pixel[i];
        if (f != 0u && f != 0xFF202020u) {
            ++frontCount;
        }
        if ((b == 0u || b == 0xFF202020u) && (f == 0u || f == 0xFF202020u)) {
            ++voidCount;
        }
    }

    // Detect cutaway rooms & underground caves by dominant flat-dark perimeter void
    // flood-filled inward from the 4 map edges (catches 0x313131, 0x101010, 0x202008, etc.
    // without touching true outdoor night maps like Burning Forest or New Pork Plaza).
    if (totalPx > 0) {
        std::vector<Color> edgeColors;
        edgeColors.reserve(static_cast<std::size_t>(fw + fh) * 2u);
        auto sampleComp = [&](int x, int y) {
            const Color f = field.front.get(x, y);
            return (f != 0u && f != 0xFF202020u) ? f : field.base.get(x, y);
        };
        for (int x = 0; x < fw; ++x) {
            edgeColors.push_back(sampleComp(x, 0));
            edgeColors.push_back(sampleComp(x, fh - 1));
        }
        for (int y = 0; y < fh; ++y) {
            edgeColors.push_back(sampleComp(0, y));
            edgeColors.push_back(sampleComp(fw - 1, y));
        }
        // Check what fraction of perimeter is dark void, and find its dominant exact swatch.
        int darkEdge = 0;
        for (Color c : edgeColors) {
            if (isRoomVoidColor(c)) ++darkEdge;
        }
        if (darkEdge * 100 >= static_cast<int>(edgeColors.size()) * 70 || voidCount * 4 > totalPx) {
            std::vector<std::uint8_t> vis(totalPx, 0u);
            std::vector<int> q;
            q.reserve(totalPx / 2u);
            auto tryEdge = [&](int x, int y) {
                if (static_cast<unsigned>(x) >= static_cast<unsigned>(fw) ||
                    static_cast<unsigned>(y) >= static_cast<unsigned>(fh)) return;
                const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(fw) + static_cast<std::size_t>(x);
                if (vis[idx]) return;
                const Color f = field.front.pixel[idx];
                const Color c = (f != 0u && f != 0xFF202020u) ? f : field.base.pixel[idx];
                if (isRoomVoidColor(c)) {
                    vis[idx] = 1u;
                    q.push_back(static_cast<int>(idx));
                }
            };
            for (int x = 0; x < fw; ++x) { tryEdge(x, 0); tryEdge(x, fh - 1); }
            for (int y = 0; y < fh; ++y) { tryEdge(0, y); tryEdge(fw - 1, y); }
            for (std::size_t qi = 0; qi < q.size(); ++qi) {
                const int idx = q[qi];
                const int cx = idx % fw;
                const int cy = idx / fw;
                if (cx > 0) tryEdge(cx - 1, cy);
                if (cx + 1 < fw) tryEdge(cx + 1, cy);
                if (cy > 0) tryEdge(cx, cy - 1);
                if (cy + 1 < fh) tryEdge(cx, cy + 1);
            }
            if (voidCount * 4 > totalPx || q.size() * 4 >= totalPx) {
                out.likelyIndoor = true;
                out.borderVoid = std::move(vis);
                return out;
            }
        }
    }

    // Side-view railroad tunnels / deep cliff strips (16 rows tall) whose entire lower border
    // is solid near-black void (e.g. m38, m40, m43, m45, m204, m381, m386, m402, m404).
    // Mark as room so sunny sky, mountains, and floating leaves never render inside tunnels.
    if (rows <= 16 && fh >= 32) {
        int bottomVoid = 0;
        for (int y = fh - 2; y < fh; ++y) {
            for (int x = 0; x < fw; ++x) {
                const Color f = field.front.get(x, y);
                const Color c = (f != 0u && f != 0xFF202020u) ? f : field.base.get(x, y);
                const int mx = std::max({static_cast<int>((c >> 16) & 255u),
                                         static_cast<int>((c >> 8) & 255u),
                                         static_cast<int>(c & 255u)});
                if (!c || mx <= 14 || c == 0xFF202020u) ++bottomVoid;
            }
        }
        if (bottomVoid * 100 >= fw * 2 * 88) {
            out.likelyIndoor = true;
            return out;
        }
    }

    // If front covers >72% of the map, it acts as a full room/wall layer rather than props.
    if (totalPx > 0 && frontCount * 100 > totalPx * 72) {
        return out;
    }

    const std::size_t tileCount = static_cast<std::size_t>(cols) * static_cast<std::size_t>(rows);
    std::vector<std::uint8_t> active(tileCount, 0u);
    std::vector<std::uint8_t> visited(tileCount, 0u);

    for (int ty = 0; ty < rows; ++ty) {
        for (int tx = 0; tx < cols; ++tx) {
            int opaqueFront = 0;
            int opaqueBase = 0;
            for (int j = 0; j < 16; ++j) {
                for (int i = 0; i < 16; ++i) {
                    const Color f = field.front.get(tx * 16 + i, ty * 16 + j);
                    const Color b = field.base.get(tx * 16 + i, ty * 16 + j);
                    if (isFrontArt(f, b)) ++opaqueFront;
                    if (!isVoidColor(b)) ++opaqueBase;
                }
            }
            if (opaqueFront >= 48 && opaqueBase >= 32) {
                active[static_cast<std::size_t>(ty * cols + tx)] = 1u;
            }
        }
    }

    std::vector<int> queue;
    queue.reserve(64);
    constexpr int kMaxLifts = 256;

    for (int ty = 0; ty < rows; ++ty) {
        for (int tx = 0; tx < cols; ++tx) {
            const int start = ty * cols + tx;
            if (!active[static_cast<std::size_t>(start)] || visited[static_cast<std::size_t>(start)]) {
                continue;
            }

            queue.clear();
            queue.push_back(start);
            visited[static_cast<std::size_t>(start)] = 1u;
            int minX = tx, maxX = tx, minY = ty, maxY = ty;

            for (std::size_t q = 0; q < queue.size(); ++q) {
                const int idx = queue[q];
                const int cx = idx % cols;
                const int cy = idx / cols;
                if (cx < minX) minX = cx;
                if (cx > maxX) maxX = cx;
                if (cy < minY) minY = cy;
                if (cy > maxY) maxY = cy;

                static constexpr int kDirs[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
                for (int d = 0; d < 4; ++d) {
                    const int nx = cx + kDirs[d][0];
                    const int ny = cy + kDirs[d][1];
                    if (nx < 0 || nx >= cols || ny < 0 || ny >= rows) continue;
                    const std::size_t nIdx = static_cast<std::size_t>(ny * cols + nx);
                    if (active[nIdx] && !visited[nIdx]) {
                        visited[nIdx] = 1u;
                        queue.push_back(static_cast<int>(nIdx));
                    }
                }
            }

            const int tw = maxX - minX + 1;
            const int th = maxY - minY + 1;
            // Skip oversized continuous bands, map-edge crops, and thin horizontal slivers
            // (which slice truck cabs, excavator booms, umbrella canopies, logs, or arches).
            if (tw > 6 || th > 5 || queue.empty()) continue;
            if (th == 1 && tw >= 3) continue;
            if (minX == 0 || minY == 0 || maxX == cols - 1 || maxY == rows - 1) continue;

            const int pxLeft = minX * 16;
            const int pxTop  = minY * 16;
            const int pxEnd  = (maxX + 1) * 16;
            int pxFoot       = (maxY + 1) * 16;
            const int pw     = pxEnd - pxLeft;
            const int ph     = pxFoot - pxTop;

            // Only attach a base-layer trunk row for compact tree-like silhouettes (2-4 tiles wide)
            // where the center of the row directly beneath contains non-ground vertical pixels.
            bool extendTrunk = false;
            if (tw >= 2 && tw <= 4 && th >= 2 && th <= 4 && maxY + 1 < rows) {
                const int trunkY0 = pxFoot;
                const int midL = pxLeft + pw / 4;
                const int midR = pxEnd - pw / 4;
                const Color swatch = sampleGroundSwatch(field, pxLeft, pxEnd, trunkY0 + 8);
                if (swatch != 0u) {
                    int nonGround = 0;
                    int sideNonGround = 0;
                    for (int j = 0; j < 16; ++j) {
                        for (int u = pxLeft; u < pxEnd; ++u) {
                            const Color c = field.base.get(u, trunkY0 + j);
                            if (c != 0u && colorDist(c, swatch) > 36) {
                                if (u >= midL && u < midR) ++nonGround;
                                else ++sideNonGround;
                            }
                        }
                    }
                    // Centered narrow trunk pixels with mostly open ground beside it.
                    if (nonGround >= 80 && nonGround <= (midR - midL) * 14 && sideNonGround * 2 < nonGround) {
                        pxFoot += 16;
                        extendTrunk = true;
                    }
                }
            }

            // Reject front-layer slices sitting inside a continuous building wall/roof/sign,
            // straight tile-cut cliff/riverbank overhangs, diagonal fences, or pine centers
            // whose matching non-outline branches/twigs continue onto field.base across the tile edge.
            const int frontEndCheck = extendTrunk ? (pxFoot - 16) : pxFoot;
            {
                auto isDarkLine = [](Color c) {
                    const int r = static_cast<int>((c >> 16) & 255u);
                    const int g = static_cast<int>((c >> 8) & 255u);
                    const int b = static_cast<int>(c & 255u);
                    return (77 * r + 150 * g + 29 * b) < 64 * 256;
                };
                const Color edgeSwatch = sampleGroundSwatch(field, pxLeft, pxEnd, pxTop + ph / 2);
                int contL = 0, contR = 0, rawL = 0, rawR = 0, outNonBgL = 0, outNonBgR = 0;
                for (int v = pxTop; v < frontEndCheck; ++v) {
                    const Color fl = field.front.get(pxLeft, v);
                    const Color bAtL = field.base.get(pxLeft, v);
                    const Color bl = field.base.get(pxLeft - 1, v);
                    if (isFrontArt(fl, bAtL) && bl && bl != 0xFF202020u) {
                        if (colorDist(fl, bl) < 95) {
                            ++rawL;
                            if (!isDarkLine(fl) && !isDarkLine(bl) && colorDist(fl, bl) < 52) ++contL;
                        }
                        if (edgeSwatch != 0u && colorDist(bl, edgeSwatch) > 36) ++outNonBgL;
                    }
                    const Color fr = field.front.get(pxEnd - 1, v);
                    const Color bAtR = field.base.get(pxEnd - 1, v);
                    const Color br = field.base.get(pxEnd, v);
                    if (isFrontArt(fr, bAtR) && br && br != 0xFF202020u) {
                        if (colorDist(fr, br) < 95) {
                            ++rawR;
                            if (!isDarkLine(fr) && !isDarkLine(br) && colorDist(fr, br) < 52) ++contR;
                        }
                        if (edgeSwatch != 0u && colorDist(br, edgeSwatch) > 36) ++outNonBgR;
                    }
                }
                int contT = 0, contB = 0, rawT = 0, rawB = 0;
                for (int u = pxLeft; u < pxEnd; ++u) {
                    const Color ft = field.front.get(u, pxTop);
                    const Color bAtT = field.base.get(u, pxTop);
                    const Color bt = field.base.get(u, pxTop - 1);
                    if (isFrontArt(ft, bAtT) && bt && bt != 0xFF202020u && colorDist(ft, bt) < 95) {
                        ++rawT;
                        if (!isDarkLine(ft) && !isDarkLine(bt) && colorDist(ft, bt) < 52) ++contT;
                    }
                    if (!extendTrunk) {
                        const Color fb = field.front.get(u, frontEndCheck - 1);
                        const Color bAtB = field.base.get(u, frontEndCheck - 1);
                        const Color bb = field.base.get(u, frontEndCheck);
                        if (isFrontArt(fb, bAtB) && bb && bb != 0xFF202020u && colorDist(fb, bb) < 95) {
                            ++rawB;
                            if (!isDarkLine(fb) && !isDarkLine(bb) && colorDist(fb, bb) < 52) ++contB;
                        }
                    }
                }
                if (contL >= 8 || contR >= 8) continue;
                if (!extendTrunk && (contT >= std::max(8, pw / 4) || contB >= std::max(8, pw / 3))) continue;
                if (!extendTrunk && isHollowTerrainCap(field, pxLeft, pxTop, pxEnd, pxFoot)) continue;
                if (tw == 1 && th >= 2 && (rawT >= 4 || rawB >= 4 || rawL >= 3 || rawR >= 3)) continue;
                if (tw == 2 && extendTrunk && (outNonBgL >= 12 || outNonBgR >= 12)) continue;
            }
            if (!extendTrunk) {
                if (tw <= 2) {
                    int edgeL = 0, edgeR = 0;
                    for (int v = pxTop; v < pxFoot; ++v) {
                        if (field.front.get(pxLeft, v) != 0u) ++edgeL;
                        if (field.front.get(pxEnd - 1, v) != 0u) ++edgeR;
                    }
                    if (tw == 1 && (edgeL * 4 >= ph * 3 || edgeR * 4 >= ph * 3)) {
                        continue;
                    }
                    if (tw == 2 && (edgeL * 4 >= ph * 3 || edgeR * 4 >= ph * 3)) {
                        continue;
                    }
                }
                int busySide = 0;
                const int checkY0 = pxTop + ph / 2;
                const int lx = pxLeft > 0 ? pxLeft - 1 : pxLeft;
                const int rx = pxEnd < field.base.w ? pxEnd : field.base.w - 1;
                for (int v = checkY0 + 1; v < pxFoot; ++v) {
                    if (colorDist(field.base.get(lx, v), field.base.get(lx, v - 1)) > 28) ++busySide;
                    if (colorDist(field.base.get(rx, v), field.base.get(rx, v - 1)) > 28) ++busySide;
                }
                if (busySide >= std::max(4, ph / 8)) {
                    continue;
                }
            }

            float pitch = 0.68f;
            int eave = pxTop + ph / 4;
            if (extendTrunk) {
                pitch = 0.83f;
                eave = pxTop + 16;
            } else if (ph <= 32) {
                pitch = 0.85f;
                eave = pxTop + ph / 6;
            } else if (pw <= 40 && ph >= 32) {
                pitch = 0.82f;
                eave = pxTop + ph / 6;
            } else if (pw >= 48 && ph >= 48) {
                pitch = 0.54f;
                eave = pxTop + ph / 3;
            }

            out.lifts.push_back(Box{pxLeft, pxTop, pxEnd, pxFoot, eave, pitch, extendTrunk, true});
            if (static_cast<int>(out.lifts.size()) >= kMaxLifts) {
                return out;
            }
        }
    }

    return out;
}

// Every object stands up whole or stays flat whole. Past the edge of a complete
// cutout there is ground people walk on, or another cutout; anything else is a
// part of the object that was left behind.
template <class StageType>
inline void mendCuts(StageType& stage, const FieldData& field) {
    auto& all = stage.scenery;
    const int W = stage.original.w, H = stage.original.h;
    std::unordered_map<Color, int> walked;
    int steps = 0;
    for (int r = 0; r < field.rows; r++) for (int c = 0; c < field.columns; c++) {
        const unsigned a = field.attr[size_t(r) * field.columns + c];
        if ((a | a >> 16) & 1) continue;
        for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) ++walked[stage.original.get(c * 16 + x, r * 16 + y)], ++steps;
    }
    auto ground = [&](Color c) { auto it = walked.find(c); return !c || (it != walked.end() && it->second > steps * .002f); };
    auto ink = [](Color c) { return (c >> 16 & 255) < 60 && (c >> 8 & 255) < 60 && (c & 255) < 60; };
    std::vector<uint8_t> covered(size_t(W) * H);
    auto mark = [&](const auto& s, int by) {
        for (int y = 0; y < s.art.h; y++) for (int x = 0; x < s.art.w; x++)
            if (s.art.get(x, y) && unsigned(s.left + x) < unsigned(W) && unsigned(s.top + y) < unsigned(H)) covered[size_t(s.top + y) * W + s.left + x] += uint8_t(by);
    };
    for (const auto& s : all) mark(s, 1);
    for (bool again = true; again;) {
        again = false;
        for (auto& s : all) {
            int edge = 0, left = 0, run = 0, total = 0, straight = 0;
            std::vector<int> down(size_t(s.art.w) * 2), across(size_t(s.art.h) * 2);
            for (int y = 0; y < s.art.h; y++) for (int x = 0; x < s.art.w; x++) {
                const Color c = s.art.get(x, y);
                if (!c) continue;
                ++total;
                for (auto [dx, dy] : {std::pair{-1, 0}, {1, 0}, {0, -1}, {0, 1}}) {
                    const int X = s.left + x + dx, Y = s.top + y + dy;
                    if (s.art.get(x + dx, y + dy) || unsigned(X) >= unsigned(W) || unsigned(Y) >= unsigned(H)) continue;
                    ++edge;
                    const Color past = stage.original.get(X, Y);
                    if (covered[size_t(Y) * W + X]) continue;
                    const bool on = past == c && !ink(c);          // the same patch goes on
                    if (on) ++run;
                    else if (!ground(past) && !ink(past)) ++left;
                    else continue;
                    // A knife cuts straight; outlines do not run that way for long.
                    straight = std::max(straight, dx ? ++down[size_t(x) * 2 + (dx > 0)] : ++across[size_t(y) * 2 + (dy > 0)]);
                }
            }
            if (!total || (straight < 12 && run * 12 < edge && left * (s.foliage ? 4 : 7) < edge)) continue;
            mark(s, -1);
            for (int y = 0; y < s.art.h; y++) for (int x = 0; x < s.art.w; x++) if (s.art.get(x, y)) {
                stage.ground.put(s.left + x, s.top + y, stage.original.get(s.left + x, s.top + y));
                s.art.put(x, y, 0u);
            }
            again = true;
        }
    }
    all.erase(std::remove_if(all.begin(), all.end(), [](const auto& s) {
        return std::all_of(s.art.pixel.begin(), s.art.pixel.end(), [](Color c) { return !c; });
    }), all.end());
}

template <class StageType>
inline void populate(StageType& stage, const FieldData& field) {
    const Result res = analyze(field);
    // Chapter 6 Sunflower Field (m68, m69): #000000 marks the open sky behind the
    // golden flowers, not an indoor room void. Keep stage.room false so skyHorizon()
    // fills the sky seamlessly with daylight, golden sunset, or starry night clouds.
    if (stage.id == 68 || stage.id == 69) {
        stage.room = false;
        const int gw = stage.ground.w;
        const int gh = stage.ground.h;
        for (int y = 0; y < gh; ++y) {
            for (int x = 0; x < gw; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * static_cast<std::size_t>(gw) + static_cast<std::size_t>(x);
                const Color f = field.front.pixel[i];
                const Color b = field.base.pixel[i];
                // Clear repeating left-edge GBA parallax white cloud sheet on m69 (extends into notch at x~256..288).
                if (stage.id == 69 && x < 304 && y < 236 && (f == 0xFFF6FFFFu || (x < 256 && f == 0u))) {
                    stage.ground.pixel[i] = 0u;
                    continue;
                }
                if (f != 0u) continue;
                // Clear both #000000 transparency and the left-edge 256px repeating sky/cloud strip.
                if (b == 0u || b == 0xFF000000u || b == 0xFF202020u ||
                    (stage.id == 68 && x < 256 && y < 420) ||
                    (stage.id == 69 && x < 256)) {
                    stage.ground.pixel[i] = 0u;
                }
            }
        }
        return;
    }
    if (res.likelyIndoor && stage.id != 446) {  // the burning shore ends in the dark, but is no room
        stage.room = true;
        stage.hung = stage.pane();
        // Clear border-connected flat dark void pixels to transparent so scene.hpp fills
        // them seamlessly with lighting::roomBackdrop (keeping all interior 0x313131 ink outlines!).
        if (res.borderVoid.size() == stage.ground.pixel.size()) {
            for (std::size_t i = 0; i < res.borderVoid.size(); ++i) {
                if (res.borderVoid[i]) {
                    stage.ground.pixel[i] = 0u;
                }
            }
        }
        return;
    }

    // Lift complete showcase landmarks first and record claimed bounds so autostage never double-lifts them.
    std::vector<std::array<int, 4>> claimedRects;
    exterior_props::liftShowcaseLandmarks(stage, field, claimedRects);

    // Pixel-level 8-connected component lifting on field.front catches crisp standalone trees,
    // cacti, boulders, street signs, and statues (e.g. m48, m56, m465, m503, m255) that sit
    // offset across 16x16 tile seams or neighbor other sprites without slicing anything.
    auto liftFrontComponents = [&]() {
        const int fw = field.base.w;
        const int fh = field.base.h;
        if (fw < 32 || fh < 32 || stage.id == 21 || stage.id == 141 || stage.id == 103 ||
            stage.id == 268 || stage.id == 290 || stage.id == 292 || stage.id == 893) return;
        const std::size_t n = static_cast<std::size_t>(fw) * static_cast<std::size_t>(fh);
        std::size_t frontPx = 0;
        for (Color f : field.front.pixel) {
            if (f != 0u && f != 0xFF202020u) ++frontPx;
        }
        // Skip maps where field.front IS the continuous wall/cliff/snow terrain rather than props.
        if (n == 0 || frontPx * 100 > n * 62) return;

        std::vector<std::uint8_t> vis(n, 0u);
        std::vector<int> q;
        q.reserve(2048);
        int added = 0;
        for (int y = 0; y < fh && added < 96; ++y) {
            for (int x = 0; x < fw && added < 96; ++x) {
                const std::size_t start = static_cast<std::size_t>(y) * static_cast<std::size_t>(fw) + static_cast<std::size_t>(x);
                if (vis[start]) continue;
                const Color sf = field.front.pixel[start];
                if (sf == 0u || sf == 0xFF202020u) continue;
                q.clear();
                q.push_back(static_cast<int>(start));
                vis[start] = 1u;
                int x0 = x, x1 = x + 1, y0 = y, y1 = y + 1;
                for (std::size_t qi = 0; qi < q.size(); ++qi) {
                    const int idx = q[qi];
                    const int cx = idx % fw;
                    const int cy = idx / fw;
                    if (cx < x0) x0 = cx;
                    if (cx + 1 > x1) x1 = cx + 1;
                    if (cy < y0) y0 = cy;
                    if (cy + 1 > y1) y1 = cy + 1;
                    for (int dy = -1; dy <= 1; ++dy) {
                        const int ny = cy + dy;
                        if (static_cast<unsigned>(ny) >= static_cast<unsigned>(fh)) continue;
                        for (int dx = -1; dx <= 1; ++dx) {
                            const int nx = cx + dx;
                            if (static_cast<unsigned>(nx) >= static_cast<unsigned>(fw)) continue;
                            const std::size_t ni = static_cast<std::size_t>(ny) * static_cast<std::size_t>(fw) + static_cast<std::size_t>(nx);
                            if (vis[ni]) continue;
                            const Color nf = field.front.pixel[ni];
                            if (nf != 0u && nf != 0xFF202020u) {
                                vis[ni] = 1u;
                                q.push_back(static_cast<int>(ni));
                            }
                        }
                    }
                }
                const int pw = x1 - x0;
                const int ph = y1 - y0;
                if (static_cast<int>(q.size()) < 190) continue;
                if (pw < 16 || ph < 18 || pw > 112 || ph > 128) continue;
                if (ph <= 18 && pw >= 48) continue; // Reject horizontal slivers.
                if (x0 == 0 || y0 == 0 || x1 == fw || y1 == fh) continue; // Keep border-cropped pieces anchored.
                bool overlaps = false;
                for (const auto& rc : claimedRects) {
                    if (x0 < rc[2] && rc[0] < x1 && y0 < rc[3] && rc[1] < y1) {
                        overlaps = true;
                        break;
                    }
                }
                if (overlaps) continue;
                // Check seam continuity: reject front pieces sliced straight across a base-layer continuation
                // or dominated by redundant front==base flat terrain tiles (e.g. m30/m209 grass crosses, m503).
                int unbacked = 0;
                int sameAsBase = 0;
                for (int idx : q) {
                    const Color f = field.front.pixel[static_cast<std::size_t>(idx)];
                    const Color behind = field.base.pixel[static_cast<std::size_t>(idx)];
                    if (behind == 0u || behind == 0xFF202020u) ++unbacked;
                    else if (f == behind) ++sameAsBase;
                }
                if (unbacked * 20 > static_cast<int>(q.size())) continue;
                if (sameAsBase * 100 >= static_cast<int>(q.size()) * 35) continue;
                // Ensure the component silhouette is compact (not a sparse diagonal wire or huge bar).
                if (static_cast<int>(q.size()) * 100 < pw * ph * 18) continue;

                // Reject if component pixels butt straight up against matching non-dark base pixels
                // on any of the 4 edges (tile-clipped walls, snow blocks, cliff faces & ledges).
                auto isDark = [](Color c) {
                    const int r = static_cast<int>((c >> 16) & 255u);
                    const int g = static_cast<int>((c >> 8) & 255u);
                    const int b = static_cast<int>(c & 255u);
                    return (77 * r + 150 * g + 29 * b) < 64 * 256;
                };
                int contL = 0, contR = 0, contT = 0, contB = 0;
                for (int idx : q) {
                    const int cx = idx % fw;
                    const int cy = idx / fw;
                    const Color f = field.front.pixel[static_cast<std::size_t>(idx)];
                    if (isDark(f)) continue;
                    if (cx == x0 && cx > 0) {
                        const Color bl = field.base.get(cx - 1, cy);
                        if (bl && !isVoidColor(bl) && !isDark(bl) && colorDist(f, bl) < 48) ++contL;
                    }
                    if (cx == x1 - 1 && cx + 1 < fw) {
                        const Color br = field.base.get(cx + 1, cy);
                        if (br && !isVoidColor(br) && !isDark(br) && colorDist(f, br) < 48) ++contR;
                    }
                    if (cy == y0 && cy > 0) {
                        const Color bt = field.base.get(cx, cy - 1);
                        if (bt && !isVoidColor(bt) && !isDark(bt) && colorDist(f, bt) < 48) ++contT;
                    }
                    if (cy == y1 - 1 && cy + 1 < fh) {
                        const Color bb = field.base.get(cx, cy + 1);
                        if (bb && !isVoidColor(bb) && !isDark(bb) && colorDist(f, bb) < 48) ++contB;
                    }
                }
                if (contL >= std::max(8, ph / 5) || contR >= std::max(8, ph / 5)) continue;
                if (contT >= std::max(8, pw / 4) || contB >= std::max(10, pw / 3)) continue;
                if (isHollowTerrainCap(field, x0, y0, x1, y1)) continue;

                // Reject flat tile-cut cliff overhangs with razor-straight bottom edges (e.g. m4/m33/m406).
                int runB = 0, maxRunB = 0;
                for (int ux = x0; ux < x1; ++ux) {
                    const std::size_t bi = static_cast<std::size_t>(y1 - 1) * static_cast<std::size_t>(fw) + static_cast<std::size_t>(ux);
                    if (isFrontArt(field.front.pixel[bi], field.base.pixel[bi])) {
                        ++runB;
                        if (runB > maxRunB) maxRunB = runB;
                    } else {
                        runB = 0;
                    }
                }
                if (pw >= 48 && ph <= 48 && maxRunB * 100 >= pw * 85) continue;

                // Verify if foliage-like (pine trees, oaks, bushes, cacti).
                int greenPx = 0;
                for (int idx : q) {
                    const Color f = field.front.pixel[static_cast<std::size_t>(idx)];
                    const int r = static_cast<int>((f >> 16) & 255u);
                    const int g = static_cast<int>((f >> 8) & 255u);
                    const int b = static_cast<int>(f & 255u);
                    if ((g > r + 16 && g > b + 6) || (b > r + 16 && r > g + 8)) ++greenPx;
                }
                const bool isFol = greenPx * 5 >= static_cast<int>(q.size());
                // Reject wide sparse curved cliff-edge rims (e.g. m18/m20/m218) while keeping narrow streetlights (m66).
                if (!isFol && pw >= 56 && ph <= 44 && static_cast<int>(q.size()) * 100 < pw * ph * 32) continue;

                // Attach adjacent 1px 0xFF202020 charcoal ink outlines directly bordering this
                // component (keeps every lifted shrub/sign/pine crisply outlined & eliminates
                // hollow outline ghosts on stage.ground without merging neighboring sprites!).
                const std::size_t coreCount = q.size();
                for (std::size_t qi = 0; qi < coreCount; ++qi) {
                    const int cx = q[qi] % fw;
                    const int cy = q[qi] / fw;
                    static constexpr int kN4[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
                    for (int d = 0; d < 4; ++d) {
                        const int nx = cx + kN4[d][0];
                        const int ny = cy + kN4[d][1];
                        if (static_cast<unsigned>(nx) >= static_cast<unsigned>(fw) ||
                            static_cast<unsigned>(ny) >= static_cast<unsigned>(fh)) continue;
                        const std::size_t ni = static_cast<std::size_t>(ny) * static_cast<std::size_t>(fw) + static_cast<std::size_t>(nx);
                        if (vis[ni]) continue;
                        if (field.front.pixel[ni] == 0xFF202020u && !isVoidColor(field.base.pixel[ni])) {
                            vis[ni] = 1u;
                            q.push_back(static_cast<int>(ni));
                            if (nx < x0) x0 = nx;
                            if (nx + 1 > x1) x1 = nx + 1;
                            if (ny < y0) y0 = ny;
                            if (ny + 1 > y1) y1 = ny + 1;
                        }
                    }
                }
                const int lw = x1 - x0;
                const int lh = y1 - y0;
                const float pitch = (lh <= 32) ? 0.85f : (lw >= 56 && lh >= 52 ? 0.56f : 0.80f);
                const int eave = y0 + (isFol ? lh / 4 : lh / 3);

                using SurfaceT = typename std::decay_t<decltype(stage.scenery)>::value_type;
                SurfaceT s{x0, y0, y1, eave, pitch, Image(lw, lh), false, false, isFol};
                for (int idx : q) {
                    const int cx = idx % fw;
                    const int cy = idx / fw;
                    s.art.put(cx - x0, cy - y0, field.front.pixel[static_cast<std::size_t>(idx)]);
                    const Color behind = field.base.pixel[static_cast<std::size_t>(idx)];
                    if (behind != 0u && behind != 0xFF202020u) {
                        stage.ground.put(cx, cy, behind);
                    } else {
                        for (int d = 1; d <= 3; ++d) {
                            const Color cL = (cx - d >= 0) ? stage.original.get(cx - d, cy) : 0u;
                            if (cL != 0u && cL != 0xFF202020u && cL != 0xFF313131u) {
                                stage.ground.put(cx, cy, cL);
                                break;
                            }
                            const Color cR = (cx + d < stage.original.w) ? stage.original.get(cx + d, cy) : 0u;
                            if (cR != 0u && cR != 0xFF202020u && cR != 0xFF313131u) {
                                stage.ground.put(cx, cy, cR);
                                break;
                            }
                        }
                    }
                }
                stage.scenery.push_back(std::move(s));
                claimedRects.push_back({x0, y0, x1, y1});
                ++added;
            }
        }
    };

    // Run tile-grid autostage first for trunk-extended trees, then pixel-level splitter for clean
    // standalone front components missed by 16x16 grid merging (trees, cacti, signs, statues).
    for (const Box& b : res.lifts) {
        bool overlapsClaimed = false;
        for (const auto& rc : claimedRects) {
            if (b.left < rc[2] && rc[0] < b.end && b.top < rc[3] && rc[1] < b.foot) {
                overlapsClaimed = true;
                break;
            }
        }
        if (overlapsClaimed) continue;
        const int w = b.end - b.left;
        const int h = b.foot - b.top;
        if (w <= 0 || h <= 0) continue;

        using SurfaceT = typename std::decay_t<decltype(stage.scenery)>::value_type;
        SurfaceT s{b.left, b.top, b.foot, b.eave, b.pitch, Image(w, h), false};
        int copied = 0;
        bool supported = true;
        Image fill(w,h);

        const int frontEndY = b.extendTrunk ? (b.foot - 16) : b.foot;
        for (int v = b.top; v < frontEndY; ++v) {
            for (int u = b.left; u < b.end; ++u) {
                const Color f = field.front.get(u, v);
                const Color behind = field.base.get(u, v);
                if (!isFrontArt(f, behind)) {
                    continue;
                }
                s.art.put(u - b.left, v - b.top, f);
                ++copied;

                if (behind != 0u && behind != 0xFF202020u) {
                    fill.put(u-b.left,v-b.top,behind);
                } else {
                    Color cleanSide = 0u;
                    for (int d = 1; d <= 3 && !cleanSide; ++d) {
                        const Color cL = (b.left - d >= 0) ? stage.original.get(b.left - d, v) : 0u;
                        if (cL != 0u && cL != 0xFF202020u && cL != 0xFF313131u) cleanSide = cL;
                        else {
                            const Color cR = (b.end - 1 + d < stage.original.w) ? stage.original.get(b.end - 1 + d, v) : 0u;
                            if (cR != 0u && cR != 0xFF202020u && cR != 0xFF313131u) cleanSide = cR;
                        }
                    }
                    if (cleanSide) fill.put(u - b.left, v - b.top, cleanSide);
                    else supported = false;
                }
            }
        }

        // Attach the centered base-layer tree trunk cleanly so lifted canopies never float,
        // while excluding Mother 3's baked base-layer turf/dirt shadow ovals so trees do not
        // show a flat ring or double shadow underneath Scene's directional cast shadow.
        if (b.extendTrunk) {
            const Color swatch = sampleGroundSwatch(field, b.left, b.end, frontEndY + 8);
            const auto lum = [](Color col) {
                return static_cast<int>((col >> 16) & 255u) * 3 +
                       static_cast<int>((col >> 8) & 255u) * 4 +
                       static_cast<int>(col & 255u);
            };
            const auto isGroundShadow = [&](Color col) -> bool {
                if (swatch == 0u || col == 0u) return false;
                const int cr = static_cast<int>((col >> 16) & 255u);
                const int cg = static_cast<int>((col >> 8) & 255u);
                const int cb = static_cast<int>(col & 255u);
                if (cr < 48 && cg < 48 && cb < 48) return false; // Preserve dark ink outlines.
                const int sr = static_cast<int>((swatch >> 16) & 255u);
                const int sg = static_cast<int>((swatch >> 8) & 255u);
                const int sb = static_cast<int>(swatch & 255u);
                // Restrict strictly to darkened turf-green shadow rings on green grass so
                // tan/brown/crimson tree trunks (r >= g) are never thinned out.
                if (sg < sr + 24 || sg < sb + 12) return false;
                if (cg < cr + 24 || cg < cb + 12) return false;
                const int cl = lum(col), sl = lum(swatch);
                if (cl > sl + 40) return false;
                const float cn = std::sqrt(static_cast<float>(cr * cr + cg * cg + cb * cb));
                const float sn = std::sqrt(static_cast<float>(sr * sr + sg * sg + sb * sb));
                if (cn < 1.0f || sn < 1.0f) return false;
                const float dot = static_cast<float>(cr * sr + cg * sg + cb * sb) / (cn * sn);
                return dot >= 0.965f;
            };
            const int midL = b.left + w / 4;
            const int midR = b.end - w / 4;
            for (int v = frontEndY; v < b.foot; ++v) {
                for (int u = midL; u < midR; ++u) {
                    const Color c = field.base.get(u, v);
                    if (c == 0u || c == 0xFF202020u || (swatch != 0u && colorDist(c, swatch) <= 36)) continue;
                    Color rowFill = swatch;
                    const Color cL = (b.left > 0) ? field.base.get(b.left - 1, v) : 0u;
                    const Color cR = (b.end < field.base.w) ? field.base.get(b.end, v) : 0u;
                    const bool okL = !isVoidColor(cL) && (swatch == 0u || colorDist(cL, swatch) <= 44);
                    const bool okR = !isVoidColor(cR) && (swatch == 0u || colorDist(cR, swatch) <= 44);
                    if (okL && okR) {
                        const int t = (u - midL) * 256 / std::max(1, midR - midL);
                        const int r = (static_cast<int>((cL >> 16) & 255u) * (256 - t) + static_cast<int>((cR >> 16) & 255u) * t + 128) >> 8;
                        const int g = (static_cast<int>((cL >> 8) & 255u) * (256 - t) + static_cast<int>((cR >> 8) & 255u) * t + 128) >> 8;
                        const int bl = (static_cast<int>(cL & 255u) * (256 - t) + static_cast<int>(cR & 255u) * t + 128) >> 8;
                        rowFill = 0xFF000000u | (static_cast<unsigned>(r) << 16) | (static_cast<unsigned>(g) << 8) | static_cast<unsigned>(bl);
                    } else if (okL) {
                        rowFill = cL;
                    } else if (okR) {
                        rowFill = cR;
                    }
                    if (isGroundShadow(c)) {
                        if (rowFill != 0u) fill.put(u - b.left, v - b.top, rowFill);
                        continue;
                    }
                    s.art.put(u - b.left, v - b.top, c);
                    ++copied;
                    if (rowFill != 0u) {
                        fill.put(u - b.left, v - b.top, rowFill);
                    }
                }
            }
            // Drop disconnected corner-clipped fragments from adjacent canopies (keep anything
            // attached to the trunk region or representing a major portion of the tree).
            std::size_t totalOpaque = 0;
            for (Color px : s.art.pixel) if (px) ++totalOpaque;
            std::vector<uint8_t> vis(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0u);
            std::vector<int> q;
            for (int start = 0; start < w * h; ++start) {
                if (vis[static_cast<std::size_t>(start)] || !s.art.pixel[static_cast<std::size_t>(start)]) continue;
                q.clear();
                q.push_back(start);
                vis[static_cast<std::size_t>(start)] = 1u;
                bool hitsTrunk = false;
                for (std::size_t qi = 0; qi < q.size(); ++qi) {
                    const int ux = q[qi] % w, uy = q[qi] / w;
                    if (b.top + uy >= frontEndY - 2) hitsTrunk = true;
                    for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
                        const int nx = ux + dx, ny = uy + dy;
                        if (nx < 0 || nx >= w || ny < 0 || ny >= h) continue;
                        const int ni = ny * w + nx;
                        if (!vis[static_cast<std::size_t>(ni)] && s.art.pixel[static_cast<std::size_t>(ni)]) {
                            vis[static_cast<std::size_t>(ni)] = 1u;
                            q.push_back(ni);
                        }
                    }
                }
                if (!hitsTrunk && q.size() * 3 < totalOpaque) {
                    for (int idx : q) {
                        s.art.pixel[static_cast<std::size_t>(idx)] = 0u;
                        fill.pixel[static_cast<std::size_t>(idx)] = 0u;
                    }
                }
            }
        }

        if (supported && copied >= 160) {
            for(int y=0;y<h;y++)for(int x=0;x<w;x++)
                if(fill.get(x,y))stage.ground.put(x+b.left,y+b.top,fill.get(x,y));
            stage.scenery.push_back(std::move(s));
            // Outdoor silhouettes cast directional shadows in Scene::drawField(); skip
            // legacy baked ovals so autostaged trees/buildings never get double shadows.
            (void)b.shadow;
            claimedRects.push_back({b.left, b.top, b.end, b.foot});
        }
    }

    liftFrontComponents();
    mendCuts(stage, field);
}

} // namespace autostage

#endif // REMASTER_AUTOSTAGE_HPP
