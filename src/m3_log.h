#pragma once

#include <cstdint>
#include <deque>
#include <filesystem>
#include <string>

// What has been said: every message of the story as it comes up, with who says it and where. It
// lies in a text file beside the game and can be read again in the F11 menu.
namespace m3log {
struct Line {
    std::int64_t when = 0;
    int chapter = 0, map = 0;
    std::string who, words;  // lines apart by \n
};
void start(std::filesystem::path file);
void tick();          // once per VBlank
void state_loaded();
void open();
const std::deque<Line>& lines();
std::string name_in_party(unsigned who);  // as the player gave it
std::string name_of(unsigned figure);  // as the game shows it, the names the player gave included
}  // namespace m3log
