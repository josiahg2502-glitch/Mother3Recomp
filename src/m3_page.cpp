#include "m3_page.h"

#include <algorithm>
#include <array>
#include <deque>
#include <utility>

#include "runtime_arm.h"

namespace m3page {
namespace {
constexpr std::uint32_t kWait = 0x08086C76;       // one instruction of the game that jumps to itself
constexpr std::uint32_t kSound = 0x080037BC;      // the sound's turn, once a frame
constexpr std::uint32_t kSoundBusy = 0x02015F1C;  // it has had it
constexpr std::uint32_t kStopAll = 0x0808FB50;    // every song and sound
constexpr std::uint32_t kSoundOn = 0x0809008C;    // the title screen has it off
constexpr std::uint32_t kSoundInfo = 0x03007FF0, kSoundIdent = 0x68736D53;

struct Call {
    std::uint32_t function, r0, r1, r2 = 0;
};
enum class Step { Idle, Wanted, Kept, Leaving };
Step g_step = Step::Idle;
Page* g_page = nullptr;
std::deque<Call> g_calls;
ArmCpuState g_parked{}, g_running{};
bool g_between = false;  // a function runs while the game itself does
bool g_opened = false;
std::uint32_t g_play = 0;
void (*g_prepare)() = nullptr;
bool g_playing = false;
// The fight a page has called up shows nothing fit to be seen until its foes have stood for a moment.
bool g_staged = false;  // the page has had one, or some other moment of the game
int g_unready = 0;      // frames until this one may be seen
constexpr std::uint32_t kStack = 0x03007E00;
constexpr std::uint32_t kNextFrame = 0x348;       // where the BIOS waits for an interrupt
constexpr std::uint32_t kVectors = 0x08000838;    // the main loop does it between any two of its parts
std::uint16_t g_keys = 0;  // active low; starts as all held, so a held key is no press
int g_held = 0;
std::uint16_t g_game_keys = 0x3FF;
enum class Moment { None, Wanted, Asked, There, Failed } g_moment = Moment::None;

Backdrop g_backdrop;

bool plain_mode() { return (g_cpu.cpsr & 0x1F) == 0x1F || (g_cpu.cpsr & 0x1F) == 0x10; }
bool foes_stand() {
    const auto inside = [](std::uint32_t a) { return a >> 24 == 2 ? bus_read_u32(a) : 0; };
    const std::uint32_t list = inside(0x02002014) ? inside(inside(0x02002014) + 0x54) : 0;
    return list && bus_read_u32(list + 0x84);
}
bool waiting() { return (g_cpu.R[15] & ~1u) == kWait; }

// The game's functions end where R14 says. There the game stands still, while its interrupts and
// with them the music go on.
void send(const ArmCpuState& from, std::uint32_t function, std::uint32_t r0 = 0, std::uint32_t r1 = 0, std::uint32_t r2 = 0) {
    g_cpu = from;
    g_cpu.cpsr |= CPSR_T_BIT;
    g_cpu.R[0] = r0;
    g_cpu.R[1] = r1;
    g_cpu.R[2] = r2;
    g_cpu.R[14] = kWait | 1;
    g_cpu.R[15] = function;
}
}  // namespace

void (*stand_in_keys)(int) = nullptr;
void (*before_open)() = nullptr;
Backdrop& backdrop() { return g_backdrop; }

bool available = true;
void show(Page* page) {
    if (!available || g_step != Step::Idle) return;
    g_page = page;
    g_backdrop = {};
    g_step = Step::Wanted;
    g_opened = g_playing = g_between = false;
    g_play = 0;
    g_staged = false;
    g_unready = 0;
    g_calls.clear();
    g_keys = 0;
    g_game_keys = 0x3FF;
    g_moment = Moment::None;
}
void close() {
    if (g_step == Step::Kept) {
        g_step = Step::Leaving;
        if (g_page && g_opened) g_page->leave();
        g_backdrop = {};
    } else if (g_step == Step::Wanted) state_loaded();
}
bool shown() { return g_step != Step::Idle; }
bool aside() { return g_step == Step::Kept || g_step == Step::Leaving; }
void call(std::uint32_t function, std::uint32_t r0, std::uint32_t r1, std::uint32_t r2) {
    g_calls.push_back({function, r0, r1, r2});
}

void play(std::uint32_t function, void (*prepare)()) {
    g_play = function;
    g_prepare = prepare;
    if (prepare) g_staged = true, g_unready = 3;
}
bool playing() { return g_playing && !g_play; }
void halt() { play(kStopAll, nullptr); }

void go_to_moment() { g_moment = Moment::Wanted, g_staged = true; }
bool at_moment() { return g_moment == Moment::There; }
bool moment_failed() { return g_moment == Moment::Failed; }
void game_sees(std::uint16_t keys) { g_game_keys = keys; }
std::uint16_t host_keys() { return g_keys; }

void state_loaded() {
    if (g_moment == Moment::Asked) {
        g_moment = Moment::There;
        return;
    }
    // A save can replace the game while an Extras page still owns a view.
    if (g_step == Step::Kept && g_page && g_opened) g_page->leave();
    if (stand_in_keys) stand_in_keys(-1);
    g_backdrop = {};
    g_moment = Moment::None;
    g_step = Step::Idle;
    g_page = nullptr;
    g_playing = false;
    g_play = 0;
    g_calls.clear();
}

int request() {
    if (aside() && stand_in_keys) stand_in_keys(g_step == Step::Kept ? g_game_keys : 0x3FF);
    switch (g_step) {
    case Step::Idle: return 0;
    case Step::Wanted: {
        // Between two boots of its sound the game has nothing to play with.
        const std::uint32_t info = bus_read_u32(kSoundInfo);
        if (!plain_mode() || info >> 24 != 3) return 0;
        if (const auto state = bus_read_u32(info) - kSoundIdent; state != 0 && state != 10) return 0;
        g_step = Step::Kept;
        return 1;
    }
    case Step::Leaving:
        // Never send the press that closed it to the game.
        if ((g_keys & (A | B | Start)) == (A | B | Start)) return 2;
        [[fallthrough]];
    case Step::Kept:
        if (g_opened && g_moment == Moment::Wanted) {
            g_moment = Moment::Asked;
            return 4;
        }
        if (g_moment == Moment::Asked) g_moment = Moment::Failed;
        if (g_moment == Moment::There) return 0;
        if (!plain_mode()) return 0;
        if (!g_opened) {
            g_opened = true;
            g_parked = g_cpu;
            bus_write_u16(kSoundBusy, 0);
            send(g_parked, kWait);
            call(kSoundOn);
            if (before_open) before_open();
            if (g_page) g_page->open();
            return 3;
        }
        if (g_play && g_playing) {
            // What runs now has its own part in the interrupts: that ends first.
            g_calls.clear();
            g_playing = g_between = false;
            send(g_parked, kVectors);
            return 3;
        }
        if (g_playing) {
            if (g_between) {
                if (!waiting()) return 0;
                g_cpu = g_running;
                g_between = false;
                return 3;
            }
            // Only while it has nothing to do but wait for the next frame.
            if (g_calls.empty() || g_cpu.R[15] != kNextFrame) return 0;
            const Call c = g_calls.front();
            g_calls.pop_front();
            g_running = g_cpu;
            // On the running game's own stacks, below what it has there.
            send(g_running, c.function, c.r0, c.r1, c.r2);
            g_cpu.R[13] = (g_running.R[13] - 64) & ~7u;
            g_between = true;
            return 3;
        }
        if (!waiting()) return 0;
        if (g_play && g_calls.empty()) {
            if (g_prepare) g_prepare();
            g_cpu.cpsr |= CPSR_T_BIT;
            g_cpu.R[13] = kStack;
            g_cpu.R[14] = kWait | 1;
            g_cpu.R[15] = std::exchange(g_play, 0);
            g_playing = true;
            return 3;
        }
        {
            Call c{kSound, 0, 0};
            if (!g_calls.empty()) {
                c = g_calls.front();
                g_calls.pop_front();
            }
            send(g_parked, c.function, c.r0, c.r1, c.r2);
            return 3;
        }
    }
    return 0;
}

void tick(std::uint16_t keys) {
    if (!aside() || !g_opened || !g_page) return;
    const std::uint16_t down = std::uint16_t(~keys & 0x3FF);
    std::uint16_t pressed = std::uint16_t(down & g_keys);
    constexpr std::uint16_t kWays = Up | Down | Left | Right;
    if (keys == g_keys && (down & kWays)) {
        if (++g_held >= 22 && (g_held - 22) % 4 == 0) pressed |= down & kWays;
    } else g_held = 0;
    g_keys = keys;
    if (g_unready && playing() && foes_stand()) --g_unready;
    g_backdrop.since = g_backdrop.map && g_backdrop.ready ? g_backdrop.since + 1 : 0;
    if (g_step == Step::Kept) g_page->frame(pressed);
}

Pen::Pen(gbarecomp::HostOverlay* overlay) : to(overlay) {
    const float w = float(to->drawable_width()), h = float(to->drawable_height());
    u = std::min(w / 320, h / 180);
    left = (w - 320 * u) / 2;
    top = (h - 180 * u) / 2;
}
void Pen::box(float x, float y, float w, float h, gbarecomp::OverlayColor c, float round) const {
    to->fill_rect(left + x * u, top + y * u, w * u, h * u, round * u, c, gbarecomp::OverlaySpace::Drawable);
}
void Pen::dot(float x, float y, float radius, gbarecomp::OverlayColor c) const {
    to->fill_circle(left + x * u, top + y * u, radius * u, c, gbarecomp::OverlaySpace::Drawable);
}
void Pen::text(float x, float y, float size, gbarecomp::OverlayColor c, const char* words, gbarecomp::OverlayAlign align) const {
    to->text(left + x * u, top + y * u, size * u, c, words, align, gbarecomp::OverlaySpace::Drawable);
}
float Pen::width(const char* words, float size) const {
    return to->text_width(words, size * u, gbarecomp::OverlaySpace::Drawable) / u;
}
void Pen::frame(float x, float y, float w, float h, float round, float thick, gbarecomp::OverlayColor c) const {
    to->stroke_rect(left + x * u, top + y * u, w * u, h * u, round * u, thick * u, c, gbarecomp::OverlaySpace::Drawable);
}
void Pen::line(float x0, float y0, float x1, float y1, float thick, gbarecomp::OverlayColor c) const {
    to->line(left + x0 * u, top + y0 * u, left + x1 * u, top + y1 * u, thick * u, c, gbarecomp::OverlaySpace::Drawable);
}
void Pen::ring(float x, float y, float radius, float thick, gbarecomp::OverlayColor c) const {
    to->stroke_circle(left + x * u, top + y * u, radius * u, thick * u, c, gbarecomp::OverlaySpace::Drawable);
}
void Pen::arc(float x, float y, float radius, float thick, float from, float until, gbarecomp::OverlayColor c) const {
    to->arc(left + x * u, top + y * u, radius * u, thick * u, from, until, c, gbarecomp::OverlaySpace::Drawable);
}
void Pen::fit(float x, float y, float size, float room, gbarecomp::OverlayColor c, const char* words, gbarecomp::OverlayAlign align) const {
    const float wide = width(words, size), less = wide > room ? room / wide : 1;
    text(x, y + size * (1 - less) / 2, size * less, c, words, align);
}
float Pen::seconds() const { return float(to->host_ms() % 3600000) / 1000; }
void Pen::unveil() const {
    constexpr int kFrames = 18;
    const auto& b = backdrop();
    if (const int left_over = b.ready ? kFrames - b.since : kFrames; b.map && left_over > 0) dim(std::uint8_t(255 * left_over / kFrames));
}
void Pen::dim(std::uint8_t how) const {
    to->fill_rect(0, 0, float(to->drawable_width()), float(to->drawable_height()), 0, {16, 12, 24, how},
                  gbarecomp::OverlaySpace::Drawable);
}

std::array<float, 4> screen() {
    const float k = float(g_backdrop.near_by) / 3;
    return {160 + k * float(kScreenLeft - g_backdrop.left - 120), 90 + k * float(kScreenTop - g_backdrop.top - 80), k * kScreenWide, k * kScreenHigh};
}

void render_overlay(gbarecomp::HostOverlay* overlay) {
    if (!overlay || !g_page || !g_opened) return;
    // On the way back to the game what the page has shown last is still there.
    if (aside() && g_unready && g_backdrop.cinema) {
        // Only the screen in the cinema goes dark.
        const Pen p(overlay);
        const auto at = screen();
        p.box(at[0], at[1], at[2], at[3], {12, 10, 14, 255});
    } else if (aside() && ((g_unready && !g_backdrop.map) || (g_step == Step::Leaving && g_staged)))
        overlay->fill_rect(0, 0, float(overlay->drawable_width()), float(overlay->drawable_height()), 0, {0, 0, 0, 255},
                           gbarecomp::OverlaySpace::Drawable);
    if (g_step == Step::Kept) g_page->draw(Pen(overlay));
}
}  // namespace m3page
