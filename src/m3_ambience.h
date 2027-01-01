#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

// Sound with a place: running water, waterfalls and fires are heard from where they are on the
// map, and caves and halls answer the game's own sound with a light echo.
namespace m3ambience {
enum Kind { kRiver, kFall, kFire, kKinds };
struct Heard {
    std::array<std::array<float, 2>, kKinds> loud{};  // left and right, 0 to 1
    float echo = 0;                                   // how much the room answers, 0 to 1
    float size = 0;                                   // 0 a chamber, 1 a cathedral
};
// The view tells once per picture what can be heard. Without news everything fades.
void hear(const Heard& now);
// The game's sound on its way to the player, stereo.
void mix(std::int16_t* stereo, std::size_t frames, std::uint32_t rate);
void silence();  // at once, as after loading a state
}  // namespace m3ambience
