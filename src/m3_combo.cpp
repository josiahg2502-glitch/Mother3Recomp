#include "m3_combo.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "host_overlay.h"
#include "mod_function_hooks.h"
#include "mod_runtime.h"
#include "runtime_arm.h"

namespace m3combo {
namespace {

constexpr double kFrameMs = 1000.0 / 59.7275;

// The battle song measures the duration of each beat before judging the hit.
// Only the load at 08074916 is for judging. Changing the phase in memory would
// also shift the game's clock and leave it shifted when the player turns help off.
constexpr std::uint32_t kBeatCheck = 0x080748C8;
constexpr std::uint32_t kJudgePhase = 0x08074916;
constexpr const char* kHook = "m3.combo-timing";
constexpr int kPlaces = 24;

int g_delay = 0;
int g_speed = 1;
bool g_pulse = false;
bool g_watch = false;
std::uint32_t g_judge = 0;  // where the game keeps the song it judges by, and how long ago it did
int g_since_judged = 1000;
std::uint32_t g_song = 0;
int g_since_beat = 1000;   // frames since the beat, as the game now sees it
int g_since_song = 1000;   // frames since a song was last checked
int g_place = 0, g_steady = 0;

int judge_phase(std::uint32_t pc, std::uint32_t addr, std::uint32_t width,
                std::uint32_t raw, std::uint32_t* out) {
    if (pc != kJudgePhase || width != 4 || addr != g_song + 0x44) return 0;
    g_runtime_bus_read_override = nullptr;
    if (raw >= kPlaces || (!g_delay && !g_pulse)) return 0;

    // R4 contains the game's just-measured beat in frames. Ignore one-frame
    // jitter, but never estimate a tempo from part of a beat after enabling.
    const auto frames = g_cpu.R[4];
    if (frames < 10 || frames > 120) g_steady = 0;
    else if (std::abs(int(frames) - g_steady) > 1) g_steady = int(frames);
    // Calibration is in real milliseconds. A faster fight advances more game frames in that time.
    const int back = g_steady ? int(std::lround(g_delay / kFrameMs * g_speed * kPlaces / g_steady)) : 0;
    const int place = (int(raw) + kPlaces - back % kPlaces) % kPlaces;
    if (g_since_song < 3 && place < g_place) g_since_beat = 0;
    g_place = place;
    g_since_song = 0;
    if (!back) return 0;
    *out = std::uint32_t(place);
    return 1;
}

void reset_beat() {
    if (g_runtime_bus_read_override == judge_phase) g_runtime_bus_read_override = nullptr;
    g_song = 0;
    g_steady = g_place = 0;
    g_since_song = g_since_beat = 1000;
}

int move_beat(std::uint32_t, int, ArmCpuState* cpu) {
    g_judge = cpu->R[0];
    g_since_judged = 0;
    if (!g_delay && !g_pulse) return 0;
    if (g_song != cpu->R[0] || g_since_song >= 3) reset_beat();
    g_song = cpu->R[0];
    // Arm for just this call. Never displace another game's or mod's reader.
    if (!g_runtime_bus_read_override) g_runtime_bus_read_override = judge_phase;
    return 0;  // the game goes on from here
}

GBA_MOD_CONSTRUCTOR(register_combo_timing) {
    gba_mod_register_function_entry_plugin(kHook, kBeatCheck, 1, &move_beat);
}

// The test: clicks at a steady 100 a minute, through the same path as the game's
// sound. How late the presses come in is what the beat has to move by.
constexpr int kPeriod = 36, kListen = 4, kTaps = 12;
struct Test {
    bool on = false;
    bool leaving = false;
    int frame = 0;
    std::uint16_t keys = 0;     // active low; starts as all held, so a held key is no tap
    double sample = 0;          // sound owed, in fractions of a frame
    int tone = -1;              // samples into the click
    int last_click = -1;
    std::vector<int> late;
    int shown = 0;              // frames the result stays
    int result = -1;
} g_test;
int g_result = -1;

void finish() {
    auto v = g_test.late;
    std::sort(v.begin(), v.end());
    const double middle = v.size() % 2 ? v[v.size() / 2] : (v[v.size() / 2 - 1] + v[v.size() / 2]) / 2.0;
    g_test.result = std::clamp(int(std::lround(middle * kFrameMs / 10)) * 10, 0, kMaxDelay);
    g_result = g_test.result;
    g_test.shown = 180;
}

}  // namespace

void set_delay(int ms) {
    const int delay = std::clamp(ms, 0, kMaxDelay);
    if (delay != g_delay) reset_beat();
    g_delay = delay;
}
int delay() { return g_delay; }
void set_pulse(bool on) {
    g_pulse = on;
    if (!g_pulse && !g_delay) reset_beat();
}
bool pulse() { return g_pulse; }
void watch(bool on) { g_watch = on; }
int judged() { return g_since_judged < 3 ? int(bus_read_u32(g_judge + 0x58)) : -1; }

void state_loaded() {
    reset_beat();
    g_judge = 0;
    g_since_judged = 1000;
    g_speed = 1;
    g_test = {};
    g_result = -1;
}

void tick(int game_speed) {
    if (game_speed != g_speed) reset_beat();  // A changed offset must not trigger a beat pulse.
    g_speed = game_speed;
    // Hooks start disabled and a launch disables them again.
    const int wanted = g_delay || g_pulse || g_watch;
    if (gba_mod_function_hook_enabled(kHook) != wanted) gba_mod_set_function_hook_enabled(kHook, wanted);
    ++g_since_beat;
    ++g_since_song;
    ++g_since_judged;
}

void start_test() {
    g_test = {};
    g_test.on = true;
}

std::size_t test_frame(std::uint16_t keys, std::int16_t* stereo, std::size_t max, std::uint32_t rate) {
    Test& t = g_test;
    if (!t.on) return 0;
    const std::uint16_t pressed = std::uint16_t(~keys & t.keys & 0x3FF);  // up before, down now
    t.keys = keys;
    if (t.leaving || (pressed & 2)) {
        t.leaving = true;  // B cancels even if A was pressed too.
    } else if (t.shown) {
        // Whoever is still tapping should get to read it.
        if (!--t.shown || (t.shown < 140 && (pressed & 1))) t.leaving = true;
    } else {
        if (t.frame % kPeriod == 0) t.tone = 0;
        if ((pressed & 1) && t.frame >= kPeriod * kListen) {
            // A press belongs to the click before it, or to the next when it comes a little early.
            int late = t.frame % kPeriod;
            if (late > kPeriod - 9) late -= kPeriod;
            const int click = (t.frame - late) / kPeriod;
            if (click != t.last_click) {
                t.last_click = click;
                t.late.push_back(late);
                if (int(t.late.size()) == kTaps) finish();
            }
        }
    }
    // The first unpaused frame reuses these keys. Never send a dismissal to a battle menu.
    if (t.leaving) {
        t.tone = -1;
        if ((keys & 3) == 3) {
            t.on = false;
            return 0;
        }
    }
    ++t.frame;
    t.sample += rate / 59.7275;
    const std::size_t n = std::min(max, std::size_t(t.sample));
    t.sample -= double(n);
    for (std::size_t i = 0; i < n; ++i) {
        int v = 0;
        if (t.tone >= 0) {
            const double s = double(t.tone++) / rate;
            v = int(9000 * std::sin(2 * 3.14159265 * 1320 * s) * std::exp(-s * 60));
            if (s > 0.12) t.tone = -1;
        }
        stereo[2 * i] = stereo[2 * i + 1] = std::int16_t(v);
    }
    return n;
}

bool take_result(int* ms) {
    if (g_result < 0) return false;
    *ms = g_result;
    g_result = -1;
    return true;
}

void render_overlay(gbarecomp::HostOverlay* overlay) {
    using namespace gbarecomp;
    if (!overlay) return;
    // The game's window: paper, white rim, dark ink. Sizes in 180ths of the height.
    constexpr OverlayColor kPaper{0xE7, 0xD6, 0xCE, 255}, kRim{255, 255, 255, 255}, kInk{0x38, 0x30, 0x40, 255},
        kDim{0x8A, 0x7F, 0x86, 255}, kHot{0xC0, 0x30, 0x4A, 255};
    const float w = float(overlay->drawable_width()), h = float(overlay->drawable_height()), u = h / 180;
    const auto at = OverlaySpace::Drawable;
    const Test& t = g_test;
    if (t.on) {
        const float ww = 190 * u, wh = 74 * u, x = (w - ww) / 2, y = (h - wh) / 2;
        overlay->fill_rect(x - 2 * u, y - 2 * u, ww + 4 * u, wh + 4 * u, 4 * u, kRim, at);
        overlay->fill_rect(x, y, ww, wh, 3 * u, kPaper, at);
        const auto line = [&](float row, float size, OverlayColor c, const char* text) {
            overlay->text(w / 2, y + row * u, size * u, c, text, OverlayAlign::Center, at);
        };
        if (t.leaving) {
            line(31, 9, kInk, "Release A and B to continue.");
            return;
        }
        if (t.shown) {
            char text[64];
            std::snprintf(text, sizeof text, "Combo timing set to %d ms.", t.result);
            line(20, 10, kInk, text);
            line(42, 8, kDim, "Press A to go on.");
            return;
        }
        line(7, 10, kInk, t.frame < kPeriod * kListen ? "Listen to the beat..." : "Tap A along with the beat.");
        for (int i = 0; i < kTaps; ++i) {
            const float size = 7 * u, px = w / 2 + (i - kTaps / 2.f) * 12 * u + 2.5f * u;
            overlay->fill_rect(px, y + 32 * u, size, size, 0, i < int(t.late.size()) ? kHot : OverlayColor{0xCF, 0xBD, 0xB5, 255}, at);
        }
        line(54, 8, kDim, "Go by what you hear. B leaves.");
        return;
    }
    // Two marks light up on the beat.
    // A ring closes in on each until then, to press at the right moment without hearing anything.
    if (g_pulse && g_since_song < 3) {
        const float lit = std::max(0.f, 1 - g_since_beat / 12.f), dot = (2 + 1.5f * lit) * u;
        // The calibrated phase is valid even before we hear a full beat or when the tempo changes.
        const float left = (kPlaces - g_place) / float(kPlaces);
        const OverlayColor dark{0x20, 0x18, 0x29, 200}, c{255, 230, 90, std::uint8_t(120 + 135 * lit)};
        for (const float px : {w / 2 - 60 * u, w / 2 + 60 * u}) {
            overlay->fill_circle(px, h * .62f, dot + .8f * u, dark, at);
            overlay->fill_circle(px, h * .62f, dot, c, at);
            const float ring = (3.5f + 9 * left) * u;
            overlay->stroke_circle(px, h * .62f, ring, 1.8f * u, dark, at);
            overlay->stroke_circle(px, h * .62f, ring, 1 * u, {255, 230, 90, std::uint8_t(235 * (1 - left * .7f))}, at);
        }
    }
}

}  // namespace m3combo
