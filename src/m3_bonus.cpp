#include "m3_bonus.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "gba_bus.h"
#include "m3_chapter.h"
#include "m3_gallery.h"
#include "m3_log.h"
#include "m3_looks.h"
#include "m3_mouse.h"
#include "m3_music.h"
#include "m3_page.h"
#include "m3_recap.h"
#include "m3_rush.h"
#include "m3_theater.h"
#include "m3_words.h"
#include "runtime_arm.h"
#include "runtime_bus_bridge.h"
#include "snapshot.h"
#ifdef _WIN32
#include "m3_making.h"
#endif

namespace m3bonus {
namespace {
using namespace m3page;
using gbarecomp::OverlayAlign;
using gbarecomp::OverlayColor;
using Bytes = std::vector<std::uint8_t>;

// What a saved game knows of the party, its goods, the foes met and the chapters, in EWRAM.
constexpr std::size_t kPeople = 0x4110, kParty = 0x4860, kEnd = 0x508C;
constexpr std::uint32_t kMap = 0x0200C3AC;
constexpr std::size_t kPersonSize = 0x6C, kPeopleSize = 0x738;

struct Story {
    Bytes bytes;  // from kPeople to kEnd
    int map = 0;
    std::pair<int, int> far{-1, 0};
    std::uint8_t at(std::size_t a) const { return bytes[a - kPeople]; }
    bool whole() {
        const int who = at(kParty);
        if (!who || who > 15) return false;
        const auto hp = kPeople + kPersonSize * std::size_t(who) + 0x20;
        if (!(at(hp) | at(hp + 1) | at(hp + 2) | at(hp + 3))) return false;
        const auto p = m3chapter::at([this](std::uint32_t a) { return at(a); });
        far = {p.chapter, p.step};
        return true;
    }
};
std::filesystem::path g_states;
int g_lent_map = 0;

Bytes read(const std::filesystem::path& path) {
    std::ifstream f(path, std::ios::binary);
    return Bytes(std::istreambuf_iterator<char>(f), {});
}
// Both files of the cartridge, each kept twice, with the same mark before every part.
std::vector<Story> of_cartridge(const Bytes& d) {
    constexpr std::uint8_t kMark[4] = {2, 0, 0x4D, 0x33};
    const auto marked = [&](std::size_t o) { return o + 0x1000 <= d.size() && !std::memcmp(&d[o], kMark, 4); };
    std::vector<Story> out;
    for (std::size_t file = 0; file < 2; ++file) {
        const std::size_t head = marked(0) ? 0 : 0x1000, body = (file ? 0xA000 : 0x4000) + (marked(file ? 0xA000 : 0x4000) ? 0 : 0x3000);
        if (!marked(head) || !marked(body)) continue;
        Story s;
        s.map = d[head + 0x12 + 0x64 * file] | d[head + 0x13 + 0x64 * file] << 8;
        if (!s.map) continue;
        s.bytes.assign(kEnd - kPeople, 0);
        std::copy_n(&d[body + 8], kEnd - kParty, s.bytes.begin() + std::ptrdiff_t(kParty - kPeople));
        std::copy_n(&d[body + 8 + kEnd - kParty], kPeopleSize, s.bytes.begin());
        out.push_back(std::move(s));
    }
    return out;
}
// The CPU's return stack varies in size. Walk the snapshot sections without
// restoring anything. Work memory starts at the beginning of BUS0.
bool of_state(const Bytes& d, Story& s) {
    if (d.size() < 52 || std::memcmp(d.data(), "GBAS", 4)) return false;
    gbarecomp::debug::SnapshotReader r(d.data() + 4, d.size() - 4);
    const auto version = r.u32();
    if (version != 2 && version != gbarecomp::debug::kSnapshotVersion) return false;
    r.skip(40);  // ROM identity
    const auto count = r.u32();
    const std::uint8_t* memory = nullptr;
    for (std::uint32_t i = 0; i < count; ++i) {
        if (r.remaining() < 8) return false;
        char tag[4];
        r.bytes(tag, sizeof(tag));
        const auto size = r.u32();
        if (size > r.remaining()) return false;
        if (!std::memcmp(tag, "BUS0", 4)) {
            if (memory || size < 0x40000) return false;
            memory = d.data() + (d.size() - r.remaining());
        }
        r.skip(size);
    }
    if (!memory || r.remaining()) return false;
    s.bytes.assign(memory + kPeople, memory + kEnd);
    s.map = memory[0xC3AC] | memory[0xC3AD] << 8;
    return s.map != 0;
}
const Story* furthest() {
    static Story best;
    best = {};
    const auto take = [](Story s) { if (s.whole() && s.far > best.far) best = std::move(s); };
    if (const auto* bus = gbarecomp::active_bus())
        for (auto& s : of_cartridge(bus->save().flash_bytes())) take(std::move(s));
    for (int slot = 0; slot <= 10; ++slot)
        if (Story s; of_state(read(g_states / (slot ? "state" + std::to_string(slot) : "autosave")), s)) take(std::move(s));
    return best.bytes.empty() ? nullptr : &best;
}
// Only for as long as a page is open: closing it brings the title back just as it was.
void lend() {
    g_lent_map = 0;
    if (bus_read_u8(0x02000000 + kParty)) return;
    const Story* s = furthest();
    if (!s) return;
    for (std::size_t a = kPeople; a < kEnd; ++a) bus_write_u8(std::uint32_t(0x02000000 + a), s->at(a));
    g_lent_map = s->map;
}

struct Item {
    const char *name, *about;
    void (*open)();
    bool needs_party;
};
constexpr Item kItems[] = {
    {"Music Room", "Every song by chapter, and the beat of the battle songs.", &m3music::open, false},
    {"Scene Theater", "The scenes you have seen, played again by the game.", &m3theater::open, false},
    {"Battle Memory", "Every foe you have met, from the front and behind.", &m3gallery::open, true},
    {"Boss Rush", "The story's great fights in a row, against the clock.", &m3rush::open, true},
    {"Combo Practice", "Hit to the beat of a sleeping foe's song.", &m3gallery::open_practice, true},
#ifdef _WIN32
    {"Making-of", "The original beside the remaster: places and people.", &m3making::open, false},
#endif
    {"Where was I?", "The chapter, what happened before and what was said last.", &m3recap::open, true},
    {"Past Dialogue", "What has been said so far, to read again.", &m3log::open, false},
};
constexpr int kCount = int(std::size(kItems)), kAcross = 4;

int g_next = -1;     // the extra that opens once this page is gone
bool g_back = false; // and this page after that one
bool g_ask = false, g_early = false;  // wanted from the opening window; the logos are still to come
int g_at = 0;

struct Bonus final : Page {
    bool party = false, playing = false;
    int refused = 0;
    void open() override {
        party = bus_read_u8(0x02000000 + kParty) != 0;
        playing = bus_read_u16(kMap) != 0;
        refused = 0;
        if (!playing) village();
    }
    bool ready(int i) const { return party || !kItems[i].needs_party; }
    void frame(std::uint16_t pressed) override {
        if (refused) --refused;
        if (pressed & B) return close();
        if (pressed & Right) g_at = (g_at + 1) % kCount;
        if (pressed & Left) g_at = (g_at + kCount - 1) % kCount;
        if (pressed & (Up | Down)) {
            const int other = g_at < kAcross ? g_at + kAcross : g_at - kAcross;
            g_at = std::min(other, kCount - 1);
        }
        if (pressed & (A | Start)) {
            if (!ready(g_at)) return void(refused = 40);
            g_next = g_at;
            close();
        }
    }
    // Every card is a little of the page it opens.
    static void card(const Pen& p, int i, float x, float y, float w, float h) {
        using namespace m3looks;
        const float mid = x + w / 2, name_at = y + h - 13;
        const auto name = [&](OverlayColor c, float shift = 0, float up = 0) { p.fit(mid + shift, name_at - up, 8, w - 12 - 2 * shift, c, kItems[i].name, OverlayAlign::Center); };
        const auto opens = kItems[i].open;
        if (opens == &m3music::open) {
            club(p, x, y, w, h);
            p.dot(mid, y + 22, 14, {16, 12, 22, 255});
            for (float r : {12.f, 10.f, 8.f}) p.ring(mid, y + 22, r, .4f, {92, 80, 116, 255});
            p.dot(mid, y + 22, 5, kClub.rim);
            p.dot(mid, y + 22, 1, {16, 12, 22, 255});
            p.line(mid + 19, y + 8, mid + 15, y + 22, 1.2f, {206, 204, 220, 255});
            p.line(mid + 15, y + 22, mid + 9, y + 27, 1.2f, {206, 204, 220, 255});
            name(kClub.hot);
        } else if (opens == &m3theater::open) {
            film(p, x, y, w, h);
            p.box(mid - 20, y + 9, 40, 24, {206, 214, 226, 255}, .8f);
            p.box(mid - 18.8f, y + 10.2f, 37.6f, 21.6f, {42, 64, 82, 255});
            for (float r = 0; r < 12; r += .5f) p.box(mid - 4, y + 15 + r, 10 * (1 - std::abs(r - 5.75f) / 6), .6f, {244, 236, 220, 255});
            name(kFilm.hot);
        } else if (opens == &m3gallery::open) {
            guide(p, x + 4, y + 4, w - 8, h - 8);
            for (float k : {-9.f, 0.f, 9.f})
                for (float t = 0; t < 1; t += .04f)
                    p.dot(mid + k + 5 - 10 * t, y + 11 + 22 * t, .5f + 1.3f * std::sin(3.1416f * t), kGuide.hot);
            name(kGuide.ink, 0, 2);
        } else if (opens == &m3rush::open) {
            iron(p, x + 2, y + 2, w - 4, h - 4);
            constexpr float kDown = 22;  // a stopwatch
            p.box(mid - 2, y + kDown - 14, 4, 4, {206, 200, 190, 255}, .8f);
            p.dot(mid, y + kDown, 11, {206, 200, 190, 255});
            p.dot(mid, y + kDown, 9.2f, {34, 30, 36, 255});
            for (int k = 0; k < 12; ++k) {
                const float a = .5236f * float(k);
                p.line(mid + 7.2f * std::sin(a), y + kDown - 7.2f * std::cos(a), mid + 8.5f * std::sin(a), y + kDown - 8.5f * std::cos(a), .7f, {156, 150, 156, 255});
            }
            p.line(mid, y + kDown, mid + 4.6f, y + kDown - 4.6f, 1.2f, kIron.hot);
            p.dot(mid, y + kDown, 1.3f, kIron.hot);
            name(kIron.hot, 0, 3.4f);
        } else if (opens == &m3gallery::open_practice) {
            club(p, x, y, w, h);
            // A heart's beat, and a hit on each.
            constexpr float kBeat[][2] = {{-28, 24}, {-20, 24}, {-16, 20}, {-12, 24}, {-9, 26}, {-5, 10}, {0, 35}, {4, 24}, {10, 24}, {14, 20}, {18, 24}, {28, 24}};
            for (std::size_t k = 1; k < std::size(kBeat); ++k)
                p.line(mid + kBeat[k - 1][0], y + kBeat[k - 1][1], mid + kBeat[k][0], y + kBeat[k][1], 1.4f, {84, 214, 255, 255});
            p.dot(mid - 5, y + 10, 2.6f, {255, 222, 92, 255});
            name({84, 214, 255, 255});
        } else if (opens == &m3recap::open) {
            notebook(p, x + 2, y, w - 4, h - 3);
            p.text(mid + 4, y + 5, 27, kNotes.hot, "?", OverlayAlign::Center);
            name(kNotes.ink, 5);
        } else if (opens == &m3log::open) {
            board(p, x + 9, y + 5, w - 18, h - 10);
            p.box(mid - 16, y + 12, 32, 17, kBoard.ink, 5);
            p.line(mid - 8, y + 28, mid - 11, y + 34, 2.2f, kBoard.ink);
            p.line(mid - 6, y + 28, mid - 11, y + 34, 2.2f, kBoard.ink);
            for (float k : {-8.f, 0.f, 8.f}) p.dot(mid + k, y + 20.5f, 1.8f, kBoard.paper);
            p.fit(mid, name_at - 1, 7.5f, w - 24, kBoard.ink, kItems[i].name, OverlayAlign::Center);
        } else {
            // A house on the drawing board.
            p.box(x, y, w, h, {20, 54, 104, 255}, 1);
            for (float a = x + 7; a < x + w; a += 7) p.line(a, y, a, y + h, .25f, {110, 156, 210, 90});
            for (float b = y + 7; b < y + h; b += 7) p.line(x, b, x + w, b, .25f, {110, 156, 210, 90});
            p.frame(x + 2, y + 2, w - 4, h - 4, 0, .6f, kPlans.rim);
            const OverlayColor c = kPlans.ink;
            p.frame(mid - 14, y + 19, 28, 16, 0, .9f, c);
            p.line(mid - 18, y + 20, mid, y + 7, .9f, c), p.line(mid, y + 7, mid + 18, y + 20, .9f, c);
            p.frame(mid - 3, y + 25, 6, 10, 0, .7f, c);
            p.frame(mid - 11, y + 23, 5, 5, 0, .6f, c), p.frame(mid + 6, y + 23, 5, 5, 0, .6f, c);
            p.line(mid + 23, y + 7, mid + 23, y + 35, .5f, kPlans.rim);
            for (float b : {y + 7, y + 35}) p.line(mid + 21, b, mid + 25, b, .5f, kPlans.rim);
            name(kPlans.hot);
        }
    }
    void draw(const Pen& p) const override {
        p.dim(70);
        constexpr float kWide = 68, kHigh = 54, kGap = 8, kLeft = (320 - kAcross * kWide - (kAcross - 1) * kGap) / 2, kTop = 30;
        const auto where = [&](int i) { return std::pair{kLeft + float(i % kAcross) * (kWide + kGap), kTop + float(i / kAcross) * (kHigh + kGap)}; };
        p.box(98, 5, 124, 20, {16, 14, 28, 214}, 4);
        p.text(160.6f, 7.1f, 14, {0, 0, 0, 150}, "Bonus Features", OverlayAlign::Center);
        p.text(160, 6.4f, 14, {255, 246, 226, 255}, "Bonus Features", OverlayAlign::Center);
        for (int i = 0; i < kCount; ++i) {
            const auto [x, y] = where(i);
            card(p, i, x, y, kWide, kHigh);
            if (i != g_at) p.box(x - 3, y - 3, kWide + 6, kHigh + 6, {12, 12, 26, std::uint8_t(ready(i) ? 84 : 170)}, 3);
        }
        const auto [x, y] = where(g_at);
        if (!ready(g_at)) p.box(x - 3, y - 3, kWide + 6, kHigh + 6, {12, 12, 26, 120}, 3);
        p.frame(x - 4.6f, y - 4.6f, kWide + 9.2f, kHigh + 9.2f, 4, 2.6f, {20, 16, 30, 200});
        p.frame(x - 4.2f, y - 4.2f, kWide + 8.4f, kHigh + 8.4f, 4, 1.6f, {255, 238, 170, 255});
        p.box(20, 151, 280, 23, {16, 14, 28, 214}, 4);
        const bool no = !ready(g_at);
        p.fit(160, 153.5f, 8.5f, 268, no && refused ? OverlayColor{255, 170, 140, 255} : OverlayColor{248, 242, 232, 255},
              no ? "This one needs a saved game. Save once, and it is open." : kItems[g_at].about, OverlayAlign::Center);
        p.text(160, 164, 7, {176, 172, 190, 255}, no ? "B To the title" : playing ? "A Open    B Back to the game" : "A Open    B To the title", OverlayAlign::Center);
        p.unveil();
    }
} g_page;

// The menu during the game. Its last choice put the console to sleep, which means nothing here: it opens
// this page instead, under a name and a picture of its own.
constexpr std::uint32_t kRow = 0x02027995, kRowWaits = 0x020281E1, kRowAt = 0x020281EB;
constexpr int kSleeps = 4;
bool g_holding = false, g_pressed = false, g_kept_back = false;

// A star in place of its two Z: ten wide, eight high.
constexpr int kStar[8] = {0b0000110000, 0b0001111000, 0b1111111111, 0b0111111110, 0b0011111100, 0b0111111110, 0b0111001110, 0b0100000010};
constexpr bool star(int x, int y) { return unsigned(x) < 10 && unsigned(y) < 8 && kStar[y] >> (9 - x) & 1; }
// The gray picture is unpacked anew whenever the menu opens: two tiles side by side, and others where a party
// has no PSI yet. The star begins at a column of the first and everything up to the frame is paper.
struct Gray { std::uint32_t tile[2]; int from, last; std::uint32_t was[16]; };
constexpr Gray kGrays[] = {
    {{0x12F, 0x130}, 5, 15, {0x66664777, 0x66664777, 0x66664777, 0x66664777, 0x66664777, 0x44664777, 0x46664777, 0x44664777,
                             0x66666666, 0x66444466, 0x66646666, 0x66664666, 0x66444466, 0x66666664, 0x66666666, 0x66666664}},
    {{0x11D, 0x145}, 0, 10, {0x66666666, 0x44466666, 0x46666666, 0x64666666, 0x44466666, 0x66664446, 0x66666466, 0x66664446,
                             0x77774666, 0x77774664, 0x77774666, 0x77774666, 0x77774664, 0x77774666, 0x77774666, 0x77774666}},
};
void gray() {
    for (const Gray& g : kGrays) {
        const auto at = [&](int i) { return 0x06008000 + 32 * g.tile[i / 8] + 4 * std::uint32_t(i % 8); };
        int same = 0;
        while (same < 16 && bus_read_u32(at(same)) == g.was[same]) ++same;
        if (same < 16) continue;
        for (int i = 0; i < 16; ++i) {
            std::uint32_t row = g.was[i];
            for (int x = std::max(g.from, i / 8 * 8); x <= std::min(g.last, i / 8 * 8 + 7); ++x)
                row = (row & ~(15u << 4 * (x % 8))) | (star(x - g.from, i % 8) ? 4u : 6u) << 4 * (x % 8);
            bus_write_u32(at(i), row);
        }
    }
}
// The bright one is a sprite, kept as it is.
void bright(std::uint8_t* rom) {
    const auto at = [&](int x, int y) -> std::uint8_t& { return rom[0x1AF5B80 + 32 * (y / 8 * 4 + x / 8) + 4 * (y % 8) + x % 8 / 2]; };
    int lines = 0, paper = 0;
    for (int y = 7; y < 17; ++y) for (int x = 3; x < 15; ++x) {
        const int c = at(x, y) >> 4 * (x & 1) & 15;
        lines += c == 1, paper += c == 7;
    }
    if (lines != 17 || paper != 103) return;
    for (int y = 7; y < 17; ++y) for (int x = 3; x < 15; ++x) {
        auto& two = at(x, y);
        two = std::uint8_t((two & (x & 1 ? 0x0F : 0xF0)) | (star(x - 4, y - 8) ? 1 : 7) << 4 * (x & 1));
    }
}
// Its name. A longer one stands where the game asked whether to sleep.
void rename(std::uint8_t* rom, const std::string& to) {
    const auto at = [&](std::size_t a) { return unsigned(rom[a] | rom[a + 1] << 8); };
    const auto put = [&](std::size_t a, unsigned v) { rom[a] = std::uint8_t(v), rom[a + 1] = std::uint8_t(v >> 8); };
    const auto reads = [&](std::size_t a) {
        std::string s;
        for (int i = 0; i < 40 && at(a) != 0xFFFF; ++i, a += 2) s += m3words::letter(at(a));
        return s;
    };
    const auto encoded = [](std::string words) {
        std::vector<unsigned> out;
        while (!words.empty()) {
            unsigned n = 0;
            const auto& all = m3words::alphabet;
            while (n < all.size() && (all[n].empty() || words.rfind(all[n], 0))) ++n;
            if (n >= all.size()) return std::vector<unsigned>();
            out.push_back(n);
            words.erase(0, all[n].size());
        }
        return out;
    };
    const auto name = encoded(to);
    if (name.empty()) return;
    const auto write = [&](std::size_t a) { for (const unsigned c : name) put(a, c), a += 2; put(a, 0xFFFF); };
    if (m3words::japanese) {
        constexpr std::size_t kWord = 0x1AFD8B0;
        if (name.size() <= 4 && reads(kWord) == "\u30B9\u30EA\u30FC\u30D7") write(kWord);
        return;
    }
    for (const std::size_t psi : {std::size_t(0xD07F32), std::size_t(0xD07F22)}) {
        const std::size_t base = psi + 12, asks = at(psi - 14);
        const std::string is = reads(base + at(psi));
        if ((is != "PSI" && is != "\u041F\u0421\u0418") || at(psi - 12) < asks + 2 * name.size() + 2) continue;
        write(base + asks);
        put(psi + 4, unsigned(asks));
        return;
    }
}
void menu_keys(std::uint16_t keys) {
    const bool pressed = !(keys & A), fresh = pressed && !std::exchange(g_pressed, pressed);
    if (!pressed) g_holding = false;
    if (shown()) return;
    const bool ours = bus_read_u8(kRow) == 1 && bus_read_u8(kRowWaits) == 2 && bus_read_u8(kRowAt) == kSleeps;
    if (ours && fresh) g_holding = true, show(&g_page);
    // The game never hears of A there, or it might ask about sleeping before this is looked at.
    if (stand_in_keys && (ours || g_holding)) stand_in_keys(g_holding ? 0x3FF : keys | A), g_kept_back = true;
    else if (std::exchange(g_kept_back, false) && stand_in_keys) stand_in_keys(-1);
}

// The title's own menu: ours is the line after its last one.
enum class Line { Theirs, Ours, Letting } g_line = Line::Theirs;
int g_lines = 0, g_lit = -1, g_fresh = 0, g_give = 0;
std::uint16_t g_was = 0x3FF, g_given = 0;

void title_keys(std::uint16_t keys) {
    const std::uint16_t down = std::uint16_t(~keys & 0x3FF), pressed = std::uint16_t(down & g_was);
    g_was = keys;
    if (g_fresh) --g_fresh;
    if (shown() || g_next >= 0 || g_back) {
        // Only a page opened from the extra title line keeps that line lit.
        g_fresh = g_line == Line::Ours ? 30 : 0;
        return;
    }
    if (!g_fresh) {
        if (std::exchange(g_line, Line::Theirs) != Line::Theirs && stand_in_keys) stand_in_keys(-1);
        return;
    }
    const bool first = g_lit == 0, final_one = g_lit == g_lines - 1;
    switch (g_line) {
    case Line::Theirs:
        if (!((pressed & Down && final_one) || (pressed & Up && first))) return;
        g_line = Line::Ours;
        break;
    case Line::Ours:
        if (pressed & (A | Start)) return show(&g_page);
        if (pressed & (Up | Down)) {
            g_line = Line::Letting;
            // Theirs may stand at the other end: then the game moves it there itself.
            if (pressed & Up ? !final_one : !first) g_given = pressed & (Up | Down), g_give = 3;
        }
        break;
    case Line::Letting:
        if (!down && !g_give) {
            g_line = Line::Theirs;
            if (stand_in_keys) stand_in_keys(-1);
            return;
        }
        break;
    }
    if (stand_in_keys) stand_in_keys(g_give ? 0x3FF & ~g_given : 0x3FF);
    if (g_give) --g_give;
}
}  // namespace

void start(std::filesystem::path states) {
    g_states = std::move(states);
    before_open = &lend;
}
void attach(std::uint8_t* rom, const std::string& name) { rename(rom, name), bright(rom); }
void at_start() { g_ask = g_early = true; }
void village() {
    // Where the opening window is as well.
    auto& b = backdrop();
    b.map = 36;
    b.left = 392;
    b.top = 296;
}
void title(int lines, int chosen) {
    m3mouse::at_title();
    g_lines = lines;
    g_lit = chosen;
    g_fresh = chosen >= 0 && chosen < lines ? 4 : 0;
}
bool chosen() { return g_line == Line::Ours; }
int lent_map() { return g_lent_map; }

void tick(std::uint16_t host_keys) {
    title_keys(host_keys);
    menu_keys(host_keys);
    if (!aside()) gray();
    if (shown()) return;
    if (g_next >= 0) {
        g_back = true;
        kItems[std::exchange(g_next, -1)].open();
    } else if (std::exchange(g_back, false) || std::exchange(g_ask, false)) show(&g_page);
    else if (std::exchange(g_early, false)) m3mouse::skip_logos_again();
}
void state_loaded(bool page_restore) {
    // Somebody loaded a game: that is where they want to be.
    if (page_restore) return;
    g_next = g_lit = -1;
    g_back = g_ask = g_early = false;
    g_line = Line::Theirs;
    g_holding = false;
    g_fresh = g_lines = g_give = g_lent_map = 0;
}
void render_overlay(gbarecomp::HostOverlay* overlay) {
    if (overlay && (g_ask || g_next >= 0 || g_back || (shown() && !aside())) && !aside()) Pen(overlay).dim(255);
}
}  // namespace m3bonus
