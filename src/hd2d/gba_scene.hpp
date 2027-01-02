#ifndef REMASTER_GBA_SCENE_HPP
#define REMASTER_GBA_SCENE_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>
#include "../m3_objpos.h"

namespace gba_scene {

struct MemView {
    const std::uint8_t* p = nullptr;
    std::size_t n = 0;

    std::uint8_t u8(std::size_t i) const {
        return i < n ? p[i] : static_cast<std::uint8_t>(0);
    }
    std::uint16_t u16(std::size_t i) const {
        return static_cast<std::uint16_t>(u8(i) | (static_cast<unsigned>(u8(i + 1)) << 8));
    }
    std::int16_t s16(std::size_t i) const {
        return static_cast<std::int16_t>(u16(i));
    }
};

struct BgLayer {
    bool enabled      = false;
    bool is8bpp       = false;
    int priority      = 0;
    int charBaseBlock = 0; // 0..3 -> 0x4000 * block in BG VRAM
    int screenBase    = 0; // 0..31 -> 0x0800 * block in BG VRAM
    int screenSize    = 0; // 0: 256x256, 1: 512x256, 2: 256x512, 3: 512x512
    int scrollX       = 0; // 0..511
    int scrollY       = 0; // 0..511

    int widthPx() const {
        return (screenSize == 1 || screenSize == 3) ? 512 : 256;
    }
    int heightPx() const {
        return (screenSize == 2 || screenSize == 3) ? 512 : 256;
    }
};

struct WindowRect {
    int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
    bool enabled = false;
};

// How far beyond the 240x160 screen sprites are wanted.
struct Reach {
    int left = 0, right = 0, up = 0, down = 0;
};

struct Sprite {
    int oamIndex   = 0;
    int x          = 0;  // Signed screen X of bounding box top-left
    int y          = 0;  // Signed screen Y of bounding box top-left
    bool told      = false;  // x and y are the full position (m3_objpos.h)
    int width      = 8;  // Source sprite pixel width
    int height     = 8;  // Source sprite pixel height
    int boxWidth   = 8;  // Screen bounding box width (2x for affine double-size)
    int boxHeight  = 8;  // Screen bounding box height
    int tileIndex  = 0;
    int priority   = 0;
    int palette    = 0;  // 0..15 for 4bpp
    int objMode    = 0;  // 0 normal, 1 semi-transparent, 2 obj window
    int matrixIdx  = 0;  // 0..31 for affine sprites
    bool affine    = false;
    bool doubleSz  = false;
    bool flipX     = false;
    bool flipY     = false;
    bool is8bpp    = false;
    std::int16_t pa = 256, pb = 0, pc = 0, pd = 256; // 8.8 fixed-point inverse matrix

    int footX() const { return x + boxWidth / 2; }
    int footY() const { return y + boxHeight; }
};

enum class FrameKind {
    FieldCandidate,  // Mode 0/1 with display active and no heavy brightness fade
    BitmapMode,      // Mode 3/4/5 (title cards, cutscenes, special effects)
    BlankOrFade      // Forced blank or heavy fade-in/fade-out
};

inline std::uint32_t expandBgr555(std::uint16_t c) {
    const unsigned r = (static_cast<unsigned>(c) & 31u) * 255u / 31u;
    const unsigned g = ((static_cast<unsigned>(c) >> 5) & 31u) * 255u / 31u;
    const unsigned b = ((static_cast<unsigned>(c) >> 10) & 31u) * 255u / 31u;
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

class Snapshot {
public:
    unsigned dispCnt    = 0;
    int bgMode          = 0;
    bool obj1D          = false;
    bool forcedBlank    = false;
    bool objEnabled     = false;
    unsigned bldCnt     = 0;
    int bldEffect       = 0; // 0 none, 1 alpha, 2 brighten, 3 darken
    int bldEva          = 0; // 0..16
    int bldEvb          = 0; // 0..16
    int bldY            = 0; // 0..16
    std::array<BgLayer, 4> bg{};
    std::array<WindowRect, 2> win{};
    std::array<std::uint32_t, 256> bgPal{};
    std::array<std::uint32_t, 256> objPal{};
    std::vector<Sprite> sprites;
    MemView vram{};

    FrameKind classify() const {
        if (forcedBlank || (bldEffect >= 2 && bldY >= 12)) {
            return FrameKind::BlankOrFade;
        }
        if (bgMode >= 3) {
            return FrameKind::BitmapMode;
        }
        return FrameKind::FieldCandidate;
    }

    // Samples a single pixel from a regular text-mode BG layer (0xFFRRGGBB or 0 if transparent).
    // Coordinates wrap naturally around the layer's 256/512 pixel dimensions.
    std::uint32_t sampleBgPixel(int layerIndex, int worldX, int worldY) const {
        if (layerIndex < 0 || layerIndex >= 4) {
            return 0u;
        }
        const BgLayer& layer = bg[static_cast<std::size_t>(layerIndex)];
        if (!layer.enabled || vram.p == nullptr) {
            return 0u;
        }

        const int mw = layer.widthPx();
        const int mh = layer.heightPx();
        int px = worldX % mw;
        if (px < 0) px += mw;
        int py = worldY % mh;
        if (py < 0) py += mh;

        const int tx = px >> 3;
        const int ty = py >> 3;
        const int lx = px & 7;
        const int ly = py & 7;

        // Determine 32x32 screen block offset within the layer's map.
        int blockOffset = 0;
        const int bx = tx >> 5; // 0 or 1
        const int by = ty >> 5; // 0 or 1
        if (layer.screenSize == 1) {
            blockOffset = bx;
        } else if (layer.screenSize == 2) {
            blockOffset = by;
        } else if (layer.screenSize == 3) {
            blockOffset = by * 2 + bx;
        }

        const std::size_t mapAddr =
            static_cast<std::size_t>(layer.screenBase + blockOffset) * 0x0800u +
            static_cast<std::size_t>((ty & 31) * 32 + (tx & 31)) * 2u;
        const std::uint16_t entry = vram.u16(mapAddr);
        const unsigned tileId = static_cast<unsigned>(entry) & 0x03FFu;
        const bool flipX = (entry & 0x0400u) != 0u;
        const bool flipY = (entry & 0x0800u) != 0u;
        const unsigned palBank = (static_cast<unsigned>(entry) >> 12) & 0x0Fu;

        const int sx = flipX ? (7 - lx) : lx;
        const int sy = flipY ? (7 - ly) : ly;
        const std::size_t charBase = static_cast<std::size_t>(layer.charBaseBlock) * 0x4000u;

        unsigned colorIdx = 0u;
        if (layer.is8bpp) {
            const std::size_t addr = charBase + static_cast<std::size_t>(tileId) * 64u +
                                     static_cast<std::size_t>(sy * 8 + sx);
            colorIdx = vram.u8(addr);
        } else {
            const std::size_t addr = charBase + static_cast<std::size_t>(tileId) * 32u +
                                     static_cast<std::size_t>(sy * 4 + (sx >> 1));
            const unsigned byte = vram.u8(addr);
            const unsigned nibble = (sx & 1) != 0 ? (byte >> 4) : (byte & 0x0Fu);
            if (nibble == 0u) {
                return 0u;
            }
            colorIdx = palBank * 16u + nibble;
        }

        return colorIdx == 0u ? 0u : bgPal[colorIdx & 0xFFu];
    }

    // Samples a single pixel from an OAM sprite at bounding-box-local coordinates (bx, by).
    // Returns 0xFFRRGGBB or 0 if transparent / out of bounds.
    // The one color of a sprite's square that stands for the dark behind it, by OAM index: not drawn,
    // but for the line around what is painted in it.
    std::array<std::uint32_t, 128> backing{};
    std::uint32_t sampleSpritePixel(const Sprite& s, int bx, int by) const {
        const std::uint32_t c = spritePixel(s, bx, by);
        const std::uint32_t dark = backing[static_cast<std::size_t>(s.oamIndex) & 127u];
        if (!c || c != dark) return c;
        const auto art = [&](int x, int y) { const std::uint32_t d = spritePixel(s, x, y); return d && d != dark; };
        return art(bx - 1, by) || art(bx + 1, by) || art(bx, by - 1) || art(bx, by + 1) ? c : 0u;
    }
    std::uint32_t spritePixel(const Sprite& s, int bx, int by) const {
        if (vram.p == nullptr || bx < 0 || bx >= s.boxWidth || by < 0 || by >= s.boxHeight) {
            return 0u;
        }
        if (s.objMode == 2) {
            return 0u; // OBJ window mask, not visible art.
        }

        int sx = 0;
        int sy = 0;
        if (s.affine) {
            const int dx = bx - (s.boxWidth >> 1);
            const int dy = by - (s.boxHeight >> 1);
            const int numX = dx * s.pa + dy * s.pb;
            const int numY = dx * s.pc + dy * s.pd;
            sx = (numX < 0 ? (numX - 255) / 256 : numX / 256) + (s.width >> 1);
            sy = (numY < 0 ? (numY - 255) / 256 : numY / 256) + (s.height >> 1);
            if (sx < 0 || sx >= s.width || sy < 0 || sy >= s.height) {
                return 0u;
            }
        } else {
            sx = s.flipX ? (s.width - 1 - bx) : bx;
            sy = s.flipY ? (s.height - 1 - by) : by;
        }

        const int tileX = sx >> 3;
        const int tileY = sy >> 3;
        const int lx = sx & 7;
        const int ly = sy & 7;
        const int tilesWide = s.width >> 3;
        const int rowStrideSlots = obj1D ? (s.is8bpp ? tilesWide * 2 : tilesWide) : 32;
        const int baseSlot = s.is8bpp ? (s.tileIndex & ~1) : s.tileIndex;
        const int slot = baseSlot + tileY * rowStrideSlots + (s.is8bpp ? tileX * 2 : tileX);
        if (slot < 0 || slot >= 1024) {
            return 0u;
        }

        const std::size_t objBase = 0x10000u;
        unsigned colorIdx = 0u;
        if (s.is8bpp) {
            const std::size_t addr = objBase + static_cast<std::size_t>(slot) * 32u +
                                     static_cast<std::size_t>(ly * 8 + lx);
            colorIdx = vram.u8(addr);
        } else {
            const std::size_t addr = objBase + static_cast<std::size_t>(slot) * 32u +
                                     static_cast<std::size_t>(ly * 4 + (lx >> 1));
            const unsigned byte = vram.u8(addr);
            const unsigned nibble = (lx & 1) != 0 ? (byte >> 4) : (byte & 0x0Fu);
            if (nibble == 0u) {
                return 0u;
            }
            colorIdx = static_cast<unsigned>(s.palette) * 16u + nibble;
        }

        return colorIdx == 0u ? 0u : objPal[colorIdx & 0xFFu];
    }

    // OAM keeps eight bits of y, so a part below the screen reads like one far
    // above it. The parts of one actor follow each other and touch: move them
    // together to where the actor meets the rows the game draws actors for.
    void unwrapRows(const Reach& reach) {
        const auto place = [&reach](std::size_t from, std::size_t to, std::vector<Sprite>& all) {
            // Rows relative to the first part, which may itself be on either side.
            int lo = 0, hi = 0;
            const int base = all[from].y;
            for (std::size_t i = from; i < to; ++i) {
                const int at = static_cast<std::int8_t>(all[i].y - base);
                lo = std::min(lo, at);
                hi = std::max(hi, at + all[i].boxHeight);
            }
            const auto shown = [&](int y) { return std::min(y + hi, 160 + reach.down) - std::max(y + lo, -reach.up); };
            const int y = shown(base) >= shown(base - 256) ? base : base - 256;
            for (std::size_t i = from; i < to; ++i) all[i].y = y + static_cast<std::int8_t>(all[i].y - base);
        };
        std::size_t from = 0;
        for (std::size_t i = 1; i <= sprites.size(); ++i) {
            if (sprites[i - 1].told) { from = i; continue; }
            if (i < sprites.size() && !sprites[i].told) {
                const Sprite &a = sprites[i - 1], &b = sprites[i];
                const int down = static_cast<std::int8_t>(b.y - a.y);
                if (a.palette == b.palette && a.priority == b.priority && b.x <= a.x + a.boxWidth && a.x <= b.x + b.boxWidth &&
                    down <= a.boxHeight && -down <= b.boxHeight)
                    continue;
            }
            place(from, i, sprites);
            from = i;
        }
        std::erase_if(sprites, [&reach](const Sprite& s) { return s.y + s.boxHeight <= -reach.up || s.y >= 160 + reach.down; });
    }

    // Decodes a snapshot from raw GBA hardware memory regions (matching Host::RegionView).
    static Snapshot capture(MemView io, MemView pal, MemView video, MemView oam, const Reach& reach={}) {
        Snapshot snap{};
        snap.vram = video;

        snap.dispCnt = io.u16(0x00);
        snap.bgMode = static_cast<int>(snap.dispCnt & 7u);
        snap.obj1D = (snap.dispCnt & (1u << 6)) != 0u;
        snap.forcedBlank = (snap.dispCnt & (1u << 7)) != 0u;
        snap.objEnabled = (snap.dispCnt & (1u << 12)) != 0u;

        for (int i = 0; i < 4; ++i) {
            const unsigned cnt = io.u16(static_cast<std::size_t>(0x08 + i * 2));
            BgLayer& layer = snap.bg[static_cast<std::size_t>(i)];
            layer.enabled       = (snap.dispCnt & (1u << (8 + i))) != 0u;
            layer.priority      = static_cast<int>(cnt & 3u);
            layer.charBaseBlock = static_cast<int>((cnt >> 2) & 3u);
            layer.is8bpp        = (cnt & (1u << 7)) != 0u;
            layer.screenBase    = static_cast<int>((cnt >> 8) & 31u);
            layer.screenSize    = static_cast<int>((cnt >> 14) & 3u);
            layer.scrollX       = static_cast<int>(io.u16(static_cast<std::size_t>(0x10 + i * 4)) & 0x01FFu);
            layer.scrollY       = static_cast<int>(io.u16(static_cast<std::size_t>(0x12 + i * 4)) & 0x01FFu);
        }

        const unsigned win0h = io.u16(0x40);
        const unsigned win1h = io.u16(0x42);
        const unsigned win0v = io.u16(0x44);
        const unsigned win1v = io.u16(0x46);
        snap.win[0] = {
            static_cast<int>((win0h >> 8) & 0xFFu), static_cast<int>((win0v >> 8) & 0xFFu),
            static_cast<int>(win0h & 0xFFu),        static_cast<int>(win0v & 0xFFu),
            (snap.dispCnt & (1u << 13)) != 0u
        };
        snap.win[1] = {
            static_cast<int>((win1h >> 8) & 0xFFu), static_cast<int>((win1v >> 8) & 0xFFu),
            static_cast<int>(win1h & 0xFFu),        static_cast<int>(win1v & 0xFFu),
            (snap.dispCnt & (1u << 14)) != 0u
        };

        snap.bldCnt = io.u16(0x50);
        snap.bldEffect = static_cast<int>((snap.bldCnt >> 6) & 3u);
        const unsigned bldAlpha = io.u16(0x52);
        snap.bldEva = static_cast<int>(bldAlpha & 0x1Fu);
        snap.bldEvb = static_cast<int>((bldAlpha >> 8) & 0x1Fu);
        if (snap.bldEva > 16) snap.bldEva = 16;
        if (snap.bldEvb > 16) snap.bldEvb = 16;
        snap.bldY = static_cast<int>(io.u16(0x54) & 0x1Fu);
        if (snap.bldY > 16) snap.bldY = 16;

        for (std::size_t i = 0; i < 256; ++i) {
            snap.bgPal[i] = expandBgr555(pal.u16(i * 2u));
            snap.objPal[i] = expandBgr555(pal.u16(0x200u + i * 2u));
        }

        if (snap.objEnabled && oam.p != nullptr) {
            static constexpr int kDims[3][4][2] = {
                { { 8,  8}, {16, 16}, {32, 32}, {64, 64} }, // Square
                { {16,  8}, {32,  8}, {32, 16}, {64, 32} }, // Horizontal
                { { 8, 16}, { 8, 32}, {16, 32}, {32, 64} }  // Vertical
            };

            snap.sprites.reserve(64);
            for (int i = 0; i < 128; ++i) {
                const std::size_t base = static_cast<std::size_t>(i) * 8u;
                const unsigned a0 = oam.u16(base);
                const unsigned a1 = oam.u16(base + 2u);
                const unsigned a2 = oam.u16(base + 4u);

                const bool affine = (a0 & (1u << 8)) != 0u;
                const bool bit9   = (a0 & (1u << 9)) != 0u;
                if (!affine && bit9 && !objpos::away(a0, a1)) {
                    continue; // Disabled regular sprite.
                }

                const unsigned shape = (a0 >> 14) & 3u;
                if (shape == 3u) {
                    continue; // Prohibited shape.
                }
                const unsigned size = (a1 >> 14) & 3u;
                const int w = kDims[shape][size][0];
                const int h = kDims[shape][size][1];
                const bool doubleSz = affine && bit9;
                const int bw = doubleSz ? w * 2 : w;
                const int bh = doubleSz ? h * 2 : h;

                int x = static_cast<int>(a1 & 0x01FFu);
                int y = static_cast<int>(a0 & 0x00FFu);
                const bool rows = reach.up || reach.down;
                // The field's actors come with their full position.
                const bool told = rows && objpos::told(a0, a1);
                if (told) {
                    const objpos::View seen{reach.left, reach.right, reach.up, reach.down};
                    x = objpos::x(a1, bw, seen), y = objpos::y(a0, a1, bh, seen);
                }
                // Nine bits of x: the side where more of it can be seen.
                else if (x >= 240 && x - 512 + bw + reach.left >= 240 + reach.right - x) x -= 512;
                if (!rows && y >= 160 && y + bh > 256) y -= 256;

                // Cull fully off-screen sprites.
                if (x + bw <= -reach.left || x >= 240 + reach.right || (!rows && y >= 160)) {
                    continue;
                }

                Sprite s{};
                s.oamIndex  = i;
                s.x         = x;
                s.y         = y;
                s.told      = told;
                s.width     = w;
                s.height    = h;
                s.boxWidth  = bw;
                s.boxHeight = bh;
                s.tileIndex = static_cast<int>(a2 & 0x03FFu);
                s.priority  = static_cast<int>((a2 >> 10) & 3u);
                s.palette   = static_cast<int>((a2 >> 12) & 0x0Fu);
                s.objMode   = static_cast<int>((a0 >> 10) & 3u);
                s.affine    = affine;
                s.doubleSz  = doubleSz;
                s.is8bpp    = (a0 & (1u << 13)) != 0u;
                if (affine) {
                    s.matrixIdx = static_cast<int>((a1 >> 9) & 0x1Fu);
                    const std::size_t m = static_cast<std::size_t>(s.matrixIdx) * 32u;
                    s.pa = oam.s16(m + 6u);
                    s.pb = oam.s16(m + 14u);
                    s.pc = oam.s16(m + 22u);
                    s.pd = oam.s16(m + 30u);
                } else {
                    s.flipX = (a1 & (1u << 12)) != 0u;
                    s.flipY = (a1 & (1u << 13)) != 0u;
                }
                snap.sprites.push_back(s);
            }
            if (reach.up || reach.down) snap.unwrapRows(reach);
        }

        return snap;
    }
};

} // namespace gba_scene

#endif // REMASTER_GBA_SCENE_HPP
