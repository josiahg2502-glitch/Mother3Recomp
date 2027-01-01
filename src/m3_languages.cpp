#include "m3_languages.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string_view>
#include <unordered_map>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace m3languages {
const Language kAll[kCount] = {
    {"en", "English", "306fb8874533b0fd0796208faa8bed2db4ae77fb", "Tomato, Jeffman, Chewy, Lorenzooone"},
    {"ja", "\u65E5\u672C\u8A9E", "4f0f493e12c2a8c61b2d809af03f7abf87a85776", ""},
    {"es", "Espa\u00F1ol", "b875a277921ac81c3e06c5d2db930e52975aecec", "DanionelP, Jimmytrius"},
    {"pt", "Portugu\u00EAs (Brasil)", "330c62deaf9d285ce316e13a65feb784cec9030f", "EarthBound Brasil"},
    {"de", "Deutsch", "e4ae967fc261fbdafc82f77da2784bc169a97f65", "Madokamiiiiii"},
    {"it", "Italiano", "0a1883d5889b2e07a6fe266afb3625111d3e258a", "Lorenzooone, snifit"},
    {"ru", "\u0420\u0443\u0441\u0441\u043A\u0438\u0439", "894dece25954f8c2c395a36b27eab2b6c585d4cd", "ThatOneMeganium"},
    {"fr", "Fran\u00E7ais", "7e287108e6388c43d1a01ad7ef417ab8a527b740", "JumpmanFR, Anthiflo, Zeilk, Lostindark"},
};

namespace {
constexpr int kJapanese = 1;

struct Words { const char *english, *to[kCount - 1]; };
struct Pattern { const char *english, *to[kCount - 1][4]; };  // by number: one, few, many, other
#include "m3_ui_words.inc"
// The column of a language there.
constexpr int kColumn[kCount] = {-1, 0, 1, 2, 3, 4, 5, 6};

std::uint32_t crc32(const std::uint8_t* p, std::size_t n) {
    static const auto table = [] {
        std::vector<std::uint32_t> t(8 * 256);
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1;
            t[i] = c;
        }
        for (std::uint32_t i = 0; i < 256; ++i)
            for (int k = 1; k < 8; ++k) t[k * 256 + i] = t[(k - 1) * 256 + i] >> 8 ^ t[t[(k - 1) * 256 + i] & 255];
        return t;
    }();
    std::uint32_t c = ~0u;
    for (; n >= 8; n -= 8, p += 8) {
        std::uint32_t a, b;
        std::memcpy(&a, p, 4), std::memcpy(&b, p + 4, 4);
        a ^= c;
        c = table[7 * 256 + (a & 255)] ^ table[6 * 256 + (a >> 8 & 255)] ^ table[5 * 256 + (a >> 16 & 255)] ^ table[4 * 256 + (a >> 24)] ^
            table[3 * 256 + (b & 255)] ^ table[2 * 256 + (b >> 8 & 255)] ^ table[256 + (b >> 16 & 255)] ^ table[b >> 24];
    }
    for (; n; --n) c = table[(c ^ *p++) & 255] ^ c >> 8;
    return ~c;
}

std::filesystem::path patch_of(const std::string& dir, int language) {
    return std::filesystem::path(dir) / "assets" / "languages" / (std::string(kAll[language].code) + ".ups");
}

// Forward or back, whichever way `rom` fits. Both are of one size.
bool turn(const std::string& dir, int language, std::vector<std::uint8_t>& rom) {
    std::ifstream f(patch_of(dir, language), std::ios::binary);
    const std::vector<std::uint8_t> ups((std::istreambuf_iterator<char>(f)), {});
    if (ups.size() < 18 || std::memcmp(ups.data(), "UPS1", 4)) return false;
    const std::size_t end = ups.size() - 12;
    std::uint32_t sums[3];
    std::memcpy(sums, &ups[end], 12);
    if (crc32(ups.data(), ups.size() - 4) != sums[2]) return false;
    const std::uint32_t has = crc32(rom.data(), rom.size());
    if (has != sums[0] && has != sums[1]) return false;
    std::size_t at = 4;
    const auto number = [&] {
        std::uint64_t v = 0, shift = 1;
        while (at < end) {
            const std::uint8_t x = ups[at++];
            v += (x & 127) * shift;
            if (x & 128 || shift > 1ull << 40) break;
            shift <<= 7;
            v += shift;
        }
        return v;
    };
    if (number() != rom.size() || number() != rom.size()) return false;
    for (std::uint64_t to = 0; at < end;) {
        to += number();
        for (; at < end && ups[at]; ++at, ++to) {
            if (to >= rom.size()) return false;
            rom[std::size_t(to)] ^= ups[at];
        }
        ++at, ++to;
    }
    return crc32(rom.data(), rom.size()) == (has == sums[0] ? sums[1] : sums[0]);
}

int g_language = 0;
std::mutex g_lock;
std::unordered_map<std::string, std::string> g_now, g_before;

// Which form of a word goes with a number.
int form(int language, long long n) {
    n = n < 0 ? -n : n;
    if (!std::strcmp(kAll[language].code, "ru"))
        return n % 10 == 1 && n % 100 != 11 ? 0 : n % 10 >= 2 && n % 10 <= 4 && (n % 100 < 12 || n % 100 > 14) ? 1 : 2;
    if (!std::strcmp(kAll[language].code, "fr")) return n < 2 ? 0 : 3;
    return n == 1 ? 0 : 3;
}

// \1 on: a place for anything; \21 on: one for a number.
bool fits(const char* pattern, std::string_view words, std::string_view (&parts)[8]) {
    for (; *pattern; ++pattern) {
        const unsigned char c = static_cast<unsigned char>(*pattern);
        if (c >= 32 || c == '\n') {
            if (words.empty() || words[0] != *pattern) return false;
            words.remove_prefix(1);
            continue;
        }
        const bool number = c > 16;
        std::string_view& part = parts[(c & 15) - 1];
        if (number) {
            std::size_t n = 0;
            while (n < words.size() && ((words[n] >= '0' && words[n] <= '9') || (n && words[n] == '.'))) ++n;
            if (!n) return false;
            part = words.substr(0, n);
            words.remove_prefix(n);
            continue;
        }
        if (!pattern[1]) {
            part = words;
            return !words.empty();
        }
        for (std::size_t n = 1; n <= words.size(); ++n) {
            part = words.substr(0, n);
            const std::string_view mine = part;
            if (fits(pattern + 1, words.substr(n), parts)) { part = mine; return true; }
        }
        return false;
    }
    return words.empty();
}

std::string translated(std::string_view words, int depth) {
    const int column = kColumn[g_language];
    std::size_t from = 0, to = words.size();
    while (from < to && words[from] == ' ') ++from;
    while (to > from && words[to - 1] == ' ') --to;
    const std::string_view bare = words.substr(from, to - from);
    if (bare.size() < 2) return std::string(words);
    const auto framed = [&](const std::string& is) { return std::string(words.substr(0, from)) + is + std::string(words.substr(to)); };
    const auto* i = std::lower_bound(std::begin(kWords), std::end(kWords), bare, [](const Words& w, std::string_view v) { return std::string_view(w.english) < v; });
    if (i != std::end(kWords) && bare == i->english) return framed(i->to[column]);
    if (depth > 3) return std::string(words);
    // A whole line of hints first, then each of them; they stand far apart.
    const auto by_pattern = [&](bool line) {
        for (const Pattern& p : kPatterns) {
            std::string_view parts[8];
            if (line != (std::strstr(p.english, "   ") != nullptr) || !fits(p.english, bare, parts)) continue;
            int which = 3;
            for (const char* c = p.english; *c; ++c)
                if (static_cast<unsigned char>(*c) > 16 && static_cast<unsigned char>(*c) < 32) {
                    which = form(g_language, std::strtoll(std::string(parts[(*c & 15) - 1]).c_str(), nullptr, 10));
                    break;
                }
            std::string out;
            for (const char* c = p.to[column][which]; *c; ++c) {
                if (static_cast<unsigned char>(*c) >= 32 || *c == '\n') out += *c;
                else out += translated(parts[(*c & 15) - 1], depth + 1);
            }
            return out;
        }
        return std::string();
    };
    if (const std::size_t gap = bare.find("   "); gap != bare.npos) {
        if (const auto whole = by_pattern(true); !whole.empty()) return framed(whole);
        std::size_t next = gap;
        while (next < bare.size() && bare[next] == ' ') ++next;
        return framed(translated(bare.substr(0, gap), depth + 1) + std::string(bare.substr(gap, next - gap)) + translated(bare.substr(next), depth + 1));
    }
    if (const auto whole = by_pattern(false); !whole.empty()) return framed(whole);
    return std::string(words);
}
}  // namespace

int of(const std::string& sha1) {
    for (int i = 0; i < kCount; ++i) if (*kAll[i].sha1 && sha1 == kAll[i].sha1) return i;
    return kOwn;
}
int named(const std::string& code) {
    for (int i = 0; i < kCount; ++i) if (code == kAll[i].code) return i;
    return kOwn;
}
int of_system() {
#if defined(_WIN32)
    switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
        case LANG_JAPANESE: return named("ja");
        case LANG_SPANISH: return named("es");
        case LANG_PORTUGUESE: return named("pt");
        case LANG_GERMAN: return named("de");
        case LANG_ITALIAN: return named("it");
        case LANG_RUSSIAN: return named("ru");
        case LANG_FRENCH: return named("fr");
        default: break;
    }
#endif
    return 0;
}
bool packed(const std::string& dir, int language) {
    std::error_code ec;
    return language == kJapanese || (language >= 0 && *kAll[language].sha1 && std::filesystem::is_regular_file(patch_of(dir, language), ec));
}

std::vector<std::uint8_t> make(const std::string& dir, std::vector<std::uint8_t> rom, int from, int to) {
    if (from == kOwn || to == kOwn) return {};
    if (from == to) return rom;
    if (from != kJapanese && !turn(dir, from, rom)) return {};
    if (to != kJapanese && !turn(dir, to, rom)) return {};
    return rom;
}

void speak(int language) {
    const std::lock_guard hold(g_lock);
    g_language = std::max(language, 0);
    g_now.clear(), g_before.clear();
}
int spoken() { return g_language; }

const char* say(const char* english) {
    if (!g_language || !english || !*english) return english;
    const std::lock_guard hold(g_lock);
    if (const auto i = g_now.find(english); i != g_now.end()) return i->second.c_str();
    // Clocks run through many words. Those of the last while stay where they are.
    if (g_now.size() > 2000) g_before = std::move(g_now), g_now.clear();
    return g_now.emplace(english, translated(english, 0)).first->second.c_str();
}

std::string heading(int chapter, const std::string& place) {
    const std::string first = say(chapter ? "Chapter " + std::to_string(chapter) : std::string("Prologue"));
    return place.empty() ? first : first + (spoken() == kJapanese ? "\uFF1A" : spoken() == 7 ? " : " : ": ") + say(place);
}
const char* next_of_list() { return spoken() == kJapanese ? "\u3001" : ", "; }
const char* last_of_list() {
    static constexpr const char* kAnd[kCount] = {" and ", "\u3001", " y ", " e ", " und ", " e ", " \u0438 ", " et "};
    return kAnd[std::max(0, spoken())];
}
}  // namespace m3languages
