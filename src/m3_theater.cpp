#include "m3_theater.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <future>
#include <string>
#include <system_error>
#include <utility>

#include "m3_chapter.h"
#include "m3_extras.h"
#include "m3_looks.h"
#include "m3_pack.h"
#include "m3_page.h"
#include "m3_places.h"
#include "runtime_arm.h"

namespace m3theater {
std::vector<std::uint8_t> moment;

namespace {
using namespace m3page;
constexpr std::uint32_t kGame = 0x02005C00;
constexpr std::uint32_t kMap = kGame + 0x67AC;
constexpr std::uint32_t kLine = kGame + 0x9476;    // where the story's script is
constexpr std::uint32_t kScript = kGame + 0x9480;  // its three low bits: a script has the game in hand; 1 brings up a place
constexpr std::uint32_t kPart = 0x02004848;        // the part of the game last asked for; 8 is a fight
constexpr std::uint32_t kCamera = 0x02001004;
constexpr int kGap = 45;                           // one scene can hand over to the next this quickly
constexpr int kLeast = 8 * 60;                     // shorter ones are chats and doors

struct Head {
    char mark[4] = {'M', '3', 'S', 'C'};
    std::uint32_t version = 1;
    std::uint16_t map = 0, line = 0, place = 0, spare = 0;  // place: the first of them with a name
    std::uint32_t chapter = 0, frames = 0;
    std::int64_t when = 0;
};
std::filesystem::path g_folder;
std::future<void> g_write;

struct Watch {
    bool fight = false, held = false, arrives = false;
    int gap = 0, last = 0;
    // True while a scene goes on.
    bool look() {
        fight = bus_read_u8(kPart) == 8;
        const int script = bus_read_u8(kScript) & 7, was = std::exchange(last, script);
        held = !fight && script;
        arrives = script == 1 && was > 1;
        gap = held ? 0 : gap + 1;
        return !fight && gap <= kGap;
    }
};
Watch g_watch;
enum class Take { No, Wanted, Kept } g_take = Take::No;
std::vector<std::uint8_t> g_interrupted;
Head g_head;
bool g_moved = false, g_was_held = true, g_named = false;
int g_seen = -1;
std::array<int, 2> g_camera{};

std::array<int, 2> camera() { return {std::int16_t(bus_read_u16(kCamera)), std::int16_t(bus_read_u16(kCamera + 2))}; }

void keep() {
    if (g_write.valid()) g_write.wait();
    char name[48];
    std::snprintf(name, sizeof name, "%u-%03u-%04X.scene", unsigned(g_head.chapter), unsigned(g_head.map), unsigned(g_head.line));
    // Seen again, it stays as it was the first time.
    std::error_code e;
    const auto path = g_folder / name;
    if (std::filesystem::exists(path, e)) return;
    g_head.when = std::int64_t(std::time(nullptr));
    g_write = std::async(std::launch::async, [path, head = g_head, bytes = std::exchange(moment, {})] {
        std::error_code problem;
        std::filesystem::create_directories(path.parent_path(), problem);
        const auto packed = m3pack::pack(bytes);
        auto part = path;
        part += ".part";
        std::ofstream f(part, std::ios::binary);
        f.write(reinterpret_cast<const char*>(&head), sizeof head);
        f.write(reinterpret_cast<const char*>(packed.data()), std::streamsize(packed.size()));
        f.close();
        if (f) std::filesystem::rename(part, path, problem);
        if (!f || problem) std::filesystem::remove(part, problem);
    });
}

bool read_head(const std::filesystem::path& path, Head& head) {
    std::ifstream f(path, std::ios::binary);
    const Head expected;
    return f.read(reinterpret_cast<char*>(&head), sizeof head) && !std::memcmp(head.mark, expected.mark, 4) &&
           head.version == expected.version;
}

class Theater final : public Page {
    struct Scene {
        std::filesystem::path path;
        Head head;
        std::string name;
    };
    std::vector<Scene> scenes;
    int at = 0, rest = 0, shown_for = 0, still = 0, press = 0;
    bool full = false, playing = false, begun = false, broken = false;
    std::uint32_t line = 0, sum = 0;
    Watch watch;

    void run() {
        playing = begun = broken = false;
        shown_for = still = press = 0;
        watch = {};
        if (scenes.empty()) return;
        std::ifstream f(scenes[std::size_t(at)].path, std::ios::binary);
        f.seekg(sizeof(Head));
        const std::vector<std::uint8_t> packed((std::istreambuf_iterator<char>(f)), {});
        auto bytes = m3pack::unpack(packed);
        broken = !bytes;
        if (!bytes) {
            full = false;
            return;
        }
        // The recorder and previews share the engine's one snapshot buffer.
        if (g_take == Take::Kept && g_interrupted.empty()) g_interrupted.swap(moment);
        moment = std::move(*bytes);
        go_to_moment();
        playing = true;
    }
    // Turns the page when the words have stood for a while, as nobody needs to hold the keys here.
    std::uint16_t turn_page() {
        if (press && --press) return A;
        std::uint32_t now = bus_read_u16(kLine);
        for (std::uint32_t i = 0; i < 0x800; i += 4) now = now * 31 + bus_read_u32(words + i);
        if (now != sum || !watch.held) still = 0;
        sum = now;
        if (++still < 150) return 0;
        still = 0;
        press = 4;
        return A;
    }
    std::uint32_t words = 0x0600F000;

public:
    void open() override {
        scenes.clear();
        std::error_code e;
        if (g_write.valid()) g_write.wait();
        for (const auto& file : std::filesystem::directory_iterator(g_folder, e)) {
            Scene s{file.path(), {}, {}};
            if (file.path().extension() == ".scene" && read_head(file.path(), s.head)) scenes.push_back(std::move(s));
        }
        std::sort(scenes.begin(), scenes.end(), [](const Scene& a, const Scene& b) {
            return std::pair(a.head.chapter, a.head.when) < std::pair(b.head.chapter, b.head.when);
        });
        for (std::size_t i = 0; i < scenes.size(); ++i) {
            const std::string name = m3places::name(scenes[i].head.place);
            int others = 1;
            for (std::size_t k = 0; k < i; ++k) others += scenes[k].head.chapter == scenes[i].head.chapter && scenes[k].head.place && m3places::name(scenes[k].head.place) == name;
            scenes[i].name = others > 1 ? name + " " + std::to_string(others) : name;
        }
        at = std::clamp(at, 0, std::max(0, int(scenes.size()) - 1));
        full = playing = broken = false;
        rest = 1;
        seats();
    }
    // The cinema, with the chosen scene on its screen. In full, the scene has the display to itself.
    void seats() {
        auto& b = backdrop();
        b.map = full ? 0 : 344;
        b.cinema = true;
        b.left = 79;
        b.top = 38;
        b.near_by = 5;
        b.screening = playing || begun;
    }
    void frame(std::uint16_t pressed) override {
        go_on(pressed);
        if (shown()) seats();
    }
    void go_on(std::uint16_t pressed) {
        const int count = int(scenes.size());
        game_sees(0x3FF);
        if (playing && moment_failed()) playing = full = false, broken = true;
        if (playing && at_moment()) {
            ++shown_for;
            const bool on = watch.look();
            begun |= watch.held;
            if (begun && !on) {
                playing = false;
                full = false;
                // What follows a scene can be a fight, and that is not for the theater.
                if (watch.fight) rest = 1;
            }
        }
        if (full) {
            if (pressed & Start) full = false;
            else if (playing) {
                words = 0x06000000 + (bus_read_u16(0x04000008) >> 8 & 31) * 0x800;
                const std::uint16_t own = std::uint16_t(~host_keys() & (A | B | Up | Down | Left | Right));
                game_sees(std::uint16_t(~(own | turn_page()) & 0x3FF));
            }
            return;
        }
        if (pressed & B) return close();
        if (!count) return;
        const int was = at;
        if (pressed & Down) at = (at + 1) % count;
        if (pressed & Up) at = (at + count - 1) % count;
        if (pressed & (R | Right)) at = std::min(count - 1, at + 10);
        if (pressed & (L | Left)) at = std::max(0, at - 10);
        if (at != was) rest = 20;
        if (rest && !--rest) run();
        if (pressed & A && !broken) {
            full = true;
            rest = 0;
            run();
        }
    }
    void draw(const Pen& p) const override {
        using gbarecomp::OverlayAlign;
        const auto& [kPaper, kRim, kInk, kDim, kHot, kShade] = m3looks::kFilm;
        if (full) {
            if (shown_for < 240 && playing) {
                p.box(110, 160, 100, 13, kPaper, 2);
                p.frame(110, 160, 100, 13, 2, .7f, kRim);
                p.text(160, 162, 8, kInk, "START Leave the scene", OverlayAlign::Center);
            }
            return;
        }
        p.unveil();
        if (scenes.empty()) {
            m3looks::marquee(p, 180, 128, 124, 18);
            p.text(242, 131, 11, kHot, "Scene Theater", OverlayAlign::Center);
            m3looks::film(p, 8, 54, 136, 66);
            p.text(76, 64, 8, kInk, "Nothing to show yet.", OverlayAlign::Center);
            p.text(76, 79, 7, kInk, "From now on, the story's scenes", OverlayAlign::Center);
            p.text(76, 88, 7, kInk, "are kept here as you see them.", OverlayAlign::Center);
            p.text(76, 105, 7, kDim, "B Leave", OverlayAlign::Center);
            return;
        }
        constexpr int kRows = 13;
        const int count = int(scenes.size()), top = std::clamp(at - kRows / 2, 0, std::max(0, count - kRows));
        m3looks::film(p, 6, 5, 140, 170);
        for (int i = top; i < std::min(count, top + kRows); ++i) {
            const float y = 9.5f + 12.3f * float(i - top);
            const Scene& s = scenes[std::size_t(i)];
            // Each one is a picture on the strip.
            p.box(13.5f, y - 1, 125, 11.4f, i == at ? kShade : gbarecomp::OverlayColor{34, 30, 38, 255}, 1);
            if (i == at) p.frame(13.5f, y - 1, 125, 11.4f, 1, .8f, kRim);
            char line[16];
            // A chapter's number stands at its first scene.
            if (i == top || scenes[std::size_t(i - 1)].head.chapter != s.head.chapter) {
                std::snprintf(line, sizeof line, "%u", unsigned(s.head.chapter));
                p.text(17, y, 8, kDim, s.head.chapter ? line : "P");
            }
            p.fit(26, y, 8, 88, i == at ? kHot : kInk, s.name.c_str());
            const int seconds = int(s.head.frames / 60);
            std::snprintf(line, sizeof line, "%d:%02d", seconds / 60, seconds % 60);
            p.text(135, y + .5f, 7, kDim, line, OverlayAlign::Right);
        }
        if (count > kRows) {
            p.box(148, 9, 2, 160, kPaper, 1);
            p.box(148, 9 + 160 * float(top) / float(count), 2, 160 * kRows / float(count), kRim, 1);
        }
        m3looks::marquee(p, 180, 128, 124, 18);
        p.text(242, 131, 11, kHot, "Scene Theater", OverlayAlign::Center);
        p.box(180, 152, 124, 20, kPaper, 2);
        p.fit(242, 154, 8, 116, kInk, broken ? "Kept by another version" : scenes[std::size_t(at)].name.c_str(), OverlayAlign::Center);
        p.fit(242, 163.5f, 6.5f, 116, kDim, "A Watch    L R Ten on    B Leave", OverlayAlign::Center);
    }
} g_theater;
}  // namespace

void start(std::filesystem::path folder) { g_folder = std::move(folder); }

void tick() {
    if (aside() || g_folder.empty()) return;
    if (!m3extras::get(m3extras::kTheater)) {
        g_take = Take::No;
        return;
    }
    const auto begin = [] {
        g_head = {};
        g_head.map = bus_read_u16(kMap);
        g_head.line = bus_read_u16(kLine);
        g_head.chapter = std::uint32_t(std::max(0, m3chapter::at([](std::uint32_t a) { return bus_read_u8(0x02000000 + a); }).chapter));
        g_moved = g_named = false;
        g_seen = -1;
        g_camera = camera();
        g_take = Take::Wanted;
    };
    const bool on = g_watch.look();
    const bool starts = g_watch.held && !g_was_held;
    g_was_held = g_watch.held;
    if (g_take == Take::No) {
        if (starts) begin();
        return;
    }
    ++g_head.frames;
    const auto now = camera();
    // Black pages and the naming of everybody have no place, and no scene goes by them.
    if (const int map = bus_read_u16(kMap); !g_named && map != g_seen) {
        g_seen = map;
        if (map && !m3places::name(map).empty()) g_named = true, g_head.place = std::uint16_t(map);
    }
    g_moved |= bus_read_u16(kMap) != g_head.map || std::abs(now[0] - g_camera[0]) + std::abs(now[1] - g_camera[1]) > 24;
    // One long tale through many places gets a scene for each.
    const bool next = on && g_watch.arrives && g_head.frames >= std::uint32_t(kLeast);
    if (on && !next) return;
    if (!on) g_head.frames -= std::uint32_t(std::min<int>(g_watch.gap, int(g_head.frames)));
    if (g_take == Take::Kept && g_moved && g_named && g_head.frames >= std::uint32_t(kLeast)) keep();
    g_take = Take::No;
    if (next) begin();
}

int request() {
    if (g_take != Take::Wanted) return 0;
    g_take = Take::Kept;
    return 5;
}

void state_loaded(bool page_restore) {
    if (aside()) return;
    if (page_restore) {
        if (!g_interrupted.empty()) moment = std::exchange(g_interrupted, {});
        return;
    }
    g_interrupted.clear();
    g_take = Take::No;
    g_was_held = true;
}

void finish() {
    if (g_write.valid()) g_write.wait();
}

void open() { show(&g_theater); }
}  // namespace m3theater
