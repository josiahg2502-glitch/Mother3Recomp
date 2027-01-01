#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <vector>

// Writes a picture as a PNG file, with nothing but this header: filtered rows, then copies from up to
// 32 KB back in the fixed code of the format.
namespace m3png {
using Bytes = std::vector<std::uint8_t>;

namespace detail {
inline std::uint32_t crc(const std::uint8_t* p, std::size_t n) {
    static const auto table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0u);
            t[i] = c;
        }
        return t;
    }();
    std::uint32_t c = ~0u;
    while (n--) c = table[(c ^ *p++) & 255] ^ c >> 8;
    return ~c;
}
struct Bits {
    Bytes& out;
    std::uint64_t held = 0;
    int count = 0;
    void put(std::uint32_t v, int n) {
        held |= std::uint64_t(v) << count;
        for (count += n; count >= 8; count -= 8, held >>= 8) out.push_back(std::uint8_t(held));
    }
    void code(std::uint32_t v, int n) {  // codes go in from their highest bit
        std::uint32_t turned = 0;
        for (int i = 0; i < n; ++i) turned |= (v >> i & 1) << (n - 1 - i);
        put(turned, n);
    }
    void symbol(int s) {
        if (s < 144) code(0x30 + s, 8);
        else if (s < 256) code(0x190 + s - 144, 9);
        else if (s < 280) code(s - 256, 7);
        else code(0xC0 + s - 280, 8);
    }
    void copy(int length, int back) {
        // Four codes for every number of further bits, twice as many places each time.
        int extra = 0, l = length - 3;
        if (length == 258) symbol(285);
        else {
            while (l >> extra >= 8) ++extra;
            symbol(extra ? 257 + 4 * extra + (l >> extra) : 257 + l);
            put(l & ((1 << extra) - 1), extra);
        }
        int d = back - 1, more = 0;
        while (d >> more >= 4) ++more;
        code(std::uint32_t(more ? 2 * more + (d >> more) : d), 5);
        put(d & ((1 << more) - 1), more);
    }
};
}  // namespace detail

inline Bytes deflate(const Bytes& in) {
    Bytes out;
    out.reserve(in.size() / 6 + 64);
    detail::Bits bits{out};
    bits.put(1, 1);
    bits.put(1, 2);
    std::vector<std::uint32_t> last(1 << 16, 0);
    std::size_t at = 0;
    const std::size_t size = in.size();
    while (at < size) {
        int length = 0;
        std::size_t back = 0;
        if (at + 4 <= size) {
            const std::uint32_t four = in[at] | in[at + 1] << 8 | in[at + 2] << 16 | std::uint32_t(in[at + 3]) << 24;
            std::uint32_t& seen = last[four * 2654435761u >> 16];
            if (seen && at - (seen - 1) <= 32768) {
                const std::size_t from = seen - 1;
                const int most = int(std::min<std::size_t>(258, size - at));
                while (length < most && in[from + std::size_t(length)] == in[at + std::size_t(length)]) ++length;
                back = at - from;
            }
            seen = std::uint32_t(at + 1);
        }
        if (length >= 4) bits.copy(length, int(back)), at += std::size_t(length);
        else bits.symbol(in[at++]);
    }
    bits.symbol(256);
    if (bits.count) bits.put(0, 8 - bits.count);
    return out;
}

// pixel: 0x??RRGGBB, row by row.
inline Bytes encode(const std::uint32_t* pixel, int w, int h) {
    const std::size_t row = std::size_t(w) * 3;
    Bytes raw, before(row), now(row), tried(row), best(row);
    raw.reserve((row + 1) * std::size_t(h));
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x, ++pixel)
            for (int c = 0; c < 3; ++c) now[std::size_t(3 * x + c)] = std::uint8_t(*pixel >> (16 - 8 * c));
        // The filter that leaves the least: from the left, from above, or from both.
        std::uint64_t least = ~0ull;
        std::uint8_t which = 0;
        for (const std::uint8_t f : {2, 1, 4}) {
            std::uint64_t sum = 0;
            for (std::size_t i = 0; i < row; ++i) {
                const int a = i >= 3 ? now[i - 3] : 0, b = before[i], c = i >= 3 ? before[i - 3] : 0;
                int guess = f == 1 ? a : b;
                if (f == 4) {
                    const int p = a + b - c, pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
                    guess = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
                }
                tried[i] = std::uint8_t(now[i] - guess);
                sum += tried[i] < 128 ? tried[i] : 256 - tried[i];
            }
            if (sum < least) least = sum, which = f, best.swap(tried);
        }
        raw.push_back(which);
        raw.insert(raw.end(), best.begin(), best.end());
        before.swap(now);
    }
    Bytes out{0x89, 'P', 'N', 'G', 13, 10, 26, 10};
    const auto word = [](Bytes& to, std::uint32_t v) {
        for (int s = 24; s >= 0; s -= 8) to.push_back(std::uint8_t(v >> s));
    };
    const auto chunk = [&](const char* name, const Bytes& data) {
        word(out, std::uint32_t(data.size()));
        const std::size_t from = out.size();
        out.insert(out.end(), name, name + 4);
        out.insert(out.end(), data.begin(), data.end());
        word(out, detail::crc(out.data() + from, out.size() - from));
    };
    Bytes head;
    word(head, std::uint32_t(w));
    word(head, std::uint32_t(h));
    head.insert(head.end(), {8, 2, 0, 0, 0});
    chunk("IHDR", head);
    Bytes body{0x78, 0x01};
    const Bytes packed = deflate(raw);
    body.insert(body.end(), packed.begin(), packed.end());
    std::uint32_t a = 1, b = 0;
    for (const std::uint8_t v : raw) {
        a += v;
        if (a >= 65521) a -= 65521;
        b += a;
        if (b >= 65521) b -= 65521;
    }
    word(body, b << 16 | a);
    chunk("IDAT", body);
    chunk("IEND", {});
    return out;
}
}  // namespace m3png
