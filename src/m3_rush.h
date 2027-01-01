#pragma once
#include <filesystem>

// The boss rush: the story's great fights one after the other, with the party of the moment.
namespace m3rush {
void start(const std::filesystem::path& file);
void tick();  // once per VBlank: has the story ended?
void open();
}  // namespace m3rush
