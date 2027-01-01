#pragma once
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <map>

// The score of a combo practice: a round is a few attacks, and a long combo is worth much more
// than the same hits in short ones.
namespace m3score {
inline constexpr int kAttacks = 8, kHits = 16;

struct Round {
    std::array<int, kAttacks> hits{};
    int attacks = 0;  // begun
    int since = 0;    // frames since the last hit

    // A strike of the running attack, in the order of its hits; `first` begins a new attack.
    void hit(bool first) {
        since = 0;
        if (first && attacks < kAttacks) ++attacks;
        if (attacks && hits[size_t(attacks - 1)] < kHits) ++hits[size_t(attacks - 1)];
    }
    static int worth(int hits) { return 5 * hits * (hits + 1) + (hits >= kHits ? 640 : 0); }  // 10 for the first, 20 for the second...
    int score() const {
        int sum = 0;
        for (const int n : hits) sum += worth(n);
        return sum;
    }
    int longest() const { return *std::max_element(hits.begin(), hits.end()); }
};

struct Best { int score = 0, hits = 0; };

// The best of each foe, one line each: its number, the score, the longest combo.
struct Table {
    std::filesystem::path path;
    std::map<int, Best> best;

    void load(std::filesystem::path from) {
        path = std::move(from);
        best.clear();
        std::ifstream in(path);
        for (int foe, score, hits; in >> foe >> score >> hits;)
            if (foe >= 0 && foe < 256 && score >= 0 && score <= kAttacks * Round::worth(kHits) && hits >= 0 && hits <= kHits) best[foe] = {score, hits};
    }
    // Returns whether the score is a new best.
    bool add(int foe, const Round& r) {
        Best& b = best[foe];
        const bool more = r.score() > b.score;
        if (!more && r.longest() <= b.hits) return false;
        b = {std::max(b.score, r.score()), std::max(b.hits, r.longest())};
        // Written beside it first, so a cut never costs the old ones.
        auto part = path;
        part += ".part";
        {
            std::ofstream out(part);
            for (const auto& [id, one] : best) out << id << ' ' << one.score << ' ' << one.hits << '\n';
            if (!out.flush()) return more;
        }
        std::error_code failed;
        std::filesystem::rename(part, path, failed);
        return more;
    }
};
}  // namespace m3score
