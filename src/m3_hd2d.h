#pragma once

#include <cstddef>
#include <cstdint>

namespace m3hd2d {
void set_zoom(int level);
void set_detail(int level);
void set_automatic(bool on);  // down to 540p where the computer cannot keep up
int detail_now();
void set_life(bool on);
bool life();
void load(const std::uint8_t* rom, std::size_t size);
const std::uint8_t* render(const std::uint8_t* rgb, unsigned& width, unsigned& height);
// The moment t (0 to 1) between the last two frames, for displays above 60 Hz.
// 1 is the last frame itself, which render() may leave undrawn once this is in use.
const std::uint8_t* between(float t, unsigned& width, unsigned& height);
// Starts drawing that moment, so that between(t) has less to wait for.
void begin(float t);
// Has between() start drawing the moment t as soon as it has the one begun from the card. False if none is begun.
bool follow(float t);
// Whether the picture last handed out is 0xAARRGGBB rather than RGB24.
bool argb();
void watch();
// A place of the game as it is played, behind the opening window: 320x180 of the original's
// pixels from (left, top) on, drawn at detail 1, 2 or 4. Null until it is built.
struct Figure { const std::uint32_t* pixel; int w, h, x, y; };  // x, y: where its left top corner stands
const std::uint32_t* village(const std::uint8_t* rom, std::size_t size, int map, int left, int top, int detail, float time,
                             const Figure* figures, int count, unsigned& width, unsigned& height, bool& failed);
void leave_village();
}
