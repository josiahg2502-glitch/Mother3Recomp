// The key and the stick flip the picture, and the wipe keeps both pictures in place.
#include "m3_switch.h"

#include <SDL.h>
#include <cstdio>
#include <cstdlib>

static void check(bool ok, const char* label) {
    if (ok) return;
    std::fprintf(stderr, "Failed picture switch check: %s\n", label);
    std::exit(1);
}

int main(int, char**) {
    SDL_SetMainReady();
    check(SDL_Init(SDL_INIT_EVENTS) == 0, "events");
    m3switch::install();
    m3switch::install();  // twice must not listen twice
    SDL_Event e{};
    e.type = SDL_KEYDOWN;
    e.key.keysym.sym = SDLK_F12;
    SDL_PushEvent(&e);
    check(m3switch::original(), "F12 shows the original");
    e.key.repeat = 1;
    SDL_PushEvent(&e);
    check(m3switch::original(), "a held key does not flicker");
    e = {};
    e.type = SDL_CONTROLLERBUTTONDOWN;
    e.cbutton.button = SDL_CONTROLLER_BUTTON_RIGHTSTICK;
    SDL_PushEvent(&e);
    check(!m3switch::original(), "the stick switches back");

    std::vector<std::uint32_t> native(240 * 160), out;
    for (int i = 0; i < 240 * 160; ++i) native[i] = 0xff000000u | unsigned(i);
    for (unsigned scale : {3u, 6u, 12u}) {
        const unsigned w = 320 * scale, h = 180 * scale;
        const std::vector<std::uint8_t> rgb(std::size_t(3) * w * h, 0x40);
        const std::vector<std::uint32_t> argb(std::size_t(w) * h, 0x81404040u);
        for (bool wide : {false, true}) {
            const auto* from = wide ? reinterpret_cast<const std::uint8_t*>(argb.data()) : rgb.data();
            const std::uint32_t plain = wide ? 0x81404040u : 0xff404040u;
            m3switch::wipe(native.data(), from, !wide, w, h, 0, out);
            check(out.front() == plain && out.back() == plain, "nothing of the original at 0");
            m3switch::wipe(native.data(), from, !wide, w, h, 1, out);
            check(out.front() == 0xff000000u, "the original has a black surround");
            bool whole = true;
            for (unsigned y = 0; y < 160 * scale; ++y)
                for (unsigned x = 0; x < 240 * scale; ++x)
                    whole = whole && out[(y + 10 * scale) * w + x + 40 * scale] == native[y / scale * 240 + x / scale];
            check(whole, "every pixel of the original, whole and in its place");
            m3switch::wipe(native.data(), from, !wide, w, h, .5f, out);
            check(out[90 * scale * w + 41 * scale] == native[80 * 240 + 1] && out[90 * scale * w + w - 1] == plain,
                  "halfway the original is on the left");
        }
    }
    SDL_Quit();
    return 0;
}
