#include "m3_devwarp.h"
#include "m3_effects.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <utility>

#include "mod_function_hooks.h"
#include "mod_runtime.h"
#include "runtime_arm.h"

namespace m3devwarp {
namespace {

// The field asks 0x0800F5EC after each player step whether it took an exit (a
// door or a map edge); on 0 its caller (0x0800CD40) runs the map transition.
constexpr std::uint32_t kExitCheck = 0x0800F5EC;
constexpr std::uint32_t kGame = 0x02005C00;
// The game's entrance table (0x0801B4E4): 0x5DC records of 8 bytes, the
// destination map at +4 and its tile x, y at +6, +7.
constexpr std::uint32_t kWarpTable = 0x09169C28;
constexpr std::uint32_t kWarpCount = 0x5DC;
constexpr const char* kHook = "m3.dev-warp";
int g_target = -1;  // map to warp to once, from M3_WARP
int g_x = -1, g_y = -1;  // the place there, from M3_WARP=<map>:<x>:<y>

// What the story's command 0x080213EC hands an enemy group to for a fight.
// M3_FIGHT=<group> does the same on the first step after the warp.
constexpr std::uint32_t kStartFight = 0x08026508;
int g_fight = -1;

// Plays one picture effect of a fight, on one target or on several; R0 is its
// number. M3_EFFECT=<number> puts another in its place, so every PSI can be seen
// with nobody having learned it.
constexpr std::uint32_t kPlayEffect = 0x080730FC, kPlayEffects = 0x08073150;
int g_effect = -1;

void play_effect(std::uint32_t entered) {
    if (entered != kPlayEffect && entered != kPlayEffects) return;
    g_cpu.R[0] = static_cast<std::uint32_t>(g_effect);
    m3effects::note(g_effect);
}

// Takes the exit to the target map's first entrance, as a door does: the
// record is decoded like 0x08039D98 and stored like the warp setup 0x0801A434.
int take_exit(std::uint32_t, int, ArmCpuState* cpu) {
    if (g_target < 0 && g_fight >= 0) {
        bus_write_u8(kGame + 0x9D14, static_cast<std::uint8_t>(bus_read_u8(kGame + 0x9D14) | 1));  // as 0x080052E4(1)
        bus_write_u8(0x020051E4, 1);
        bus_write_u8(kGame + 0x8494, static_cast<std::uint8_t>(bus_read_u8(kGame + 0x8494) | 2));
        cpu->R[0] = static_cast<std::uint32_t>(std::exchange(g_fight, -1));
        cpu->R[1] = bus_read_u16(kGame + 0x8450);
        cpu->R[15] = kStartFight;  // it returns its caller's address, not 0, so no exit is taken
        return 1;
    }
    if (g_target < 0) return 0;
    // A map the story alone goes to has no entrance: any record will do then.
    const bool placed = g_x >= 0 && g_y >= 0;
    for (std::uint32_t i = 0; i < kWarpCount; ++i) {
        const std::uint32_t e = kWarpTable + 8 * i;
        if (!placed && bus_read_u16(e + 4) != g_target) continue;
        const int bits = bus_read_u16(e), b0 = bits & 0xFF, b1 = bits >> 8;
        const int x = placed ? g_x : 16 * bus_read_u8(e + 6) + 8 * (b0 & 3) + 8;
        const int y = placed ? g_y : 16 * bus_read_u8(e + 7) + 8 * (((b0 >> 2) & 3) + 1);
        const int flag = b1 >> 7, flag2 = flag ? bus_read_u8(e + 2) & 1 : 0;
        bus_write_u8(kGame + 0x5958, 1);  // a door warp
        bus_write_u16(kGame + 0x5978, static_cast<std::uint16_t>(g_target));
        bus_write_u8(kGame + 0x5959, static_cast<std::uint8_t>((bits >> 7) & 3));
        bus_write_u8(kGame + 0x595A, static_cast<std::uint8_t>((b0 >> 4) & 7));  // facing
        bus_write_u8(kGame + 0x598C, static_cast<std::uint8_t>((bus_read_u8(kGame + 0x598C) & ~0x18) | flag << 3 | flag2 << 4));
        bus_write_u8(kGame + 0x595B, 0);
        bus_write_u8(kGame + 0x595C, 0);
        bus_write_u16(kGame + 0x5960, 10);
        bus_write_u16(kGame + 0x597C, static_cast<std::uint16_t>(x));
        bus_write_u16(kGame + 0x597E, static_cast<std::uint16_t>(y));
        bus_write_u16(kGame + 0x5980, bus_read_u16(kGame + 0x67AC));  // the map we leave
        bus_write_u16(kGame + 0x5982, 0xFFFF);
        // shortcut: skips the warp setup's record of the old position (+0x5984/+0x5988), which only a return warp reads.
        g_target = -1;
        cpu->R[0] = 0;  // exit taken
        cpu->R[15] = cpu->R[14] & ~1u;
        return 1;
    }
    g_target = -1;  // no entrance into that map
    return 0;
}

GBA_MOD_CONSTRUCTOR(register_dev_warp) {
    gba_mod_register_function_entry_plugin(kHook, kExitCheck, 1, &take_exit);
}

}  // namespace

void tick() {
    static bool s_read = false;
    if (!s_read) {
        s_read = true;
        if (const char* m = std::getenv("M3_WARP")) std::sscanf(m, "%d:%d:%d", &g_target, &g_x, &g_y);
        if (const char* m = std::getenv("M3_FIGHT")) g_fight = std::atoi(m);
        if (const char* m = std::getenv("M3_EFFECT")) g_effect = std::atoi(m);
    }
    // Layer 0 carries the rain. Only story scripts show it, by this bit of the
    // game's copy of DISPCNT; M3_RAIN=1 does the same everywhere.
    static const bool s_rain = std::getenv("M3_RAIN") != nullptr;
    if (s_rain && g_target < 0) bus_write_u16(0x02016030, static_cast<std::uint16_t>(bus_read_u16(0x02016030) | 0x200));
    // M3_NIGHT=1 turns whatever palette the game sets into a moonlit one, as its
    // own night scenes do.
    static const bool s_night = std::getenv("M3_NIGHT") != nullptr;
    static std::uint16_t s_set[480];
    constexpr std::uint32_t kPalette = 0x0202CD48;  // the game's copy, from the third row on
    if (s_night && g_target < 0)
        for (std::uint32_t i = 0; i < 480; ++i) {
            const int c = bus_read_u16(kPalette + 2 * i);
            if (c == s_set[i]) continue;
            s_set[i] = static_cast<std::uint16_t>((c & 31) * 11 / 32 | (c >> 5 & 31) * 15 / 32 << 5 | (c >> 10 & 31) * 25 / 32 << 10);
            bus_write_u16(kPalette + 2 * i, s_set[i]);
        }
    // Hooks start disabled and a launch disables them again.
    if (g_effect >= 0) g_runtime_fn_entry_hook = &play_effect;
    if ((g_target >= 0 || g_fight >= 0) && !gba_mod_function_hook_enabled(kHook)) gba_mod_set_function_hook_enabled(kHook, 1);
}

}  // namespace m3devwarp
