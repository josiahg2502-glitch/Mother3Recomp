#pragma once

#include <cstddef>
#include <cstdint>

namespace gbarecomp {
class HostOverlay;
}

// Help with hitting to the beat of a battle song: the beat the game listens for
// can move to where the player hears it, a tap-along test finds how far, and a
// mark can pulse on the beat.
namespace m3combo {
constexpr int kMaxDelay = 250;  // ms

void set_delay(int ms);
int delay();
void set_pulse(bool on);
bool pulse();

void watch(bool on);  // keeps judged() up to date
int judged();         // what a press would be now: 0 on the beat, 1 close, 2 off, -1 without a battle song

void tick(int game_speed);  // once per VBlank, with the current battle playback speed
void state_loaded(); // discard the previous song and any unfinished calibration
void start_test();  // the game stands still until it ends
// One frame of the test: reads the active-low keys and writes stereo sound.
// Returns the sound's length in frames, 0 when no test runs.
std::size_t test_frame(std::uint16_t keys, std::int16_t* stereo, std::size_t max, std::uint32_t rate);
bool take_result(int* ms);  // true once after a finished test

void render_overlay(gbarecomp::HostOverlay* overlay);
}  // namespace m3combo
