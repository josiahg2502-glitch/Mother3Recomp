#pragma once
#include "rom.hpp"
#include <span>

// Four outdoor scenes are barely wider than the original screen. They go on to
// both sides here: strips of the map's own art, joined along the line where two
// strips differ least. The original columns stay as they are, and no strip holds
// a landmark (the grave, the tower, the ship).
namespace surround {
inline constexpr int margin = 256;
// Columns first..first+run of the map read outward, or of the map turned round.
// A negative run stays at the edge, wavering a little, instead. `over` columns overlap the strip before.
struct Strip { bool turned; int first, run, over; };
struct Recipe { int width; bool front; std::vector<Strip> right, left; };

inline const Recipe* recipe(int id) {
    static const Recipe desert{256, false,
        {{true, 3, 90, 0}, {true, 42, 144, 48}, {false, 34, 144, 48}},
        {{true, 3, 90, 0}, {true, 42, 144, 48}, {false, 28, 144, 48}}};
    static const Recipe grave{256, true,
        {{true, 9, 107, 0}, {false, 144, 112, 48}, {true, 8, 112, 48}, {true, 152, 80, 48}},
        {{false, 255, -22, 0}, {true, 0, 100, 0}, {false, 166, 80, 48}, {true, 0, 80, 48}, {true, 136, 112, 48}, {false, 0, 112, 48}}};
    static const Recipe tower{240, true,
        {{true, 0, 48, 0}, {false, 12, 112, 48}, {true, 116, 112, 48}, {false, 60, 80, 48}, {true, 94, 144, 48}},
        {{true, 3, 90, 0}, {false, 100, 112, 48}, {true, 2, 144, 48}, {true, 50, 80, 48}}};
    return id == 29 ? &desert : id == 193 || id == 194 ? &grave : id == 208 ? &tower : nullptr;
}
// For every texel past the edge, the column of the map it repeats.
inline std::vector<int> outward(const Image& art, int width, std::span<const Strip> strips, bool left) {
    const int h = art.h;
    int have = width;
    std::vector<std::vector<int>> rows(h, std::vector<int>(width));
    for (auto& r : rows) for (int x = 0; x < width; x++) r[x] = left ? width - 1 - x : x;
    auto apart = [&](int y, int a, int b) {
        const Color p = art.get(a, y), q = art.get(b, y);
        int sum = 0;
        for (int s : {0, 8, 16}) sum += std::abs(int(p >> s & 255) - int(q >> s & 255));
        return (p >> 24) != (q >> 24) ? sum + 255 : sum;
    };
    for (const Strip& s : strips) {
        auto column = [&](int i) { const int x = s.turned ? width - 1 - s.first - i : s.first + i; return left ? width - 1 - x : x; };
        const int start = have - s.over, reach = 2;
        std::vector<int> path(h, 0);
        if (s.over) {
            std::vector<int> cost(size_t(h) * s.over);
            auto at = [&](int y, int x) -> int& { return cost[size_t(y) * s.over + x]; };
            for (int y = 0; y < h; y++) for (int x = 0; x < s.over; x++) {
                int before = y ? 1 << 30 : 0;
                if (y) for (int k = std::max(0, x - reach); k <= std::min(s.over - 1, x + reach); k++) before = std::min(before, at(y - 1, k));
                at(y, x) = before + apart(y, rows[y][start + x], column(x));
            }
            for (int y = h - 1; y >= 0; y--) {
                const int a = y == h - 1 ? 0 : std::max(0, path[y + 1] - reach), b = y == h - 1 ? s.over - 1 : std::min(s.over - 1, path[y + 1] + reach);
                path[y] = a;
                for (int x = a; x <= b; x++) if (at(y, x) < at(y, path[y])) path[y] = x;
            }
        }
        static constexpr int held[20] = {0,0,-1,-1,-2,-2,-3,-3,-4,-4,-4,-3,-3,-2,-2,-1,-1,-1,0,0};
        const int run = std::abs(s.run);
        for (int y = 0; y < h; y++) {
            rows[y].resize(start + run);
            for (int x = path[y]; x < run; x++) rows[y][start + x] = column(s.run < 0 ? held[x % 20] : x);
        }
        have = start + run;
    }
    std::vector<int> out(size_t(h) * 2 * margin);
    for (int y = 0; y < h; y++) for (int x = 0; x < 2 * margin; x++) out[size_t(y) * 2 * margin + x] = rows[y][std::min(have - 1, width + x)];
    return out;
}
// Returns how far the map's own first column has moved to the right.
inline int widen(int id, FieldData& f) {
    const Recipe* r = recipe(id);
    if (!r || f.base.w != 256) return 0;
    const int w = f.base.w, h = f.base.h, wide = w + 2 * margin;
    const auto right = outward(r->front ? f.front : f.base, r->width, r->right, false);
    const auto left = outward(r->front ? f.front : f.base, r->width, r->left, true);
    // Columns the map leaves empty at its right end belong to the new land too.
    auto source = [&](int x, int y) {
        x -= margin;
        if (x < 0) return left[size_t(y) * 2 * margin + (-1 - x)];
        if (x >= r->width) return right[size_t(y) * 2 * margin + (x - r->width)];
        return x;
    };
    // The other layer: clouds and the sky go round, the ship's own mounds are folded.
    auto fold = [&](int x) { x -= margin; return x < 0 ? -1 - x : x >= w ? 2 * w - 1 - x : x; };
    Image base(wide, h), front(wide, h);
    for (int y = 0; y < h; y++) for (int x = 0; x < wide; x++) {
        const int s = source(x, y), k = fold(x);
        const bool out = x < margin || x >= margin + w;
        if (r->front) base.put(x, y, f.base.get(id == 208 ? (x + w) % w : k, y)), front.put(x, y, f.front.get(s, y));
        else {
            Color c = f.base.get(s, y);
            // One patch of light sand in front of the ship is enough.
            if (out && y >= 350 && c == 0xffffe67bu) c = 0xffffcd7bu;
            base.put(x, y, c);
            front.put(x, y, !out || y >= 440 || k < 32 || k >= w - 32 ? f.front.get(k, y) : 0u);
        }
    }
    const int columns = wide / 16;
    std::vector<unsigned> attr(size_t(columns) * f.rows), tiles(attr.size());
    std::vector<uint8_t> moved(f.moved.empty() ? 0 : attr.size());
    for (int y = 0; y < f.rows; y++) for (int x = 0; x < columns; x++) {
        const size_t from = size_t(y) * f.columns + source(16 * x + 8, 16 * y + 8) / 16, to = size_t(y) * columns + x;
        attr[to] = f.attr[from];
        tiles[to] = f.tiles[from];
        if (!moved.empty()) moved[to] = f.moved[from];
    }
    f.base = std::move(base); f.front = std::move(front);
    f.attr = std::move(attr); f.tiles = std::move(tiles); f.moved = std::move(moved);
    f.columns = columns;
    return margin;
}
}
