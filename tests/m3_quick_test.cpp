#include "m3_extras.h"
#include "m3_quick.h"
#include "runtime_arm.h"

#include <cstdio>
#include <cstdlib>

ArmCpuState g_cpu{};
unsigned g_runtime_work_per_cycle = 1;
static uint16_t ram[0x20000]{};
uint16_t bus_read_u16(uint32_t at) { return ram[(at - 0x02000000) / 2]; }
uint8_t bus_read_u8(uint32_t at) { return static_cast<uint8_t>(bus_read_u16(at) >> 8 * (at & 1)); }
void bus_write_u16(uint32_t at, uint16_t value) { ram[(at - 0x02000000) / 2] = value; }
void bus_write_u8(uint32_t at, uint8_t value) { reinterpret_cast<uint8_t*>(ram)[at - 0x02000000] = value; }

static void check(bool ok, const char* label) {
    if (!ok) {
        std::fprintf(stderr, "Failed quick menu check: %s\n", label);
        std::exit(1);
    }
}

int main() {
    auto frame = [](uint16_t left, bool faster, const char* label) {
        bus_write_u16(0x0200001A, left);
        bus_write_u16(0x0201A246, left);
        m3quick::tick();
        check(bus_read_u16(0x0200001A) == left - faster &&
              bus_read_u16(0x0201A246) == left - faster, label);
    };
    bus_write_u16(0x0200001C, 10);
    bus_write_u16(0x0201A248, 15);
    bus_write_u16(0x02005C00, 10);
    g_cpu.R[15] = 0x08091084;
    m3quick::set_enabled(true);
    frame(8, false, "first frame");
    check(g_runtime_work_per_cycle == 4, "save acceleration");
    m3quick::state_loaded();
    check(m3quick::enabled() && g_runtime_work_per_cycle == 1, "restore during save");
    frame(7, false, "restored fade");
    frame(6, true, "continuing fade");
    m3quick::set_enabled(false);
    check(g_runtime_work_per_cycle == 1, "disable during save");
    g_cpu.R[15] = 0;
    m3quick::set_enabled(true);
    frame(4, false, "re-enable");
    bus_write_u16(0x02000024, 2);
    bus_write_u16(0x02005C00, 0);
    frame(3, false, "unrelated transition");
    bus_write_u16(0x02000024, 0);
    bus_write_u16(0x02005C00, 10);
    frame(3, false, "return to menus");
    bus_write_u16(0x02000024, 1);
    bus_write_u16(0x0201A248, 32);
    frame(2, false, "adjacent different fades");
    frame(1, true, "last step");
    frame(0, false, "finished fade");

    // The speed of the words: only while a message goes on, only from a pace the game knows.
    constexpr uint32_t busy = 0x0201AB40, letters = 0x0201AB25, wait = 0x0201AB1C;
    const auto pace = [&](unsigned going, unsigned l, unsigned w, unsigned l2, unsigned w2, const char* label) {
        bus_write_u16(busy, uint16_t(going));
        bus_write_u8(letters, uint8_t(l));
        bus_write_u16(wait, uint16_t(w));
        m3quick::tick();
        check(bus_read_u8(letters) == l2 && bus_read_u16(wait) == w2, label);
    };
    pace(1, 1, 5, 1, 5, "speed of the save");
    m3extras::set(m3extras::kTextSpeed, 4);
    pace(1, 1, 5, 4, 3, "very fast");
    pace(0, 1, 5, 1, 5, "no message");
    pace(1, 7, 5, 7, 5, "unknown pace");
    m3extras::set(m3extras::kTextSpeed, 1);
    pace(1, 4, 3, 1, 10, "slow");
    // Slow leaves out every other frame, once: here the frame before did.
    constexpr uint32_t pause = 0x0201AB18, count = 0x0201AB20, chosen = 0x02005C08;
    bus_write_u16(pause, 0);
    m3quick::tick();
    check(bus_read_u16(pause) == 0, "slow, letters");
    m3quick::tick();
    check(bus_read_u16(pause) == 1, "slow, rest");
    bus_write_u16(chosen, 2 << 6);
    bus_write_u16(pause, 0);
    m3quick::tick();
    m3quick::tick();
    check(bus_read_u16(pause) == 0, "slow already");
    m3extras::set(m3extras::kTextSpeed, 3);
    bus_write_u16(count, 7);
    m3quick::tick();
    check(bus_read_u16(count) == 0, "faster than the save");
}
