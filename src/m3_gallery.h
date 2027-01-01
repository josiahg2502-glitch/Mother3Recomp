#pragma once

#include <filesystem>

// The gallery of the Battle Memory: every foe on its own stage, from the front and from behind,
// with its attacks and its song. Against any of them one can practice combos, for a score.
namespace m3gallery {
void start(const std::filesystem::path& scores);  // where the best scores are kept
void open();
void open_practice();
}
