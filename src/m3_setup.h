// First-run and "change game files" setup for the game-owned launcher: picks the
// BIOS and ROM with the OS file dialog, applies a language patch to a Japanese
// ROM, and remembers the result in bios.cfg / rom.cfg next to the executable.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "m3_settings.h"

namespace m3setup {

struct Files {
    std::string rom_path;             // the image the game boots (patched output for a Japanese ROM)
    std::string bios_path;
    std::vector<std::uint8_t> rom;    // rom_path's bytes
    std::string source_path;          // the player's own file, which the others are made from
    int own = -1, language = -1;      // what it holds and what is played, see m3_languages.h
    bool fresh = false;               // just chosen
    bool drawable = false;            // its tables match English v1.3 (as do translations built on it), so the launcher can draw it
};

// Loads the remembered files (carrying over a classic-launcher Japanese ROM + patch).
// Returns false when the ROM or BIOS is missing or unreadable.
bool load(const std::string& dir, Files* out);

// Asks for the BIOS (when `bios` is set or none is remembered) and the ROM.
// Returns false if the player cancels.
bool choose(const std::string& dir, Files* files, bool bios);

// Plays another language from now on, made from the player's own file; -1 for what that holds.
// Returns false, and plays the file itself, where that cannot be done.
bool speak(const std::string& dir, Files* files, int language);

// The save of a language. Names are spelled in its own letters, so each has one. The save from
// before that stays with the language it was played in, which the settings remember.
std::string save_path(const std::string& dir, m3settings::Settings& settings, int own, int language);

// Asks for a save from another emulator (.sav / .srm) and copies it over the
// one at `target`, keeping the old one as a .bak. Returns true once imported.
bool import_save(const std::string& target);

}  // namespace m3setup
