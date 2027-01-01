// Kept moments: packed and unpacked they are the same, and damaged ones are refused.
#include "m3_pack.h"

#include <cstdio>
#include <cstdlib>

namespace {
void check(bool ok, const char* label) {
    if (!ok) {
        std::fprintf(stderr, "Failed pack check: %s\n", label);
        std::exit(1);
    }
}
std::uint32_t g_seed = 1;
std::uint32_t any() { return g_seed = g_seed * 1664525u + 1013904223u, g_seed >> 8; }
}  // namespace

int main() {
    using m3pack::Bytes;
    std::vector<Bytes> all{{}, {7}, Bytes(5, 1), Bytes(6, 1), Bytes(300000, 0)};
    Bytes noise(70000), mixed;
    for (auto& b : noise) b = std::uint8_t(any());
    while (mixed.size() < 400000) {
        const std::uint8_t b = std::uint8_t(any());
        const bool run = any() & 1;
        for (std::uint32_t n = any() % 200; n--;) mixed.push_back(run ? b : std::uint8_t(any() % 5));
    }
    all.push_back(noise);
    all.push_back(mixed);
    for (const auto& bytes : all) {
        const auto back = m3pack::unpack(m3pack::pack(bytes));
        check(back && *back == bytes, "the same again");
    }
    check(m3pack::pack(all[4]).size() < 64, "an empty stretch takes no room");

    const Bytes good = m3pack::pack(mixed);
    for (int i = 0; i < 400; ++i) {
        Bytes bad = good;
        bad[any() % bad.size()] ^= std::uint8_t(1 + any() % 255);
        check(!m3pack::unpack(bad), "a changed byte is noticed");
        bad = good;
        bad.resize(any() % good.size());
        check(!m3pack::unpack(bad), "a cut one is noticed");
        for (auto& b : bad) b = std::uint8_t(any());
        check(!m3pack::unpack(bad), "noise is refused");
    }
    std::puts("m3_pack_test: passed");
}
