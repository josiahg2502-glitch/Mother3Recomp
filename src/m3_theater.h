#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

// The scene theater. When the story takes over, the moment is kept in memory; if it turns out to
// be a scene rather than a chat, it goes to a file. The theater lets the game play it again.
namespace m3theater {
void start(std::filesystem::path folder);
void tick();         // once per VBlank
int request();       // for RunOptions::aside_request, while no page wants anything
void state_loaded(bool page_restore); // returning from Extras resumes the same scene
void finish();       // waits for the last file
void open();
extern std::vector<std::uint8_t> moment;  // RunOptions::aside_state
}  // namespace m3theater
