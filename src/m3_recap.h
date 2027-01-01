#pragma once

#include <cstdint>
#include <filesystem>

// "Where was I?": the chapter, the place, who is along, what has happened so far and what was
// said last. It comes up by itself after a break of some days, and stands in the F11 menu.
namespace m3recap {
void start(std::filesystem::path file);  // keeps the time of the last play
void tick();                             // once per VBlank
void finish();
void open();
}  // namespace m3recap
