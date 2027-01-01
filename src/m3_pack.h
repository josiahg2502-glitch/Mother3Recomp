#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <vector>

// A small byte packer for kept moments of the game: runs of bytes as they are, then copies from
// up to 64 KB back. Quick rather than tight; a machine state shrinks to about a sixth.
namespace m3pack {
using Bytes = std::vector<std::uint8_t>;

namespace detail {
inline void number(Bytes& out, std::size_t n) {
    for (; n >= 128; n >>= 7) out.push_back(std::uint8_t(n | 128));
    out.push_back(std::uint8_t(n));
}
inline std::uint32_t sum(std::span<const std::uint8_t> bytes) {
    std::uint32_t h = 2166136261u;
    for (const std::uint8_t b : bytes) h = (h ^ b) * 16777619u;
    return h;
}
}  // namespace detail

inline Bytes pack(std::span<const std::uint8_t> in) {
    constexpr std::size_t kLeast = 6;
    Bytes out;
    detail::number(out, in.size());
    std::vector<std::uint32_t> last(1 << 15, 0);  // where these four bytes were last, plus one
    std::size_t at = 0, plain = 0;
    const auto put = [&](std::size_t length, std::size_t back) {
        detail::number(out, at - plain);
        out.insert(out.end(), in.begin() + std::ptrdiff_t(plain), in.begin() + std::ptrdiff_t(at));
        detail::number(out, length);
        if (length) detail::number(out, back);
    };
    while (at + kLeast <= in.size()) {
        std::uint32_t four;
        std::memcpy(&four, in.data() + at, 4);
        std::uint32_t& seen = last[four * 2654435761u >> 17];
        const std::size_t from = seen;
        seen = std::uint32_t(at + 1);
        std::size_t n = 0;
        if (from && at - (from - 1) < 65536)
            while (at + n < in.size() && in[from - 1 + n] == in[at + n]) ++n;
        if (n < kLeast) {
            ++at;
            continue;
        }
        put(n, at - (from - 1));
        at += n;
        plain = at;
    }
    at = in.size();
    put(0, 0);
    const std::uint32_t sum = detail::sum(in);
    for (int shift = 0; shift < 32; shift += 8) out.push_back(std::uint8_t(sum >> shift));
    return out;
}

// Nothing when the bytes are damaged.
inline std::optional<Bytes> unpack(std::span<const std::uint8_t> in) {
    std::size_t at = 0;
    bool good = true;
    const auto number = [&] {
        std::size_t n = 0;
        for (int shift = 0; shift < 35; shift += 7) {
            if (at >= in.size()) break;
            const std::uint8_t b = in[at++];
            n |= std::size_t(b & 127) << shift;
            if (b < 128) return n;
        }
        good = false;
        return std::size_t(0);
    };
    const std::size_t size = number();
    if (!good || size > (std::size_t(1) << 26)) return std::nullopt;
    Bytes out;
    out.reserve(size);
    for (;;) {
        const std::size_t plain = number();
        if (!good || plain > in.size() - at || plain > size - out.size()) return std::nullopt;
        out.insert(out.end(), in.begin() + std::ptrdiff_t(at), in.begin() + std::ptrdiff_t(at + plain));
        at += plain;
        const std::size_t length = number();
        if (!length) break;
        const std::size_t back = number();
        if (!good || !back || back > out.size() || length > size - out.size()) return std::nullopt;
        for (std::size_t i = 0; i < length; ++i) out.push_back(out[out.size() - back]);
    }
    if (!good || out.size() != size || in.size() - at < 4) return std::nullopt;
    std::uint32_t sum = 0;
    for (int shift = 0; shift < 32; shift += 8) sum |= std::uint32_t(in[at++]) << shift;
    if (sum != detail::sum(out)) return std::nullopt;
    return out;
}
}  // namespace m3pack
