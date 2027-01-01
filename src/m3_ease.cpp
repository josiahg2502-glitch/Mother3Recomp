#include "m3_ease.h"

#include <algorithm>
#include <cmath>
#include <vector>
#if defined(__SSE2__)
#include <emmintrin.h>
#endif

#include "hd2d/parallel.hpp"
#include "m3_extras.h"
#include "m3_page.h"

#define SDL_MAIN_HANDLED
#include "SDL.h"

namespace m3ease {
std::array<int, 9> colors(int weak) {
    // How such eyes see, after Machado, Oliveira and Fernandes (2009).
    constexpr float kSeen[3][9] = {
        {.152286f, 1.052583f, -.204868f, .114503f, .786281f, .099216f, -.003882f, -.048116f, 1.051998f},
        {.367322f, .860646f, -.227968f, .280085f, .672501f, .047413f, -.011820f, .042940f, .968881f},
        {1.255528f, -.076749f, -.178779f, -.078411f, .930809f, .147602f, .004733f, .691367f, .303900f}};
    constexpr float kMoved[2][9] = {{0, 0, 0, .7f, 1, 0, .7f, 0, 1}, {1, 0, .7f, 0, 1, .7f, 0, 0, 0}};
    std::array<int, 9> out{256, 0, 0, 0, 256, 0, 0, 0, 256};
    if (weak < 1 || weak > 3) return out;
    const float* seen = kSeen[weak - 1];
    const float* moved = kMoved[weak == 3];
    for (int r = 0; r < 3; ++r) {
        int sum = 0;
        for (int c = 0; c < 3; ++c) {
            float v = r == c;
            for (int k = 0; k < 3; ++k) v += moved[3 * r + k] * (float(k == c) - seen[3 * k + c]);
            sum += out[3 * r + c] = int(std::lround(v * 256));
        }
        out[3 * r + r] += 256 - sum;
    }
    return out;
}

std::uint16_t one_hand(std::uint16_t keys, int hand, const Pad& pad, const Board& board) {
    using namespace m3page;
    const auto press = [&](std::uint16_t key, bool down) { if (down) keys = std::uint16_t(keys & ~key); };
    const auto free = [&](std::uint16_t key, bool taken) { if (taken) keys = std::uint16_t(keys | key); };
    if (hand == 1) {
        // The left stick or the cross walks; its shoulder buttons are A and B.
        free(L, pad.l1 || pad.l2);
        free(Select, pad.back);
        press(A, pad.l1);
        press(B, pad.l2);
        press(Start, pad.l3);
        press(R, pad.back);
    } else if (hand == 2) {
        free(R, pad.r1 || pad.r2);
        free(B, pad.r2);
        free(A, pad.y);
        press(A, pad.r1);
        press(B, pad.r2);
        press(R, pad.y);
        press(Left, pad.rx < -.3f);
        press(Right, pad.rx > .3f);
        press(Up, pad.ry < -.3f);
        press(Down, pad.ry > .3f);
        free(Select, board.b);
    } else return keys;
    press(Up, board.up);
    press(Down, board.down);
    press(Left, board.left);
    press(Right, board.right);
    press(A, board.a);
    press(B, board.b);
    press(Start, board.start);
    press(R, board.map);
    return keys;
}

std::uint16_t keys(std::uint16_t physical) {
    const int hand = m3extras::get(m3extras::kOneHand);
    if (!hand) return physical;
    Pad pad;
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        auto* c = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
        if (!c) continue;
        const auto button = [c](SDL_GameControllerButton b) { return SDL_GameControllerGetButton(c, b) != 0; };
        const auto axis = [c](SDL_GameControllerAxis a) { return SDL_GameControllerGetAxis(c, a) / 32767.f; };
        pad = {button(SDL_CONTROLLER_BUTTON_LEFTSHOULDER), axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT) > .25f, button(SDL_CONTROLLER_BUTTON_LEFTSTICK),
               button(SDL_CONTROLLER_BUTTON_BACK), button(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER), axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > .25f,
               button(SDL_CONTROLLER_BUTTON_Y), axis(SDL_CONTROLLER_AXIS_RIGHTX), axis(SDL_CONTROLLER_AXIS_RIGHTY)};
        break;
    }
    const Uint8* k = SDL_GetKeyboardState(nullptr);
    Board board;
    if (hand == 1)
        board = {k[SDL_SCANCODE_W] != 0, k[SDL_SCANCODE_S] != 0, k[SDL_SCANCODE_A] != 0, k[SDL_SCANCODE_D] != 0,
                 k[SDL_SCANCODE_E] != 0, k[SDL_SCANCODE_Q] != 0, k[SDL_SCANCODE_SPACE] != 0, k[SDL_SCANCODE_R] != 0};
    else
        board = {false, false, false, false, k[SDL_SCANCODE_RCTRL] != 0, k[SDL_SCANCODE_RSHIFT] != 0, false, k[SDL_SCANCODE_SLASH] != 0};
    return one_hand(physical, hand, pad, board);
}

void mix(const std::uint8_t* from, bool rgb, const std::array<int, 9>& m, int gain, std::uint32_t* to, std::size_t count) {
    const auto pixel = [&](std::size_t i) {
        if (rgb) return 0xff000000u | std::uint32_t(from[3 * i]) << 16 | std::uint32_t(from[3 * i + 1]) << 8 | from[3 * i + 2];
        return reinterpret_cast<const std::uint32_t*>(from)[i];
    };
    std::size_t i = 0;
#if defined(__SSE2__)
    const auto pair = [](int a, int b) { return _mm_set1_epi32(int(std::uint32_t(a & 0xffff) | std::uint32_t(b) << 16)); };
    const __m128i low = _mm_set1_epi32(255), full = low;
    const __m128i rg[3] = {pair(m[0], m[1]), pair(m[3], m[4]), pair(m[6], m[7])}, b0[3] = {pair(m[2], 0), pair(m[5], 0), pair(m[8], 0)};
    for (; i + 4 <= count; i += 4) {
        const __m128i c = rgb ? _mm_set_epi32(int(pixel(i + 3)), int(pixel(i + 2)), int(pixel(i + 1)), int(pixel(i)))
                              : _mm_loadu_si128(reinterpret_cast<const __m128i*>(from + 4 * i));
        const __m128i red_green = _mm_or_si128(_mm_and_si128(_mm_srli_epi32(c, 16), low), _mm_slli_epi32(_mm_and_si128(c, _mm_set1_epi32(0xff00)), 8));
        const __m128i blue = _mm_and_si128(c, low);
        const auto row = [&](int n) { return _mm_srai_epi32(_mm_add_epi32(_mm_madd_epi16(red_green, rg[n]), _mm_madd_epi16(blue, b0[n])), 8); };
        const __m128i beyond = _mm_sub_epi32(full, _mm_srli_epi32(_mm_madd_epi16(_mm_sub_epi32(full, _mm_srli_epi32(c, 24)), pair(gain, 0)), 8));
        // Blue, green, red, alpha of four pixels, then in the order of the pixels.
        const __m128i all = _mm_packus_epi16(_mm_packs_epi32(row(2), row(1)), _mm_packs_epi32(row(0), beyond));
        const __m128i bg = _mm_unpacklo_epi8(all, _mm_srli_si128(all, 4)), ra = _mm_unpacklo_epi8(_mm_srli_si128(all, 8), _mm_srli_si128(all, 12));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(to + i), _mm_unpacklo_epi16(bg, ra));
    }
#endif
    const auto fit = [](int v) { return std::uint32_t(std::clamp(v >> 8, 0, 255)); };
    for (; i < count; ++i) {
        const std::uint32_t c = pixel(i);
        const int r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
        // The alpha is the light beyond white on an HDR screen, 255 for none.
        const std::uint32_t beyond = 255u - (255u - (c >> 24)) * std::uint32_t(gain) / 256u;
        to[i] = beyond << 24 | fit(m[0] * r + m[1] * g + m[2] * b) << 16 | fit(m[3] * r + m[4] * g + m[5] * b) << 8 | fit(m[6] * r + m[7] * g + m[8] * b);
    }
}

const std::uint8_t* see(const std::uint8_t* picture, bool rgb, unsigned width, unsigned height, std::uint64_t frame) {
    static Calm calm;
    const int weak = m3extras::get(m3extras::kColorHelp);
    int gain = 256;
    if (!m3extras::get(m3extras::kCalm)) calm.forget();
    else {
        Light light{};
        std::array<int, kTiles> count{};
        const unsigned step = std::max(1u, height / 90);
        for (unsigned y = step / 2; y < height; y += step)
            for (unsigned x = step / 2; x < width; x += step) {
                const std::size_t at = std::size_t(y) * width + x;
                const int tile = int(y * kDown / height) * kAcross + int(x * kAcross / width);
                int r, g, b;
                if (rgb) r = picture[3 * at], g = picture[3 * at + 1], b = picture[3 * at + 2];
                else {
                    const std::uint32_t c = reinterpret_cast<const std::uint32_t*>(picture)[at];
                    r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
                }
                // A strong red counts as much as white: it is the worst to flicker.
                light[tile] += std::max(.3f * r + .59f * g + .11f * b, float(r - (g + b) / 2));
                ++count[tile];
            }
        for (int i = 0; i < kTiles; ++i) light[i] /= float(std::max(1, count[i]));
        gain = int(calm.gain(light, frame) * 256);
    }
    if (gain >= 255 && !weak) return picture;
    static std::vector<std::uint32_t> out;
    out.resize(std::size_t(width) * height);
    auto m = colors(weak);
    for (int& v : m) v = v * gain / 256;
    parallel::rows(int(height), [&](int from, int to) {
        const std::size_t at = std::size_t(from) * width, count = std::size_t(to - from) * width;
        mix(picture + at * (rgb ? 3 : 4), rgb, m, gain, out.data() + at, count);
    });
    return reinterpret_cast<const std::uint8_t*>(out.data());
}
}  // namespace m3ease
