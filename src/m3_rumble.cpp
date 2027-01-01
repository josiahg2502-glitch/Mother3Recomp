#include "m3_rumble.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>

#include <SDL.h>

#include "m3_combo.h"
#include "m3_effects.h"
#include "m3_extras.h"
#include "runtime_arm.h"

namespace m3rumble {
namespace {
const bool g_trace = std::getenv("M3_RUMBLE_TRACE") != nullptr;
unsigned g_tick = 0;

void shake(const char* why, Feel feel) {
    const float k = m3extras::get(m3extras::kRumble) * .5f;
    if (g_trace) std::fprintf(stderr, "[mother3:rumble] %u %s %.2f %.2f %ums\n", g_tick, why, feel.low, feel.high, feel.ms);
    if (k <= 0) return;
    for (int i = 0; i < SDL_NumJoysticks(); ++i)
        if (auto* pad = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i)))
            SDL_GameControllerRumble(pad, Uint16(65535 * feel.low * k), Uint16(65535 * feel.high * k), feel.ms);
}

template <std::size_t N>
constexpr bool any(const std::uint8_t (&list)[N], int n) {
    return std::find(std::begin(list), std::end(list), n) != std::end(list);
}
constexpr std::uint8_t kStrike[] = {1, 3, 73, 75}, kSmash[] = {2, 74, 76};
}  // namespace

// Every picture effect was looked at (hd2d/battle.hpp); those left out only tint a foe or show a sign.
Feel feel(int effect) {
    static constexpr std::uint8_t heavy[] = {79, 80, 85, 107, 108}, blow[] = {69, 77, 90, 91, 92};
    static constexpr std::uint8_t wide[] = {5, 6, 7, 8, 9, 10, 11, 12, 21, 22, 23, 25, 29, 33, 42, 43, 49, 52, 55, 58, 61, 62,
                                            82, 83, 84, 118, 119, 120, 125};
    static constexpr std::uint8_t small[] = {13, 14, 15, 16, 36, 37, 38, 39, 40, 41, 44, 50, 53, 56, 59, 93, 106, 116, 117, 123, 124};
    if (any(kSmash, effect)) return {1.f, .8f, 350};
    if (any(kStrike, effect)) return {.15f, .45f, 90};
    if (any(heavy, effect)) return {.9f, .5f, 350};
    if (any(blow, effect)) return {.6f, .35f, 200};
    if (any(wide, effect)) return {.5f, .3f, 400};
    if (any(small, effect)) return {.25f, .2f, 180};
    return {};
}

// The ground shakes: the scenery turns round again and again, which no walk can make it do.
bool Quake::sees(int x, int y) {
    ++frame;
    int step[2] = {((x - at[0] + 256) & 511) - 256, ((y - at[1] + 256) & 511) - 256};
    at = {x, y};
    for (int i = 0; i < 2; ++i) {
        if (!step[i]) continue;
        if (std::abs(step[i]) > 12) turns.fill(0);  // another place
        else if (way[i] && (step[i] > 0) != (way[i] > 0)) turns[next++ % turns.size()] = frame;
        way[i] = step[i];
    }
    const unsigned first = turns[next % turns.size()];
    return first && frame - first <= 24 && frame - turns[(next + turns.size() - 1) % turns.size()] <= 6;
}

void tick(std::array<int, 2> scroll) {
    static unsigned seen = m3effects::count();
    static bool combo = false, held = true;
    static unsigned strike = 0;
    ++g_tick;
    m3combo::watch(m3extras::get(m3extras::kRumble) != 0);
    if (m3effects::count() != seen) {
        seen = m3effects::count();
        const int n = m3effects::number();
        if (g_trace) std::fprintf(stderr, "[mother3:rumble] %u effect %d\n", g_tick, n);
        if (const Feel f = feel(n); f.ms) shake("effect", f);
        if (any(kStrike, n) || any(kSmash, n)) combo = true, strike = g_tick;
    }
    const bool press = !(bus_read_u16(0x04000130) & 1);
    if (const int beat = m3combo::judged(); combo) {
        if (g_tick - strike > 90 || beat < 0) combo = false;
        else if (press && !held && g_tick - strike > 4) {
            if (beat == 0) shake("beat", {0, .22f, 45}), strike = g_tick;
            else if (beat == 2) combo = false;
        }
    }
    held = press;

    static Quake quake;
    static unsigned last = 0;
    if (quake.sees(scroll[0], scroll[1]) && g_tick - last >= 6)
        last = g_tick, shake("quake", {.55f, .15f, 130});
}
}  // namespace m3rumble
