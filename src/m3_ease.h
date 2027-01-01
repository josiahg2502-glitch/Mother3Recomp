#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

// Easier on the eyes and hands: flashes held back, colors moved apart for those who see some of
// them alike, and the game played with one hand.
namespace m3ease {
constexpr int kAcross = 4, kDown = 3, kTiles = kAcross * kDown;
using Light = std::array<float, kTiles>;  // the mean brightness of each part of the picture, 0 to 255

// How much of the picture's light goes through. What becomes brighter does so over some frames, and
// what turns dark may do it at once, so nothing can flicker far.
class Calm {
    Light last{}, base{};  // as shown; before the frame of now
    std::uint64_t frame = 0;
    float steps = 1;
    bool known = false;

public:
    static constexpr float kTile = 16, kWhole = 6;  // brighter by this in a frame, a part and the whole
    static float mean(const Light& l) {
        float sum = 0;
        for (float v : l) sum += v;
        return sum / kTiles;
    }
    // Any number of pictures may belong to one frame of the game.
    float gain(const Light& now, std::uint64_t at) {
        if (!known || at < frame || at > frame + 60) base = now, known = true, steps = 1;
        else if (at != frame) base = last, steps = float(std::min<std::uint64_t>(at - frame, 4));
        frame = at;
        float g = 1;
        for (int i = 0; i < kTiles; ++i)
            if (now[i] > base[i] + kTile * steps) g = std::min(g, (base[i] + kTile * steps) / now[i]);
        if (const float m = mean(now), most = mean(base) + kWhole * steps; m > most) g = std::min(g, most / m);
        for (int i = 0; i < kTiles; ++i) last[i] = now[i] * g;
        return g;
    }
    void forget() { known = false; }
};

// The colors of a picture for eyes that see red, green or blue weakly: what they would miss goes to
// the colors they do tell apart. Grays stay as they are. In 256ths, rows red, green, blue.
std::array<int, 9> colors(int weak);  // 1 red, 2 green, 3 blue
// Every pixel through those colors, its light times gain / 256. From three bytes a pixel, or four.
void mix(const std::uint8_t* from, bool rgb, const std::array<int, 9>& m, int gain, std::uint32_t* to, std::size_t count);

// One hand on a controller or the keyboard.
struct Pad {
    bool l1 = false, l2 = false, l3 = false, back = false, r1 = false, r2 = false, y = false;
    float rx = 0, ry = 0;  // the right stick, -1 to 1
};
struct Board { bool up = false, down = false, left = false, right = false, a = false, b = false, start = false, map = false; };
std::uint16_t one_hand(std::uint16_t keys, int hand, const Pad& pad, const Board& board);  // active low; 1 left, 2 right

std::uint16_t keys(std::uint16_t physical);  // for the engine, with what is held now

// The finished picture as the player wants to see it, or the same one if there is nothing to do.
// rgb says whether it is RGB24; a new one is 0xAARRGGBB.
const std::uint8_t* see(const std::uint8_t* picture, bool rgb, unsigned width, unsigned height, std::uint64_t frame);
}  // namespace m3ease
