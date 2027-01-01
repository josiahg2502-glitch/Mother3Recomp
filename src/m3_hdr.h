#pragma once

// HDR output: lamps, lit windows, lava and glints shine brighter than the white
// of the menus. Everything else keeps the brightness Windows gives ordinary programs.
namespace m3hdr {
void set_enabled(bool on);
bool enabled();
// Takes the place of SDL's present. False when the display is not in HDR.
bool present(void* sdl_renderer, void* sdl_window);
}  // namespace m3hdr
