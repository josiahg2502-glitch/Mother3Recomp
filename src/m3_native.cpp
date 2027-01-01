#include "m3_native.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

#include "gba_bus.h"
#include "runtime_arm.h"
#include "runtime_bus_bridge.h"

#if defined(MOTHER3_NATIVE_SPANS)
extern const std::uint32_t kNativeSpans[];
extern const unsigned kNativeSpanWords;
#else
static const std::uint32_t kNativeSpans[1] = {};
static const unsigned kNativeSpanWords = 0;
#endif

namespace m3native {
namespace {
constexpr std::uint32_t kCart = 0x08000000, kRam = 0x03000000, kRamSize = 0x8000;
// One byte per halfword of the cartridge: 1 where every routine that holds it matches.
std::vector<std::uint8_t> g_cart;
// Routines copied to RAM match only while their bytes are there.
struct Copied {
    std::uint32_t at, size;
    std::vector<std::uint8_t> bytes;
};
std::vector<Copied> g_copied;
std::array<std::int16_t, kRamSize / 2> g_ram;  // halfword -> first of g_copied, -1: none
std::vector<int> g_next;                       // the other ranges of the same routine, -1: no more

std::uint32_t crc32(std::uint32_t crc, const std::uint8_t* data, std::size_t size) {
    static const auto table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    crc = ~crc;
    while (size--) crc = table[(crc ^ *data++) & 255] ^ (crc >> 8);
    return ~crc;
}

int filter(std::uint32_t pc, int) {
    if (pc >= kCart) {
        const std::size_t at = (pc - kCart) >> 1;
        return at < g_cart.size() && g_cart[at] == 1;
    }
    if (pc < kRam || pc >= kRam + kRamSize) return 0;
    auto* bus = gbarecomp::active_bus();
    int i = g_ram[(pc - kRam) >> 1];
    if (!bus || i < 0) return 0;
    for (; i >= 0; i = g_next[i]) {
        const Copied& c = g_copied[i];
        if (std::memcmp(bus->iwram_ptr() + (c.at - kRam), c.bytes.data(), c.size) != 0) return 0;
    }
    return 1;
}

struct Routine {
    const std::uint32_t *range, *jump;  // {address, cartridge offset, bytes}; numbers of routines
    std::uint32_t ranges, jumps;
    bool same;
};

// Every routine, and whether the cartridge still holds it and all it enters directly.
std::vector<Routine> compare(const std::uint8_t* rom, std::size_t size) {
    std::vector<Routine> all;
    if (kNativeSpanWords) all.reserve(kNativeSpans[0]);
    for (unsigned i = 1; i < kNativeSpanWords;) {
        const std::uint32_t ranges = kNativeSpans[i], jumps = kNativeSpans[i + 1], want = kNativeSpans[i + 2];
        const std::uint32_t* range = &kNativeSpans[i + 3];
        std::uint32_t crc = 0;
        bool same = ranges > 0;
        for (std::uint32_t n = 0; n < ranges && same; ++n) {
            same = std::size_t(range[3 * n + 1]) + range[3 * n + 2] <= size;
            if (same) crc = crc32(crc, rom + range[3 * n + 1], range[3 * n + 2]);
        }
        all.push_back({range, range + 3 * ranges, ranges, jumps, same && crc == want});
        i += 3 + 3 * ranges + jumps;
    }
    for (bool changed = true; std::exchange(changed, false);)
        for (Routine& r : all)
            if (r.same && std::any_of(r.jump, r.jump + r.jumps, [&](std::uint32_t to) { return !all[to].same; }))
                changed = true, r.same = false;
    return all;
}
}  // namespace

bool attach(const std::uint8_t* rom, std::size_t size) {
    g_cart.assign(size / 2, 0);
    g_copied.clear();
    g_next.clear();
    g_ram.fill(-1);
    const auto all = compare(rom, size);
    const std::size_t same = std::count_if(all.begin(), all.end(), [](const Routine& r) { return r.same; });
    for (const Routine& r : all) {
        int first = -1;
        for (std::uint32_t n = 0; n < r.ranges; ++n) {
            const std::uint32_t at = r.range[3 * n], from = r.range[3 * n + 1], bytes = r.range[3 * n + 2];
            if (at >= kCart) {
                // A halfword may belong to several routines; one that differs spoils it.
                for (std::uint32_t h = (at - kCart) / 2; h < (at - kCart + bytes) / 2 && h < g_cart.size(); ++h)
                    g_cart[h] = r.same && g_cart[h] != 2 ? 1 : 2;
            } else if (r.same && at >= kRam && at + bytes <= kRam + kRamSize) {
                const int i = int(g_copied.size());
                g_copied.push_back({at, bytes, {rom + from, rom + from + bytes}});
                g_next.push_back(first);
                first = i;
            }
        }
        for (int i = first; i >= 0; i = g_next[i])
            std::fill_n(g_ram.begin() + (g_copied[i].at - kRam) / 2, g_copied[i].size / 2, std::int16_t(first));
    }
    std::fprintf(stderr, "[mother3:native] %zu of %zu routines are the same as in this build's cartridge\n", same, all.size());
    if (all.empty() || same < all.size() / 2) return false;
    g_runtime_native_filter = &filter;
    return true;
}

bool same_engine(const std::uint8_t* rom, std::size_t size) {
    if (!rom || size != 0x2000000 || std::memcmp(rom + 0xAC, "A3UJ", 4) != 0) return false;
    // The tables of maps, their sheets, palettes and characters, as long as in every known version.
    constexpr std::uint32_t tables[][2] = {{0xF9003C, 3000}, {0xD3B4E0, 3000}, {0x104D9CC, 1000}, {0xF3C344, 700},
                                           {0x1A442A4, 1000}, {0x14383E4, 1001}, {0x1A41548, 365}};
    for (const auto& t : tables) {
        std::uint32_t entries;
        std::memcpy(&entries, rom + t[0], 4);
        if (entries != t[1]) return false;
    }
    const auto all = compare(rom, size);
    return std::size_t(std::count_if(all.begin(), all.end(), [](const Routine& r) { return r.same; })) > all.size() * 4 / 5;
}
}  // namespace m3native
