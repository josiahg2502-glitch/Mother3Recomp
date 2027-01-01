#pragma once
#include <cstdint>

// The letters of the cartridge in Unicode, for the pages of this port (m3words).
namespace m3letters {
void learn(const std::uint8_t* rom);
bool original(const std::uint8_t* rom);  // the Japanese cartridge, whose letters are kept in another way
bool by_rows(const std::uint8_t* rom);   // a translation's letters: row by row, not tile by tile
// The font with what Lato lacks for them, in the folder of the fonts; null where it has all.
const char* font();
}  // namespace m3letters
