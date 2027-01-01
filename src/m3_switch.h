#pragma once
#include <cstdint>
#include <vector>

// The original picture in place of the remastered one, at one press (F12 or the right stick).
// It lies where the remastered one shows the same place, in whole pixels, and wipes across.
namespace m3switch {
void install();  // listens for the key and the stick
void set_original(bool on);
bool original();
// Lays the original over the finished picture, as far as the wipe has come. native is the game's own
// 240x160 screen. Returns null when nothing of the original shows.
// rgb says whether picture is RGB24; the result is always 0xAARRGGBB.
const std::uint32_t* lay(const std::uint32_t* native, const std::uint8_t* picture, bool rgb, unsigned width, unsigned height);
// 0: only the remastered picture, 1: only the original.
float share();
// The wipe itself: what lay() does at a given share.
void wipe(const std::uint32_t* native, const std::uint8_t* picture, bool rgb, unsigned width, unsigned height, float share,
          std::vector<std::uint32_t>& out);
}  // namespace m3switch
