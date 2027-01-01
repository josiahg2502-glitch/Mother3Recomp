#pragma once

#include <algorithm>
#include <cmath>

#include "m3_page.h"

// What the pages look like. Each has the look of what it is about; all of it is drawn here from
// plain shapes, and everything that is a picture comes from the game.
namespace m3looks {
using gbarecomp::OverlayColor;
using m3page::Pen;
struct Look { OverlayColor paper, rim, ink, dim, hot, shade; };

inline constexpr Look
    kClub{{24, 14, 44, 236}, {255, 84, 176, 255}, {242, 234, 255, 255}, {158, 142, 200, 255}, {255, 122, 198, 255}, {78, 44, 122, 255}},
    kIron{{32, 30, 36, 242}, {112, 108, 120, 255}, {236, 232, 226, 255}, {156, 150, 156, 255}, {255, 190, 60, 255}, {92, 32, 34, 255}},
    kFilm{{20, 17, 22, 244}, {226, 178, 84, 255}, {244, 236, 220, 255}, {160, 148, 136, 255}, {255, 206, 104, 255}, {74, 50, 42, 255}},
    kGuide{{238, 224, 190, 255}, {92, 56, 36, 255}, {66, 44, 34, 255}, {140, 112, 84, 255}, {164, 48, 34, 255}, {218, 198, 156, 255}},
    kNotes{{250, 247, 237, 255}, {52, 76, 128, 255}, {48, 50, 72, 255}, {126, 130, 150, 255}, {196, 48, 62, 255}, {228, 232, 240, 255}},
    kBoard{{247, 239, 216, 255}, {112, 70, 42, 255}, {66, 48, 38, 255}, {140, 118, 96, 255}, {160, 54, 36, 255}, {230, 214, 176, 255}},
    kPlans{{20, 54, 104, 235}, {150, 196, 240, 255}, {238, 246, 255, 255}, {150, 184, 222, 255}, {255, 222, 130, 255}, {44, 84, 140, 255}},
    kCamera{{14, 16, 20, 216}, {255, 255, 255, 70}, {240, 242, 244, 255}, {160, 166, 174, 255}, {255, 172, 64, 255}, {54, 60, 70, 255}};

inline OverlayColor faint(OverlayColor c, int a) { return c.a = std::uint8_t(a), c; }

// Neon tubes around dark glass.
inline void club(const Pen& p, float x, float y, float w, float h) {
    for (int i = 4; i; --i) p.frame(x - float(i), y - float(i), w + 2 * float(i), h + 2 * float(i), 5 + float(i), 2, faint(kClub.rim, 46 - 9 * i));
    p.box(x, y, w, h, kClub.paper, 5);
    p.frame(x, y, w, h, 5, 1.1f, kClub.rim);
    p.frame(x + 2.2f, y + 2.2f, w - 4.4f, h - 4.4f, 3.5f, .6f, {84, 214, 255, 190});
}
// The stripes of a place where one had better not stand.
inline void hazard(const Pen& p, float x, float y, float w, float h) {
    p.box(x, y, w, h, {236, 176, 40, 255});
    constexpr float kRow = .5f, kEach = 9;
    for (float r = 0; r < h; r += kRow)
        for (float s = -kEach; s < w; s += kEach) {
            const float from = std::clamp(s + h - r, 0.f, w), to = std::clamp(s + h - r + kEach / 2, 0.f, w);
            if (to > from) p.box(x + from, y + r, to - from, kRow + .1f, {34, 30, 32, 255});
        }
}
inline void iron(const Pen& p, float x, float y, float w, float h, bool striped = true) {
    p.box(x - 2, y - 2, w + 4, h + 4, {18, 16, 20, 255}, 2);
    p.box(x - 1.2f, y - 1.2f, w + 2.4f, h + 2.4f, kIron.rim, 1.6f);
    p.box(x, y, w, h, kIron.paper, 1);
    if (striped) hazard(p, x, y, w, 4.5f), hazard(p, x, y + h - 4.5f, w, 4.5f);
    const float in = striped ? 8.f : 3.6f;
    for (float a : {x + 3.6f, x + w - 3.6f})
        for (float b : {y + in, y + h - in}) {
            p.dot(a, b, 1.5f, {20, 18, 22, 255});
            p.dot(a - .2f, b - .2f, 1.2f, {134, 130, 142, 255});
        }
}
// A strip of film with its holes.
inline void film(const Pen& p, float x, float y, float w, float h) {
    p.box(x, y, w, h, kFilm.paper, 1.5f);
    for (float a : {x + 2.2f, x + w - 5.4f})
        for (float b = y + 3; b + 4.5f < y + h; b += 7.6f) p.box(a, b, 3.2f, 4.4f, {232, 224, 208, 200}, .9f);
}
// The sign over a cinema's door: a row of bulbs runs around it.
inline void marquee(const Pen& p, float x, float y, float w, float h) {
    p.box(x, y, w, h, {122, 24, 36, 255}, 2);
    p.frame(x, y, w, h, 2, 1, kFilm.rim);
    const int across = std::max(2, int(w / 6)), down = std::max(1, int(h / 6)), all = 2 * (across + down), run = int(p.seconds() * 6);
    for (int i = 0; i < all; ++i) {
        const bool flat = i < across || (i >= across + down && i < 2 * across + down);
        const int k = i < across ? i : i < across + down ? i - across : i < 2 * across + down ? i - across - down : i - 2 * across - down;
        const float step = flat ? w / float(across) : h / float(down), at = step * float(k);
        const float bx = i < across ? x + at : i < across + down ? x + w : flat ? x + w - at : x;
        const float by = i < across ? y : i < across + down ? y + at : flat ? y + h : y + h - at;
        const bool lit = (i - run % 3 + 3) % 3 != 0;
        if (lit) p.dot(bx, by, 2, {255, 214, 120, 60});
        p.dot(bx, by, 1.1f, lit ? OverlayColor{255, 236, 170, 255} : OverlayColor{150, 96, 50, 255});
    }
}
// A page of a field guide, bound in leather.
inline void guide(const Pen& p, float x, float y, float w, float h) {
    p.box(x - 4, y - 4, w + 8, h + 8, {58, 34, 22, 255}, 4);
    p.box(x - 3.3f, y - 3.3f, w + 6.6f, h + 6.6f, kGuide.rim, 3.4f);
    constexpr float kStitch = 4;
    const OverlayColor thread{206, 164, 112, 255};
    for (float a = x + 1; a + 2 < x + w; a += kStitch) p.box(a, y - 2, 2.2f, .5f, thread), p.box(a, y + h + 1.5f, 2.2f, .5f, thread);
    for (float b = y + 1; b + 2 < y + h; b += kStitch) p.box(x - 2, b, .5f, 2.2f, thread), p.box(x + w + 1.5f, b, .5f, 2.2f, thread);
    p.box(x, y, w, h, {206, 184, 140, 255}, 1.2f);
    p.box(x + .8f, y + .8f, w - 1.6f, h - 1.6f, kGuide.paper, 1);
}
// A page of a ruled book on a spiral.
inline constexpr float kRule = 9;
inline void notebook(const Pen& p, float x, float y, float w, float h) {
    p.box(x + 2, y + 1, w + 2, h + 2.5f, kNotes.rim, 4);
    p.box(x + 1, y, w, h + .8f, {226, 222, 208, 255}, 3);
    p.box(x, y, w, h, kNotes.paper, 3);
    for (float b = y + 18; b < y + h - 3; b += kRule) p.box(x + 1, b, w - 2, .35f, {150, 178, 220, 120});
    p.box(x + 13, y + 1, .5f, h - 2, {226, 110, 120, 170});
    for (float b = y + 8; b < y + h - 4; b += 9) {
        p.dot(x + 6, b, 1.7f, {70, 78, 104, 255});
        p.line(x - 2.5f, b - 1, x + 6, b, 1.2f, {110, 116, 132, 255});
        p.line(x - 2.5f, b - 1.2f, x + 5.6f, b - .3f, .4f, {224, 228, 236, 255});
    }
}
inline void pin(const Pen& p, float x, float y, OverlayColor c) {
    p.dot(x + .7f, y + 1.1f, 2.1f, {40, 26, 16, 70});
    p.dot(x, y, 2.1f, c);
    p.dot(x - .6f, y - .6f, .7f, {255, 255, 255, 190});
}
// The village's notice board: planks, and a sheet pinned to them.
inline void board(const Pen& p, float x, float y, float w, float h) {
    constexpr float kOut = 9;
    const float X = x - kOut, Y = y - 5, W = w + 2 * kOut, H = h + 10;
    p.box(X - 1, Y - 1, W + 2, H + 2, {52, 32, 20, 255}, 2);
    p.box(X, Y, W, H, kBoard.rim, 1.5f);
    const int planks = 6;
    for (int i = 0; i < planks; ++i) {
        const float at = Y + H * float(i) / planks;
        p.box(X, at, W, .7f, {150, 98, 60, 255});
        p.box(X, at + H / planks - .6f, W, .6f, {72, 44, 26, 255});
        for (float a : {X + 3.5f, X + W - 3.5f}) p.dot(a, at + H / planks / 2, .9f, {62, 40, 28, 255});
    }
    p.box(x + 1, y + 1.4f, w, h, {40, 24, 14, 90}, 1);
    p.box(x, y, w, h, kBoard.paper, .8f);
    pin(p, x + 4, y + 3.5f, {206, 52, 48, 255});
    pin(p, x + w - 4, y + 3.5f, {62, 116, 196, 255});
}
// The little screen of a camera.
inline void screen(const Pen& p, float x, float y, float w, float h) {
    p.box(x, y, w, h, kCamera.paper, 2.5f);
    p.frame(x, y, w, h, 2.5f, .6f, kCamera.rim);
}
}  // namespace m3looks
