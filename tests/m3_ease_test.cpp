#include "../src/m3_ease.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "../src/m3_page.h"

static int failed = 0;
#define CHECK(x) do { if (!(x)) std::printf("line %d: %s\n", __LINE__, #x), failed = 1; } while (0)

using namespace m3ease;
static Light even(float v) {
    Light l;
    l.fill(v);
    return l;
}

int main() {
    // What stands or changes gently is left alone, however often it is asked for.
    {
        Calm c;
        for (int f = 0; f < 200; ++f)
            for (int k = 0; k < 3; ++k) CHECK(c.gain(even(90 + 40 * std::sin(f * .1f)), std::uint64_t(f)) == 1);
    }
    // White again and again, three frames each: hardly anything of it is left.
    {
        Calm c;
        float low = 255, high = 0;
        for (int f = 0; f < 240; ++f) {
            const float v = f / 3 % 2 ? 255.f : 60.f, shown = v * c.gain(even(v), std::uint64_t(f));
            if (f > 60) low = std::min(low, shown), high = std::max(high, shown);
        }
        CHECK(high - low < 25);
        CHECK(high >= 60);
    }
    // A door opens on a bright place: that is all there within half a second.
    {
        Calm c;
        c.gain(even(0), 1);
        CHECK(c.gain(even(120), 2) < .1f);
        float g = 0;
        for (int f = 3; f < 30; ++f) g = c.gain(even(120), std::uint64_t(f));
        CHECK(g == 1);
        CHECK(c.gain(even(0), 40) == 1);  // and dark at once
    }
    // One corner flashes.
    {
        Calm c;
        auto l = even(50);
        c.gain(l, 1);
        l[0] = 250;
        CHECK(c.gain(l, 2) < .3f);
    }
    // Grays stay, and red moves away from the green that looks like it.
    for (int weak = 0; weak < 4; ++weak) {
        const auto m = colors(weak);
        for (int r = 0; r < 3; ++r) CHECK(m[3 * r] + m[3 * r + 1] + m[3 * r + 2] == 256);
        const bool none = m[0] == 256 && m[4] == 256 && m[8] == 256;
        CHECK(none == !weak);
    }
    CHECK(colors(1)[6] > 50);
    // Many pixels at once are the same as one by one.
    std::array<std::uint32_t, 1003> some{}, whole{}, single{};
    std::uint32_t dice = 1;
    for (auto& c : some) c = (dice = dice * 1664525u + 1013904223u) ^ dice >> 13;
    some[0] = 0xffffffffu, some[1] = 0xff000000u, some[2] = 0xffff0000u, some[3] = 0x80ffffffu;
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(some.data());
    for (int weak = 0; weak < 4; ++weak)
        for (int gain : {256, 200, 0})
            for (bool rgb : {false, true}) {
                auto m = colors(weak);
                for (int& v : m) v = v * gain / 256;
                const std::size_t count = rgb ? 1001 : 1003, size = rgb ? 3 : 4;
                mix(bytes, rgb, m, gain, whole.data(), count);
                for (std::size_t i = 0; i < count; ++i) mix(bytes + size * i, rgb, m, gain, &single[i], 1);
                CHECK(std::equal(whole.begin(), whole.begin() + std::ptrdiff_t(count), single.begin()));
            }
    // One hand.
    using namespace m3page;
    constexpr std::uint16_t none = 0x3FF;
    const auto held = [&](std::uint16_t keys, int hand, const Pad& p, const Board& b = {}) { return std::uint16_t(~one_hand(keys, hand, p, b) & none); };
    Pad p;
    CHECK(held(none & ~A, 0, p) == A && held(none & ~A, 1, p) == A && held(none & ~A, 2, p) == A);
    p.l1 = true;
    CHECK(held(none & ~(L | Up), 1, p) == (A | Up));
    CHECK(held(none & ~L, 2, p) == L);
    p = {};
    p.r2 = true, p.rx = -1;
    CHECK(held(none & ~(R | B), 2, p) == (B | Left));
    Board k;
    k.up = k.b = true;
    CHECK(held(none, 1, {}, k) == (Up | B));
    if (!failed) std::puts("ok");
    return failed;
}
