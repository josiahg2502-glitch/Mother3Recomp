#pragma once
#include <filesystem>
#include <string>

// Puts an unpacked release into the game's folder. The player's own files are
// left alone, and a step that fails takes the ones before it back.
namespace m3update {

// Saves, settings, mods and the paths of the game files: never replaced.
bool is_players(const std::filesystem::path& relative);

// The folder inside `unpacked` that holds the game, empty when there is none.
std::filesystem::path find_release(const std::filesystem::path& unpacked);

// Copies `release` over `game`. What it replaces goes to `game`/update/previous,
// also a program that is running: Windows lets those be renamed.
bool install(const std::filesystem::path& release, const std::filesystem::path& game, std::string* error);

#if defined(_WIN32)
std::string sha256(const std::filesystem::path& file);  // lower-case hex, empty on failure
bool unzip(const std::filesystem::path& zip, const std::filesystem::path& into);
bool start_game(const std::filesystem::path& game);
#endif

}  // namespace m3update
