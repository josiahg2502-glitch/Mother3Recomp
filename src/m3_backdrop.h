#pragma once

#include <array>
#include <vector>

// What a page stands before: a place of the game with somebody in it, painted as the game itself is.
namespace m3page {
struct Figure {
    bool foe;       // as seen in a fight
    int id, pose;   // the pose among all those drawn of somebody
    int x, foot;    // on the map: the middle, and where the soles are
};
struct Backdrop {
    int map = 0;              // 0: none, the game's own picture stands behind
    int left = 0, top = 0;    // as the original's picture would lie
    int near_by = 3;          // 3 as in the game, 5 is the nearest
    std::vector<Figure> folk;
    bool cinema = false;      // the place has a screen for the game's picture
    bool screening = false;   // and it is shown there now
    bool ready = false;       // painted
    int since = 0;            // for how many frames
};
Backdrop& backdrop();
// The screen of map 344, on the map.
inline constexpr int kScreenLeft = 202, kScreenTop = 80, kScreenWide = 75, kScreenHigh = 45;
std::array<float, 4> screen();  // on the sheet of 320 by 180: left, top, width, height
}  // namespace m3page
