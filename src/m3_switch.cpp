#include "m3_switch.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <utility>

#include <SDL.h>

#include "hd2d/parallel.hpp"
#include "m3_photo.h"

namespace m3switch {
namespace {
std::atomic<bool> g_original{false};

int SDLCALL watch(void*, SDL_Event* e) {
    if ((e->type == SDL_KEYDOWN && e->key.keysym.sym == SDLK_F12 && !e->key.repeat) ||
        (e->type == SDL_CONTROLLERBUTTONDOWN && e->cbutton.button == SDL_CONTROLLER_BUTTON_RIGHTSTICK))
        g_original = !g_original;
    if (e->type == SDL_KEYDOWN && e->key.keysym.sym == SDLK_F10 && !e->key.repeat) m3photo::asked = true;
    return 0;
}
}  // namespace

void install() {
    static bool installed = false;
    if (!std::exchange(installed, true)) SDL_AddEventWatch(&watch, nullptr);
}
void set_original(bool on) { g_original = on; }
bool original() { return g_original; }

float share() {
    static const char* fixed = std::getenv("M3_SWITCH");  // test aid: the wipe stands still there
    if (fixed) return float(std::atof(fixed));
    using clock = std::chrono::steady_clock;
    static float at = g_original ? 1.f : 0.f;
    static auto last = clock::now();
    const auto now = clock::now();
    // Not a step longer than two frames, or a pause would swallow the wipe.
    const float step = std::min(std::chrono::duration<float>(now - last).count(), 1 / 30.f) / .55f;
    last = now;
    const float to = g_original ? 1.f : 0.f;
    at = at < to ? std::min(to, at + step) : std::max(to, at - step);
    return at;
}

void wipe(const std::uint32_t* native, const std::uint8_t* picture, bool rgb, unsigned width, unsigned height, float share,
          std::vector<std::uint32_t>& out) {
    out.resize(std::size_t(width) * height);
    const int w = int(width), h = int(height), scale = std::max(1, h / 180);
    const int left = (w - 240 * scale) / 2, top = (h - 160 * scale) / 2;
    // The original comes in from the left. Its edge is soft and moves slowly at both ends.
    const float eased = share * share * (3 - 2 * share), soft = w * .06f, edge = eased * (w + 2 * soft) - soft;
    std::vector<int> part(w);
    for (int x = 0; x < w; ++x) {
        const float t = std::clamp((edge + soft - x) / (2 * soft), 0.f, 1.f);
        part[x] = share >= 1 ? 256 : share <= 0 ? 0 : int(t * t * (3 - 2 * t) * 256 + .5f);
    }
    const auto* whole = reinterpret_cast<const std::uint32_t*>(picture);
    parallel::rows(h, [&](int from, int to) {
        for (int y = from; y < to; ++y) {
            const int v = y - top;
            const std::uint32_t* row = v >= 0 && v < 160 * scale ? native + v / scale * 240 : nullptr;
            std::uint32_t* d = &out[std::size_t(y) * w];
            const std::uint8_t* s = picture + (rgb ? 3 : 4) * std::size_t(y) * w;
            for (int x = 0; x < w; ++x) {
                const int a = part[x];
                std::uint32_t now = 0xff000000u;
                if (a < 256) now = rgb ? 0xff000000u | std::uint32_t(s[3 * x]) << 16 | s[3 * x + 1] << 8 | s[3 * x + 2] : whole[std::size_t(y) * w + x];
                const int u = x - left;
                const std::uint32_t old = a && row && u >= 0 && u < 240 * scale ? row[u / scale] : 0;
                const std::uint32_t rb = ((now & 0xff00ff) * (256 - a) + (old & 0xff00ff) * a) >> 8 & 0xff00ff;
                const std::uint32_t g = ((now & 0xff00) * (256 - a) + (old & 0xff00) * a) >> 8 & 0xff00;
                // The alpha is the light beyond white, for an HDR display; the original has none.
                d[x] = (a < 128 ? now & 0xff000000u : 0xff000000u) | rb | g;
            }
        }
    });
}

const std::uint32_t* lay(const std::uint32_t* native, const std::uint8_t* picture, bool rgb, unsigned width, unsigned height) {
    static std::vector<std::uint32_t> out;
    const float at = share();
    if (at <= 0) return nullptr;
    wipe(native, picture, rgb, width, height, at, out);
    return out.data();
}
}  // namespace m3switch
