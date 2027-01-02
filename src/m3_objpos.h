// Where a field sprite really stands. OAM has nine bits for x and eight for y,
// fewer rows than a wide view shows. For a sprite without rotation the hardware
// ignores bits 9-11 of attribute 1: bit 11 says the other two are told, bit 9
// is the tenth bit of x and bit 10 the ninth of y. That is more than any view
// with its sprites spans, so the place nearest the middle of the view is meant.
// The original picture would still show such a sprite where the low bits point:
// one that stands elsewhere is switched off for it (bit 9 of attribute 0). Bit 12
// tells it from the slots the game switches off itself, whose old position stays.
#pragma once
#include <cstdint>

namespace objpos {

// How far the picture reaches beyond the 240x160 screen.
struct View { int left = 0, right = 0, up = 0, down = 0; };

inline int nearest(int bits, int range, int size, int middle) {
    const int off = (bits + size / 2 - middle + range / 2) & (range - 1);
    return middle - size / 2 + off - range / 2;
}
inline bool told(unsigned attr0, unsigned attr1) { return !(attr0 & 0x100) && (attr1 & 0x800); }
inline int x(unsigned attr1, int w, const View& v) {
    return nearest(static_cast<int>(attr1 & 0x3FF), 1024, w, 120 + (v.right - v.left) / 2);
}
inline int y(unsigned attr0, unsigned attr1, int h, const View& v) {
    return nearest(static_cast<int>((attr0 & 0xFF) | (attr1 & 0x400) >> 2), 512, h, 80 + (v.down - v.up) / 2);
}
// Attribute 1 of a piece near (near_x, near_y), whose own low bits are right.
inline std::uint16_t tell(unsigned attr0, unsigned attr1, int near_x, int near_y, const View& v) {
    int px = static_cast<int>((attr1 - static_cast<unsigned>(near_x)) & 0x1FF), py = static_cast<int>((attr0 - static_cast<unsigned>(near_y)) & 0xFF);
    px = near_x + (px >= 256 ? px - 512 : px);
    py = near_y + (py >= 128 ? py - 256 : py);
    // Some are drawn however far away they are. Those stand half a turn from the view's middle.
    if (px < -v.left - 96 || px > 272 + v.right || py < -v.up - 80 || py > 176 + v.down) px = 120 + (v.right - v.left) / 2 + 480;
    const unsigned ux = static_cast<unsigned>(px) & 0x3FF, uy = static_cast<unsigned>(py) & 0x1FF;
    return static_cast<std::uint16_t>((attr1 & 0xF000) | 0x800 | ux | (uy & 0x100) << 2);
}

inline constexpr unsigned kAway = 0x1200;
inline bool away(unsigned attr0, unsigned attr1) { return (attr0 & 0x1300) == kAway && told(attr0 & ~kAway, attr1); }

struct Size { int w, h; };
inline Size size(unsigned attr0, unsigned attr1) {
    constexpr Size k[3][4] = {{{8, 8}, {16, 16}, {32, 32}, {64, 64}}, {{16, 8}, {32, 8}, {32, 16}, {64, 32}}, {{8, 16}, {8, 32}, {16, 32}, {32, 64}}};
    const unsigned shape = attr0 >> 14 & 3;
    return shape > 2 ? Size{8, 8} : k[shape][attr1 >> 14 & 3];
}
inline bool on_screen(int px, int py, Size s) { return px < 240 && px + s.w > 0 && py < 160 && py + s.h > 0; }
// True when the 240x160 picture would show a told sprite that is not there.
inline bool ghost(unsigned attr0, unsigned attr1, const View& v) {
    const Size s = size(attr0, attr1);
    const int hx = static_cast<int>(attr1 & 0x1FF), hy = static_cast<int>(attr0 & 0xFF);
    return on_screen(hx >= 256 ? hx - 512 : hx, hy >= 160 ? hy - 256 : hy, s) && !on_screen(x(attr1, s.w, v), y(attr0, attr1, s.h, v), s);
}

}  // namespace objpos
