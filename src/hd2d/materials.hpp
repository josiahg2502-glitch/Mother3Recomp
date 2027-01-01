#pragma once
#include "rom.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// World-locked material detail pass. Keeps silhouettes crisp and avoids screen-space shimmer.
namespace material {

inline unsigned seed(int x, int y) {
    uint32_t n = uint32_t(x) * 0x9e3779b1u + uint32_t(y) * 0x85ebca6bu;
    n = (n ^ (n >> 15)) * 0x7feb352du;
    return n ^ (n >> 16);
}

inline Color rgb(int r, int g, int b) {
    return 0xff000000u | (std::clamp(r, 0, 255) << 16) |
           (std::clamp(g, 0, 255) << 8) | std::clamp(b, 0, 255);
}

inline Color add(Color c, int r, int g, int b) {
    return rgb(int(c >> 16 & 255) + r, int(c >> 8 & 255) + g, int(c & 255) + b);
}

inline int falloff(int x, int y, int rx, int ry, int amount) {
    float k = std::max(0.f, 1.f - float(x * x) / (rx * rx) - float(y * y) / (ry * ry));
    return int(k * k * amount);
}

inline Color timber(Color c, int x, int y, bool interior) {
    int r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
    if (!c || r <= g + 10 || g < b || r - g > 135) return c;
    // Long organic grain streaks aligned with horizontal planks.
    int vein = int(seed((x + int(seed(0, y) % 13)) / 12, y) % 15) - 7;
    if ((seed(x / 4, y) & 63) == 0) vein -= 10;
    int warm = interior ? 7 : 3;
    return rgb(r + vein + warm, g + vein - 3, b + vein / 2 + (r < 135 ? 9 : -4));
}

inline void cabin(Image& art, int id, int ox, int oy) {
    const int w = art.w, h = art.h;
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        int x = i + ox, y = j + oy;
        auto& c = art.pixel[j * w + i];
        if (!c || c == 0xff202020) continue;
        c = timber(c, x, y, true);

        const int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
        const bool isDark = (r < 46 && g < 46 && b < 46);
        // Subtle bevel highlight & shadow groove along horizontal plank seams & furniture edges!
        int bevel = 0;
        if (!isDark && j > 0 && j + 1 < h) {
            const Color up = art.pixel[(j - 1) * w + i];
            const Color dn = art.pixel[(j + 1) * w + i];
            if (up && ((up >> 16 & 255) < 46 && (up >> 8 & 255) < 46 && (up & 255) < 46)) bevel -= 10;
            if (dn && ((dn >> 16 & 255) < 46 && (dn >> 8 & 255) < 46 && (dn & 255) < 46)) bevel += 8;
        }

        int edge = std::max(0, std::abs(x - 264) - 68);
        int shade = edge * edge / 29 + std::max(0, 112 - y) / 6;
        if (id == 141) {
            shade += falloff(x - 240, y - 110, 26, 11, 38) + falloff(x - 274, y - 110, 24, 12, 34);
            shade += falloff(x - 198, y - 152, 26, 17, 36) + falloff(x - 332, y - 156, 40, 13, 34);
            shade += falloff(x - 192, y - 100, 20, 10, 26); // Under flower shelf
        } else {
            shade += falloff(x - 231, y - 156, 58, 22, 38) + falloff(x - 245, y - 111, 68, 16, 28);
            shade += falloff(x - 344, y - 178, 36, 16, 30); // Under bed
        }
        int light = falloff(x - 218 - (y - 78) / 2, y - 123, 66, 106, 28);
        if (!isDark) {
            c = add(c, light - shade + bevel, light * 2 / 3 - shade + bevel, light / 4 - shade / 2 + bevel / 2);
        }
    }
}

inline void meadow(Image& floor, int id) {
    // Natural multi-octave sunlit grass patches, cohesive sand variation, worn edges & sparing details.
    const bool plateau = id == 21 || id == 14;
    Color grass = plateau ? 0xff8be69c : 0xff83f6bd;
    int w = floor.w, h = floor.h;
    if (w < 8 || h < 8) return;
    std::vector<uint8_t> plantable(floor.pixel.size(), 0);
    std::vector<float> horiz(w);
    for (int x = 0; x < w; x++) {
        horiz[x] = std::sin(.031f * x) * 0.7f + .45f * std::sin(.097f * x + 0.8f) + .25f * std::sin(.21f * x);
    }
    for (int y = 0; y < h; y++) {
        float v = std::sin(.043f * y + 0.4f) * 0.7f + .48f * std::sin(.127f * y) + .22f * std::sin(.25f * y);
        for (int x = 0; x < w; x++) {
            auto& c = floor.pixel[y * w + x];
            if (c == grass) {
                auto d = seed(x / 3, y / 2);
                int t = int(6.0f * horiz[x] + 5.5f * v) + int(d % 7) - 3;
                if (plateau) {
                    // Cohesive diagonal sunlit variation (cabin shadow comes from Scene's castShadow).
                    t = int(5.0f * horiz[x] + 4.5f * v) + int(d % 5) - 2;
                    float dapple = std::sin(float(x) * 0.017f + float(y) * 0.013f) * 0.5f + 0.5f;
                    t += int(dapple * 8.0f);
                    c = rgb(110 + t * 2, 193 + t, 113 - t / 3);
                } else {
                    c = rgb(104 + t * 2, 192 + t, 118 - t / 4);
                }
                plantable[y * w + x] = 1;
            } else if (plateau && c == 0xffeeac62) {
                // Gentle wind-swept sand swells & fine warm grain locked to world coordinates.
                float drift = std::sin(float(x) * 0.021f + float(y) * 0.014f + 0.5f * std::sin(float(y) * 0.041f)) * 4.5f;
                float ripple = std::sin(float(x) * 0.065f + float(y) * 0.16f + drift * 0.35f) * 2.2f;
                int grain = int(seed(x / 2, y / 2) % 5) - 2;
                int t = int(drift + ripple) + grain;
                c = rgb(232 + t, 166 + (t * 4) / 5, 94 + t / 2);
                plantable[y * w + x] = 2;
            } else if (!plateau && c == 0xffffbd6au) {
                // Warm cohesive village dirt-path variation on Tazmily maps 1 & 2 (leaves map 21 untouched).
                float drift = std::sin(float(x) * 0.023f + float(y) * 0.016f + 0.4f * std::sin(float(y) * 0.043f)) * 4.5f;
                float ripple = std::sin(float(x) * 0.062f + float(y) * 0.14f + drift * 0.3f) * 2.0f;
                int grain = int(seed(x / 2, y / 2) % 5) - 2;
                int t = int(drift + ripple) + grain;
                c = rgb(246 + t, 184 + (t * 4) / 5, 102 + t / 2);
                plantable[y * w + x] = 2;
            }
        }
    }
    auto isKind = [&](int x, int y, uint8_t kind) {
        return x >= 0 && x < w && y >= 0 && y < h && plantable[y * w + x] == kind;
    };
    auto open = [&](int x, int y) {
        return isKind(x, y, 1);
    };
    if (plateau) {
        // Subtle worn edges where grass meets sand (keeps original silhouettes & material classes intact).
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            uint8_t k = plantable[y * w + x];
            if (!k) continue;
            auto& c = floor.pixel[y * w + x];
            if (k == 1) {
                bool near1 = isKind(x - 1, y, 2) || isKind(x + 1, y, 2) || isKind(x, y - 1, 2) || isKind(x, y + 1, 2);
                bool near2 = !near1 && (isKind(x - 2, y, 2) || isKind(x + 2, y, 2) || isKind(x, y - 2, 2) || isKind(x, y + 2, 2));
                if (near1) {
                    int wv = int(seed(x / 2, y / 2) % 3);
                    c = add(c, 11 + wv, -7 - wv, -8);
                } else if (near2 && (seed(x, y) & 3u) != 0u) {
                    c = add(c, 5, -4, -4);
                }
            } else if (k == 2) {
                if (isKind(x, y - 1, 1)) {
                    c = add(c, -11, -10, -7);
                } else if (isKind(x, y - 2, 1) && (seed(x / 2, y) & 1u) == 0u) {
                    c = add(c, -5, -5, -3);
                } else if ((isKind(x - 1, y, 1) || isKind(x + 1, y, 1) || isKind(x, y + 1, 1)) && (seed(x, y / 2) & 3u) != 0u) {
                    c = add(c, -6, -5, -3);
                }
            }
        }
    } else {
        // Worn grass-to-path transitions on Tazmily maps 1 & 2 (leaves map 21 untouched).
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            uint8_t k = plantable[y * w + x];
            if (!k) continue;
            auto& c = floor.pixel[y * w + x];
            if (k == 1) {
                if (isKind(x - 1, y, 2) || isKind(x + 1, y, 2) || isKind(x, y - 1, 2) || isKind(x, y + 1, 2)) {
                    c = add(c, 9, -8, -8);
                }
            } else if (k == 2) {
                if (isKind(x, y - 1, 1)) {
                    c = add(c, -10, -10, -6);
                } else if ((isKind(x - 1, y, 1) || isKind(x + 1, y, 1) || isKind(x, y + 1, 1)) && (seed(x, y / 2) & 1u) == 0u) {
                    c = add(c, -5, -5, -3);
                } else if ((seed(x, y) & 1023u) == 0u && isKind(x - 2, y, 2) && isKind(x + 2, y, 2) && isKind(x, y + 2, 2)) {
                    floor.put(x, y, add(c, 10, 9, 8));
                    floor.put(x, y + 1, add(floor.get(x, y + 1), -14, -12, -8));
                }
            }
        }
    }
    for (int y = 4; y < h - 2; y++) for (int x = 4; x < w - 4; x++) {
        auto n = seed(x, y);
        if (plateau && isKind(x, y, 2)) {
            // Sparing pebbles and tiny wind-blown grass flecks strictly on open interior sand.
            if (!isKind(x - 2, y, 2) || !isKind(x + 2, y, 2) || !isKind(x, y - 2, 2) || !isKind(x, y + 2, 2) ||
                !isKind(x - 1, y - 1, 2) || !isKind(x + 1, y + 1, 2)) continue;
            if ((n & 1023u) == 0u) {
                Color base = floor.get(x, y);
                floor.put(x, y, add(base, 14, 12, 10));
                floor.put(x + 1, y, add(base, 4, 3, 2));
                floor.put(x, y + 1, add(base, -18, -16, -12));
            } else if ((n & 2047u) == 7u) {
                Color base = floor.get(x, y);
                floor.put(x, y, add(base, -18, -4, -10));
                floor.put(x + (int(n >> 12) & 1 ? 1 : -1), y - 1, add(base, -6, 8, -8));
            }
            continue;
        }
        if (!open(x, y)) continue;
        if ((n & 255u) > (plateau ? 3u : 4u)) continue;
        if (!open(x - 3, y - 3) || !open(x + 3, y + 1) || !open(x, y - 4)) continue;
        Color leaf = floor.get(x, y);
        int high = (n >> 8) & 3;
        for (int u = -2; u <= 2; u++) {
            int ht = 1 + int(seed(x + u, y) % 3);
            if (!open(x + u, y - ht)) continue;
            floor.put(x + u, y, add(leaf, -26, -22, -6));
            if ((n >> (10 + u)) & 1) continue;
            for (int j = 1; j < ht; j++) floor.put(x + u, y - j, add(leaf, -15, -10, -4));
            floor.put(x + u + (u / 2), y - ht, add(leaf, high ? 24 : -12, high ? 18 : -9, -6));
        }
        // Scatter tiny clover wildflowers sparingly across open lawn.
        if ((n >> 16) % (plateau ? 19u : 11u) == 0u) {
            Color petal = ((n >> 20) & 1) ? 0xfffff4cc : 0xffffffff;
            Color center = ((n >> 21) & 1) ? 0xffffb044 : 0xffffd860;
            floor.put(x, y - 3, petal);
            floor.put(x - 1, y - 3, petal);
            floor.put(x, y - 2, center);
        }
    }
}

// Restrained, color-preserving grounded contact AO & top-edge bevel for cutaway rooms
// and interiors (excluding handcrafted cabin rooms 103/141). Runs once per map load.
inline void polishRoom(Image& ground, int id) {
    const int w = ground.w;
    const int h = ground.h;
    if (w < 4 || h < 4) return;
    auto isInk = [](Color c) {
        if (!c) return false;
        return ((c >> 16) & 255u) <= 56u && ((c >> 8) & 255u) <= 56u && (c & 255u) <= 56u;
    };
    auto lumOf = [](Color c) {
        return static_cast<int>((((c >> 16) & 255u) * 77u + ((c >> 8) & 255u) * 150u + (c & 255u) * 29u) >> 8);
    };
    const Image src = ground;
    // Only these rooms have a verified open front and a continuous floor.
    const bool inn = id==131 || id==171;
    const bool cells = id>=195 && id<=199;
    const bool lab = id==347 || id==351 || id==352 || id==353 || id==363;
    const bool cutaway = inn || cells || lab || id==301 || id==302 || id==625 || id==704;
    for (int y = 1; y < h - 1; ++y) {
        const std::size_t row = static_cast<std::size_t>(y) * static_cast<std::size_t>(w);
        for (int x = 1; x < w - 1; ++x) {
            const std::size_t i = row + static_cast<std::size_t>(x);
            const Color c = src.pixel[i];
            if (!c || isInk(c)) continue;
            int ao = 0;
            int hi = 0;
            if (cutaway) {
                // Taper the ambient light near side walls in map coordinates.
                for (int d=1; d<=20; ++d) {
                    if (!src.get(x-d,y) || !src.get(x+d,y)) {
                        ao += (21-d)*(21-d)/20;
                        break;
                    }
                }
                // Limit shadows to matching floor colors so they never land on props.
                if ((inn && c==0xff9c6a52u) || (cells && c==0xff947b52u)) {
                    hi += int(seed((x+int(seed(0,y)%17))/13,y)%9)-4;
                }
                if (inn && y>=112 && c==0xff9c6a52u) {
                    ao += falloff(x-254,y-141,23,10,39) + falloff(x-302,y-141,23,10,39);
                    ao += falloff(x-199,y-126,30,9,34) + falloff(x-149,y-126,30,8,31);
                } else if ((id==301 || id==302) && y>=112 && (c==0xffe63941u || c==0xffffde31u)) {
                    ao += std::max(0,131-y);
                    if (id==301) for (int u : {192,320}) ao += falloff(x-u,y-126,27,13,48);
                } else if (id==704 && y>=128 && (c==0xfffff6a4u || c==0xfff6cd29u)) {
                    ao += std::max(0,145-y);
                    for (int u : {216,280}) ao += falloff(x-u,y-141,24,12,53);
                } else if (id==351 && c==0xff94c594u) {
                    ao += falloff(x-234,y-188,42,13,42);
                    for (int u : {204,264}) for (int v : {167,187}) ao += falloff(x-u,y-v,11,6,35);
                } else if (id==625 && c==0xff7373acu) {
                    ao += falloff(x-240,y-206,39,12,38);
                }
            }
            const Color u1 = src.pixel[i - static_cast<std::size_t>(w)];
            if (isInk(u1) || !u1) ao += 18;
            else if (y > 1 && (isInk(src.pixel[i - static_cast<std::size_t>(w) * 2u]) || !src.pixel[i - static_cast<std::size_t>(w) * 2u])) ao += 9;
            else if (y > 2 && (isInk(src.pixel[i - static_cast<std::size_t>(w) * 3u]) || !src.pixel[i - static_cast<std::size_t>(w) * 3u])) ao += 4;
            const Color l1 = src.pixel[i - 1u];
            if (isInk(l1) || !l1) ao += 10;
            else if (x > 1 && (isInk(src.pixel[i - 2u]) || !src.pixel[i - 2u])) ao += 5;
            if (isInk(src.pixel[i + static_cast<std::size_t>(w)]) && lumOf(c) > 70) hi += 7;
            if (ao > 0 || hi != 0) {
                const int r = std::clamp(static_cast<int>((c >> 16) & 255u) - ao + hi, 0, 255);
                const int g = std::clamp(static_cast<int>((c >> 8) & 255u) - ao + hi, 0, 255);
                const int b = std::clamp(static_cast<int>(c & 255u) - (ao * 3) / 4 + (hi * 3) / 4, 0, 255);
                ground.pixel[i] = 0xFF000000u | (static_cast<unsigned>(r) << 16) |
                                  (static_cast<unsigned>(g) << 8) | static_cast<unsigned>(b);
            }
        }
    }
    if (!cutaway) return;
    // Extend the bottom silhouette into empty space only. Never fill holes
    // between objects or overwrite the thresholds projecting from the floor.
    const Color trim = inn ? 0xff734331u : cells ? 0xff625346u :
                       lab ? 0xff53667cu : id==625 ? 0xff48405au : 0xff854227u;
    for (int x=0; x<w; ++x) {
        int y=h-1;
        while (y>=0 && (!src.get(x,y) || src.get(x,y)==0xff202020u)) --y;
        if (y<0 || y+8>=h) continue;
        for (int j=1;j<=8;++j) {
            const int grain = int(seed(x/11,j/3)%7)-3;
            const int shade = (j==1 ? 28 : j==2 ? -20 : j==8 ? -50 : 3-4*j) + grain;
            ground.put(x,y+j,add(trim,shade,shade,shade*3/4));
        }
    }
}

} // namespace material
