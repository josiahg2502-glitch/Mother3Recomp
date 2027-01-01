#include "m3_ambience.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "m3_extras.h"

namespace m3ambience {
namespace {
constexpr float kPi = 3.14159265f;
std::array<std::array<std::atomic<float>, 2>, kKinds> g_loud{};
std::atomic<float> g_echo{0}, g_size{0};
std::atomic<unsigned> g_news{0};
std::atomic_bool g_silence{false};

struct Noise {
    std::uint32_t seed = 0x9e3779b9u;
    float operator()() {  // -1 to 1
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        return float(std::int32_t(seed)) * (1.f / 2147483648.f);
    }
};
// Lets through what is slower than its corner.
struct Low {
    float at = 0;
    float operator()(float in, float k) { return at += (in - at) * k; }
};
float corner(float hertz, float rate) { return 1 - std::exp(-2 * kPi * hertz / rate); }

// A bubble or a crackle: a short tone or a short burst.
struct Blip {
    float phase = 0, step = 0, rise = 0, loud = 0, fade = 0;
};

struct Voices {
    float rate = 0;
    Noise noise;
    std::array<std::array<float, 2>, kKinds> level{};
    std::array<Low, 2> hiss, body, deep, spray, roar, ember, tick, veil, mist, warm;
    std::array<Blip, 5> bubbles;
    std::array<Blip, 4> cracks;
    float breath = 0, swell = 0;

    // Four delays that feed one another, and lose their brightness on the way round.
    std::array<std::vector<float>, 4> line;
    std::array<std::size_t, 4> at{};
    std::array<Low, 4> dull;
    float echo = 0, size = 0;
    // Smears a sound over a few hundredths of a second, so that no single repeat stands out.
    struct Smear {
        std::vector<float> held;
        std::size_t at = 0;
        float operator()(float in) {
            const float back = held[at], out = back - .6f * in;
            held[at] = in + .6f * out;
            if (++at == held.size()) at = 0;
            return out;
        }
    };
    std::array<Smear, 4> smear;

    void start(float to) {
        *this = Voices{};
        rate = to;
        for (auto& l : line) l.assign(std::size_t(rate * .13f) + 1, 0.f);
        static constexpr float spread[4] = {.0023f, .0053f, .0089f, .0137f};
        for (int i = 0; i < 4; ++i) smear[i].held.assign(std::size_t(rate * spread[i]) + 1, 0.f);
    }
    float bubble() {
        float sum = 0;
        for (auto& b : bubbles) {
            if (b.loud < .003f) {
                if (noise() > 1 - 14.f / rate) {
                    const float r = noise() * .5f + .5f;
                    b = {0, 2 * kPi * (330 + 620 * r) / rate, 1 + 1.6f / rate * (3 + 5 * r), .30f + .35f * r, std::exp(-1.f / (rate * (.018f + .03f * r)))};
                }
                continue;
            }
            sum += std::sin(b.phase) * b.loud;
            b.phase += b.step;
            b.step *= b.rise;
            b.loud *= b.fade;
        }
        return sum;
    }
    float crackle() {
        float sum = 0;
        for (auto& c : cracks) {
            if (c.loud < .004f) {
                if (noise() > 1 - 5.f / rate) {
                    const float r = noise() * .5f + .5f;
                    c.loud = .25f + .75f * r * r;
                    c.fade = std::exp(-1.f / (rate * (.0012f + .006f * r)));
                }
                continue;
            }
            sum += noise() * c.loud;
            c.loud *= c.fade;
        }
        return sum;
    }
};
Voices g_voices;
}  // namespace

void hear(const Heard& now) {
    for (int k = 0; k < kKinds; ++k)
        for (int side = 0; side < 2; ++side) g_loud[k][side] = now.loud[k][side];
    g_echo = now.echo;
    g_size = now.size;
    ++g_news;
}

void silence() {
    hear({});  // Discard the old field even if no new picture follows the load.
    g_silence = true;
}

void mix(std::int16_t* stereo, std::size_t frames, std::uint32_t rate) {
    auto& v = g_voices;
    if (!frames || rate < 8000) return;
    if (g_silence.exchange(false) || v.rate != float(rate)) v.start(float(rate));
    static unsigned seen = 0;
    static float since = 1;
    if (const unsigned news = g_news; news != seen) seen = news, since = 0;
    else since += float(frames) / rate;
    const bool fresh = since < .25f, places = m3extras::get(m3extras::kPlaces) != 0, rooms = m3extras::get(m3extras::kEcho) != 0;

    std::array<std::array<float, 2>, kKinds> want{};
    float most = 0;
    for (int k = 0; k < kKinds; ++k)
        for (int side = 0; side < 2; ++side) {
            want[k][side] = fresh && places ? std::clamp(g_loud[k][side].load(), 0.f, 1.f) : 0.f;
            most = std::max({most, want[k][side], v.level[k][side]});
        }
    static const bool trace = std::getenv("M3_AMBIENCE_TRACE") != nullptr;  // test aid
    static std::size_t told = 0;
    if (trace && (told += frames) >= rate) {
        told = 0;
        std::fprintf(stderr, "[mother3:ambience] river %.2f %.2f fall %.2f %.2f fire %.2f %.2f echo %.2f size %.2f rate %u\n", v.level[0][0], v.level[0][1],
                     v.level[1][0], v.level[1][1], v.level[2][0], v.level[2][1], v.echo, v.size, unsigned(rate));
    }
    const float echo = fresh && rooms ? std::clamp(g_echo.load(), 0.f, 1.f) : 0.f;
    if (most < .0005f && echo <= 0 && v.echo < .0005f) return;  // the game's sound, untouched

    if (echo > 0) v.size = v.echo < .01f ? g_size.load() : v.size + (g_size - v.size) * .02f;
    const float r = v.rate, glide = corner(1.1f, r), quick = corner(6.f, r);
    const float c60 = corner(60, r), c150 = corner(150, r), c420 = corner(420, r), c1200 = corner(1200, r), c2600 = corner(2600, r), c4200 = corner(4200, r);
    static constexpr float base[4] = {.0297f, .0371f, .0411f, .0437f};
    std::array<std::size_t, 4> length;
    for (int i = 0; i < 4; ++i) length[i] = std::min(v.line[i].size() - 1, std::size_t(base[i] * (1 + 1.7f * v.size) * r));
    const float keep = .62f + .20f * v.size, dull = corner(2300 - 700 * v.size, r);
    const float wet = .55f * std::sqrt(1 - keep * keep);  // a held note grows no louder in a larger hall

    for (std::size_t n = 0; n < frames; ++n) {
        for (int k = 0; k < kKinds; ++k)
            for (int side = 0; side < 2; ++side) v.level[k][side] += (want[k][side] - v.level[k][side]) * glide;
        v.echo += (echo - v.echo) * quick;
        float out[2] = {float(stereo[2 * n]), float(stereo[2 * n + 1])};

        if (v.echo > .0005f) {
            float in = (out[0] + out[1]) * .25f;
            for (auto& s : v.smear) in = s(in);
            float back[4], sum = 0;
            for (int i = 0; i < 4; ++i) {
                auto& l = v.line[i];
                const std::size_t from = v.at[i] >= length[i] ? v.at[i] - length[i] : v.at[i] + l.size() - length[i];
                sum += back[i] = v.dull[i](l[from], dull);
            }
            for (int i = 0; i < 4; ++i) {
                v.line[i][v.at[i]] = in + (back[i] - sum * .5f) * keep;
                if (++v.at[i] == v.line[i].size()) v.at[i] = 0;
            }
            out[0] += (back[0] + back[2]) * v.echo * wet;
            out[1] += (back[1] + back[3]) * v.echo * wet;
        } else if (echo == 0 && v.echo > 0) {
            // Once the room has faded out, discard its tail before suspending
            // the delays. The outdoor voices can keep playing.
            v.echo = 0;
            v.dull = {};
            for (auto& l : v.line) std::fill(l.begin(), l.end(), 0.f);
            for (auto& s : v.smear) std::fill(s.held.begin(), s.held.end(), 0.f);
        }

        if (most >= .0005f) {
            v.breath += 2 * kPi * .23f / r;
            v.swell += 2 * kPi * .071f / r;
            if (v.breath > 2 * kPi) v.breath -= 2 * kPi;
            if (v.swell > 2 * kPi) v.swell -= 2 * kPi;
            const float slow = 1 + .16f * std::sin(v.breath) + .12f * std::sin(v.swell);
            const float drops = v.bubble(), snap = v.crackle();
            for (int side = 0; side < 2; ++side) {
                const float white = v.noise();
                // A river murmurs between its bubbles, a fall is broad and deep, a fire breathes and snaps.
                const float river = v.veil[side](v.hiss[side](white, c1200) - v.body[side](v.hiss[side].at, c420), c1200) * 2.9f * slow + drops * .24f;
                const float fall = v.mist[side](v.spray[side](white, c4200) - v.roar[side](v.spray[side].at, c150), c2600) * .95f + v.deep[side](white, c150) * 2.2f;
                const float fire = v.warm[side](v.ember[side](white, c420) - v.tick[side](v.ember[side].at, c60), c1200) * 1.5f * slow + snap * .34f;
                out[side] += 2100 * (river * v.level[kRiver][side] + fall * v.level[kFall][side] + fire * v.level[kFire][side]);
            }
        }
        for (int side = 0; side < 2; ++side) stereo[2 * n + side] = std::int16_t(std::lround(std::clamp(out[side], -32768.f, 32767.f)));
    }
}
}  // namespace m3ambience
