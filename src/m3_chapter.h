#pragma once
#include <cstdint>

// How far the story is. The game counts the steps of every chapter in a byte of its own: chapter 1
// from 1 on (that is the prologue, the knock at Flint's door comes at 2), and 255 once it is over.
namespace m3chapter {
// In EWRAM, one byte per chapter; those of chapters 5 to 8 lie one row further on.
inline constexpr std::uint32_t steps(int chapter) { return (chapter < 5 ? 0x4BE0u : 0x4BF0u) + std::uint32_t(chapter); }
struct Point {
    int chapter = 0;  // 0 the prologue, 1 to 8
    int step = 0;
};
template <class Read>  // offset in EWRAM -> byte
Point at(const Read& read) {
    for (int c = 8; c > 0; --c)
        if (const int step = int(read(steps(c)))) return {c == 1 && step < 2 ? 0 : c, step};
    return {};
}
}  // namespace m3chapter
