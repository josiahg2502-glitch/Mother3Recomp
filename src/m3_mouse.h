#pragma once

#include "cstdint"

namespace gbarecomp {
struct TouchFrameInfo;
class HostOverlay;
}  // namespace gbarecomp

namespace m3mouse {
void install();
void state_loaded();
bool enabled();
void set_enabled(bool on);
int cursor_style();
void set_cursor_style(int style);
bool show_rings();
bool skip_logos();
void set_skip_logos(bool on);
void skip_logos_again();  // after keys have been pressed for something else, until the title
void at_title();
void set_show_rings(bool on);
std::uint16_t input_frame(const gbarecomp::TouchFrameInfo* frame);
void render_overlay(gbarecomp::HostOverlay* overlay);
}  // namespace m3mouse
