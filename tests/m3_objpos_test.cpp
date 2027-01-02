// The full position a field sprite carries in OAM bits the hardware ignores.
#include "../src/m3_objpos.h"

#include <cstdio>
#include <initializer_list>

static int failed = 0;
#define CHECK(x) do { if (!(x)) { if (!failed) std::printf("line %d: %s\n", __LINE__, #x); failed = 1; } } while (0)

int main() {
    // The 720x405 view at a map's middle and in its corners, and the smallest one.
    const objpos::View views[] = {{240, 240, 122, 123}, {496, 16, 253, 8}, {8, 488, 8, 253}, {56, 56, 30, 10}};
    for (const auto& v : views)
        for (int size : {8, 16, 32, 64})
            for (int y = -v.up - size; y <= 160 + v.down; ++y)
                for (int x = -v.left - size; x <= 240 + v.right; x += 3) {
                    const unsigned a0 = 0x8000u | (y & 0xFF), a1 = 0x7000u | (x & 0x1FF);
                    const unsigned t = objpos::tell(a0, a1, x + 20, y + 30, v);  // the actor's feet
                    CHECK(objpos::told(a0, t));
                    CHECK((t & 0xF1FF) == a1);  // what the hardware reads is untouched
                    CHECK(objpos::x(t, size, v) == x);
                    CHECK(objpos::y(a0, t, size, v) == y);
                }
    // An actor drawn from far away shows nowhere.
    for (const auto& v : views)
        for (int y : {-900, -400, 500, 700, 1200}) {
            const unsigned a0 = y & 0xFF, t = objpos::tell(a0, 100, 100, y, v);
            const int x = objpos::x(t, 64, v);
            CHECK(x + 64 <= -v.left || x >= 240 + v.right);
        }
    // What stands off the original screen but reads as on it is a ghost there.
    const auto ghost = [&](int px, int py) {
        const unsigned a0 = py & 0xFF, t = objpos::tell(a0, 0x4000u | (px & 0x1FF), px, py, views[0]);
        return objpos::ghost(a0, t, views[0]);
    };
    CHECK(ghost(113, 249) && ghost(113, 265) && ghost(500, 40) && ghost(-300, 40));
    CHECK(!ghost(113, 80) && !ghost(113, -8) && !ghost(-10, 20) && !ghost(113, 170) && !ghost(300, 40));
    // A slot the game switched off keeps its old position and stays off.
    CHECK(objpos::away(0x1232, 0x4800) && !objpos::away(0x0200, 0x4800) && !objpos::away(0x1232, 0x4000) && !objpos::away(0x0032, 0x4800));
    // Sprites with rotation use those bits themselves.
    CHECK(!objpos::told(0x100, 0x800));
    return failed;
}
