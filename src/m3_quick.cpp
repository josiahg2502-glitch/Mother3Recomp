#include "m3_quick.h"

#include <cstdint>

#include "m3_extras.h"
#include "runtime_arm.h"

namespace m3quick {
namespace {

bool g_on = false;

// Only take an extra step after observing the same fade count down.
struct Fade {
    unsigned left = 0, length = 0, kind = 0;

    void hurry(std::uint32_t at, unsigned duration, unsigned direction = 0) {
        auto remaining = bus_read_u16(at);
        if (remaining && remaining + 1u == left && duration == length && direction == kind)
            bus_write_u16(at, --remaining);
        *this = {remaining, duration, direction};
    }
};
Fade g_palette, g_menu;

// The palette fade: frames left, its length and what it does (0 in, 1 out).
// 10 and 20 frames are the doors' and menus'; the story's own fades are left alone.
constexpr std::uint32_t kLeft = 0x0200001A, kLength = 0x0200001C, kKind = 0x02000024;
// The one of the menus: frames left and its length, 15 or 32 to leave the save screen.
constexpr std::uint32_t kMenuLeft = 0x0201A246, kMenuLength = 0x0201A248;
constexpr std::uint32_t kMode = 0x02005C00;
constexpr unsigned kMenus = 10;
// The library that writes the save chip byte by byte and checks each one.
bool saving(std::uint32_t pc) { return pc >= 0x08091084 && pc < 0x08091934; }
constexpr unsigned kSaveSpeed = 4;

// The message window: how many letters come at a time, and how long some of them wait. The game takes
// both from the speed chosen for the save when a message begins; at the slowest it also leaves out
// every frame with an odd count. That choice itself is left alone.
void set_text_speed() {
    constexpr std::uint32_t kWindow = 0x02016028, kBusy = kWindow + 0x4B18, kLetters = kWindow + 0x4AFD, kWait = kWindow + 0x4AF4,
                            kPause = kWindow + 0x4AF0, kCount = kWindow + 0x4AF8, kSpeed = 0x02005C08;
    struct Pace { unsigned letters, wait; };
    constexpr Pace kPaces[] = {{1, 10}, {1, 5}, {2, 3}, {4, 3}};  // the game's three, and twice the fastest
    const int choice = m3extras::get(m3extras::kTextSpeed);
    if (!choice || !(bus_read_u8(kBusy) & 1)) return;
    static bool rest = false;
    const bool slow = choice == 1, already = bus_read_u8(kSpeed) >> 6 == 2;
    if (!slow && already) bus_write_u16(kCount, 0);
    if (slow && !already && (rest = !rest) && !bus_read_u16(kPause)) bus_write_u16(kPause, 1);
    const Pace now{bus_read_u8(kLetters), bus_read_u16(kWait)}, wanted = kPaces[choice - 1];
    if (now.letters == wanted.letters && now.wait == wanted.wait) return;
    for (const Pace& p : kPaces)
        if (now.letters == p.letters && now.wait == p.wait) {
            bus_write_u8(kLetters, std::uint8_t(wanted.letters));
            bus_write_u16(kWait, std::uint16_t(wanted.wait));
            return;
        }
}

}  // namespace

void state_loaded() {
    g_palette = {};
    g_menu = {};
    g_runtime_work_per_cycle = 1;
}

void set_enabled(bool on) {
    g_on = on;
    if (!on) state_loaded();
}
bool enabled() { return g_on; }

void tick() {
    // More of the game's work fits into a frame; the frames and the music stay as they are.
    g_runtime_work_per_cycle = g_on && (saving(g_cpu.R[15]) || saving(g_cpu.R[14])) ? kSaveSpeed : 1;
    set_text_speed();
    if (!g_on) return;
    const unsigned length = bus_read_u16(kLength);
    const unsigned kind = bus_read_u8(kKind);
    if ((length == 10 || length == 20) && kind < 2) g_palette.hurry(kLeft, length, kind);
    else g_palette = {};
    const unsigned menu = bus_read_u16(kMenuLength);
    if (bus_read_u8(kMode) == kMenus && (menu == 15 || menu == 32)) g_menu.hurry(kMenuLeft, menu);
    else g_menu = {};
}

}  // namespace m3quick
