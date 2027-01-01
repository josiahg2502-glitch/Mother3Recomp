#pragma once
#include <cstdint>
#include <string>

#include "m3_words.h"
#include "runtime_arm.h"

// The names the game itself gives its places, as on its map and its saves.
namespace m3places {
inline std::string name(int map) {
    constexpr std::uint32_t kTexts = 0x08D1EE78;  // the first two of these texts: where each map's name is, and the names
    const auto entry = [](std::uint32_t i) { return kTexts + bus_read_u32(kTexts + 4 + 4 * i); };
    const std::uint32_t at = entry(1) + bus_read_u16(entry(0) + 2 * std::uint32_t(map));
    return m3words::name([](std::uint32_t a) -> std::uint32_t { return bus_read_u16(a); }, at, 40);
}
}  // namespace m3places
