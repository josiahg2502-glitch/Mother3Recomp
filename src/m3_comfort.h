#pragma once

#include <array>

// Conveniences around the game: an autosave on entering a map, and faster fights.
namespace m3comfort {
void set_autosave(bool on);
bool autosave();
void set_battle_speed(int speed);  // 1 to 4
int battle_speed();

void tick();               // once per VBlank
void state_loaded();       // the player went elsewhere: that is not entering a map
std::array<int, 2> scroll();  // where the field's scenery layers stand, 9 bits each; the last place outside the field
bool can_dash();           // field without a text box or menu
bool autosave_request();   // true once when the position is worth keeping
int game_speed();          // the speed for this moment
}  // namespace m3comfort
