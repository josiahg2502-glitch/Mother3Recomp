#ifndef REMASTER_LIGHTING_HPP
#define REMASTER_LIGHTING_HPP

#include "parallel.hpp"
#include "rom.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace lighting {

inline Color screenMix(Color dst, Color src, int alpha256) {
    if (alpha256 <= 0) return dst;
    if (alpha256 > 256) alpha256 = 256;
    const int dr = static_cast<int>((dst >> 16) & 255u);
    const int dg = static_cast<int>((dst >> 8) & 255u);
    const int db = static_cast<int>(dst & 255u);
    const int sr = static_cast<int>((src >> 16) & 255u);
    const int sg = static_cast<int>((src >> 8) & 255u);
    const int sb = static_cast<int>(src & 255u);
    // Soft screen blend lifts dark wood & night indigo richly without washing highlights white.
    const int tr = 255 - ((255 - dr) * (255 - sr) + 127) / 255;
    const int tg = 255 - ((255 - dg) * (255 - sg) + 127) / 255;
    const int tb = 255 - ((255 - db) * (255 - sb) + 127) / 255;
    const int inv = 256 - alpha256;
    const int r = (dr * inv + tr * alpha256 + 128) >> 8;
    const int g = (dg * inv + tg * alpha256 + 128) >> 8;
    const int b = (db * inv + tb * alpha256 + 128) >> 8;
    return 0xFF000000u |
           (static_cast<unsigned>(std::clamp(r, 0, 255)) << 16) |
           (static_cast<unsigned>(std::clamp(g, 0, 255)) << 8) |
           static_cast<unsigned>(std::clamp(b, 0, 255));
}

inline Color roomBackdrop(int light, int dx, int dy) {
    const int fade = std::max(0, 148 - (dx * dx + dy * dy * 2) / 2200);
    Color outer = 0xFF0D0F20u;
    Color inner = 0xFF563446u;
    if (light == 0) {
        outer = 0xFF131D2Eu;
        inner = 0xFF3E526Au;
    } else if (light == 2) {
        outer = 0xFF050814u;
        inner = 0xFF1D2D52u;
    }
    const int inv = 256 - fade;
    const int r = ((static_cast<int>((outer >> 16) & 255u) * inv) + (static_cast<int>((inner >> 16) & 255u) * fade) + 128) >> 8;
    const int g = ((static_cast<int>((outer >> 8) & 255u) * inv) + (static_cast<int>((inner >> 8) & 255u) * fade) + 128) >> 8;
    const int b = ((static_cast<int>(outer & 255u) * inv) + (static_cast<int>(inner & 255u) * fade) + 128) >> 8;
    return 0xFF000000u | (static_cast<unsigned>(r) << 16) | (static_cast<unsigned>(g) << 8) | static_cast<unsigned>(b);
}

inline void addGlow(Image& frame, float cx, float cy, float rx, float ry, Color color, int alpha256) {
    if (rx <= 1.0f || ry <= 1.0f || alpha256 <= 0) return;
    const int x0 = std::max(0, static_cast<int>(std::floor(cx - rx)));
    const int x1 = std::min(frame.w, static_cast<int>(std::ceil(cx + rx)) + 1);
    const int y0 = std::max(0, static_cast<int>(std::floor(cy - ry)));
    const int y1 = std::min(frame.h, static_cast<int>(std::ceil(cy + ry)) + 1);
    const float invRx2 = 1.0f / (rx * rx);
    const float invRy2 = 1.0f / (ry * ry);

    parallel::rows(y1 - y0, [&](int from, int to) {
    for (int y = y0 + from; y < y0 + to; ++y) {
        const float dy = static_cast<float>(y) + 0.5f - cy;
        const float dy2 = dy * dy * invRy2;
        if (dy2 >= 1.0f) continue;
        for (int x = x0; x < x1; ++x) {
            const float dx = static_cast<float>(x) + 0.5f - cx;
            const float d = dx * dx * invRx2 + dy2;
            if (d >= 1.0f) continue;
            const float k = 1.0f - d;
            const int a = static_cast<int>(k * k * static_cast<float>(alpha256));
            if (a > 0) {
                auto& px = frame.pixel[static_cast<std::size_t>(y) * static_cast<std::size_t>(frame.w) +
                                       static_cast<std::size_t>(x)];
                px = screenMix(px, color, a);
            }
        }
    }
    });
}

template <class ProjectFn>
inline void applyPracticals(Image& frame, int stageId, int light, float time, float zoom, ProjectFn project) {
    const float breathe = 0.88f + 0.12f * std::sin(time * 3.1f);
    const float flicker = 0.84f + 0.10f * std::sin(time * 5.3f) + 0.06f * std::sin(time * 9.1f);
    const bool moon = (light == 2);
    const bool golden = (light == 1);

    if (stageId == 141) {
        // Bedside lamp (exact ROM shade center: 180, 96).
        const auto lamp = project(180.0f, 96.0f);
        const int lampWide = moon ? 74 : (golden ? 44 : 20);
        const int lampCore = moon ? 92 : (golden ? 54 : 24);
        addGlow(frame, lamp.x, lamp.y, zoom * 38.0f, zoom * 32.0f, 0xFFFFB856u,
                static_cast<int>(lampWide * breathe));
        addGlow(frame, lamp.x, lamp.y, zoom * 12.0f, zoom * 11.0f, 0xFFFFEAA8u,
                static_cast<int>(lampCore * breathe));

        // Stove firebox embers spilling faintly onto the wood planks (239, 105).
        const auto stove = project(239.0f, 105.0f);
        const int emberAlpha = moon ? 58 : (golden ? 36 : 16);
        addGlow(frame, stove.x, stove.y + zoom * 3.0f, zoom * 22.0f, zoom * 14.0f, 0xFFFF7A34u,
                static_cast<int>(emberAlpha * flicker));
        addGlow(frame, stove.x, stove.y, zoom * 7.0f, zoom * 5.0f, 0xFFFFB85Au,
                static_cast<int>((emberAlpha + 12) * flicker));
    } else if (stageId == 103) {
        // Table candle flame (exact ROM wick center: 232, 134).
        const auto candle = project(232.0f, 134.0f);
        const int cWide = moon ? 76 : (golden ? 46 : 20);
        const int cCore = moon ? 96 : (golden ? 58 : 26);
        addGlow(frame, candle.x, candle.y, zoom * 34.0f, zoom * 26.0f, 0xFFFFC062u,
                static_cast<int>(cWide * flicker));
        addGlow(frame, candle.x, candle.y, zoom * 10.0f, zoom * 10.0f, 0xFFFFF0B8u,
                static_cast<int>(cCore * flicker));

        // Bedside lantern (exact ROM glass center: 358, 154).
        const auto lantern = project(358.0f, 154.0f);
        const int lWide = moon ? 72 : (golden ? 42 : 18);
        const int lCore = moon ? 88 : (golden ? 50 : 22);
        addGlow(frame, lantern.x, lantern.y, zoom * 32.0f, zoom * 26.0f, 0xFFFFB24Eu,
                static_cast<int>(lWide * breathe));
        addGlow(frame, lantern.x, lantern.y, zoom * 10.0f, zoom * 9.0f, 0xFFFFE6A0u,
                static_cast<int>(lCore * breathe));

        // Hearth stove subtle ember glow (232, 106).
        const auto stove = project(232.0f, 106.0f);
        const int sAlpha = moon ? 54 : (golden ? 32 : 14);
        addGlow(frame, stove.x, stove.y + zoom * 3.0f, zoom * 26.0f, zoom * 15.0f, 0xFFFF7A34u,
                static_cast<int>(sAlpha * flicker));
    } else if (stageId == 131 || stageId == 171) {
        // The two versions of the inn share the bedside lantern and table candles.
        const auto lamp = project(280.f, 101.f);
        const auto candles = project(280.f, 191.f);
        const float gain = moon ? 1.f : (golden ? .66f : .32f);
        addGlow(frame, lamp.x, lamp.y, zoom*42, zoom*35, 0xffffb554u, int(91*gain*breathe));
        addGlow(frame, lamp.x, lamp.y, zoom*10, zoom*11, 0xffffeca8u, int(125*gain*breathe));
        addGlow(frame, candles.x, candles.y, zoom*30, zoom*23, 0xffffaa42u, int(80*gain*flicker));
        addGlow(frame, candles.x, candles.y, zoom*9, zoom*6, 0xffffe39bu, int(116*gain*flicker));
    } else if (stageId == 351) {
        // Reflected light from the two round windows over the meeting table.
        for (float x : {232.f, 264.f}) {
            auto p = project(x,108.f);
            addGlow(frame,p.x,p.y,zoom*18,zoom*15,0xff9fefffu,moon ? 65 : 36);
            p = project(x,141.f);
            addGlow(frame,p.x,p.y,zoom*25,zoom*38,0xffb6f5ffu,moon ? 33 : 21);
        }
    } else if (stageId == 21 && (moon || golden)) {
        // Warm cabin interior light spilling through the front door panes onto the porch.
        const auto door = project(266.0f, 376.0f);
        const auto porch = project(266.0f, 404.0f);
        if (moon) {
            addGlow(frame, door.x, door.y, zoom * 16.0f, zoom * 14.0f, 0xFFFFB858u,
                    static_cast<int>(82.0f * breathe));
            addGlow(frame, porch.x, porch.y, zoom * 34.0f, zoom * 22.0f, 0xFFFFA84Au,
                    static_cast<int>(56.0f * breathe));
        } else {
            addGlow(frame, door.x, door.y, zoom * 12.0f, zoom * 10.0f, 0xFFFFCF7Eu,
                    static_cast<int>(30.0f * breathe));
        }
    } else if (stageId == 71 && (moon || golden)) {
        // Warm lamp-lit cabin windows flanking the doorway in Evergreen Woods.
        const auto winL = project(248.0f, 255.0f);
        const auto winR = project(312.0f, 255.0f);
        const int coreA = moon ? 132 : 42;
        const int wideA = moon ? 68 : 22;
        for (const auto& w : {winL, winR}) {
            addGlow(frame, w.x, w.y, zoom * 8.0f, zoom * 9.0f, 0xFFFFCC68u,
                    static_cast<int>(coreA * breathe));
            addGlow(frame, w.x, w.y + zoom * 3.0f, zoom * 24.0f, zoom * 19.0f, 0xFFFFA844u,
                    static_cast<int>(wideA * breathe));
        }
    } else if (stageId == 110) {
        // Cozy stone fireplace hearth embers spilling warm orange light onto wood floorboards (255, 122).
        const auto hearth = project(255.0f, 122.0f);
        const int hWide = moon ? 84 : (golden ? 52 : 22);
        const int hCore = moon ? 104 : (golden ? 64 : 28);
        addGlow(frame, hearth.x, hearth.y + zoom * 8.0f, zoom * 42.0f, zoom * 24.0f, 0xFFFF7A30u,
                static_cast<int>(hWide * flicker));
        addGlow(frame, hearth.x, hearth.y + zoom * 2.0f, zoom * 14.0f, zoom * 9.0f, 0xFFFFBA54u,
                static_cast<int>(hCore * flicker));
        // Bedside table lamp beside the bed (343, 103).
        const auto lamp = project(343.2f, 103.4f);
        addGlow(frame, lamp.x, lamp.y, zoom * 34.0f, zoom * 28.0f, 0xFFFFB856u,
                static_cast<int>((moon ? 72 : (golden ? 42 : 18)) * breathe));
        addGlow(frame, lamp.x, lamp.y, zoom * 11.0f, zoom * 10.0f, 0xFFFFEAA8u,
                static_cast<int>((moon ? 92 : (golden ? 52 : 22)) * breathe));
    } else if (stageId == 101) {
        // Homestead bedside lamp (exact ROM shade center: 312, 100).
        const auto lamp = project(312.0f, 100.0f);
        const int lWide = moon ? 74 : (golden ? 44 : 18);
        const int lCore = moon ? 94 : (golden ? 54 : 24);
        addGlow(frame, lamp.x, lamp.y, zoom * 38.0f, zoom * 32.0f, 0xFFFFB856u,
                static_cast<int>(lWide * breathe));
        addGlow(frame, lamp.x, lamp.y, zoom * 12.0f, zoom * 11.0f, 0xFFFFEAA8u,
                static_cast<int>(lCore * breathe));

        // Stone hearth firebox embers spilling warmth onto the wood floorboards (184, 111).
        const auto hearth = project(184.0f, 111.0f);
        const int hAlpha = moon ? 68 : (golden ? 42 : 18);
        addGlow(frame, hearth.x, hearth.y + zoom * 6.0f, zoom * 34.0f, zoom * 20.0f, 0xFFFF8234u,
                static_cast<int>(hAlpha * flicker));
        addGlow(frame, hearth.x, hearth.y + zoom * 1.0f, zoom * 10.0f, zoom * 7.0f, 0xFFFFCA6Cu,
                static_cast<int>((hAlpha + 16) * flicker));

        // Curtained back window spilling subtle cool moonlight or warm afternoon sun (333, 86).
        const auto win = project(333.0f, 86.0f);
        const Color wc = moon ? 0xFFA2C4F6u : (golden ? 0xFFFFE09Cu : 0xFFFFF8E4u);
        const int wa = moon ? 34 : (golden ? 42 : 24);
        addGlow(frame, win.x + zoom * 6.0f, win.y + zoom * 16.0f, zoom * 34.0f, zoom * 28.0f, wc, wa);
    } else if (stageId == 2 && (moon || golden)) {
        // Warm lamp-lit shop windows on Thomas's Bazaar & glowing doorway on YADO inn.
        const int coreA = moon ? 114 : 34;
        const int wideA = moon ? 58 : 18;
        for (const auto& w : {project(252.0f, 561.0f), project(310.0f, 561.0f)}) {
            addGlow(frame, w.x, w.y, zoom * 8.0f, zoom * 8.0f, 0xFFFFD074u,
                    static_cast<int>(coreA * breathe));
            addGlow(frame, w.x, w.y + zoom * 4.0f, zoom * 20.0f, zoom * 16.0f, 0xFFFFAC4Cu,
                    static_cast<int>(wideA * breathe));
        }
        const auto door = project(488.0f, 586.0f);
        const auto porch = project(488.0f, 602.0f);
        addGlow(frame, door.x, door.y, zoom * 12.0f, zoom * 12.0f, 0xFFFFBE5Cu,
                static_cast<int>((moon ? 98 : 30) * breathe));
        addGlow(frame, porch.x, porch.y, zoom * 28.0f, zoom * 18.0f, 0xFFFFA646u,
                static_cast<int>((moon ? 52 : 16) * breathe));
    } else if (stageId == 3 && (moon || golden)) {
        // Warm cozy front windows flanking the door on the east-bank house (534..634).
        const int coreA = moon ? 108 : 32;
        const int wideA = moon ? 54 : 16;
        for (const auto& w : {project(554.0f, 560.0f), project(614.0f, 560.0f)}) {
            addGlow(frame, w.x, w.y, zoom * 8.0f, zoom * 8.0f, 0xFFFFD074u,
                    static_cast<int>(coreA * breathe));
            addGlow(frame, w.x, w.y + zoom * 3.0f, zoom * 20.0f, zoom * 16.0f, 0xFFFFAC4Cu,
                    static_cast<int>(wideA * breathe));
        }
    } else if ((stageId == 5 || stageId == 34) && (moon || golden)) {
        // Warm lamplit interior glowing through Sheriff's Office windows & doorway (m5 & m34 match 100%).
        const int coreA = moon ? 104 : 30;
        const int wideA = moon ? 52 : 16;
        for (const auto& w : {project(214.0f, 266.0f), project(274.0f, 266.0f)}) {
            addGlow(frame, w.x, w.y, zoom * 8.0f, zoom * 8.0f, 0xFFFFD074u,
                    static_cast<int>(coreA * breathe));
            addGlow(frame, w.x, w.y + zoom * 3.0f, zoom * 20.0f, zoom * 16.0f, 0xFFFFAC4Cu,
                    static_cast<int>(wideA * breathe));
        }
    } else if (stageId == 403 && (moon || golden)) {
        // Warm sodium-vapor streetlamps lining the canyon highway (skip broken lamp at 352,738).
        // Exact glass-bulb centers for both right-facing and left-facing lamps.
        static constexpr float kHighwayLamps[10][2] = {
            {398.0f, 169.0f}, {556.0f, 169.0f}, {302.0f, 265.0f}, {206.0f, 361.0f}, {412.0f, 361.0f},
            {190.0f, 521.0f}, {430.0f, 601.0f}, {764.0f, 617.0f}, {876.0f, 729.0f}, {718.0f, 777.0f},
        };
        const int headA = moon ? 148 : 40;
        const int poolA = moon ? 74 : 22;
        for (const auto& lp : kHighwayLamps) {
            const auto head = project(lp[0], lp[1]);
            const auto pool = project(lp[0], lp[1] + 24.0f);
            addGlow(frame, head.x, head.y, zoom * 9.0f, zoom * 6.0f, 0xFFFFE096u,
                    static_cast<int>(headA * breathe));
            addGlow(frame, pool.x, pool.y, zoom * 34.0f, zoom * 26.0f, 0xFFFFAE4Cu,
                    static_cast<int>(poolA * breathe));
        }
    } else if (stageId == 31 && (moon || golden)) {
        // Warm welcoming lobby doorway & windows on Tazmily's Chapter 4+ YADO Hotel.
        const auto door = project(576.0f, 606.0f);
        const auto awning = project(576.0f, 594.0f);
        addGlow(frame, door.x, door.y, zoom * 12.0f, zoom * 12.0f, 0xFFFFBE5Cu,
                static_cast<int>((moon ? 96 : 28) * breathe));
        addGlow(frame, awning.x, awning.y + zoom * 18.0f, zoom * 32.0f, zoom * 20.0f, 0xFFFFA846u,
                static_cast<int>((moon ? 48 : 14) * breathe));
        const int winCore = moon ? 86 : 22;
        const int winWide = moon ? 38 : 10;
        for (float wx : {487.0f, 519.0f, 551.0f, 583.0f, 615.0f, 647.0f}) {
            const auto w = project(wx, 566.0f);
            addGlow(frame, w.x, w.y, zoom * 6.0f, zoom * 7.0f, 0xFFFFD27Cu,
                    static_cast<int>(winCore * breathe));
            addGlow(frame, w.x, w.y + zoom * 2.0f, zoom * 14.0f, zoom * 12.0f, 0xFFFFAC4Cu,
                    static_cast<int>(winWide * breathe));
        }
        // Cozy dusk/night glow on purple & red cottage mullioned windows and Town Hall arched windows.
        for (const auto& pt : {std::pair{175.5f, 202.0f}, std::pair{305.5f, 202.0f}}) {
            const auto w = project(pt.first, pt.second);
            addGlow(frame, w.x, w.y, zoom * 7.5f, zoom * 8.5f, 0xFFFFD074u,
                    static_cast<int>((moon ? 112 : 30) * breathe));
            addGlow(frame, w.x, w.y + zoom * 3.0f, zoom * 20.0f, zoom * 16.0f, 0xFFFFAA48u,
                    static_cast<int>((moon ? 54 : 14) * breathe));
        }
        for (float wx : {587.5f, 615.5f, 643.5f}) {
            const auto w = project(wx, 216.0f);
            addGlow(frame, w.x, w.y, zoom * 7.0f, zoom * 9.5f, 0xFFFFD688u,
                    static_cast<int>((moon ? 98 : 26) * breathe));
            addGlow(frame, w.x, w.y + zoom * 3.0f, zoom * 17.0f, zoom * 16.0f, 0xFFFFB050u,
                    static_cast<int>((moon ? 44 : 11) * breathe));
        }
    } else if (stageId == 48 && (moon || golden)) {
        // Subtle neon sign radiance for Club TITIBOO at dusk & night (366, 300).
        const auto sign = project(366.0f, 300.0f);
        addGlow(frame, sign.x, sign.y, zoom * 34.0f, zoom * 28.0f, 0xFF98F6C8u,
                static_cast<int>((moon ? 44 : 18) * breathe));
    } else if (stageId == 255 && (moon || golden)) {
        // Electric neon glow on Empire Porky marquee sign (279, 55).
        const auto sign = project(279.0f, 55.0f);
        addGlow(frame, sign.x, sign.y, zoom * 38.0f, zoom * 24.0f, 0xFFD878FFu,
                static_cast<int>((moon ? 46 : 16) * breathe));
        addGlow(frame, sign.x, sign.y, zoom * 22.0f, zoom * 12.0f, 0xFF88E8FFu,
                static_cast<int>((moon ? 30 : 10) * breathe));
    } else if (stageId == 256 && (moon || golden)) {
        // Warm rose-pink neon awning radiance on Beauty & Tasty arcade shop (295, 32).
        const auto sign = project(295.0f, 32.0f);
        addGlow(frame, sign.x, sign.y, zoom * 56.0f, zoom * 28.0f, 0xFFFF82C8u,
                static_cast<int>((moon ? 42 : 14) * breathe));
    } else if (stageId == 1 && (moon || golden)) {
        // Cozy glowing lower windows on Flint's house in Tazmily.
        const auto winL = project(140.0f, 506.0f);
        const auto winR = project(202.0f, 506.0f);
        const int coreA = moon ? 116 : 36;
        const int wideA = moon ? 58 : 18;
        for (const auto& w : {winL, winR}) {
            addGlow(frame, w.x, w.y, zoom * 9.0f, zoom * 8.0f, 0xFFFFD074u,
                    static_cast<int>(coreA * breathe));
            addGlow(frame, w.x, w.y + zoom * 4.0f, zoom * 22.0f, zoom * 16.0f, 0xFFFFAC4Cu,
                    static_cast<int>(wideA * breathe));
        }
    }
}

// Soft floating dust specks drifting strictly inside the indoor window sunbeam / moonbeam.
inline void beamDust(Image& frame, int light, float time, float originX, float originY, float zoom, int res) {
    if (zoom <= 0.5f) return;
    const Color dustCol = (light == 2) ? 0xFFC8DCF6u : (light == 1 ? 0xFFFFEBB8u : 0xFFF2F6FAu);
    const int baseAlpha = (light == 2) ? 92 : (light == 1 ? 116 : 64);

    for (int i = 0; i < 12; ++i) {
        std::uint32_t h = static_cast<std::uint32_t>(i + 1) * 0x9E3779B1u;
        h ^= h >> 15;
        h *= 0x7FEB352Du;
        h ^= h >> 16;

        const float phase = static_cast<float>(h & 255u) / 255.0f;
        const float lane  = (static_cast<float>((h >> 8) & 255u) / 255.0f) * 2.0f - 1.0f;
        const float speed = 0.032f + static_cast<float>((h >> 16) & 63u) * 0.0007f;
        float t = std::fmod(phase + time * speed, 1.0f);
        if (t < 0.0f) t += 1.0f;

        const float v = 14.0f + t * 145.0f;
        const float sway = std::sin(time * 0.8f + phase * 6.28318f) * 2.4f;
        const float spread = zoom * 32.0f;
        const float px = originX + (0.48f * v + sway) * zoom + lane * spread * 0.78f;
        const float py = originY + v * zoom;

        const float fade = std::sin(t * 3.14159f) * (1.0f - std::abs(lane) * 0.65f);
        const int a = static_cast<int>(fade * static_cast<float>(baseAlpha));
        if (a <= 4) continue;

        const int ix = static_cast<int>(std::floor(px));
        const int iy = static_cast<int>(std::floor(py));
        const int sz = res * ((i & 3) == 0 ? 2 : 1);
        for (int dy = 0; dy < sz; ++dy) {
            for (int dx = 0; dx < sz; ++dx) {
                const int ux = ix + dx;
                const int uy = iy + dy;
                if (static_cast<unsigned>(ux) < static_cast<unsigned>(frame.w) &&
                    static_cast<unsigned>(uy) < static_cast<unsigned>(frame.h)) {
                    auto& dst = frame.pixel[static_cast<std::size_t>(uy) * static_cast<std::size_t>(frame.w) +
                                            static_cast<std::size_t>(ux)];
                    dst = screenMix(dst, dustCol, a);
                }
            }
        }
    }
}

inline void actorShadowParams(int light, Color& color, float& slant, int& alpha) {
    if (light == 0) {
        color = 0xFF283444u;
        slant = 0.42f;
        alpha = 28;
    } else if (light == 2) {
        color = 0xFF16223Cu;
        slant = 0.46f;
        alpha = 38;
    } else {
        color = 0xFF34233Cu;
        slant = 0.56f;
        alpha = 38;
    }
}

struct AutoEmitter {
    float x = 0.0f;
    float y = 0.0f;
    Color color = 0xFFFFB24Eu;
    float radius = 24.0f;
    int strength = 48;
};

struct AutoCache {
    int stageId = -1;
    int width = 0;
    int height = 0;
    bool room = false;
    std::vector<AutoEmitter> emitters;
};

// Bright things that are no light, told by eye from every one the scan below finds: flowers, produce, signs,
// girders, gilded roofs, furniture. Map, then the spot; -1 means nothing the scan finds on that map is a light.
struct NotLit { int id, x, y; };
inline constexpr NotLit kNotLit[] = {
    {5,-1,-1},{11,-1,-1},{12,-1,-1},{15,131,258},{15,171,362},{15,195,354},{15,211,338},{15,235,330},{15,259,306},
    {39,-1,-1},{47,628,37},{47,640,206},{48,-1,-1},{51,-1,-1},{56,-1,-1},{57,-1,-1},{66,-1,-1},{72,-1,-1},{75,-1,-1},
    {76,-1,-1},{80,-1,-1},{102,-1,-1},{106,-1,-1},{116,-1,-1},{127,153,172},{127,181,172},{127,217,121},{127,296,99},
    {142,160,164},{142,311,279},{148,176,196},{148,336,196},{154,-1,-1},{156,252,19},{156,276,19},{156,326,96},
    {158,119,279},{158,331,215},{158,356,215},{160,123,215},{160,148,215},{160,423,295},{169,231,171},{193,-1,-1},
    {194,-1,-1},{205,-1,-1},{208,-1,-1},{209,-1,-1},{210,-1,-1},{223,221,98},{224,213,250},{224,248,79},{230,-1,-1},
    {231,103,536},{235,-1,-1},{246,-1,-1},{248,-1,-1},{250,-1,-1},{252,244,113},{254,435,186},{255,168,23},
    {255,168,47},{255,216,23},{255,216,47},{255,232,155},{255,233,190},{255,255,177},{255,320,177},{255,342,190},
    {255,343,155},{255,344,16},{255,344,40},{255,392,16},{255,392,40},{255,448,204},{256,152,15},{256,152,39},
    {256,152,63},{256,168,162},{256,200,15},{256,200,39},{256,200,63},{256,224,55},{256,234,151},{256,276,149},
    {256,300,149},{256,341,151},{256,368,55},{256,392,8},{256,392,32},{256,392,56},{256,440,8},{256,440,32},
    {256,440,56},{257,168,415},{257,168,439},{257,168,463},{257,168,487},{257,216,415},{257,216,439},{257,216,463},
    {257,216,487},{257,344,408},{257,344,432},{257,344,456},{257,344,480},{257,344,504},{257,392,408},{257,392,432},
    {257,392,456},{257,392,480},{257,392,504},{258,227,228},{258,311,250},{258,344,250},{259,-1,-1},{262,152,407},
    {262,152,431},{262,152,455},{262,152,479},{262,152,503},{262,184,226},{262,200,407},{262,200,431},{262,200,455},
    {262,200,479},{262,200,503},{262,298,317},{262,349,155},{262,392,424},{262,392,448},{262,392,472},{262,392,496},
    {262,440,424},{262,440,448},{262,440,472},{262,440,496},{262,470,283},{301,-1,-1},{308,-1,-1},{321,-1,-1},
    {334,293,150},{336,-1,-1},{362,-1,-1},{366,-1,-1},{385,259,176},{385,299,131},{385,332,136},{385,377,166},
    {403,-1,-1},{430,-1,-1},{431,-1,-1},{432,-1,-1},{435,-1,-1},{436,-1,-1},{440,-1,-1},{442,-1,-1},{443,-1,-1},
    {454,-1,-1},{457,-1,-1},{473,-1,-1},{644,-1,-1},{702,-1,-1},{800,-1,-1},{832,-1,-1},{833,-1,-1},{841,-1,-1},
    {851,-1,-1},{852,-1,-1},{853,-1,-1},{854,-1,-1},{862,-1,-1},{871,-1,-1},{873,-1,-1},{877,-1,-1},{879,-1,-1},
    {880,148,244},{880,212,191},{880,236,85},{880,248,115},{880,261,84},{880,284,191},{880,356,244},{881,180,122},
    {881,331,122},{885,174,137},{885,329,136},{894,-1,-1},
};
inline bool notLit(int id, float x, float y) {
    for (const auto& n : kNotLit)
        if (n.id == id && (n.x < 0 || (n.x == static_cast<int>(x) && n.y == static_cast<int>(y)))) return true;
    return false;
}

// Scans ungraded map artwork once per stage load to locate compact practical emissives
// (burning trees, campfires, torches, braziers, factory warning lamps, fairy arch bulbs).
// A dark contrast halo gate keeps sunny flowers, sand paths, and terracotta roofs dark.
inline void rebuildAutoCache(AutoCache& cache, int stageId, const Image& original, bool room) {
    cache.stageId = stageId;
    cache.width = original.w;
    cache.height = original.h;
    cache.room = room;
    cache.emitters.clear();

    // Handcrafted maps already carry exact window/lamp/candle/stove lights.
    if (stageId == 141 || stageId == 103 || stageId == 101 || stageId == 21 || stageId == 71 || stageId == 1 || stageId == 2) {
        return;
    }
    const int w = original.w;
    const int h = original.h;
    if (w <= 0 || h <= 0 || static_cast<std::size_t>(w) * static_cast<std::size_t>(h) != original.pixel.size()) {
        return;
    }

    const std::size_t n = original.pixel.size();
    std::vector<std::uint8_t> hot(n, 0u);
    std::vector<std::uint8_t> visited(n, 0u);
    bool anyHot = false;

    for (std::size_t i = 0; i < n; ++i) {
        const Color c = original.pixel[i];
        if (!c || c == 0xFF202020u) continue;
        const int r = static_cast<int>((c >> 16) & 255u);
        const int g = static_cast<int>((c >> 8) & 255u);
        const int b = static_cast<int>(c & 255u);
        // Check exact Osohe Castle triple-candle flame swatch first (0 false positives across all 550 maps).
        if (room && (c & 0xFFFFFFu) == 0xFFC541u) {
            hot[i] = 2u;
            anyHot = true;
        } else if (r >= (room ? 245 : 228) && g >= 65 && g <= 212 && b <= 85 && (r - b) >= 152 && r > g + 26) {
            // Tight fire/ember/lantern band avoids ochre sandstone & indoor wood/mat tones (#EEA452, #E6A439).
            hot[i] = 1u;
            anyHot = true;
        } else if (room && r >= 250 && g >= 230 && b <= 145 && (r - b) >= 105) {
            // Pure bright lamp/fairy-bulb yellow (rejects #EEA452 wood planks & #FFDE31 tiles).
            hot[i] = 3u;
            anyHot = true;
        }
    }

    struct Candidate {
        int count;
        AutoEmitter em;
    };
    std::vector<Candidate> cands;

    // Exact structural templates for indoor wall sconces and lamps.
    //   A) Palette-independent 9x7 Tazmily/shop glass-globe sconce (11 rooms, 22 sconces)
    //   B) Empire Porky ornate brass wall sconce (m880..m884, 5 rooms, 14 sconces)
    //   C) Palette-independent 8x10 Ch1-3 cottage wall sconce (m108,118,126,127,129, 5 rooms, 10 sconces)
    //   D) Palette-independent classic mushroom bedside lamp (m136,225,252, 3 rooms, 6 lamps; m101 handcrafted)
    //   E) Frosted wall lamps in the cell block, maps 195–199
    if (room && w >= 12 && h >= 14) {
        auto isInk = [](Color c) {
            if (!c) return false;
            return ((c >> 16) & 255u) <= 60u && ((c >> 8) & 255u) <= 60u && (c & 255u) <= 60u;
        };
        auto lumOf = [](Color c) {
            return static_cast<int>((((c >> 16) & 255u) * 77u + ((c >> 8) & 255u) * 150u + (c & 255u) * 29u) >> 8);
        };
        auto pxAt = [&](int x, int y) { return original.pixel[static_cast<std::size_t>(y * w + x)]; };
        for (int y = 2; y < h - 8; ++y) {
            for (int x = 5; x < w - 6; ++x) {
                if (pxAt(x,y) == 0xffeeeeacu && pxAt(x-1,y) == 0xffffffffu && pxAt(x+1,y) == 0xffffffffu &&
                    pxAt(x-2,y) == 0xffeeeeacu && pxAt(x+2,y) == 0xffeeeeacu &&
                    pxAt(x,y+1) == 0xffffffffu && pxAt(x,y+2) == 0xffeeb473u &&
                    pxAt(x-4,y) == 0xff313131u && pxAt(x+4,y) == 0xff313131u) {
                    cands.push_back({1000, AutoEmitter{x+.5f, y+.5f, 0xffffae4cu, 39.f, 114}});
                }
                if (isInk(pxAt(x - 1, y - 1)) && isInk(pxAt(x, y - 1)) && isInk(pxAt(x + 1, y - 1)) &&
                    isInk(pxAt(x - 4, y + 1)) && isInk(pxAt(x + 4, y + 1)) &&
                    isInk(pxAt(x - 4, y + 2)) && isInk(pxAt(x + 4, y + 2))) {
                    const Color a0 = pxAt(x, y), a2 = pxAt(x, y + 2), b0 = pxAt(x, y + 1), w0 = pxAt(x, y + 5);
                    if (a0 == a2 && ((a0 >> 16) & 255u) >= 235u && ((a0 >> 8) & 255u) >= 205u &&
                        b0 == pxAt(x - 1, y + 1) && b0 == pxAt(x + 1, y + 1) && lumOf(b0) + 30 < lumOf(a0) &&
                        w0 == pxAt(x - 1, y + 5) && w0 == pxAt(x + 1, y + 5) &&
                        ((w0 >> 16) & 255u) >= 240u && ((w0 >> 8) & 255u) >= 235u && (w0 & 255u) >= 225u) {
                        cands.push_back({1000, AutoEmitter{static_cast<float>(x) + 0.5f, static_cast<float>(y + 4) + 0.5f,
                                                           0xFFFFC86Cu, 42.0f, 102}});
                    }
                }
                if (isInk(pxAt(x, y - 1)) && isInk(pxAt(x + 1, y - 1)) &&
                    isInk(pxAt(x + 2, y - 1)) && isInk(pxAt(x + 3, y - 1)) &&
                    isInk(pxAt(x - 2, y + 1)) && isInk(pxAt(x + 5, y + 1)) &&
                    (pxAt(x, y) & 0xFFFFFFu) == 0xFFFFCDu &&
                    (pxAt(x + 3, y) & 0xFFFFFFu) == 0xFFFFCDu &&
                    (pxAt(x + 1, y + 1) & 0xFFFFFFu) == 0xFFB418u &&
                    (pxAt(x, y + 1) & 0xFFFFFFu) == 0xFFD552u) {
                    cands.push_back({1000, AutoEmitter{static_cast<float>(x + 2) + 0.5f, static_cast<float>(y + 4) + 0.5f,
                                                       0xFFFFCA60u, 44.0f, 108}});
                }
                if (y < h - 10 && x < w - 8 &&
                    isInk(pxAt(x, y)) && isInk(pxAt(x + 1, y)) && isInk(pxAt(x + 2, y)) && isInk(pxAt(x + 3, y)) &&
                    isInk(pxAt(x - 1, y + 1)) && isInk(pxAt(x + 4, y + 1)) &&
                    isInk(pxAt(x - 1, y + 2)) && isInk(pxAt(x + 4, y + 2)) &&
                    isInk(pxAt(x - 2, y + 4)) && isInk(pxAt(x - 3, y + 5)) && isInk(pxAt(x - 3, y + 6))) {
                    const Color L = pxAt(x, y + 1), M = pxAt(x + 1, y + 2), W = pxAt(x + 1, y + 7);
                    if (L == pxAt(x + 3, y + 1) && L == pxAt(x, y + 3) && L == pxAt(x + 3, y + 3) &&
                        M == pxAt(x + 2, y + 2) && M != L && lumOf(L) >= 220 && lumOf(M) + 12 < lumOf(L) &&
                        W != L && lumOf(W) + 12 < lumOf(L) && W == pxAt(x + 2, y + 7) &&
                        pxAt(x + 1, y + 9) == L && pxAt(x + 2, y + 9) == L) {
                        cands.push_back({1000, AutoEmitter{static_cast<float>(x + 2) + 0.5f, static_cast<float>(y + 5) + 0.5f,
                                                           0xFFFFC86Cu, 42.0f, 102}});
                    }
                }
                if (y < h - 10 && x < w - 7 &&
                    isInk(pxAt(x, y)) && isInk(pxAt(x + 1, y)) &&
                    isInk(pxAt(x - 2, y + 1)) && isInk(pxAt(x - 1, y + 1)) &&
                    isInk(pxAt(x + 2, y + 1)) && isInk(pxAt(x + 3, y + 1)) &&
                    isInk(pxAt(x - 3, y + 2)) && isInk(pxAt(x + 4, y + 2)) &&
                    isInk(pxAt(x - 4, y + 3)) && isInk(pxAt(x + 5, y + 3)) &&
                    isInk(pxAt(x - 4, y + 4)) && isInk(pxAt(x + 5, y + 4)) &&
                    isInk(pxAt(x - 4, y + 5)) && isInk(pxAt(x + 5, y + 5)) &&
                    isInk(pxAt(x - 3, y + 6)) && isInk(pxAt(x + 4, y + 6))) {
                    const Color W = pxAt(x, y + 1), S = pxAt(x, y + 4);
                    if (W == pxAt(x + 1, y + 1) && lumOf(W) >= 225 && lumOf(S) >= 185 &&
                        S == pxAt(x + 1, y + 4) && S == pxAt(x - 1, y + 4) && S == pxAt(x + 2, y + 4) &&
                        S == pxAt(x, y + 5) && S == pxAt(x + 1, y + 5)) {
                        cands.push_back({1000, AutoEmitter{static_cast<float>(x + 1) + 0.5f, static_cast<float>(y + 4) + 0.5f,
                                                           0xFFFFC268u, 38.0f, 96}});
                    }
                }
            }
        }
    }
    if (!anyHot && cands.empty()) return;

    std::vector<int> q;
    q.reserve(64);

    if (anyHot) for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const int start = y * w + x;
            if (!hot[static_cast<std::size_t>(start)] || visited[static_cast<std::size_t>(start)]) continue;

            q.clear();
            q.push_back(start);
            visited[static_cast<std::size_t>(start)] = 1u;
            std::int64_t sx = 0, sy = 0, sr = 0, sg = 0, sb = 0;
            int x0 = x, x1 = x, y0 = y, y1 = y;

            for (std::size_t qi = 0; qi < q.size(); ++qi) {
                const int idx = q[qi];
                const int cx = idx % w;
                const int cy = idx / w;
                sx += cx;
                sy += cy;
                const Color c = original.pixel[static_cast<std::size_t>(idx)];
                sr += (c >> 16) & 255u;
                sg += (c >> 8) & 255u;
                sb += c & 255u;
                if (cx < x0) x0 = cx;
                if (cx > x1) x1 = cx;
                if (cy < y0) y0 = cy;
                if (cy > y1) y1 = cy;

                const int rx = (hot[static_cast<std::size_t>(idx)] == 2u) ? 8 : 2;
                const int ry = (hot[static_cast<std::size_t>(idx)] == 2u) ? 4 : 2;
                for (int dy = -ry; dy <= ry; ++dy) {
                    const int ny = cy + dy;
                    if (static_cast<unsigned>(ny) >= static_cast<unsigned>(h)) continue;
                    for (int dx = -rx; dx <= rx; ++dx) {
                        const int nx = cx + dx;
                        if (static_cast<unsigned>(nx) >= static_cast<unsigned>(w)) continue;
                        const int ni = ny * w + nx;
                        if (hot[static_cast<std::size_t>(ni)] && !visited[static_cast<std::size_t>(ni)]) {
                            visited[static_cast<std::size_t>(ni)] = 1u;
                            q.push_back(ni);
                        }
                    }
                }
            }

            const int count = static_cast<int>(q.size());
            const std::uint8_t kind = hot[static_cast<std::size_t>(start)];
            const bool isCandle = (kind == 2u);
            if (!isCandle && kind == 1u && (count < 3 || count > 110)) continue;
            if (kind == 3u && (count < 3 || count > 28)) continue;
            if (isCandle && (count < 2 || count > 24)) continue;

            // Dark-ring contrast gate rejects bright daytime flowers, sand, and rooftops.
            if (!isCandle) {
                int ring = 0, dark = 0;
                const int rx0 = std::max(0, x0 - 4);
                const int rx1 = std::min(w - 1, x1 + 4);
                const int ry0 = std::max(0, y0 - 4);
                const int ry1 = std::min(h - 1, y1 + 4);
                for (int ry = ry0; ry <= ry1; ++ry) {
                    for (int rx = rx0; rx <= rx1; ++rx) {
                        if (rx >= x0 && rx <= x1 && ry >= y0 && ry <= y1) continue;
                        const Color c = original.pixel[static_cast<std::size_t>(ry * w + rx)];
                        if (!c) continue;
                        const int luma = static_cast<int>(((c >> 16) & 255u) * 77u +
                                                          ((c >> 8) & 255u) * 150u +
                                                          (c & 255u) * 29u);
                        ++ring;
                        if (luma < 118 * 256) ++dark;
                    }
                }
                if (ring == 0 || dark * 100 < ring * 38) continue;
            }

            const float mx = static_cast<float>(sx) / static_cast<float>(count) + 0.5f;
            const float my = static_cast<float>(sy) / static_cast<float>(count) + 0.5f;
            const int ar = std::clamp(static_cast<int>(sr / count) + 12, 0, 255);
            const int ag = std::clamp(static_cast<int>(sg / count) + 28, 0, 255);
            const int ab = std::clamp(static_cast<int>(sb / count) + 18, 0, 255);
            const Color glowCol = isCandle ? 0xFFFFC058u
                                           : (0xFF000000u |
                                              (static_cast<unsigned>(ar) << 16) |
                                              (static_cast<unsigned>(ag) << 8) |
                                              static_cast<unsigned>(ab));
            const float radius = isCandle ? 34.0f
                                          : std::clamp(16.0f + std::sqrt(static_cast<float>(count)) * 3.6f, 20.0f, 44.0f);
            const int strength = isCandle ? 84 : std::clamp(44 + count, 48, 96);
            cands.push_back({count, AutoEmitter{mx, my, glowCol, radius, strength}});
        }
    }

    std::sort(cands.begin(), cands.end(), [](const Candidate& a, const Candidate& b) {
        return a.count > b.count;
    });

    cache.emitters.reserve(std::min<std::size_t>(96u, cands.size()));
    for (const auto& c : cands) {
        bool tooClose = false;
        for (const auto& kept : cache.emitters) {
            const float dx = kept.x - c.em.x;
            const float dy = kept.y - c.em.y;
            if (dx * dx + dy * dy < 22.0f * 22.0f) {
                tooClose = true;
                break;
            }
        }
        if (tooClose) continue;
        cache.emitters.push_back(c.em);
        if (cache.emitters.size() >= 96u) break;
    }
    // Only now, so that a neighbor of a rejected spot does not step up in its place.
    std::erase_if(cache.emitters, [&](const AutoEmitter& e) { return notLit(stageId, e.x, e.y); });
}

template <class ProjectFn>
inline void applyAutoEmissives(Image& frame, int stageId, const Image& original, bool room,
                               int light, float time, float zoom, AutoCache& cache, ProjectFn project) {
    if (cache.stageId != stageId || cache.width != original.w || cache.height != original.h || cache.room != room) {
        rebuildAutoCache(cache, stageId, original, room);
    }
    if (cache.emitters.empty()) return;

    const bool moon = (light == 2);
    const bool golden = (light == 1);
    const float modeGain = moon ? 1.05f : (golden ? 0.62f : 0.24f);
    const float margin = zoom * 48.0f;

    for (const auto& em : cache.emitters) {
        const auto p = project(em.x, em.y);
        if (p.x < -margin || p.x > static_cast<float>(frame.w) + margin ||
            p.y < -margin || p.y > static_cast<float>(frame.h) + margin) {
            continue;
        }
        const float phase = em.x * 0.173f + em.y * 0.291f;
        const float flicker = 0.85f + 0.09f * std::sin(time * 5.7f + phase) +
                              0.06f * std::sin(time * 10.3f + phase * 1.7f);
        const int wideA = static_cast<int>(static_cast<float>(em.strength) * 0.62f * modeGain * flicker);
        const int coreA = static_cast<int>(static_cast<float>(em.strength) * 0.92f * modeGain * flicker);
        if (wideA <= 2 && coreA <= 2) continue;

        addGlow(frame, p.x, p.y, zoom * em.radius, zoom * em.radius * 0.82f, em.color, wideA);
        addGlow(frame, p.x, p.y, zoom * (em.radius * 0.30f), zoom * (em.radius * 0.27f), 0xFFFFEAACu, coreA);
    }
}

} // namespace lighting

#endif // REMASTER_LIGHTING_HPP
