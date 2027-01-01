#include "m3_prompts.h"

#include <SDL.h>

#include <array>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "m3_letters.h"
#include "m3_native.h"
#include "m3_settings.h"
#if defined(GBAGAME_RECOMP_UI)
#include "gba_pad_binds.h"
#endif

namespace m3prompts {
namespace {

constexpr std::size_t kRomSize = 0x02000000;
// 16x16 1bpp glyphs, by tiles TL TR BL BR or row by row. The original has 20 bytes of ten rows and
// before them the letter's Shift-JIS code.
constexpr std::size_t kFont = 0x00CE39F8;
constexpr int kOriginalSize = 22, kOriginalA = 0xDC;
constexpr std::size_t kWidths = 0x00D1CE78;      // per-glyph advance (pixel width + 1)
constexpr std::size_t kScript = 0x01370000, kScriptEnd = 0x01420000;

// Prompted GBA buttons. Each gets a letter of its own that the script never uses.
enum Button { kA, kB, kL, kR, kStart, kSelect, kCount };
// Index of each prompted button in m3settings / input.ini order.
constexpr int kBindIndex[kCount] = {4, 5, 6, 7, 8, 9};

enum Style { kKeyboard, kXbox, kPlayStation, kNintendo, kTouch };
#if defined(__ANDROID__)
constexpr Style kNoPad = kTouch;  // phones: the on-screen buttons carry GBA names
#else
constexpr Style kNoPad = kKeyboard;
#endif
const char* const kTouchLabels[kCount] = {"A", "B", "L", "R", "St", "Se"};

using Glyph = std::array<std::uint16_t, 9>;  // 9 rows; bit x = column x

// 8x8 icons for buttons whose names don't fit in a glyph.
struct Icon { const char* name; const char* rows[8]; };
const Icon kIcons[] = {
    {"cross", {"#......#", ".#....#.", "..#..#..", "...##...", "...##...", "..#..#..", ".#....#.", "#......#"}},
    {"circle", {"..####..", ".#....#.", "#......#", "#......#", "#......#", "#......#", ".#....#.", "..####.."}},
    {"square", {"#######.", "#.....#.", "#.....#.", "#.....#.", "#.....#.", "#.....#.", "#.....#.", "#######."}},
    {"triangle", {"...#....", "...#....", "..#.#...", "..#.#...", ".#...#..", ".#...#..", "#.....#.", "#######."}},
    {"menu", {"........", "#######.", "........", "#######.", "........", "#######.", "........", "........"}},
    {"view", {"..#####.", "..#...#.", "#####.#.", "#...#.#.", "#...###.", "#...#...", "#####...", "........"}},
    {"plus", {"...#....", "...#....", "...#....", "#######.", "...#....", "...#....", "...#....", "........"}},
    {"minus", {"........", "........", "........", "#######.", "........", "........", "........", "........"}},
    {"return", {"......#.", "......#.", "..#...#.", ".##...#.", "#######.", ".##.....", "..#.....", "........"}},
    {"shift", {"...#....", "..#.#...", ".#...#..", "###.###.", "..#.#...", "..#.#...", "..###...", "........"}},
    {"space", {"........", "........", "........", "........", "........", "#.....#.", "#######.", "........"}},
    {"up", {"...#....", "..###...", ".#.#.#..", "#..#..#.", "...#....", "...#....", "...#....", "........"}},
    {"down", {"...#....", "...#....", "...#....", "#..#..#.", ".#.#.#..", "..###...", "...#....", "........"}},
    {"left", {"...#....", "..#.....", ".#......", "#######.", ".#......", "..#.....", "...#....", "........"}},
    {"right", {"...#....", "....#...", ".....#..", "#######.", ".....#..", "....#...", "...#....", "........"}},
};

// Two of these fit in the square that the original has for a letter.
const Icon kNarrow[] = {
    {"L", {"#...", "#...", "#...", "#...", "#...", "#...", "#...", "####"}},
    {"R", {"###.", "#..#", "#..#", "###.", "#.#.", "#.#.", "#..#", "#..#"}},
    {"B", {"###.", "#..#", "#..#", "###.", "#..#", "#..#", "#..#", "###."}},
    {"T", {"###.", ".#..", ".#..", ".#..", ".#..", ".#..", ".#..", ".#.."}},
    {"S", {".###", "#...", "#...", ".##.", "...#", "...#", "...#", "###."}},
    {"Z", {"####", "...#", "..#.", "..#.", ".#..", ".#..", "#...", "####"}},
    {"1", {".#..", "##..", ".#..", ".#..", ".#..", ".#..", ".#..", "###."}},
    {"2", {".##.", "#..#", "...#", "..#.", "..#.", ".#..", "#...", "####"}},
    {"3", {"###.", "...#", "...#", ".##.", "...#", "...#", "...#", "###."}},
};

struct State {
    std::uint8_t* rom = nullptr;
    bool original = false, rows = false;  // how this version keeps its letters
    std::array<std::uint16_t, kCount> slot{};
    std::uint8_t blank = 0;  // zero-width filler after a shortened word
    std::array<Glyph, 0x5F> letters{};  // stock ASCII glyphs, copied before any edit
    std::array<std::uint8_t, 0x5F> letter_width{};
    bool patched = false;
    Uint32 next_poll = 0, next_binds = 0;
    Style style = kKeyboard;
    std::array<std::string, kCount> drawn;  // what each slot currently shows
    m3settings::Settings binds = m3settings::defaults();
    std::string dir, guid;
    std::string files_stamp;  // modification times of the bind files last read
    SDL_GameControllerType pad_type = SDL_CONTROLLER_TYPE_UNKNOWN;
};
State g;

// The byte that has this point of a letter.
std::uint8_t& point(int code, int x, int y) {
    if (g.original) return g.rom[kFont + std::size_t(code) * kOriginalSize + 2 + y * 2 + x / 8];
    return g.rom[kFont + std::size_t(code) * 32 + (g.rows ? y * 2 + x / 8 : y / 8 * 16 + x / 8 * 8 + y % 8)];
}

Glyph read_glyph(int code) {
    Glyph out{};
    for (int y = 0; y < int(out.size()); ++y)
        for (int x = 0; x < 16; ++x)
            if (point(code, x, y) >> (7 - x % 8) & 1) out[y] |= std::uint16_t(1u << x);
    return out;
}

void write_glyph(int code, const Glyph& gl, int width) {
    for (int y = 0; y < (g.original ? 10 : 16); ++y)
        for (int x = 0; x < 16; ++x) {
            const std::uint8_t bit = std::uint8_t(0x80 >> (x % 8));
            auto& o = point(code, x, y);
            if (y < int(gl.size()) && gl[y] >> x & 1) o |= bit;
            else o &= std::uint8_t(~bit);
        }
    if (!g.original) g.rom[kWidths + code] = static_cast<std::uint8_t>(width);
}

// Draws a label ("A", "LB", "icon:cross") into one glyph; returns its advance.
int render(const std::string& label, Glyph& out) {
    out = {};
    const auto put = [&](const Icon& ic, int left) {
        for (int y = 0; y < 8; ++y)
            for (int x = 0; ic.rows[y][x]; ++x)
                if (ic.rows[y][x] == '#') out[y + g.original] |= std::uint16_t(1u << (x + left));
    };
    if (label.rfind("icon:", 0) == 0) {
        for (const Icon& ic : kIcons)
            if (label.compare(5, std::string::npos, ic.name) == 0) {
                put(ic, g.original);
                return 9;
            }
        return 1;
    }
    int x = 0;
    if (g.original) {
        if (label.size() > 1) {
            for (const char c : label)
                for (const Icon& ic : kNarrow)
                    if (c == *ic.name) put(ic, x), x += 5;
            if (x == 10) return x;
            out = {};
        }
        const char c = label.empty() ? ' ' : label[0];
        if (c >= 'A' && c <= 'Z') out = read_glyph(kOriginalA + c - 'A');
        return 10;
    }
    for (char c : label) {
        if (c < 32 || c > 126) continue;
        const int w = g.letter_width[c - 32];
        if (x + w > 17) break;  // a glyph is 16px wide
        for (std::size_t y = 0; y < out.size(); ++y) out[y] |= std::uint16_t(g.letters[c - 32][y] << x);
        x += w;
    }
    return x ? x : 1;
}

// SDL gamepad source ("a", "leftshoulder", "dpup") -> label for the pad style.
std::string pad_label(const std::string& src, Style s) {
    struct Row { const char *sdl, *xbox, *ps, *nin; };
    static const Row kRows[] = {
        {"a", "A", "icon:cross", "B"},       {"b", "B", "icon:circle", "A"},
        {"x", "X", "icon:square", "Y"},      {"y", "Y", "icon:triangle", "X"},
        {"leftshoulder", "LB", "L1", "L"},   {"rightshoulder", "RB", "R1", "R"},
        {"lefttrigger", "LT", "L2", "ZL"},   {"righttrigger", "RT", "R2", "ZR"},
        {"start", "icon:menu", "icon:menu", "icon:plus"},
        {"back", "icon:view", "icon:view", "icon:minus"},
        {"leftstick", "LS", "L3", "LS"},     {"rightstick", "RS", "R3", "RS"},
        {"dpup", "icon:up", "icon:up", "icon:up"},       {"dpdown", "icon:down", "icon:down", "icon:down"},
        {"dpleft", "icon:left", "icon:left", "icon:left"}, {"dpright", "icon:right", "icon:right", "icon:right"},
    };
    for (const Row& r : kRows)
        if (src == r.sdl) return s == kPlayStation ? r.ps : s == kNintendo ? r.nin : r.xbox;
    return src.substr(0, 2);
}

// SDL scancode name ("X", "Return", "Right Shift") -> label.
std::string key_label(const std::string& name) {
    if (name.size() == 1) return name;
    if (name == "Return" || name == "Keypad Enter") return "icon:return";
    if (name == "Left Shift" || name == "Right Shift") return "icon:shift";
    if (name == "Space") return "icon:space";
    if (name == "Up" || name == "Down" || name == "Left" || name == "Right") {
        std::string n = name;
        n[0] = static_cast<char>(n[0] - 'A' + 'a');
        return "icon:" + n;
    }
    return name.substr(0, 2);
}

Style style_of(SDL_GameControllerType t) {
    switch (t) {
        case SDL_CONTROLLER_TYPE_PS3: case SDL_CONTROLLER_TYPE_PS4: case SDL_CONTROLLER_TYPE_PS5:
            return kPlayStation;
        case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO: return kNintendo;
        default: return kXbox;
    }
}

// Modification times of the files the binds come from, as one string.
std::string bind_files_stamp() {
    std::string stamp;
    for (const char* name : {"/config.ini", "/keybinds.ini", "/input.ini"}) {
        std::error_code ec;
        const auto t = std::filesystem::last_write_time(g.dir + name, ec);
        stamp += ec ? std::string("-") : std::to_string(static_cast<long long>(t.time_since_epoch().count()));
        stamp += '|';
    }
    return stamp;
}

// Runs on the game thread every 2 s: the controller list is cheap to ask
// SDL for, but the three files are read again only once one has changed.
void refresh_binds() {
    const std::string stamp = bind_files_stamp();
    const bool files_changed = stamp != g.files_stamp;
    if (files_changed) {
        g.binds = m3settings::load(g.dir);
        g.files_stamp = stamp;
    }
    const std::string previous_guid = g.guid;
    g.guid.clear();
    for (int i = 0; i < SDL_NumJoysticks(); ++i)
        if (SDL_IsGameController(i)) {
            char buf[64];
            SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(i), buf, sizeof buf);
            g.guid = buf;
            g.pad_type = SDL_GameControllerTypeForIndex(i);
            break;
        }
#if defined(GBAGAME_RECOMP_UI)
    if (!g.guid.empty() && (files_changed || g.guid != previous_guid))
        rui_pad_binds_init(&kGbaPadSpec, (g.dir + "/input.ini").c_str());
#endif
}

std::string pad_source(int bind_index) {
#if defined(GBAGAME_RECOMP_UI)
    char out[64] = {};
    rui_pad_binds_label(&kGbaPadSpec, (g.dir + "/input.ini").c_str(), g.guid.c_str(), bind_index, out, sizeof out);
    return out;
#else
    static const char* const kDefaults[] = {"dpup", "dpdown", "dpleft", "dpright", "a",
                                            "b", "leftshoulder", "rightshoulder", "start", "back"};
    return kDefaults[bind_index];
#endif
}

// Which device the player touched last: any pad input beats nothing, any bound key wins back.
void poll_device() {
    if (!g.guid.empty()) {
        for (int i = 0; i < SDL_NumJoysticks(); ++i) {
            if (!SDL_IsGameController(i)) continue;
            SDL_GameController* pad = SDL_GameControllerOpen(i);  // refcounted; the runtime holds it too
            if (!pad) continue;
            bool active = false;
            for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX && !active; ++b)
                active = SDL_GameControllerGetButton(pad, static_cast<SDL_GameControllerButton>(b));
            for (int a = 0; a < SDL_CONTROLLER_AXIS_MAX && !active; ++a)
                active = std::abs(SDL_GameControllerGetAxis(pad, static_cast<SDL_GameControllerAxis>(a))) > 16000;
            SDL_GameControllerClose(pad);
            if (active) { g.style = style_of(g.pad_type); return; }
        }
    }
    const Uint8* keys = SDL_GetKeyboardState(nullptr);
    for (const std::string& k : g.binds.keys) {
        const SDL_Scancode sc = SDL_GetScancodeFromName(k.c_str());
        if (sc != SDL_SCANCODE_UNKNOWN && keys[sc]) { g.style = kKeyboard; return; }
    }
}

// The original's script: sixteen bits a letter, and the names in full-width ones.
void patch_original() {
    std::array<bool, 0x1000> used{};
    const auto at = [](std::size_t p) { return unsigned(g.rom[p] | g.rom[p + 1] << 8); };
    for (std::size_t p = kScript; p < kScriptEnd + 0x10000; p += 2)
        if (at(p) < used.size()) used[at(p)] = true;
    int found = 0;
    for (int c = 0x200; c < int(used.size()) && found < kCount; ++c)
        if (!used[c]) g.slot[found++] = std::uint16_t(c);
    if (found < kCount) return;
    const auto set = [](std::size_t p, unsigned v) { g.rom[p] = std::uint8_t(v), g.rom[p + 1] = std::uint8_t(v >> 8); };
    static const char* const kNames[kCount] = {"A", "B", "L", "R", "START", "SELECT"};
    constexpr unsigned kInk = 0xFF05, kSpace = 0xAC;
    int spans = 0;
    for (std::size_t p = kScript; p + 20 < kScriptEnd + 0x10000; p += 2) {
        if (at(p) != kInk || at(p + 2) != 3) continue;
        for (int b = 0; b < kCount; ++b) {
            const int n = int(std::strlen(kNames[b]));
            bool same = at(p + 4 + 2 * n) == kInk && at(p + 6 + 2 * n) == 0;
            for (int i = 0; i < n && same; ++i) same = at(p + 4 + 2 * i) == unsigned(kOriginalA + kNames[b][i] - 'A');
            if (!same) continue;
            // What the name had more: the color again, two for each, and a space where one is left.
            std::size_t to = p;
            if (n % 2 == 0) set(to, kSpace), to += 2;
            for (int i = 0; i <= (n - 1) / 2; ++i, to += 4) set(to, kInk), set(to + 2, 3);
            set(to, g.slot[b]);
            ++spans;
            break;
        }
    }
    SDL_Log("m3-prompts: %d button mentions now follow the controller", spans);
}

// The seven letters to give away: signs of the Saturns' handwriting that this version's script has nowhere.
bool find_slots() {
    std::array<bool, 256> used{};
    const auto letter = [](std::uint8_t c) { return (c >= 0x21 && c < 0x5B) || (c >= 0x60 && c < 0xEB); };
    for (std::size_t p = kScript; p + 5 < kScriptEnd; ++p) {
        int near = 0;
        for (int i = 0; i < 5; ++i) near += letter(g.rom[p + i]);
        if (near == 5) used[g.rom[p + 1]] = used[g.rom[p + 3]] = true;
    }
    int found = 0;
    for (int c = 0xA2; c < 0xC0 && found <= kCount; ++c)
        if (!used[c]) {
            if (found < kCount) g.slot[found] = std::uint16_t(c);
            else g.blank = std::uint8_t(c);
            ++found;
        }
    return found > kCount;
}

// Points every button mention in the script at the prompt glyphs.
void patch_script() {
    if (g.original) return patch_original();
    if (!find_slots()) return;
    auto enc = [](const char* s) {
        std::string out;
        for (; *s; ++s) out += static_cast<char>(*s - 32);
        return out;
    };
    const std::string names[kCount] = {enc("A"), enc("B"), enc("L"), enc("R"), enc("Start"), enc("Select")};
    static const std::uint8_t kOpen[] = {0xF1, 0x05, 0x03, 0x00}, kClose[] = {0xF1, 0x05, 0x00, 0x00};
    int spans = 0;
    for (std::size_t p = kScript; p + 8 < kScriptEnd; ++p) {
        if (std::memcmp(g.rom + p, kOpen, 4) != 0) continue;
        for (int b = 0; b < kCount; ++b) {
            const std::string& n = names[b];
            const std::size_t at = p + 4;
            if (std::memcmp(g.rom + at, n.data(), n.size()) != 0 ||
                std::memcmp(g.rom + at + n.size(), kClose, 4) != 0)
                continue;
            g.rom[at] = std::uint8_t(g.slot[b]);
            for (std::size_t k = 1; k < n.size(); ++k) g.rom[at + k] = g.blank;
            ++spans;
            break;
        }
    }
    // One tip names the shoulders without the highlight: "L and R", whatever the language has between them.
    constexpr std::uint8_t kSpace = 64, kLetterL = 'L' - 32, kLetterR = 'R' - 32;
    for (std::size_t p = kScript; p + 8 < kScriptEnd; ++p) {
        if (g.rom[p] != kSpace || g.rom[p + 1] != kLetterL || g.rom[p + 2] != kSpace) continue;
        std::size_t to = p + 3;
        while (to < p + 6 && g.rom[to] > kSpace && g.rom[to] < 0x9E) ++to;
        if (to == p + 3 || g.rom[to] != kSpace || g.rom[to + 1] != kLetterR || (g.rom[to + 2] != kSpace && g.rom[to + 2] < 0xF0)) continue;
        g.rom[p + 1] = std::uint8_t(g.slot[kL]);
        g.rom[to + 1] = std::uint8_t(g.slot[kR]);
        ++spans;
    }
    write_glyph(g.blank, Glyph{}, 0);
    SDL_Log("m3-prompts: %d button mentions now follow the controller", spans);
}

void redraw() {
    if (!g.slot[kCount - 1]) return;
    for (int b = 0; b < kCount; ++b) {
        const int i = kBindIndex[b];
        const std::string label = g.style == kTouch      ? kTouchLabels[b]
                                  : g.style == kKeyboard ? key_label(g.binds.keys[i])
                                                         : pad_label(pad_source(i), g.style);
        if (label == g.drawn[b]) continue;
        Glyph gl;
        const int advance = render(label, gl);
        write_glyph(g.slot[b], gl, advance);
        g.drawn[b] = label;
    }
}

}  // namespace

void attach(std::uint8_t* rom, std::size_t size) {
    if (!rom || size != kRomSize || !m3native::same_engine(rom, size)) return;
    g.rom = rom;
    g.original = m3letters::original(rom);
    g.rows = !g.original && m3letters::by_rows(rom);
    for (int c = 0; c < 0x5F && !g.original; ++c) {
        g.letters[c] = read_glyph(c);
        g.letter_width[c] = rom[kWidths + c];
    }
    if (char* base = SDL_GetBasePath()) {
        g.dir = base;
        SDL_free(base);
        if (!g.dir.empty() && (g.dir.back() == '/' || g.dir.back() == '\\')) g.dir.pop_back();
    } else {
        g.dir = ".";
    }
}

void tick() {
    if (!g.rom) return;
    const Uint32 now = SDL_GetTicks();
    if (g.patched && now < g.next_poll) return;
    g.next_poll = now + 250;
    if (!g.patched || now >= g.next_binds) {
        refresh_binds();
        g.next_binds = now + 2000;
        if (!g.patched) g.style = g.guid.empty() ? kNoPad : style_of(g.pad_type);
    }
    if (!g.patched) {
        patch_script();
        g.patched = true;
    }
    if (g.binds.prompt_style > 0)  // 4 = keyboard (the on-screen buttons on Android)
        g.style = g.binds.prompt_style == 4 ? kNoPad : static_cast<Style>(g.binds.prompt_style);
    else poll_device();
    redraw();
}

}  // namespace m3prompts
