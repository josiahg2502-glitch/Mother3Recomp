#pragma once
#include <array>

// The controller shakes with the game: hits, SMAAAASHes, PSI, quakes, and a soft tap for a combo on the beat.
namespace m3rumble {
struct Feel {
    float low = 0, high = 0;  // the slow, heavy motor and the quick, light one
    unsigned ms = 0;
};
Feel feel(int effect);  // of a picture effect in a fight; nothing for most
struct Quake {
    bool sees(int x, int y);  // once per frame
    std::array<int, 2> at{}, way{};
    std::array<unsigned, 4> turns{};
    unsigned frame = 0, next = 0;
};
void tick(std::array<int, 2> scroll);  // once per VBlank, with where the field's layers stand
}  // namespace m3rumble
