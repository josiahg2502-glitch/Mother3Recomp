#include "m3_languages.h"
#include "m3_recap.h"

#include <cstring>
#include <algorithm>
#include <array>
#include <ctime>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "m3_bonus.h"
#include "m3_chapter.h"
#include "m3_extras.h"
#include "m3_log.h"
#include "m3_looks.h"
#include "m3_page.h"
#include "m3_places.h"
#include "runtime_arm.h"

namespace m3recap {
namespace {
using namespace m3page;
constexpr std::uint32_t kGame = 0x02005C00;
constexpr std::uint32_t kMap = kGame + 0x67AC;
constexpr std::uint32_t kScript = kGame + 0x9480;  // its three low bits: a script has the game in hand
constexpr std::uint32_t kPart = 0x02004848;        // the part of the game last asked for; 8 is a fight
constexpr std::uint32_t kFigures = 0x0200C450;     // who each figure is; the party comes first
constexpr std::int64_t kDay = 24 * 60 * 60;

// What has happened by the end of each chapter, and only of those that are over. A number in
// braces is somebody's name, as the player gave it.
constexpr std::array<const char*, 8> kTold = {
    "{8}, {3} and {5} spent some days with Alec in the mountains.",
    "Fire took the forest, and {8} did not come home. {5} set out to avenge her and has not been seen since.",
    "{15}, Wess and {11} went into Osohe Castle for its treasure. {15} and the treasure disappeared.",
    "Fassad had the monkey {18} sell Happy Boxes in Tazmily, until {11} and Wess set him free.",
    "Three years later, {3} and {9} went looking for {15} and found him at Club Titiboo.",
    "{3}, {9}, {11} and {15} climbed the Thunder Tower, and its lightning is over.",
    "{3} and {9} came through a field of sunflowers.",
    "{3} and his friends searched the islands for the Seven Needles.",
};

std::filesystem::path g_file;
std::int64_t g_last = 0;  // when it was played last, before today
bool g_due = false, g_played = false;
int g_free = 0, g_frames = 0;

m3chapter::Point point() {
    return m3chapter::at([](std::uint32_t a) { return bus_read_u8(0x02000000 + a); });
}
std::string told(const char* words) {
    std::string out;
    for (const char* c = words; *c; ++c) {
        if (*c != '{') { out += *c; continue; }
        unsigned id = 0;
        while (*++c != '}') id = id * 10 + unsigned(*c - '0');
        out += m3log::name_of(id);
    }
    return out;
}
void keep_time() {
    if (g_played && !g_file.empty()) std::ofstream(g_file, std::ios::binary) << std::int64_t(std::time(nullptr)) << '\n';
}

class Recap final : public Page {
    std::string title, with, ago;
    std::vector<std::string> before;
    std::vector<m3log::Line> said;

    // Puts words on the sheet within a width; only counts lines without a pen.
    static float wrapped(const Pen& p, float x, float y, float wide, float size, gbarecomp::OverlayColor c, const std::string& words, bool show) {
        std::string line;
        constexpr float step = m3looks::kRule;
        for (std::size_t at = 0; at < words.size();) {
            const std::size_t to = std::min(words.find(' ', at), words.size());
            std::string word = words.substr(at, to - at), longer = line.empty() ? word : line + ' ' + word;
            // Japanese has hardly any spaces: a line may end after any letter, but none begins with what closes a sentence.
            if (p.width(word.c_str(), size) > wide) {
                const auto next = [&](std::size_t i) { do ++i; while (i < longer.size() && (longer[i] & 0xC0) == 0x80); return i; };
                std::size_t cut = 0, last = 0;
                for (std::size_t i = next(0); i <= longer.size() && p.width(longer.substr(0, i).c_str(), size) <= wide; i = next(i)) {
                    last = cut ? cut : i;
                    cut = i;
                    if (i == longer.size()) break;
                }
                static constexpr const char* closing[] = {"\u3001", "\u3002", "\uFF01", "\uFF1F", "\u300D", "\u30FC", "\u30FB", "\u2026"};
                for (const char* c : closing) if (!longer.compare(cut, std::strlen(c), c)) { cut = last; break; }
                if (cut && cut < longer.size()) {
                    if (show) p.text(x, y, size, c, longer.substr(0, cut).c_str());
                    y += step;
                    line.clear();
                    word = longer = longer.substr(longer[cut] == ' ' ? cut + 1 : cut);
                    if (p.width(word.c_str(), size) > wide) return wrapped(p, x, y, wide, size, c, to < words.size() ? word + words.substr(to) : word, show);
                }
            }
            if (!line.empty() && p.width(longer.c_str(), size) > wide) {
                if (show) p.text(x, y, size, c, line.c_str());
                y += step;
                line = word;
            } else line = longer;
            at = to + 1;
        }
        if (show) p.text(x, y, size, c, line.c_str());
        return y + step;
    }

public:
    void open() override {
        const auto now = point();
        const int map = bus_read_u16(kMap), lent = m3bonus::lent_map();
        const std::string place = m3places::name(map ? map : lent);
        title = m3languages::heading(now.chapter, place);
        std::vector<std::string> names;
        for (std::uint32_t i = 0; i < 5; ++i)
            if (const unsigned id = bus_read_u16(kFigures + 0xD0 * i); id && id < 0x100)
                if (auto n = m3log::name_of(id); !n.empty()) names.push_back(std::move(n));
        if (!map && lent)
            for (std::uint32_t i = 0; i < 4; ++i)
                if (const unsigned who = bus_read_u8(0x02004860 + i); who && who < 16) names.push_back(m3log::name_in_party(who));
        if (!map) m3bonus::village();
        with.clear();
        for (std::size_t i = 0; i < names.size(); ++i) with += (!i ? "" : i + 1 == names.size() ? m3languages::last_of_list() : m3languages::next_of_list()) + names[i];
        ago.clear();
        if (g_last) {
            const auto days = (std::int64_t(std::time(nullptr)) - g_last) / kDay;
            ago = days < 1 ? "Last played less than a day ago" : days == 1 ? "Last played a day ago" : "Last played " + std::to_string(days) + " days ago";
        }
        before.clear();
        for (int c = std::max(0, now.chapter - 3); c < now.chapter; ++c) before.push_back(told(m3languages::say(kTold[std::size_t(c)])));
        const auto& all = m3log::lines();
        said.assign(all.end() - std::ptrdiff_t(std::min<std::size_t>(4, all.size())), all.end());
        for (auto& l : said) std::replace(l.words.begin(), l.words.end(), '\n', ' ');
    }
    void frame(std::uint16_t pressed) override {
        if (pressed & (A | B | Start)) close();
    }
    void draw(const Pen& p) const override {
        using gbarecomp::OverlayAlign;
        constexpr float kLeft = 46, kWide = 236, kLine = m3looks::kRule, kFoot = 24.6f + 15 * kLine;
        const auto& [kPaper, kRim, kInk, kDim, kHot, kShade] = m3looks::kNotes;
        p.dim(130);
        p.unveil();
        m3looks::notebook(p, 28, 5, 262, 169);
        p.text(kLeft, 9, 10, kInk, "Where was I?");
        if (!ago.empty()) p.text(kLeft + kWide, 11, 7, kDim, ago.c_str(), OverlayAlign::Right);
        p.text(kLeft, 23.2f, 9.5f, kHot, title.c_str());
        // Every line of it stands on one of the sheet.
        float y = 24.6f + kLine;
        if (!with.empty()) y = wrapped(p, kLeft, y, kWide, 7.5f, kInk, with, true);
        const auto head = [&](const char* words) {
            if (y + 7 * kLine < kFoot) y += kLine;
            p.text(kLeft, y, 7.5f, kRim, words);
            p.box(kLeft, y + 7.2f, p.width(words, 7.5f), .8f, kRim, .4f);
            y += kLine;
        };
        if (!before.empty()) {
            head("What happened before");
            for (const auto& b : before) y = wrapped(p, kLeft, y, kWide, 7.5f, kInk, b, true);
        }
        if (!said.empty()) {
            // As much of the last words as there is room for.
            const auto tall = [&](const m3log::Line& l) { return (l.who.empty() ? 0.f : kLine) + wrapped(p, 0, 0, kWide - 8, 7.5f, kInk, l.words, false); };
            std::size_t first = said.size();
            for (float room = kFoot - y - (y + 7 * kLine < kFoot ? 2 : 1) * kLine; first && (room -= tall(said[first - 1])) >= 0;) --first;
            if (first < said.size()) {
                head("What was said last");
                for (; first < said.size(); ++first) {
                    const auto& l = said[first];
                    if (!l.who.empty()) p.text(kLeft, y, 7.5f, kHot, l.who.c_str()), y += kLine;
                    // Nobody says what stands on a sign or happens by itself.
                    y = wrapped(p, l.who.empty() ? kLeft : kLeft + 8, y, kWide - 8, 7.5f, kInk, l.words, true);
                }
            }
        }
        p.text(kLeft, kFoot + .4f, 7, kDim, "A Go on");
    }
} g_recap;
}  // namespace

void start(std::filesystem::path file) {
    g_file = std::move(file);
    std::ifstream(g_file) >> g_last;
    g_due = true;
}

void tick() {
    if (shown() || aside()) return;
    const bool walks = bus_read_u8(kPart) != 8 && !(bus_read_u8(kScript) & 7) && bus_read_u16(kMap);
    g_free = walks ? g_free + 1 : 0;
    if (g_free < 60) return;
    g_played = true;
    if (++g_frames % (60 * 60 * 5) == 0) keep_time();
    if (!std::exchange(g_due, false) || !g_last) return;
    const int when = m3extras::get(m3extras::kRecap);
    const auto away = std::int64_t(std::time(nullptr)) - g_last;
    // A game that has just begun has nothing to look back on.
    if (when == 2 || (when == 1 && away >= 3 * kDay)) if (point().chapter > 0) show(&g_recap);
}

void finish() { keep_time(); }
void open() { show(&g_recap); }
}  // namespace m3recap
