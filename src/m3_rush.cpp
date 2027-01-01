#include "m3_rush.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "m3_looks.h"
#include "m3_page.h"
#include "m3_rush_table.h"
#include "m3_words.h"
#include "runtime_arm.h"

namespace m3rush {
namespace {
using namespace m3page;
using gbarecomp::OverlayAlign;

constexpr std::uint32_t kMode = 0x02004848, kSetup = 0x020047E0, kMainLoop = 0x080002E0;
constexpr std::uint32_t kFightFrom = 0x02001C5C, kFightTo = 0x02002978;  // all zero outside of a fight
constexpr std::uint32_t kCapsule = 9999;  // its full HP; no other foe of the rush has as many
constexpr int kLost = 4;  // the mode with the question whether to try again
constexpr std::uint32_t kStopAll = 0x0808FB50;
constexpr std::uint32_t kParty = 0x02004860, kPeople = 0x02004110, kPerson = 0x6C;
constexpr std::uint32_t kLastChapter = 0x02004BF8;  // its steps; 52 is the page with END?
Record g_record;
int g_group = 0;

template <class F> void each_of_the_party(const F& f) {
    for (std::uint32_t i = 0; i < 4; ++i)
        if (const unsigned who = bus_read_u8(kParty + i); who && who < 16) f(kPeople + kPerson * who);
}
// Rested, as after a night at the inn.
void rest() {
    each_of_the_party([](std::uint32_t p) {
        bus_write_u32(p + 0x18, bus_read_u32(p + 0x20));
        bus_write_u32(p + 0x1C, bus_read_u32(p + 0x24));
        bus_write_u16(p + 0x30, 0);
    });
}
// Nothing hurts the Mecha-Drago before its armor is pierced: the story hands that over, so this does.
constexpr int kArmored = 4, kFang = 175;
void bring_the_fang() {
    std::uint32_t place = 0;
    bool there = false;
    each_of_the_party([&](std::uint32_t p) {
        for (std::uint32_t i = 0; i < 16; ++i) {
            const int item = bus_read_u8(p + 0x3C + i);
            there |= item == kFang;
            if (!item && !place) place = p + 0x3C + i;
        }
    });
    // With every hand full, the last thing of the first one waits; all goods are back after the rush.
    if (!there) bus_write_u8(place ? place : kPeople + kPerson * bus_read_u8(kParty) + 0x3C + 15, kFang);
}
// Of all foes in the running fight, 0 while there are none. The Absolutely Safe Capsule
// does not count: it cannot be beaten, and the story takes the fight as won with it.
int foes_hp() {
    const auto inside = [](std::uint32_t a) { return a >> 24 == 2 ? bus_read_u32(a) : 0; };
    const std::uint32_t fight = inside(0x02002014), list = fight ? inside(fight + 0x54) : 0;
    if (list >> 24 != 2) return 0;
    const std::uint32_t count = bus_read_u32(list + 0x84), at = bus_read_u32(list + 0x88);
    if (!count || count > 8 || at >> 24 != 2) return 0;
    int sum = 0;
    for (std::uint32_t i = 0; i < count; ++i)
        if (const std::uint32_t foe = inside(at + 4 * i); foe >> 24 == 2) {
            const std::uint32_t hp = bus_read_u32(foe + 0x2C), full = bus_read_u32(foe + 0x30);
            if (full < kCapsule && hp <= full) sum += int(hp);  // more than that is memory already given back
        }
    return sum;
}
// As the story hands a fight on, at 0x08026508.
void prepare() {
    for (std::uint32_t a = kFightFrom; a < kFightTo; a += 4) bus_write_u32(a, 0);
    for (std::uint32_t o = 0; o < 0x70; o += 4) bus_write_u32(kSetup + o, 0);
    bus_write_u8(kSetup, 1);
    bus_write_u8(kSetup + 5, 1);
    bus_write_u8(kSetup + 7, 0xFF);
    bus_write_u16(kSetup + 0xA, std::uint16_t(g_group));
    bus_write_u8(kSetup + 0x52, 0xFF);
    rest();
    if (g_group == kArmored) bring_the_fang();
    bus_write_u8(kMode, 8);
}

std::string name(int foe) {
    const auto out = m3words::foe([](std::uint32_t a) -> std::uint32_t { return bus_read_u16(a); }, unsigned(foe));
    return out.empty() ? "Boss" : out;
}

struct Rush final : Page {
    enum class At { List, Fight, Between, Pause, Over } at = At::List;
    std::array<std::string, kCount> names;
    bool all = false, whole = false, begun = false, best = false;
    int now = 0, won = 0, wait = 0;
    int down = 0;  // frames without a foe that stands
    unsigned frames = 0;

    void open() override {
        for (int i = 0; i < kCount; ++i) names[size_t(i)] = name(kBosses[size_t(i)].foe);
        at = At::List;
        now = 0;
        all = g_record.ended;
        call(kStopAll);
        lair();
    }
    // The red light in the laboratory, and who waits there.
    void lair() {
        auto& b = backdrop();
        b.map = at == At::List || at == At::Between || at == At::Over ? 333 : 0;
        b.left = 142;
        b.top = 46;
        b.folk.clear();
        const int who = at == At::Between ? now + 1 : now;
        if (b.map && all) b.folk.push_back({true, kBosses[size_t(who)].foe, 0, 342, 186});
    }
    void fight() {
        at = At::Fight;
        begun = false;
        wait = down = 0;
        g_group = kBosses[size_t(now)].group;
        game_sees(0x3FF);
        play(kMainLoop, &prepare);
    }
    void begin(bool run) {
        whole = run;
        if (run) now = 0;
        won = 0;
        frames = 0;
        best = false;
        fight();
    }
    static std::string whole_name(int i) { return "Fight " + std::to_string(i + 1) + " of " + std::to_string(kCount); }
    void over() {
        at = At::Over;
        game_sees(0x3FF);
        best = whole && g_record.add(won, frames);
    }
    void frame(std::uint16_t pressed) override {
        go_on(pressed);
        if (shown()) lair();
    }
    void go_on(std::uint16_t pressed) {
        switch (at) {
        case At::List:
            if (pressed & B) return close();
            if (pressed & Start && !all) all = true;
            else if (all && pressed & (Start | R)) return begin(true);
            else if (all && pressed & A) return begin(false);
            if (pressed & Up) now = (now + kCount - 1) % kCount;
            if (pressed & Down) now = (now + 1) % kCount;
            break;
        case At::Fight:
            if (!playing()) return;
            // The press that began it is none for the fight.
            if (!begun) {
                begun = bus_read_u8(kMode) == 8 && (host_keys() & 0x3FF) == 0x3FF;
                return;
            }
            if (const int mode = bus_read_u8(kMode); mode != 8) {
                // What the game does after a fight would need the place it began in.
                halt();
                game_sees(0x3FF);
                // What follows a victory takes longer than this; after a flight they stood until just now.
                if (std::getenv("M3_PAGES")) std::fprintf(stderr, "[mother3:rush] group %d mode %d down %d\n", g_group, mode, down);
                if (mode == kLost || down < 45) return over();
                ++won;
                if (!whole || now + 1 == kCount) return over();
                at = At::Between;
                wait = 0;
                return;
            }
            ++frames;
            down = foes_hp() > 0 ? 0 : down + 1;
            if (pressed & Select) {
                at = At::Pause;
                return game_sees(0x3FF);
            }
            game_sees(std::uint16_t(host_keys() | Select));
            break;
        case At::Pause:
            ++frames;
            down = foes_hp() > 0 ? 0 : down + 1;
            if (bus_read_u8(kMode) != 8) at = At::Fight;
            else if (pressed & A) at = At::Fight, begun = false;
            else if (pressed & B) halt(), over();
            break;
        case At::Between:
            if (++wait > 300 || (wait > 30 && pressed & (A | Start))) ++now, fight();
            else if (wait > 30 && pressed & B) over();
            break;
        case At::Over:
            if (pressed & (A | Start)) return begin(whole);
            if (pressed & B) {
                at = At::List;
                call(kStopAll);
            }
            break;
        }
    }
    void draw(const Pen& p) const override {
        const auto& [kPaper, kRim, kInk, kDim, kHot, kShade] = m3looks::kIron;
        char line[96];
        if (at == At::Fight || at == At::Pause) {
            // Beside the original's picture, so nothing of the fight is hidden.
            m3looks::iron(p, 3, 64, 35, 50, false);
            std::snprintf(line, sizeof line, "%d of %d", now + 1, kCount);
            p.text(20.5f, 68, 8, kInk, whole ? line : "Time", OverlayAlign::Center);
            p.text(20.5f, 80, 9, kHot, clock(frames).c_str(), OverlayAlign::Center);
            p.text(20.5f, 94, 6, kDim, "SELECT", OverlayAlign::Center);
            p.text(20.5f, 102, 6, kDim, "Leave", OverlayAlign::Center);
            if (at == At::Fight) return;
            m3looks::iron(p, 90, 68, 140, 42);
            p.text(160, 77, 10, kInk, "Leave the fight?", OverlayAlign::Center);
            p.text(160, 92, 7, kDim, "A Go on    B Leave", OverlayAlign::Center);
            return;
        }
        p.unveil();
        const auto sign = [&](int boss, const char* help) {
            // The name on the plate under whoever stands there.
            m3looks::iron(p, 164, 156, 148, 19, false);
            p.fit(238, 157.5f, 9, 130, kHot, names[size_t(boss)].c_str(), OverlayAlign::Center);
            p.fit(238, 167, 6.5f, 138, kDim, help, OverlayAlign::Center);
        };
        if (at == At::Between || at == At::Over) {
            const bool between = at == At::Between, done = won == (whole ? kCount : 1);
            m3looks::iron(p, 8, 40, 148, 92);
            p.fit(82, 50, 12, 134, kInk, between ? names[size_t(now)].c_str() : done ? whole ? "All of them!" : "You won!" : "It ends here", OverlayAlign::Center);
            if (whole) std::snprintf(line, sizeof line, "%d of %d beaten", won, kCount);
            else std::snprintf(line, sizeof line, done ? "%s is beaten" : "%s still stands", names[size_t(now)].c_str());
            p.fit(82, 68, 9, 134, kHot, line, OverlayAlign::Center);
            std::snprintf(line, sizeof line, "Time %s", clock(frames).c_str());
            p.text(82, 82, 9, kInk, line, OverlayAlign::Center);
            if (between) {
                p.text(82, 98, 7.5f, kInk, "Everybody is rested.", OverlayAlign::Center);
                if (kBosses[size_t(now + 1)].group == kArmored) p.text(82, 108, 7, kDim, "Your goods hold a Drago Fang for it.", OverlayAlign::Center);
                p.text(82, 118, 7, kDim, "A Go on    B Leave", OverlayAlign::Center);
                sign(now + 1, "is next");
            } else {
                if (best) p.text(82, 98, 9, kHot, "Your best run so far", OverlayAlign::Center);
                p.text(82, 117, 7, kDim, "A Again    B Back to the list", OverlayAlign::Center);
            }
            return;
        }
        constexpr int kRows = 13;
        const int top = std::clamp(now - kRows / 2, 0, kCount - kRows);
        m3looks::iron(p, 8, 6, 148, 168);
        p.text(20, 13, 12, kHot, "BOSS RUSH");
        if (g_record.frames) std::snprintf(line, sizeof line, "Best time %s", clock(g_record.frames).c_str());
        else if (g_record.won) std::snprintf(line, sizeof line, "Best run: %d of %d", g_record.won, kCount);
        else std::snprintf(line, sizeof line, "%d fights", kCount);
        p.text(144, 17, 7, kDim, line, OverlayAlign::Right);
        if (!all) {
            p.text(82, 70, 8.5f, kInk, "It opens once the story has ended.", OverlayAlign::Center);
            p.text(82, 84, 7, kDim, "The list gives away who is still to come.", OverlayAlign::Center);
            p.text(82, 148, 7, kDim, "START Open it now    B Leave", OverlayAlign::Center);
            return;
        }
        for (int i = top; i < top + kRows; ++i) {
            const float y = 30 + 9.7f * float(i - top);
            if (i == now) p.box(15, y - .6f, 130, 9.8f, kShade, 1), p.box(15, y - .6f, 1.6f, 9.8f, kHot);
            std::snprintf(line, sizeof line, "%d", i + 1);
            p.text(29, y + .5f, 7, kDim, line, OverlayAlign::Right);
            p.fit(34, y, 8, 108, i == now ? kHot : kInk, names[size_t(i)].c_str());
        }
        p.box(148, 30, 2, 9.7f * kRows, {16, 14, 18, 255}, 1);
        p.box(148, 30 + 9.7f * kRows * float(top) / kCount, 2, 9.7f * kRows * kRows / kCount, kRim, 1);
        p.fit(82, 158, 6.5f, 124, kDim, "START All in a row    A This one alone    B Leave", OverlayAlign::Center);
        sign(now, kBosses[size_t(now)].group == kArmored ? "You are given a Drago Fang" : whole_name(now).c_str());
    }
} g_rush;
}  // namespace

void start(const std::filesystem::path& file) { g_record.load(file); }
void tick() {
    if (g_record.ended || shown() || g_record.path.empty()) return;
    // Two seconds long, in a story that is there: no chance value counts.
    static int seen = 0;
    const bool there = bus_read_u8(kLastChapter) >= 52 && bus_read_u8(kLastChapter - 1) == 255 && bus_read_u8(kParty);
    seen = there ? seen + 1 : 0;
    if (seen < 120) return;
    g_record.ended = true;
    g_record.save();
}
void open() { show(&g_rush); }
}  // namespace m3rush
