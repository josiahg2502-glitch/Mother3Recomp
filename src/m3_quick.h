#pragma once

// Quick menus: the black fades at doors and in menus take half the time, and
// saving no longer waits for a GBA's slow writing. Music keeps its speed.
namespace m3quick {
void set_enabled(bool on);
bool enabled();
void state_loaded();
void tick();  // once per VBlank
}  // namespace m3quick
