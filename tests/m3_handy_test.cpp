#include "../src/m3_handy.h"

#include <cstdio>

#include "../src/m3_page.h"
#include "runtime_arm.h"

ArmCpuState g_cpu{};
uint8_t bus_read_u8(uint32_t) { return 0; }
uint16_t bus_read_u16(uint32_t) { return 0; }
uint32_t bus_read_u32(uint32_t) { return 0; }
void bus_write_u8(uint32_t, uint8_t) {}
void bus_write_u16(uint32_t, uint16_t) {}
void bus_write_u32(uint32_t, uint32_t) {}
namespace m3page { void (*stand_in_keys)(int) = nullptr; }

static int failed = 0;
#define CHECK(x) do { if (!(x)) std::printf("line %d: %s\n", __LINE__, #x), failed = 1; } while (0)

using namespace m3handy;
using namespace m3page;
constexpr std::uint16_t none = 0x3FF, ways = Up | Down | Left | Right;

// The part of the game that is asked, after its code at 0x0800B1FC, 0x0800B358, 0x0800B474 and 0x0800B504.
struct Game {
    int stage = 0, count = 0, frames = 0;
    std::uint16_t last = none;
    bool ladder = false;
    Run run;
    int go(std::uint16_t held, int choice, bool free = true) {
        int hurry;
        run.step(held, {stage, free, true}, choice, hurry);
        if (hurry >= 0) count = hurry;
        const std::uint16_t k = run.keys(held);
        const bool b = !(k & B), way = (k & ways) != ways, fresh = b && (last & B);
        last = k;
        ++frames;
        if (stage == 0) {
            if (!b) count = 0;
            else if (!way && ++count > 5 && !ladder) stage = 1;
        } else if (stage == 1) {
            if (!b || way) stage = 0;
            else if (count >= 32) stage = 2;
            else ++count;
        } else if (stage == 2) {
            if (way) stage = 0;
            else if (!b) stage = 3;
        } else if (fresh) stage = 0;
        return stage;
    }
};

int main() {
    // As in the original: nothing is touched.
    {
        Game g;
        for (int i = 0; i < 60; ++i) CHECK(g.go(none & ~(B | Left), 0) == 0);
        CHECK(g.run.keys(none & ~(B | Left)) == (none & ~(B | Left)));
    }
    // A press while walking runs within a few frames, and goes on after it.
    {
        Game g;
        for (int i = 0; i < 5; ++i) g.go(none & ~Left, 1);
        int n = 0;
        while (g.go(none & ~(B | Left), 1) != 3 && n < 60) ++n;
        CHECK(n < 8);
        for (int i = 0; i < 30; ++i) CHECK(g.go(none & ~(B | Left), 1) == 3);
        for (int i = 0; i < 30; ++i) CHECK(g.go(none & ~Left, 1) == 3);
        for (int i = 0; i < 12; ++i) g.go(none & ~(B | Left), 1);
        CHECK(g.stage != 3);  // and another ends it
    }
    // While held.
    {
        Game g;
        for (int i = 0; i < 40; ++i) g.go(none & ~(B | Up), 2);
        CHECK(g.stage == 3);
        g.stage = 0;  // a wall
        for (int i = 0; i < 10; ++i) CHECK(g.go(none & ~(B | Up), 2) == 0);
        for (int i = 0; i < 40; ++i) g.go(none & ~(B | Up), 2);
        CHECK(g.stage == 3);
        for (int i = 0; i < 6; ++i) g.go(none & ~Up, 2);
        CHECK(g.stage == 0);
        CHECK(g.run.keys(none & ~Up) == (none & ~Up));
    }
    // Where nobody runs, one still walks on.
    {
        Game g;
        g.ladder = true;
        for (int i = 0; i < 30; ++i) g.go(none & ~(B | Up), 1);
        CHECK(g.run.keys(none & ~(B | Up)) == (none & ~(B | Up)));
        for (int i = 0; i < 30; ++i) g.go(none & ~(B | Up), 2, false);
        CHECK(g.run.keys(none & ~(B | Up)) == (none & ~(B | Up)));
    }
    // Goods: kinds by their number here, 10 and up food, 20 and up things to wear.
    Goods g;
    g.item = {21, 0, 11, 30, 20, 15, 11};
    g.count = {1, 2, 3, 4, 5, 6, 7};
    g.worn = 1u << 4 | 0x80000000u;
    const auto kind = [](std::uint8_t id) { return id < 20 ? Kind{4, id} : id < 30 ? Kind{0, 0} : Kind{9, 0}; };
    CHECK(sort(g, kind));
    CHECK((g.item == std::array<std::uint8_t, 16>{15, 11, 11, 20, 21, 30}));
    CHECK((g.count == std::array<std::uint16_t, 16>{6, 3, 7, 5, 1, 4, 2}));
    CHECK(g.worn == (1u << 3 | 0x80000000u));
    CHECK(!sort(g, kind));
    if (!failed) std::puts("ok");
    return failed;
}
