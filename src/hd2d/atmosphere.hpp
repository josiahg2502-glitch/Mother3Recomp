#ifndef REMASTER_ATMOSPHERE_HPP
#define REMASTER_ATMOSPHERE_HPP

#include <cmath>
#include <cstdint>

namespace atmosphere {

namespace detail {

inline constexpr double kTwoPi = 6.28318530717958647692;
inline constexpr double kSwayPeriod = 64.0;
inline constexpr int kPeriodCells = 256;

inline constexpr int clampByte(int v) {
    return v < 0 ? 0 : (v > 255 ? 255 : v);
}

// Smoothstep on [0, 255] using exact 32-bit unsigned integer arithmetic.
// Max numerator: 255 * 255 * 255 + 32512 = 16,613,887 (fits easily in uint32_t).
inline constexpr int smooth255(int x) {
    const std::uint32_t u = static_cast<std::uint32_t>(clampByte(x));
    return static_cast<int>((u * u * (765u - 2u * u) + 32512u) / 65025u);
}

// Blend linear value x with smooth255(x) at strength / 256.
// Uses symmetric integer division (no signed right-shifts) for C++17 portability.
// For strength <= 80, derivative stays >= 0.68, preserving all 15-bit RGB555 steps.
inline constexpr int scurve(int x, int strength) {
    const int diff = smooth255(x) - x;
    if (diff >= 0) {
        return x + (diff * strength + 128) / 256;
    }
    return x - ((-diff * strength + 128) / 256);
}

inline constexpr int luma255(int r, int g, int b) {
    return (77 * r + 150 * g + 29 * b + 128) >> 8;
}

inline constexpr unsigned scaleRgb(unsigned rgb, unsigned scale256) {
    const unsigned r = (((rgb >> 16) & 0xFFu) * scale256 + 128u) >> 8;
    const unsigned g = (((rgb >> 8) & 0xFFu) * scale256 + 128u) >> 8;
    const unsigned b = ((rgb & 0xFFu) * scale256 + 128u) >> 8;
    return ((r > 255u ? 255u : r) << 16) |
           ((g > 255u ? 255u : g) << 8) |
           (b > 255u ? 255u : b);
}

inline constexpr std::uint32_t mix32(std::uint32_t x) {
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

inline double posMod(double value, double period) {
    double r = std::fmod(value, period);
    if (r < 0.0) {
        r += period;
    }
    if (r >= period || !(r > 0.0)) {
        r = 0.0;
    }
    return r;
}

inline int wrapCell(std::int64_t cell, int period) {
    const std::int64_t p = static_cast<std::int64_t>(period);
    std::int64_t r = cell % p;
    if (r < 0) {
        r += p;
    }
    return static_cast<int>(r);
}

inline unsigned moteColor(int light, int layer, unsigned idx) {
    static constexpr unsigned kDayFar[4] = {
        0xB8CE98u, 0xCEDBB0u, 0x9EBC84u, 0xDCE4C2u
    };
    static constexpr unsigned kDayNear[4] = {
        0x84B456u, 0xA2C86Au, 0x6C9C4Cu, 0xC6D88Eu
    };
    static constexpr unsigned kGoldenFar[4] = {
        0xF0D290u, 0xE2BA74u, 0xD8C480u, 0xF6DFA4u
    };
    static constexpr unsigned kGoldenNear[4] = {
        0xE6B054u, 0xF0CB72u, 0xC2A44Cu, 0xD88846u
    };
    static constexpr unsigned kMoonFar[4] = {
        0x6280A8u, 0x7694B8u, 0x567E8Au, 0x86A4C6u
    };
    static constexpr unsigned kMoonNear[4] = {
        0x8CB0D8u, 0xA8C8ECu, 0x74A8ACu, 0xBDD6EEu
    };

    const unsigned slot = idx & 3u;
    if (light == 1) {
        return layer == 0 ? kGoldenFar[slot] : kGoldenNear[slot];
    }
    if (light == 2) {
        return layer == 0 ? kMoonFar[slot] : kMoonNear[slot];
    }
    return layer == 0 ? kDayFar[slot] : kDayNear[slot];
}

template <class Put>
inline void emitPixel(int w, int h, double pxD, double pyD, unsigned rgb, Put& put) {
    const double wd = static_cast<double>(w);
    const double hd = static_cast<double>(h);
    if (pxD >= 0.0 && pxD < wd && pyD >= 0.0 && pyD < hd) {
        put(static_cast<int>(pxD), static_cast<int>(pyD), rgb);
    }
}

struct LayerConfig {
    double cellSize;
    double windX;
    double windY;
    double swayAmpX;
    double swayAmpY;
    unsigned spawnCutoff; // Out of 256
    int baseCyclesX;
    int baseCyclesY;
    int baseTumble;
    int layerId;
};

template <class Put>
inline void emitLayer(int w,
                      int h,
                      double secondsD,
                      double swayT,
                      double camXD,
                      double camYD,
                      int light,
                      const LayerConfig& cfg,
                      Put& put) {
    static constexpr double kMargin = 16.0;
    const double periodPx = static_cast<double>(kPeriodCells) * cfg.cellSize;
    const double wd = static_cast<double>(w);
    const double hd = static_cast<double>(h);

    const double originX = posMod(
        posMod(camXD, periodPx) - posMod(cfg.windX * secondsD, periodPx),
        periodPx);
    const double originY = posMod(
        posMod(camYD, periodPx) - posMod(cfg.windY * secondsD, periodPx),
        periodPx);

    const std::int64_t firstCellX =
        static_cast<std::int64_t>(std::floor((originX - kMargin) / cfg.cellSize));
    const std::int64_t firstCellY =
        static_cast<std::int64_t>(std::floor((originY - kMargin) / cfg.cellSize));

    const double baseX = static_cast<double>(firstCellX) * cfg.cellSize - originX;
    const double baseY = static_cast<double>(firstCellY) * cfg.cellSize - originY;
    const double limitX = wd + kMargin;
    const double limitY = hd + kMargin;

    for (std::int64_t dy = 0;; ++dy) {
        const double cellTop = static_cast<double>(dy) * cfg.cellSize + baseY;
        if (cellTop >= limitY) {
            break;
        }
        const int cy = wrapCell(firstCellY + dy, kPeriodCells);

        for (std::int64_t dx = 0;; ++dx) {
            const double cellLeft = static_cast<double>(dx) * cfg.cellSize + baseX;
            if (cellLeft >= limitX) {
                break;
            }
            const int cx = wrapCell(firstCellX + dx, kPeriodCells);

            const std::uint32_t raw =
                static_cast<std::uint32_t>(cx) * 0x9E3779B1u ^
                static_cast<std::uint32_t>(cy) * 0x85EBCA77u ^
                static_cast<std::uint32_t>(cfg.layerId) * 0xC2B2AE3Du ^
                0x27D4EB2Fu;
            const std::uint32_t h1 = mix32(raw);

            if ((h1 & 0xFFu) >= cfg.spawnCutoff) {
                continue;
            }

            const std::uint32_t h2 = mix32(h1 ^ 0x9E3779B9u);

            const double offX = (static_cast<double>((h1 >> 8) & 0xFFu) + 0.5) * (cfg.cellSize / 256.0);
            const double offY = (static_cast<double>((h1 >> 16) & 0xFFu) + 0.5) * (cfg.cellSize / 256.0);

            const double phaseX = (static_cast<double>(h2 & 0xFFu) / 256.0) * kTwoPi;
            const double phaseY = (static_cast<double>((h2 >> 8) & 0xFFu) / 256.0) * kTwoPi;
            const double cyclesX = static_cast<double>(cfg.baseCyclesX + static_cast<int>((h2 >> 16) & 0x07u));
            const double cyclesY = static_cast<double>(cfg.baseCyclesY + static_cast<int>((h2 >> 19) & 0x07u));

            const double tNorm = swayT / kSwayPeriod;
            const double angleX = tNorm * cyclesX * kTwoPi + phaseX;
            const double angleY = tNorm * cyclesY * kTwoPi + phaseY;

            const double swayX = std::sin(angleX) * cfg.swayAmpX;
            const double swayY = (std::cos(angleY) * 0.75 + std::sin(angleX * 2.0) * 0.25) * cfg.swayAmpY;

            const double px = std::floor(cellLeft + offX + swayX);
            const double py = std::floor(cellTop + offY + swayY);

            const unsigned col = moteColor(light, cfg.layerId, (h1 >> 24) & 0x03u);

            if (cfg.layerId == 0) {
                emitPixel(w, h, px, py, col, put);
                continue;
            }

            const unsigned shaded = scaleRgb(col, 196u);
            const int flip = ((h2 >> 26) & 1u) != 0u ? -1 : 1;
            const double tumbleRate =
                static_cast<double>(cfg.baseTumble + static_cast<int>((h2 >> 27) & 0x07u));
            const int tumbleOffset = static_cast<int>((h2 >> 24) & 0x03u);
            const int frame =
                (static_cast<int>(std::floor(tNorm * tumbleRate * 4.0)) + tumbleOffset) & 3;

            const double flipD = static_cast<double>(flip);
            if (frame == 0) {
                emitPixel(w, h, px - flipD, py, shaded, put);
                emitPixel(w, h, px, py, col, put);
                emitPixel(w, h, px + flipD, py + 1.0, col, put);
            } else if (frame == 1) {
                emitPixel(w, h, px, py, col, put);
                emitPixel(w, h, px, py + 1.0, shaded, put);
            } else if (frame == 2) {
                emitPixel(w, h, px - flipD, py + 1.0, shaded, put);
                emitPixel(w, h, px, py, col, put);
                emitPixel(w, h, px + flipD, py, col, put);
            } else {
                emitPixel(w, h, px, py, col, put);
                emitPixel(w, h, px + flipD, py, col, put);
            }
        }
    }
}

} // namespace detail

// Pure integer, constexpr-friendly color grading for 0xRRGGBB pixels.
// Preserves the upper byte (0xFF000000u) for modes 1 and 2; returns rgb
// unmodified for light == 0 (or any unrecognized lighting mode).
inline constexpr unsigned grade(unsigned rgb, int light) {
    if (light != 1 && light != 2) {
        return rgb;
    }

    const unsigned alpha = rgb & 0xFF000000u;
    const int r = static_cast<int>((rgb >> 16) & 0xFFu);
    const int g = static_cast<int>((rgb >> 8) & 0xFFu);
    const int b = static_cast<int>(rgb & 0xFFu);

    int outR = r;
    int outG = g;
    int outB = b;

    if (light == 1) {
        // Warm golden afternoon: mild S-curve preserves every 15-bit shade and crisp
        // black outlines, warm golden mid-highlights, subtle cool-neutral shadow anchor.
        const int sr = detail::scurve(r, 44);
        const int sg = detail::scurve(g, 44);
        const int sb = detail::scurve(b, 44);
        const int l = detail::luma255(sr, sg, sb);
        const int sh = (l * (255 - l)) >> 8; // 0 at black/white, peaks at 63 in mids
        const int hi = (l * l) >> 8;         // 0..254 highlight weight

        outR = ((sr * 252 + sg * 6 + 128) >> 8) + ((sh * 32) >> 8);
        outG = (sr * 6 + sg * 241 + 128) >> 8;
        outB = ((sb * 208 + 128) >> 8) + ((sh * 10) >> 8) - ((hi * 6) >> 8);
    } else {
        // Moonlit cool palette: stronger S-curve for readable nocturnal silhouettes,
        // gentle Purkinje desaturation, deep indigo shadows, silver-blue highlights.
        const int sr = detail::scurve(r, 64);
        const int sg = detail::scurve(g, 64);
        const int sb = detail::scurve(b, 64);
        const int l = detail::luma255(sr, sg, sb);
        const int dr = (sr * 176 + l * 80 + 128) >> 8;
        const int dg = (sg * 184 + l * 72 + 128) >> 8;
        const int db = (sb * 176 + l * 80 + 128) >> 8;
        const int sh = (l * (255 - l)) >> 8;
        const int hi = (l * l) >> 8;

        outR = ((dr * 112 + 128) >> 8) + ((hi * 30) >> 8);
        outG = ((dg * 144 + 128) >> 8) + ((hi * 28) >> 8) + ((sh * 6) >> 8);
        outB = ((db * 196 + 128) >> 8) + ((hi * 22) >> 8) + ((sh * 26) >> 8);
    }

    return alpha |
           (static_cast<unsigned>(detail::clampByte(outR)) << 16) |
           (static_cast<unsigned>(detail::clampByte(outG)) << 8) |
           static_cast<unsigned>(detail::clampByte(outB));
}

// Draws subtle, deterministic, windblown leaf motes and distant specks in screen
// pixels by calling put(x, y, rgb) only for pixels inside [0, w) x [0, h).
// camX and camY are in screen pixels.
template <class Put>
inline void motes(int w, int h, float seconds, float camX, float camY, int light, Put put) {
    if (w <= 0 || h <= 0) {
        return;
    }
    if (!std::isfinite(seconds) || !std::isfinite(camX) || !std::isfinite(camY)) {
        return;
    }

    const double secondsD = static_cast<double>(seconds);
    const double swayT = detail::posMod(secondsD, detail::kSwayPeriod);
    const double camXD = static_cast<double>(camX);
    const double camYD = static_cast<double>(camY);

    // Far layer: tiny 1x1 pollen/air flecks drifting slowly.
    static constexpr detail::LayerConfig kFarLayer = {
        88.0,  // cellSize
        12.0,  // windX (px/s)
        4.5,   // windY (px/s)
        5.0,   // swayAmpX
        3.5,   // swayAmpY
        179u,  // spawnCutoff (~70%)
        8,     // baseCyclesX
        10,    // baseCyclesY
        0,     // baseTumble (unused for 1x1)
        0      // layerId
    };

    // Near layer: tumbling 2-3 pixel windblown leaf motes.
    static constexpr detail::LayerConfig kNearLayer = {
        112.0, // cellSize
        25.0,  // windX (px/s)
        9.0,   // windY (px/s)
        8.5,   // swayAmpX
        6.0,   // swayAmpY
        166u,  // spawnCutoff (~65%)
        10,    // baseCyclesX
        12,    // baseCyclesY
        12,    // baseTumble
        1      // layerId
    };

    detail::emitLayer(w, h, secondsD, swayT, camXD, camYD, light, kFarLayer, put);
    detail::emitLayer(w, h, secondsD, swayT, camXD, camYD, light, kNearLayer, put);
}

} // namespace atmosphere

#endif // REMASTER_ATMOSPHERE_HPP
