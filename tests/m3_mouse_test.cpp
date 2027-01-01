// Feed the actual input policy deterministic mouse samples without a window.
#define SDL_MAIN_HANDLED
#include "SDL.h"
#include "m3_mouse.h"
#include "runtime_bus_bridge.h"
#include "touch_input.h"

#include <cstdio>
#include <cstdlib>

static Uint32 buttons = 0;
static int y = 100;

extern "C" Uint32 SDLCALL FakeMouseState(int* px, int* py) {
    if (px) *px = 100;
    if (py) *py = y;
    return buttons;
}

namespace gbarecomp { gba::GbaBus* active_bus() { return nullptr; } }
namespace m3comfort { bool can_dash() { return true; } }

int main() {
    gbarecomp::TouchFrameInfo frame{};
    frame.drawable_width = 240;
    frame.drawable_height = 160;
    auto check = [&](unsigned expected, int frames = 1) {
        while (frames--) {
            ++frame.frame_count;
            frame.host_ms += 17;
            const unsigned keys = m3mouse::input_frame(&frame) ^ 0x3ff;
            if (keys != expected) {
                std::fprintf(stderr, "Mouse frame %u: got %x, expected %x\n",
                             unsigned(frame.frame_count), keys, expected);
                std::exit(1);
            }
        }
    };
    m3mouse::set_enabled(false);
    m3mouse::set_skip_logos(true);
    check(0, 175);
    check(1);  // Startup skip works even when mouse controls are off.
    m3mouse::state_loaded();
    check(0, 16);
    m3mouse::set_enabled(true);

    buttons = SDL_BUTTON_LMASK;
    check(0);
    y = 40;
    check(64, 3);  // Face up, stop, then charge.
    check(0, 3);
    check(2, 3);
    m3mouse::state_loaded();
    check(0);
    buttons = 0;
    check(0, 5);  // Releasing the old drag must not become a tap.

    buttons = SDL_BUTTON_LMASK | SDL_BUTTON_MMASK | SDL_BUTTON_RMASK | SDL_BUTTON_X1MASK | SDL_BUTTON_X2MASK;
    m3mouse::state_loaded();
    check(0, 3);
    buttons = SDL_BUTTON_LMASK;
    check(0);
    buttons |= SDL_BUTTON_MMASK | SDL_BUTTON_RMASK | SDL_BUTTON_X1MASK | SDL_BUTTON_X2MASK;
    check(8 | 2 | 512 | 256);  // Fresh buttons work even while the old drag is still held.
    buttons = 0;
    check(8, 3);
    check(0);
    m3mouse::state_loaded();
    buttons = SDL_BUTTON_LMASK;
    check(0);
    buttons = 0;
    check(1, 4);
    check(0);

    m3mouse::set_enabled(false);
    buttons = SDL_BUTTON_RMASK;
    m3mouse::set_enabled(true);
    check(0);
    buttons = 0;
    check(0);
    buttons = SDL_BUTTON_RMASK;
    check(2);
}
