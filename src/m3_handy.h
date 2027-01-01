#pragma once

#include <array>
#include <cstdint>

// Two things that take less waiting: running at once, and goods put in order with one press.
namespace m3handy {
// The game runs after B was held for a quarter of a second while standing, and let go. This goes
// through the same steps in a few frames. All keys are active low.
class Run {
    enum class At { Rest, Start, Charge, Go, Running, Stop, Denied } at = At::Rest;
    int frames = 0, still = 0;

public:
    struct Now {
        int stage;     // the game's own: 0 on foot, 1 and 2 charging, 3 running
        bool free;     // the player is the one who moves, and may run
        bool moving;
    };
    // Once a frame of the game. Says in `hurry` what the game's own count is to be, or -1.
    void step(std::uint16_t held, const Now& now, int choice, int& hurry);
    std::uint16_t keys(std::uint16_t held) const;  // what the game is to see of them
    void forget() { *this = {}; }
};

struct Goods {
    std::array<std::uint8_t, 16> item{};
    std::array<std::uint16_t, 16> count{};  // what the game keeps about each
    std::uint32_t worn = 0;                 // one bit for each place
};
struct Kind { int type, strength; };  // as in the game's table
// What heals comes first, the strongest at the top, then cures, other things, things to fight with
// and what can be worn, with what is worn first of its kind. False if nothing moves.
bool sort(Goods& g, Kind (*kind)(std::uint8_t));

void frame(std::uint16_t held);  // once a frame of the game, with the player's keys
void state_loaded();
}  // namespace m3handy
