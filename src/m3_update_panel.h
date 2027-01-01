#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace gbarecomp {
class HostOverlay;
}

// "Check for updates" inside the game: a window in the game's own style that asks,
// downloads and installs. The game stands still while it is open.
namespace m3update {
void open_panel(const std::string& dir);
// One frame of it: reads the active-low keys and writes silence. Returns the
// sound's length in frames, 0 when the window is closed.
std::size_t panel_frame(std::uint16_t keys, std::int16_t* stereo, std::size_t max, std::uint32_t rate);
void render_panel(gbarecomp::HostOverlay* overlay);
}  // namespace m3update
