#include "m3_comfort.h"

#include <cstdint>

#include "gba_bus.h"
#include "gba_io.h"
#include "m3_page.h"
#include "runtime_bus_bridge.h"

namespace m3comfort {
namespace {

constexpr std::uint32_t kMapId = 0xC3AC;  // in EWRAM; see m3_presence.cpp
constexpr int kSettled = 30;              // frames a map is in view before it counts as entered

bool g_autosave = true;
int g_battle_speed = 1;
int g_map = -1;      // the last map walked on, -1 until the first
int g_in_view = 0;   // frames the field has been showing one map
int g_seen = -1;
bool g_wanted = false;
bool g_fight = false;
bool g_can_dash = false;
std::array<int, 2> g_scroll{};

int current_map(gba::GbaBus* bus) {
    const std::uint8_t* ram = bus ? bus->ewram_ptr() : nullptr;
    return ram ? ram[kMapId] | ram[kMapId + 1] << 8 : 0;
}

}  // namespace

void set_autosave(bool on) {
    g_autosave = on;
    if (!on) g_wanted = false;
}
bool autosave() { return g_autosave; }
void set_battle_speed(int speed) { g_battle_speed = speed < 1 ? 1 : speed > 4 ? 4 : speed; }
int battle_speed() { return g_battle_speed; }

void tick() {
    gba::GbaBus* bus = gbarecomp::active_bus();
    if (!bus || !bus->ewram_ptr()) return;
    const std::uint8_t* io = bus->io().raw();
    const auto reg = [io](int at) { return unsigned(io[at] | io[at + 1] << 8); };
    // The display setup of a fight, as in BattleStage::layout.
    g_fight = (reg(0) & 0xC07) == 0xC00 && (reg(0xC) >> 8 & 31) == 29 && (reg(0xE) >> 8 & 31) == 28 &&
              !(reg(0xC) & 0xC080) && !(reg(0xE) & 0xC080);
    const int map = current_map(bus);
    // The field: all layers on, no windows and no forced blank. Menus and fights differ.
    const bool field = map && !g_fight && (reg(0) & 0xF887) == 0x1800;
    g_can_dash = field && !(reg(0) & 0x0100);  // BG0 carries dialogue
    // A delayed write should only capture the map that requested it.
    if (!field || map != g_seen) {
        g_in_view = 0;
        g_wanted = false;
    }
    if (!field) return;
    g_scroll = {int(reg(0x18) & 511), int(reg(0x1A) & 511)};
    g_seen = map;
    if (++g_in_view != kSettled || map == g_map) return;
    g_wanted = g_autosave && g_map >= 0;  // where a session starts is the player's own save
    g_map = map;
}

void state_loaded() {
    g_can_dash = g_fight = false;
    g_map = g_seen = current_map(gbarecomp::active_bus());
    g_in_view = 0;
    g_wanted = false;
}

std::array<int, 2> scroll() { return g_scroll; }
bool can_dash() { return g_can_dash; }

bool autosave_request() {
    const bool wanted = g_wanted && g_autosave;
    g_wanted = false;
    return wanted;
}

int game_speed() { return g_fight && !m3page::aside() ? g_battle_speed : 1; }

}  // namespace m3comfort
