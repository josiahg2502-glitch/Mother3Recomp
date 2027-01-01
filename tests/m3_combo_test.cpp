// Exercise the actual hook registry without a cartridge, a window or a bus.
// Intentionally do not link guest memory accessors. Timing help should only
// change the value of one read, never the song data captured in a save state.
#include "m3_combo.h"
#include "host_overlay.h"
#include "mod_function_hooks.h"
#include "runtime_arm.h"

#include <cstdio>
#include <cstdlib>

ArmCpuState g_cpu{};
RuntimeBusReadOverride g_runtime_bus_read_override = nullptr;
uint32_t bus_read_u32(uint32_t addr) { return addr == 0x02008058 ? 0 : 9; }

namespace {
using namespace gbarecomp;
constexpr uint32_t kSong = 0x02008000, kJudge = 0x08074916;

struct Rings final : HostOverlay {
    float radius = 0;
    int drawable_width() const override { return 1280; }
    int drawable_height() const override { return 720; }
    PresentationLayout game_rect() const override { return {}; }
    int view_width() const override { return 320; }
    int view_height() const override { return 180; }
    float drawable_px_per_mm() const override { return 4; }
    Insets safe_insets() const override { return {}; }
    uint32_t host_ms() const override { return 0; }
    void to_drawable(float, float, OverlaySpace, float*, float*) const override {}
    void line(float, float, float, float, float, OverlayColor, OverlaySpace) override {}
    void polyline(const OverlayPoint*, size_t, float, OverlayColor, OverlaySpace) override {}
    void fill_rect(float, float, float, float, float, OverlayColor, OverlaySpace) override {}
    void stroke_rect(float, float, float, float, float, float, OverlayColor, OverlaySpace) override {}
    void fill_circle(float, float, float, OverlayColor, OverlaySpace) override {}
    void stroke_circle(float, float, float r, float, OverlayColor, OverlaySpace) override { radius = r; }
    void arc(float, float, float, float, float, float, OverlayColor, OverlaySpace) override {}
    bool text_supported() const override { return false; }
    void text(float, float, float, OverlayColor, const char*, OverlayAlign, OverlaySpace) override {}
    float text_width(const char*, float, OverlaySpace) const override { return 0; }
};

float ring_radius() {
    Rings rings;
    m3combo::render_overlay(&rings);
    return rings.radius;
}

void check(bool ok, const char* label) {
    if (!ok) {
        std::fprintf(stderr, "Failed combo check: %s\n", label);
        std::exit(1);
    }
}

void enter() {
    g_cpu.R[0] = kSong;
    check(!gba_mod_function_entry(0x080748C8, 1, &g_cpu), "guest function must execute");
}

uint32_t read(uint32_t pc, uint32_t value, uint32_t address = kSong + 0x44, uint32_t width = 4) {
    uint32_t result = value;
    return g_runtime_bus_read_override && g_runtime_bus_read_override(pc, address, width, value, &result)
               ? result : value;
}

void beat_window() {
    m3combo::set_delay(100);  // Six frames, or four 24ths of a 36-frame beat.
    uint32_t start = 0, previous = 0;
    for (uint32_t frame = 0; frame <= 72; ++frame) {
        if (frame == 54) m3combo::set_delay(0);  // turn off halfway through a beat
        m3combo::tick(1);
        enter();
        const uint32_t phase = frame % 36 * 24 / 36;
        const uint32_t raw = read(0x080748D2, phase);
        check(raw == phase && read(0x08074900, phase) == phase, "native clock reads");
        if (raw < previous) {
            check(frame - start == 36, "native beat duration");
            start = frame;
        }
        previous = raw;
        g_cpu.R[4] = 36;
        check(read(kJudge, phase, kSong + 0x48) == phase, "other address");
        check(read(kJudge, phase, kSong + 0x44, 2) == phase, "other width");
        check(read(kJudge, phase) == (frame < 54 ? (phase + 20) % 24 : phase), "delay or reversal");
        check(!g_runtime_bus_read_override, "reader released");
    }

    m3combo::set_pulse(true);
    m3combo::tick(1);
    enter();
    check(g_runtime_bus_read_override && read(kJudge, 23) == 23, "pulse only");
    check(ring_radius() == 15.5f, "ring visible one step before the first beat");
    m3combo::tick(1);
    enter();
    check(read(kJudge, 0) == 0 && ring_radius() == 50, "ring expands on the beat");
    m3combo::tick(1);
    enter();
    // The phase accelerates while R4 still holds the duration of the last beat.
    check(read(kJudge, 2) == 2 && ring_radius() == 47, "ring follows the new tempo");
    m3combo::set_delay(110);
    m3combo::tick(1);
    enter();
    g_cpu.R[4] = 36;
    check(read(kJudge, 12) == 8, "enable mid-beat");
    check(ring_radius() == 38, "ring follows calibrated phase");
    m3combo::set_pulse(false);
    enter();
    m3combo::state_loaded();
    check(!g_runtime_bus_read_override, "load during pending read");
    enter();
    g_cpu.R[4] = 35;
    check(read(kJudge, 12) == 7, "no tempo history from before load");
    enter();
    m3combo::set_delay(0);
    check(!g_runtime_bus_read_override, "disable during pending read");
    m3combo::state_loaded();
    m3combo::tick(1);
    enter();
    check(!g_runtime_bus_read_override, "disabled after load");
}

void battle_speed() {
    m3combo::set_delay(100);
    g_cpu.R[4] = 36;
    const int speeds[] = {1, 2, 3, 4, 1};
    for (const int speed : speeds) {
        m3combo::tick(speed);
        enter();
        check(read(0x080748D2, 20) == 20, "speed preserves the native clock");
        check(read(kJudge, 20) == 20u - 4u * speed, "same milliseconds at each battle speed");
        check(m3combo::delay() == 100, "stored calibration unchanged");
    }
    m3combo::set_delay(30);
    m3combo::tick(4);
    enter();
    check(read(kJudge, 2) == 21, "round once after multiplying and wrap");
    m3combo::set_delay(250);
    enter();
    check(read(kJudge, 20) == 4, "offset spans a whole beat");
    m3combo::set_delay(0);
    m3combo::set_pulse(true);
    m3combo::tick(4);
    enter();
    check(read(kJudge, 20) == 20, "pulse only at high speed");
    m3combo::set_pulse(false);
}

void calibration(bool cancel) {
    m3combo::start_test();
    int16_t sound[4096]{};
    int ms = -1;
    constexpr int first = 4 * 36 + 6, last = first + 11 * 36;
    for (int n = 0; n <= last; ++n) {
        const bool tap = n >= first && ((n - first) % 36 == 0 || (n - first) % 36 == 2);
        const bool leave = cancel && n == last;
        const uint16_t keys = leave ? 0x3fc : tap ? 0x3fe : 0x3ff;
        const auto count = m3combo::test_frame(keys, sound, 2048, 65536);
        check(count > 0, "calibration consumes the cancel press");
        if (n < last) check(!m3combo::take_result(&ms), "one tap per click");
    }
    if (!cancel) check(m3combo::take_result(&ms) && ms == 100, "six-frame tap delay");
    check(!m3combo::take_result(&ms), "cancel or consume result");
    if (!cancel) {
        for (int i = 0; i < 42; ++i)
            check(m3combo::test_frame(0x3ff, sound, 2048, 65536) > 0, "result remains visible");
    }
    // A accepts the result. B after a simultaneous A+B cancel is still held.
    for (int i = 0; i < 8; ++i) {
        const auto n = m3combo::test_frame(cancel ? 0x3fd : 0x3fe, sound, 2048, 65536);
        check(n && sound[2 * n - 1] == 0, "dismissal stays silent and paused until release");
    }
    check(!m3combo::test_frame(0x3ff, sound, 2048, 65536), "resume on release");
    check(!m3combo::test_frame(0x3fe, sound, 2048, 65536), "new gameplay press passes through");
}
}  // namespace

int main() {
    m3combo::watch(true);
    m3combo::tick(1);
    check(m3combo::judged() == -1, "nothing is judged before a song");
    enter();
    check(m3combo::judged() == 0, "a watcher learns the judgement");
    m3combo::state_loaded();
    check(m3combo::judged() == -1, "loading discards the previous song's judgement");
    enter();
    check(m3combo::judged() == 0, "watch resumes on the next song");
    for (int i = 0; i < 4; ++i) m3combo::tick(1);
    check(m3combo::judged() == -1, "it ends with the song");
    m3combo::watch(false);
    m3combo::tick(1);
    beat_window();
    battle_speed();
    calibration(true);
    calibration(false);
    std::puts("Combo timing, battle speeds, reversal, state loading and calibration passed");
}
