// The menus' words in each language, and one version of the game made from another.
#include "m3_languages.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>

static int failed = 0;
#define CHECK(x) do { if (!(x)) std::printf("line %d: %s\n", __LINE__, #x), ++failed; } while (0)

static std::uint32_t crc(const std::vector<std::uint8_t>& d) {
    std::uint32_t c = ~0u;
    for (const auto b : d) {
        c ^= b;
        for (int i = 0; i < 8; ++i) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0);
    }
    return ~c;
}
static void word(std::vector<std::uint8_t>& to, std::uint32_t v) { for (int i = 0; i < 4; ++i) to.push_back(std::uint8_t(v >> 8 * i)); }

int main() {
    using namespace m3languages;
    const auto is = [](const char* code, const char* english, const char* expected) {
        speak(named(code));
        const std::string got = say(english);
        if (got != expected) std::printf("%s: '%s' is '%s', not '%s'\n", code, english, got.c_str(), expected), ++failed;
    };
    for (int i = 0; i < kCount; ++i) CHECK(named(kAll[i].code) == i && of(kAll[i].sha1) == i);
    CHECK(named("xx") == kOwn && of("") == kOwn);

    is("en", "Settings", "Settings");
    is("de", "Settings", "Optionen");
    is("de", "  Settings ", "  Optionen ");
    is("fr", "Load state", "Charger");
    is("de", "Nobody wrote this", "Nobody wrote this");  // the game's own lines stay as they are
    is("de", "", "");
    is("es", "Slot 3 - Empty", "Ranura 3 - Vac\u00EDa");
    is("fr", "L Repeat: on    R Show all", "L R\u00E9p\u00E9ter : oui    R Tout voir");
    speak(named("ru"));
    std::set<std::string> forms;
    for (const char* days : {"Last played 2 days ago", "Last played 5 days ago", "Last played 21 days ago"}) {
        const std::string one = say(days);
        CHECK(one != days);
        forms.insert(one.substr(one.find_last_of("0123456789") + 1));
    }
    CHECK(forms.size() == 3);  // two, five and twenty-one take three forms
    speak(named("fr"));
    CHECK(heading(2, "Osohe") == "Chapitre 2 : Osohe");
    speak(kOwn);
    CHECK(std::string(say("Settings")) == "Settings" && heading(0, "") == "Prologue");

    // Two bytes change. A patch works in both directions, so German can become Japanese and then Spanish.
    const auto dir = std::filesystem::temp_directory_path() / "m3_languages_test";
    std::filesystem::create_directories(dir / "assets/languages");
    std::vector<std::uint8_t> ja(64), de, es;
    for (int i = 0; i < 64; ++i) ja[std::size_t(i)] = std::uint8_t(i);
    de = es = ja, de[3] ^= 0x55, es[10] ^= 0x0F;
    const auto patch = [&](const char* code, const std::vector<std::uint8_t>& to, int at, int change) {
        std::vector<std::uint8_t> p{'U', 'P', 'S', '1', 64 | 128, 64 | 128, std::uint8_t(at | 128), std::uint8_t(change), 0};
        word(p, crc(ja)), word(p, crc(to)), word(p, crc(p));
        std::ofstream(dir / "assets/languages" / (std::string(code) + ".ups"), std::ios::binary).write(reinterpret_cast<const char*>(p.data()), std::streamsize(p.size()));
    };
    patch("de", de, 3, 0x55), patch("es", es, 10, 0x0F);
    const std::string where = dir.string();
    const int J = named("ja"), D = named("de"), E = named("es");
    CHECK(packed(where, D) && packed(where, J) && !packed(where, named("fr")));
    CHECK(make(where, ja, J, D) == de);
    CHECK(make(where, de, D, J) == ja);
    CHECK(make(where, de, D, E) == es);
    CHECK(make(where, es, D, E).empty());             // not what it is said to be
    CHECK(make(where, ja, J, named("fr")).empty());   // no patch
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::printf(failed ? "%d failed\n" : "all languages speak\n", failed);
    return failed != 0;
}
