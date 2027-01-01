#include "m3_gallery.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "gba_ppu.h"
#include "m3_combo_score.h"
#include "m3_looks.h"
#include "m3_page.h"
#include "m3_words.h"
#include "runtime_arm.h"

namespace m3gallery {
namespace {
using namespace m3page;

constexpr std::uint32_t kOrder = 0x080C6B64;   // the Battle Memory's own order, -1 ends it
constexpr std::uint32_t kFoes = 0x080D0D28, kFoeSize = 0x90;
constexpr std::uint32_t kFront = 0x02004FAA, kBack = 0x02004FCA;  // seen that way: one bit a foe
constexpr std::uint32_t kMode = 0x02004848, kSetup = 0x020047E0;  // what the game is doing; its next fight
constexpr std::uint32_t kMainLoop = 0x080002E0;
constexpr std::uint32_t kSkills = 0x080D9D28, kSkillSize = 0x30;
constexpr std::uint32_t kStopAll = 0x0808FB50, kPlaySound = 0x0800399C, kPlayEffect = 0x080730FC;
constexpr std::uint32_t kWords = 0x0600F000;   // the map of the layer with the words, which effects use too
constexpr std::uint32_t kFight = 0x02002014;
constexpr std::uint32_t kInstrument = 0x03002DE0;  // the player of the notes that combo hits play, and nothing else
constexpr std::uint32_t kSongs = 0x08120E94;
constexpr std::uint32_t kPictures = 0x09C90960;  // a pack: a mark, its size, then where each part is and how long
constexpr unsigned kPoses = 676;                 // its first list of a foe's pictures
constexpr int kFirstNote = 259, kLastNote = 391;
constexpr std::uint32_t kFightFrom = 0x02001C5C, kFightTo = 0x02002978;  // all zero outside of a fight

struct Foe {
    std::string name;
    int id = 0, level = 0, hp = 0;
    struct Attack { int effect, sound; };
    std::vector<Attack> attacks;
    bool front = false, back = false;
};
int g_foe = 0, g_side = 0;
m3score::Table g_scores;
bool g_clear = false;       // the words are gone: from here on an attack may show all it has,
std::vector<int> g_panels;  // but not these pictures of the party's panels

// The foe as the running fight has it: its manager, the fight's list of foes, the first of them.
std::uint32_t standing() {
    const auto inside = [](std::uint32_t a) { return a >> 24 == 2 ? bus_read_u32(a) : 0; };
    const std::uint32_t list = inside(kFight) ? inside(inside(kFight) + 0x54) : 0;
    return list && bus_read_u32(list + 0x84) ? inside(inside(list + 0x88)) : 0;
}

// Two of them were never drawn from behind: their list holds the front alone.
bool has_back(int foe) {
    const std::uint32_t list = kPictures + bus_read_u32(kPictures + 8 + 8 * (kPoses + unsigned(foe)));
    return bus_read_u16(list + 4) > 1;
}

// The arrow that asks for a press, bobbing at the end of the hidden words.
bool is_arrow(const std::uint8_t* s, int look) {
    const int x = s[2] | (s[3] & 1) << 8;
    return x == 217 && s[0] >= 9 && s[0] <= 18 && !(s[1] >> 6) && s[3] >> 6 == 1 && !(look >> 10 & 3);
}

// Only the stage and the foe: the words are on layer 1, the party's panels and the cursor before all else.
void stage_only(std::uint16_t* dispcnt, std::uint8_t* oam) {
    if (!m3page::playing()) return;
    *dispcnt &= std::uint16_t(g_clear ? ~0x0100 : ~0x0300);
    for (int i = 0; i < 128; i++) {
        const int look = oam[i * 8 + 4] | oam[i * 8 + 5] << 8;
        if ((look >> 10 & 3) < 2 && (!g_clear || is_arrow(oam + i * 8, look) || std::find(g_panels.begin(), g_panels.end(), look & 1023) != g_panels.end()))
            oam[i * 8] = 0, oam[i * 8 + 1] = 2;
    }
}

// As the game's practice fight sets itself up.
void prepare() {
    g_clear = false;
    for (std::uint32_t a = kFightFrom; a < kFightTo; a += 4) bus_write_u32(a, 0);
    for (std::uint32_t o = 0; o < 0x70; o += 4) bus_write_u32(kSetup + o, 0);
    bus_write_u8(kSetup, 2);
    bus_write_u8(kSetup + 5, 1);
    bus_write_u16(kSetup + 0xC, std::uint16_t(0x100 + g_foe));
    bus_write_u8(kSetup + 0x3D, 1);
    bus_write_u8(kSetup + 0x52, 0xFF);
    bus_write_u8(kSetup + 0x66, std::uint8_t(g_side));  // 1: from behind
    bus_write_u8(kMode, 8);
}

struct Gallery final : Page {
    std::vector<Foe> foes;
    int at = 0, next = 0, rest = 0;  // frames until the chosen foe comes
    bool all = false, bare = false;
    int met_ones = 0;
    // The practice: the game's own, with the party of the moment against the sleeping foe.
    bool combos = false, fighting = false, begun = false, done = false, record = false;
    int wait = 0;                       // frames without a hit
    std::uint32_t note = 0, clock = 0;  // what the instrument plays, and how far it is
    m3score::Round round;

    void read() {
        foes.clear();
        for (int i = 0; i < 256; i++) {
            const int id = std::int16_t(bus_read_u16(kOrder + 2u * unsigned(i)));
            if (id < 0) break;
            Foe f;
            f.id = id;
            const std::uint32_t row = kFoes + kFoeSize * unsigned(id);
            f.level = bus_read_u8(row + 0x12);
            f.hp = int(bus_read_u32(row + 0x14));
            f.name = m3words::foe([](std::uint32_t a) -> std::uint32_t { return bus_read_u16(a); }, unsigned(id));
            for (unsigned k = 0; k < 8; k++)
                if (const unsigned skill = bus_read_u16(row + 0x54 + 2 * k)) {
                    const int effect = bus_read_u8(kSkills + kSkillSize * skill + 0x27);
                    if (std::none_of(f.attacks.begin(), f.attacks.end(), [&](const auto& a) { return a.effect == effect; }))
                        f.attacks.push_back({effect, bus_read_u16(row + 0x64)});
                }
            if (f.name.empty()) f.name = "Foe " + std::to_string(i + 1);
            foes.push_back(std::move(f));
        }
    }
    void open() override {
        read();
        met_ones = 0;
        for (auto& f : foes) {
            const auto seen = [&](std::uint32_t a) { return bool(bus_read_u8(a + unsigned(f.id >> 3)) >> (f.id & 7) & 1); };
            f.front = seen(kFront);
            f.back = seen(kBack);
            met_ones += f.front || f.back;
        }
        gba::g_ws_scanline_view = &stage_only;
        fighting = false;
        rest = 1;
    }
    void leave() override {
        if (gba::g_ws_scanline_view == &stage_only) gba::g_ws_scanline_view = nullptr;
    }
    void fight() {
        gba::g_ws_scanline_view = nullptr;
        fighting = true;
        begun = done = record = false;
        g_side = 0;
        round = {};
        wait = 1000;
        note = clock = 0;
        g_foe = foes[size_t(at)].id;
        play(kMainLoop, &prepare);
    }
    void end_fight() {
        fighting = false;
        game_sees(0x3FF);
        gba::g_ws_scanline_view = &stage_only;
        rest = 0;
        show_foe();
    }
    // Each hit of a combo starts a note on this player.
    bool struck() {
        const std::uint32_t song = bus_read_u32(kInstrument), now = bus_read_u32(kInstrument + 12);
        const bool other = song != note || now < clock;
        note = song;
        clock = now;
        if (!other) return false;
        for (int i = kFirstNote; i <= kLastNote; i++)
            if (bus_read_u32(kSongs + 8u * unsigned(i)) == song) return true;
        return false;
    }
    void practice(std::uint16_t pressed) {
        if (pressed & Select) return end_fight();
        if (done) {
            // Who still taps along must not tap the score away.
            if (++wait < 45) return;
            if (pressed & (A | Start)) return fight();
            if (pressed & B) return end_fight();
            return;
        }
        if (!playing()) return;
        // The press that chose the foe is none for the fight.
        if (!begun) {
            struck();
            begun = (host_keys() & 0x3FF) == 0x3FF;
            return game_sees(0x3FF);
        }
        game_sees(std::uint16_t(host_keys() | Select));
        if (struck()) {
            round.hit(wait > 75);
            wait = 0;
        } else wait++;
        // Over after the last attack, or when somebody has fled or won.
        if ((round.attacks == m3score::kAttacks && wait > 110) || bus_read_u8(kMode) != 8) {
            // What the game does after a fight would need the place it began in.
            if (bus_read_u8(kMode) != 8) halt();
            if (!round.attacks) return end_fight();
            done = true;
            wait = 0;
            record = g_scores.add(g_foe, round);
            game_sees(0x3FF);
        }
    }
    bool known(int i) const { return all || foes[size_t(i)].front || foes[size_t(i)].back; }
    // The back can give a secret away: it waits until one has seen it.
    bool turns(int i) const { return (all || foes[size_t(i)].back) && has_back(foes[size_t(i)].id); }
    void show_foe() {
        if (!known(at)) return call(kStopAll);
        g_foe = foes[size_t(at)].id;
        next = 0;
        play(kMainLoop, &prepare);
    }
    void attack() {
        const auto& all_of_them = foes[size_t(at)].attacks;
        if (all_of_them.empty()) return;
        const auto& a = all_of_them[size_t(next++) % all_of_them.size()];
        if (!g_clear) {
            for (std::uint32_t o = 0; o < 0x800; o += 4) bus_write_u32(kWords + o, 0);
            g_panels.clear();
            for (std::uint32_t o = 0x07000004; o < 0x07000400; o += 8)
                if (const int look = bus_read_u16(o); (look >> 10 & 3) < 2) g_panels.push_back(look & 1023);
            g_clear = true;
        }
        call(kPlaySound, unsigned(a.sound));
        if (const std::uint32_t foe = standing(); foe && a.effect) call(kPlayEffect, unsigned(a.effect), foe, foe);
    }
    void frame(std::uint16_t pressed) override {
        if (fighting) return practice(pressed);
        const int count = int(foes.size()), was = at;
        if (pressed & B) return close();
        if (pressed & Up) at = (at + count - 1) % count;
        if (pressed & Down) at = (at + 1) % count;
        if (pressed & R) all = !all, g_side = 0, rest = 1;
        if (pressed & Select) bare = !bare;
        if (pressed & (combos ? A | Start : Start) && known(at)) return fight();
        if (pressed & (Left | Right) && turns(at)) g_side ^= 1, rest = 1;
        // Paging through the list, only the foe one stays at comes.
        if (at != was) g_side = 0, rest = 12;
        if (rest && !--rest) show_foe();
        if (pressed & A && !rest && known(at)) attack();
    }
    // Beside the original's picture, so nothing of the fight is hidden.
    void draw_score(const Pen& p) const {
        using gbarecomp::OverlayAlign;
        const auto& [kPaper, kRim, kInk, kDim, kHot, kShade] = m3looks::kClub;
        char line[64];
        const auto best = g_scores.best.find(g_foe);
        m3looks::club(p, 4, 44, 42, 92);
        p.text(25, 47, 7, kDim, "Score", OverlayAlign::Center);
        std::snprintf(line, sizeof line, "%d", round.score());
        p.text(25, 56, 10, kHot, line, OverlayAlign::Center);
        p.text(25, 74, 7, kDim, "Attack", OverlayAlign::Center);
        std::snprintf(line, sizeof line, "%d of %d", std::max(1, round.attacks), m3score::kAttacks);
        p.text(25, 83, 8, kInk, line, OverlayAlign::Center);
        p.text(25, 101, 7, kDim, "Best", OverlayAlign::Center);
        std::snprintf(line, sizeof line, "%d", best == g_scores.best.end() ? 0 : best->second.score);
        p.text(25, 110, 8, kInk, line, OverlayAlign::Center);
        p.text(25, 121, 5.5f, kDim, "SELECT", OverlayAlign::Center);
        p.text(25, 127.5f, 5.5f, kDim, "Leave", OverlayAlign::Center);
        // One light for each of the sixteen hits.
        m3looks::club(p, 290, 14, 20, 152);
        const int hits = round.attacks ? round.hits[size_t(round.attacks - 1)] : 0;
        for (int i = 0; i < m3score::kHits; i++) {
            const float y = 154 - 8.6f * float(i);
            p.dot(300, y, 3, i < hits ? kHot : kShade);
            if (i == hits - 1 && wait < 10) p.dot(300, y, 3 + 2 * (1 - float(wait) / 10), m3looks::faint(kHot, 110));
        }
        if (!done) return;
        p.dim(110);
        m3looks::club(p, 80, 44, 160, 92);
        p.text(160, 51, 10, kInk, record ? "A new best!" : "Round over", OverlayAlign::Center);
        std::snprintf(line, sizeof line, "%d points", round.score());
        p.text(160, 66, 12, kHot, line, OverlayAlign::Center);
        for (int i = 0; i < m3score::kAttacks; i++) {
            const float x = 92 + 17 * float(i);
            p.box(x, 86, 15, 16, kShade, 2);
            if (i >= round.attacks) continue;
            std::snprintf(line, sizeof line, "%d", round.hits[size_t(i)]);
            p.text(x + 7.5f, 89, 9, round.hits[size_t(i)] == m3score::kHits ? kHot : kInk, line, OverlayAlign::Center);
        }
        p.text(160, 105, 7, kDim, "Hits of each attack", OverlayAlign::Center);
        p.text(160, 121, 7, kDim, "A Again    B Back to the list", OverlayAlign::Center);
    }
    void draw(const Pen& p) const override {
        if (fighting) return draw_score(p);
        const bool met = known(at);
        if (!met) p.dim(255);
        if (bare && met) return;
        // A field guide to foes, or the club's own list of who is asleep.
        const auto& [kPaper, kRim, kInk, kDim, kHot, kShade] = combos ? m3looks::kClub : m3looks::kGuide;
        const auto sheet = [&](float x, float y, float w, float h) { combos ? m3looks::club(p, x, y, w, h) : m3looks::guide(p, x, y, w, h); };
        constexpr int kRows = 13;
        const int count = int(foes.size()), top = std::clamp(at - kRows / 2, 0, std::max(0, count - kRows));
        sheet(7, 7, 96, 166);
        p.text(13, 10, 10, combos ? kHot : kRim, combos ? "Combo Practice" : "Battle Memory");
        for (int i = top; i < std::min(count, top + kRows); i++) {
            const float y = 24 + 10.5f * float(i - top);
            if (i == at) p.box(10, y - .5f, 86, 10, kShade, 2);
            p.fit(13, y, 8, 82, i == at ? kHot : known(i) ? kInk : kDim, known(i) ? foes[size_t(i)].name.c_str() : "???");
        }
        p.box(97.5f, 24, 2, 136, kShade, 1);
        p.box(97.5f, 24 + 136 * float(top) / float(count), 2, 136 * kRows / float(count), kDim, 1);
        char line[64];
        std::snprintf(line, sizeof line, "%d of %d met", met_ones, count);
        p.text(13, 162.5f, 7, kDim, line);

        sheet(114, 147, 198, 26);
        if (!met) {
            p.text(213, 151, 8, kInk, "You have not met this one yet.", gbarecomp::OverlayAlign::Center);
            p.text(213, 162, 7, kDim, "R Show everyone    B Leave", gbarecomp::OverlayAlign::Center);
            return;
        }
        const Foe& f = foes[size_t(at)];
        std::snprintf(line, sizeof line, "Level %d    HP %d", f.level, f.hp);
        p.text(120, 149.5f, 9, combos ? kInk : kHot, f.name.c_str());
        p.text(306, 150.5f, 8, kInk, line, gbarecomp::OverlayAlign::Right);
        if (combos) {
            const auto best = g_scores.best.find(f.id);
            if (best == g_scores.best.end()) std::snprintf(line, sizeof line, "A Practice    B Leave");
            else std::snprintf(line, sizeof line, "A Practice    Best score %d, longest combo %d", best->second.score, best->second.hits);
            p.fit(120, 161.5f, 7, 186, kDim, line);
            return;
        }
        std::string help = f.attacks.size() > 1 ? "A Attacks    " : f.attacks.empty() ? "" : "A Attack    ";
        if (turns(at)) help += g_side ? "LEFT Front    " : "LEFT Back    ";
        help += "START Combos    SELECT Bare";
        if (met_ones < count) help += all ? "    R Hide unmet" : "    R Show all";
        // With every button in it the line is longer than its window.
        p.fit(120, 161.5f, 7, 186, kDim, help.c_str());
    }
} g_gallery;
}  // namespace

void start(const std::filesystem::path& scores) { g_scores.load(scores); }
void open() {
    g_gallery.combos = false;
    show(&g_gallery);
}
void open_practice() {
    g_gallery.combos = true;
    show(&g_gallery);
}
}  // namespace m3gallery
