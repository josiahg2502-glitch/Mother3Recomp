#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

#include "host_overlay.h"

// Bonus Features: one page with every extra, as a fourth line of the title's menu, in the opening
// window, and as the last choice of the menu during the game. An extra left again leads back to it. Before a game is loaded there is no party,
// so the saved game that is furthest along lends its own; nothing of it is ever written back.
namespace m3bonus {
void start(std::filesystem::path states);  // where the kept positions are
void attach(std::uint8_t* rom, const std::string& name);  // the game's own menu names this page where it had its sleep mode
void at_start();                       // open it as soon as the game runs, as the opening window asks
void title(int lines, int chosen);     // the title's menu is on the display, and which of its own lines is lit
bool chosen();                         // ours is instead
void tick(std::uint16_t host_keys);    // once per VBlank, active low
void state_loaded(bool page_restore);
void render_overlay(gbarecomp::HostOverlay* overlay);  // between two pages
void village();                        // behind a page that is open without a game
int lent_map();                        // where the lent game was saved, 0 without one
}  // namespace m3bonus
