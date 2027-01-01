#include "m3_effects.h"

#include <atomic>
#include <cstdint>

#include "mod_function_hooks.h"
#include "mod_runtime.h"
#include "runtime_arm.h"

namespace m3effects {
namespace {

// PlayAnimation and PlayAnimationForEach: R0 is the number, 0 for none.
constexpr std::uint32_t kOne = 0x080730FC, kEach = 0x08073150;
constexpr const char* kOneHook = "m3.effect-one";
constexpr const char* kEachHook = "m3.effect-each";
std::atomic<int> g_number{0};
std::atomic<unsigned> g_count{0};

int play(std::uint32_t, int, ArmCpuState* cpu) {
    note(static_cast<int>(cpu->R[0] & 0xFFFF));
    return 0;  // the game's own code runs
}

GBA_MOD_CONSTRUCTOR(register_effects) {
    gba_mod_register_function_entry_plugin(kOneHook, kOne, 1, &play);
    gba_mod_register_function_entry_plugin(kEachHook, kEach, 1, &play);
}

}  // namespace

void tick() {
    // Hooks start disabled and a launch disables them again.
    for (const char* hook : {kOneHook, kEachHook})
        if (!gba_mod_function_hook_enabled(hook)) gba_mod_set_function_hook_enabled(hook, 1);
}

void note(int number) {
    if (!number) return;
    g_number = number;
    ++g_count;
}
int number() { return g_number; }
unsigned count() { return g_count; }

}  // namespace m3effects
