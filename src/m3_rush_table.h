#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

// The boss rush: the great fights of the story, about as they come in it, and the best run so far.
namespace m3rush {
struct Boss { std::uint8_t group, foe; };  // the game's own number of the fight, and who is in it
// Left out: the King Statue, which nobody can beat, and the last meeting, which is no fight to win.
inline constexpr std::array<Boss, 23> kBosses{{
    {34, 8}, {1, 1}, {4, 5}, {5, 2}, {7, 3}, {17, 97}, {8, 6}, {3, 4}, {16, 16}, {13, 15}, {14, 124}, {12, 162}, {11, 7},
    {23, 125}, {24, 142}, {25, 22}, {38, 101}, {50, 174}, {28, 84}, {29, 13}, {64, 28}, {36, 12}, {56, 11},
}};
inline constexpr int kCount = int(kBosses.size());

struct Record {
    std::filesystem::path path;
    bool ended = false;   // the story, once
    int won = 0;          // fights in a row
    unsigned frames = 0;  // of the fastest whole run, 0 for none

    void load(std::filesystem::path from) {
        path = std::move(from);
        ended = false, won = 0, frames = 0;
        std::ifstream in(path);
        int e = 0, w = 0;
        unsigned f = 0;
        if (!(in >> e >> w >> f) || w < 0 || w > kCount || (f && w != kCount)) return;
        ended = e != 0, won = w, frames = f;
    }
    void save() const {
        auto part = path;
        part += ".part";
        {
            std::ofstream out(part);
            out << ended << ' ' << won << ' ' << frames << '\n';
            if (!out.flush()) return;
        }
        std::error_code none;
        std::filesystem::rename(part, path, none);
    }
    // Returns whether the run is a new best.
    bool add(int fights, unsigned time) {
        const bool whole = fights >= kCount;
        if (whole ? frames && time >= frames : fights <= won) return false;
        won = std::max(won, std::min(fights, kCount));
        if (whole) frames = std::max(1u, time);
        save();
        return true;
    }
};
inline std::string clock(unsigned frames) {
    const unsigned s = unsigned(frames * 280896ull / 16777216);
    char out[32];
    std::snprintf(out, sizeof out, "%u:%02u", s / 60, s % 60);
    return out;
}
}  // namespace m3rush
