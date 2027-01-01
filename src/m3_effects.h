#pragma once

// Which picture effect a fight plays: PSI, attacks, the SMAAAASH. The game asks
// for one by its number; the HD battle view draws some of them differently.
namespace m3effects {
void tick();     // once per VBlank
void note(int number);
int number();    // the last one asked for, 0 before the first
unsigned count();  // goes up with every one
}  // namespace m3effects
