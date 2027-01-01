// What the controller is told to do for hits, combo beats, quakes and walking.
#include "m3_combo.h"
#include "m3_effects.h"
#include "m3_extras.h"
#include "m3_rumble.h"
#include "runtime_arm.h"

#include <SDL.h>
#include <cstdio>
#include <cstdlib>
#include <cstdint>

static int g_effect, g_beat = -1, g_x, g_y;
static unsigned g_count;
static bool g_press, g_watched;
namespace m3effects {
int number() { return g_effect; }
unsigned count() { return g_count; }
}
namespace m3combo {
void watch(bool on) { g_watched = on; }
int judged() { return g_beat; }
}
uint16_t bus_read_u16(uint32_t addr) {
    return addr == 0x04000130 ? g_press ? 0x3FE : 0x3FF : 0;
}

struct Shake { int count = 0; unsigned low = 0, high = 0, ms = 0; } g_shake;
int FakeNumJoysticks() { return 1; }
SDL_JoystickID FakeInstance(int) { return 7; }
SDL_GameController* FakeFromInstance(SDL_JoystickID id) { return id == 7 ? reinterpret_cast<SDL_GameController*>(&g_shake) : nullptr; }
int FakeRumble(SDL_GameController*, Uint16 low, Uint16 high, Uint32 ms) {
    g_shake = {g_shake.count + 1, low, high, ms};
    return 0;
}

static void check(bool ok, const char* what) {
    if (ok) return;
    std::fprintf(stderr, "m3_rumble_test: %s\n", what);
    std::exit(1);
}
static void run(int frames) { while (frames--) m3rumble::tick({g_x & 511, g_y & 511}); }
static void effect(int n) { g_effect = n; ++g_count; run(1); }
static void press() { g_press = true; run(3); g_press = false; run(3); }

int main() {
    run(30);
    check(!g_shake.count && g_watched, "quiet at rest");
    effect(70);
    check(!g_shake.count, "a tint is not felt");

    effect(73);
    check(g_shake.count == 1 && g_shake.high > g_shake.low, "a strike is felt");
    const Shake strike = g_shake;
    effect(74);
    check(g_shake.count == 2 && g_shake.low > 3 * strike.low && g_shake.ms > strike.ms, "SMAAAASH is much stronger");

    g_beat = 0; effect(73); run(10);
    int before = g_shake.count;
    for (int i = 0; i < 4; ++i) { press(); run(20); }
    check(g_shake.count == before + 4 && !g_shake.low, "each beat is one soft tap");
    g_beat = 2; press(); g_beat = 0; run(20); press();
    check(g_shake.count == before + 4, "a missed beat ends the combo");
    effect(73); run(100); before = g_shake.count; press();
    check(g_shake.count == before, "no combo long after the hit");

    // Walking to and fro, and a new place, are no quake.
    for (int i = 0; i < 400; ++i) { g_x += i / 20 % 2 ? -2 : 2; run(1); }
    g_x = 900; g_y = 40; run(30);
    check(g_shake.count == before, "walking is not felt");
    for (int i = 0; i < 60; ++i) { g_y += i / 2 % 2 ? -2 : 2; run(1); }
    check(g_shake.count > before + 3, "a quake is felt");
    run(30); before = g_shake.count; run(60);
    check(g_shake.count == before, "it ends with the quake");

    m3extras::set(m3extras::kRumble, 1); effect(74);
    const unsigned soft = g_shake.low;
    m3extras::set(m3extras::kRumble, 2); effect(74);
    check(soft && g_shake.low > soft + soft / 2, "soft is softer than full");
    m3extras::set(m3extras::kRumble, 0); before = g_shake.count; effect(74); run(2);
    check(g_shake.count == before && !g_watched, "off is off");
    std::puts("m3_rumble_test: passed");
}
