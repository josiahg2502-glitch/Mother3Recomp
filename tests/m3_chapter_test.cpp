#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <map>
#include "m3_chapter.h"
#include "staging.hpp"

static int failed = 0;
static void check(bool ok, const char* what) {
    if (!ok) std::printf("FAILED: %s\n", what), ++failed;
}

int main() {
    // As the game's own test room leaves them: every chapter that is over reads 255.
    const auto point = [](std::map<std::uint32_t, int> ram) {
        return m3chapter::at([&](std::uint32_t at) { const auto i = ram.find(at); return i == ram.end() ? 0 : i->second; });
    };
    check(point({}).chapter == 0, "a new game stands in the prologue");
    check(point({{0x4BE1, 1}}).chapter == 0, "the prologue is part of chapter 1");
    check(point({{0x4BE1, 2}}).chapter == 1, "the knock at the door opens chapter 1");
    check(point({{0x4BE1, 255}, {0x4BE2, 12}}).chapter == 2, "chapter 2");
    check(point({{0x4BE1, 255}, {0x4BE2, 255}, {0x4BE3, 255}, {0x4BE4, 45}}).chapter == 4, "chapter 4");
    check(point({{0x4BE4, 255}, {0x4BF5, 16}}).chapter == 5, "chapter 5 counts further on");
    const auto last = point({{0x4BE4, 255}, {0x4BF5, 255}, {0x4BF7, 255}, {0x4BF8, 50}});
    check(last.chapter == 8 && last.step == 50, "chapter 8");

    check(staging::of(2, 0, true, false) == staging::Set{}, "Tazmily keeps still when its setting is off");
    check(!(staging::of(2, 0, true, true) == staging::of(2, 8, true, true)), "Tazmily changes with the chapters");
    check(staging::of(130, 1, false, true) == staging::Set{}, "scene light is off when its setting is off");
    check(!(staging::of(130, 1, true, true) == staging::Set{}), "the church is set by hand");
    check(staging::of(2, 99, true, true) == staging::Set{}, "an unknown chapter changes nothing");
    if (!failed) std::printf("OK\n");
    return failed != 0;
}
