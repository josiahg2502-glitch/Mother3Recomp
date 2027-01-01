#include "m3_languages.h"
#include "m3_log.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <system_error>
#include <utility>
#include <vector>

#include "m3_bonus.h"
#include "m3_chapter.h"
#include "m3_extras.h"
#include "m3_looks.h"
#include "m3_page.h"
#include "m3_places.h"
#include "m3_words.h"
#include "runtime_arm.h"

namespace m3log {
namespace {
using namespace m3page;
constexpr std::uint32_t kGame = 0x02005C00;
constexpr std::uint32_t kMap = kGame + 0x67AC;
constexpr std::uint32_t kSpeaker = kGame + 0x8452;  // the figure whose name stands on the window's tab, or -1
constexpr std::uint32_t kFigures = 0x0200C450;      // who each figure is
constexpr std::uint32_t kWindow = 0x02016028;       // the message window
constexpr std::uint32_t kText = kWindow + 0x3A94;   // the message with all names in place
constexpr std::uint32_t kSource = kWindow + 0x3688; // where it comes from
constexpr std::uint32_t kBusy = kWindow + 0x4B18;   // bit 0: a message goes on
constexpr std::uint32_t kPart = 0x02004848;         // 8 is a fight
constexpr int kDebugRoom = 893;
constexpr std::size_t kMost = 3000;

std::filesystem::path g_file;
std::deque<Line> g_lines;
std::uint32_t g_source = 0;
bool g_busy = true;

std::uint32_t half(std::uint32_t at) { return bus_read_u16(at); }

}  // namespace

std::string name_of(unsigned id) {
    constexpr std::uint32_t kTexts = 0x08D1EE78, kGiven = 0x08CDB8BC;
    if (id == 8) return m3words::name(half, 0x02004EE2);
    if (id >= 5 && id <= 7) return m3words::name(half, 0x02004EF2);
    const auto text = [&](std::uint32_t list, unsigned n) {
        const std::uint32_t at = kTexts + bus_read_u32(kTexts + 4 + 4 * list);
        return m3words::name(half, at + 4 + 2 * n * bus_read_u16(at));
    };
    if (id >= 0x100) return id <= 0x26B ? text(7, id - 0x100) : std::string();
    for (std::uint32_t i = 0; i < 64; i += 2) {
        const unsigned who = bus_read_u16(kGiven + 2 * i);
        if (who == 0xFFFF) break;
        if (who == id) return m3words::name(half, 0x02004112 + 0x6C * bus_read_u16(kGiven + 2 * i + 2));
    }
    return text(5, id);
}

std::string name_in_party(unsigned who) { return m3words::name(half, 0x02004112 + 0x6C * who); }

namespace {
std::string speaker() {
    const int figure = std::int16_t(bus_read_u16(kSpeaker));
    if (figure < 0 || figure > 63) return {};
    const unsigned id = bus_read_u16(kFigures + 0xD0 * std::uint32_t(figure));
    return id && id < 0xFFFF ? name_of(id) : std::string();
}

std::string packed(const Line& l) {
    std::string words = l.words;
    std::replace(words.begin(), words.end(), '\n', '|');
    return std::to_string(l.when) + '\t' + std::to_string(l.chapter) + '\t' + std::to_string(l.map) + '\t' + l.who + '\t' + words + '\n';
}
bool unpacked(const std::string& row, Line& l) {
    std::size_t at[4], from = 0;
    for (auto& a : at) {
        if ((a = row.find('\t', from)) == std::string::npos) return false;
        from = a + 1;
    }
    l.when = std::strtoll(row.c_str(), nullptr, 10);
    l.chapter = std::atoi(row.c_str() + at[0] + 1);
    l.map = std::atoi(row.c_str() + at[1] + 1);
    l.who = row.substr(at[2] + 1, at[3] - at[2] - 1);
    l.words = row.substr(at[3] + 1);
    if (!l.words.empty() && l.words.back() == '\r') l.words.pop_back();
    std::replace(l.words.begin(), l.words.end(), '|', '\n');
    return l.map && !l.words.empty();
}

class Log final : public Page {
    struct Row {
        enum Kind { Words, Said, Who, Place, Gap } kind;  // Words: nobody's, from a sign or of what happens
        std::string text;
    };
    static constexpr int kRows = 15;
    std::vector<Row> rows;
    int top = 0;

    int last() const { return std::max(0, int(rows.size()) - kRows); }

public:
    void open() override {
        if (!bus_read_u16(kMap)) m3bonus::village();
        rows.clear();
        int chapter = -1;
        std::string place, who;
        for (const auto& l : g_lines) {
            const std::string here = m3places::name(l.map);
            if (l.chapter != chapter || (here != place && !here.empty())) {
                chapter = l.chapter;
                if (!here.empty()) place = here;
                who.clear();
                if (!rows.empty()) rows.push_back({Row::Gap, {}});
                rows.push_back({Row::Place, m3languages::heading(chapter, place)});
            }
            if (l.who != who || l.who.empty()) {
                if (rows.back().kind <= Row::Said) rows.push_back({Row::Gap, {}});
                if (!l.who.empty()) rows.push_back({Row::Who, l.who});
                who = l.who;
            }
            for (std::size_t from = 0; from <= l.words.size();) {
                const std::size_t to = std::min(l.words.find('\n', from), l.words.size());
                rows.push_back({l.who.empty() ? Row::Words : Row::Said, l.words.substr(from, to - from)});
                from = to + 1;
            }
        }
        top = last();
    }
    void frame(std::uint16_t pressed) override {
        if (pressed & (B | A)) return close();
        if (pressed & Up) --top;
        if (pressed & Down) ++top;
        if (pressed & (Left | L)) top -= kRows - 2;
        if (pressed & (Right | R)) top += kRows - 2;
        // From one place to the one before it.
        if (pressed & Select)
            for (--top; top > 0 && rows[std::size_t(top)].kind != Row::Place;) --top;
        top = std::clamp(top, 0, last());
    }
    void draw(const Pen& p) const override {
        using gbarecomp::OverlayAlign;
        const auto& [kPaper, kRim, kInk, kDim, kHot, kShade] = m3looks::kBoard;
        p.dim(130);
        p.unveil();
        if (rows.empty()) {
            m3looks::board(p, 54, 62, 212, 54);
            p.text(160, 71, 11, kInk, "Past dialogue", OverlayAlign::Center);
            p.text(160, 87, 8, kInk, "From now on, what is said is kept here as you hear it.", OverlayAlign::Center);
            p.text(160, 100, 7, kDim, "B Leave", OverlayAlign::Center);
            return;
        }
        m3looks::board(p, 36, 7, 248, 166);
        p.text(160, 9.5f, 10, kRim, "Past dialogue", OverlayAlign::Center);
        for (int i = 0; i < kRows && top + i < int(rows.size()); ++i) {
            const Row& r = rows[std::size_t(top + i)];
            const float y = 24 + 9.2f * float(i);
            if (r.kind == Row::Place) p.box(40, y - .4f, 232, 9.2f, kShade, 2), p.text(44, y, 7.5f, kInk, r.text.c_str());
            else if (r.kind == Row::Who) p.text(44, y, 8, kHot, r.text.c_str());
            else p.text(r.kind == Row::Said ? 52 : 44, y, 8, kInk, r.text.c_str());
        }
        const float count = float(rows.size());
        if (count > kRows) {
            p.box(277, 24, 2, 136, kShade, 1);
            const float tall = std::max(6.f, 136 * kRows / count);
            p.box(277, 24 + (136 - tall) * float(top) / float(last()), 2, tall, kDim, 1);
        }
        p.text(44, 162.5f, 7, kDim, "Up, Down Read    L, R Turn a page    SELECT Place before    B Leave");
    }
} g_log;
}  // namespace

void start(std::filesystem::path file) {
    g_file = std::move(file);
    g_lines.clear();
    std::size_t read = 0;
    {
        std::ifstream f(g_file, std::ios::binary);
        std::string row;
        for (Line l; std::getline(f, row); ++read)
            if (unpacked(row, l)) {
                g_lines.push_back(l);
                if (g_lines.size() > kMost) g_lines.pop_front();
            }
    }
    if (read < 2 * kMost) return;  // now and then the oldest go
    auto part = g_file;
    part += ".part";
    std::ofstream f(part, std::ios::binary);
    for (const auto& l : g_lines) f << packed(l);
    f.close();
    std::error_code e;
    if (f) std::filesystem::rename(part, g_file, e);
    if (!f || e) std::filesystem::remove(part, e);
}

void tick() {
    if (aside() || g_file.empty()) return;
    const bool busy = bus_read_u8(kBusy) & 1 && bus_read_u8(kPart) != 8;
    const std::uint32_t source = bus_read_u32(kSource);
    const bool fresh = busy && (!g_busy || source != g_source);
    g_busy = busy;
    g_source = source;
    if (!fresh || !m3extras::get(m3extras::kLog)) return;
    Line l;
    l.map = bus_read_u16(kMap);
    if (!l.map || l.map == kDebugRoom) return;  // without a place: the screens before the story use the same memory
    for (const auto& words : m3words::lines(half, kText)) l.words += (l.words.empty() ? "" : "\n") + words;
    if (l.words.empty()) return;
    l.when = std::int64_t(std::time(nullptr));
    l.chapter = m3chapter::at([](std::uint32_t a) { return bus_read_u8(0x02000000 + a); }).chapter;
    l.who = speaker();
    // Asked again, somebody says the same.
    if (!g_lines.empty() && g_lines.back().words == l.words && g_lines.back().who == l.who) return;
    std::ofstream(g_file, std::ios::binary | std::ios::app) << packed(l);
    g_lines.push_back(std::move(l));
    if (g_lines.size() > kMost) g_lines.pop_front();
}

void state_loaded() { g_busy = true, g_source = bus_read_u32(kSource); }

void open() { show(&g_log); }
const std::deque<Line>& lines() { return g_lines; }
}  // namespace m3log
