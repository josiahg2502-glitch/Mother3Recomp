#include "m3_languages.h"
#include "m3_launcher.h"

#include "m3_mods.h"
#include "m3_paths.h"
#include "m3_discord_auth.h"
#include "m3_updater.h"
#include "m3_update_install.h"
#include "m3_setup.h"
#include "m3_hd2d.h"
#include "hd2d/opening.hpp"

#include <SDL.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <map>
#include <utility>
#include <string>
#include <vector>

#if defined(GBAGAME_RECOMP_UI)
#include "gba_pad_binds.h"
#endif

namespace m3launcher {
namespace {

// 16:9 canvas; deliberately not 240x160 so the in-game bezel hook ignores it.
constexpr int kW = 320, kH = 180;
constexpr std::uint32_t kInk = 0xFF383040u, kDim = 0xFF8A7F86u, kHot = 0xFFC0304Au;

// Scene: the crossroads by the bell tower north of Tazmily (map 36, 64 tiles wide).
constexpr int kSceneMap = 36, kSceneWidthTiles = 64;
struct Point { int x, y; };
// The camera holds on the crossroads (feet at 512,384 sit mid-screen between the bars).
constexpr Point kCamera = {352, 286};
// Walks through the crossroads along the dirt roads: each pass starts just out of view
// and ends once the last member has left it, so the party never turns back on itself.
struct Pass { Point pts[3]; int count; };
constexpr Pass kPasses[] = {
    {{{310, 384}, {774, 384}}, 2},              // west to east
    {{{512, 290}, {512, 554}}, 2},              // north to south
    {{{714, 384}, {512, 384}, {512, 230}}, 3},  // east, turning north
    {{{512, 494}, {512, 384}, {250, 384}}, 3},  // south, turning west
};
constexpr int kPassCount = sizeof kPasses / sizeof kPasses[0];

// stride: frame offsets for step, stand, step, stand; null uses the sprite's ROM walk cycle.
// Duster's ROM cycle is his limp, so the launcher steps him between his two stride poses.
constexpr int kDusterStride[4] = {16, 0, 40, 0};
struct Member { const char* name; int sprite; const int* stride; };
constexpr Member kParty[] = {{"Lucas", 4, nullptr}, {"Kumatora", 13, nullptr},
                             {"Duster", 15, kDusterStride}, {"Boney", 10, nullptr}};
constexpr int kPartySize = 4;
constexpr int kFollowGap = 18;  // frames of leader history between party members

// Window flavors: 7 sets of 6 menu palettes in the ROM; the first of each is the window.
const char* const kFlavors[] = {"Plain", "Mint", "Strawberry", "Banana", "Peanut", "Grape", "Melon"};
const char* const kDisplayModes[] = {"Windowed", "Fullscreen", "Exclusive fullscreen"};
const char* const kScreens[] = {"raw", "backlit", "frontlit", "unlit", "classic"};
const char* const kScreenNames[] = {"Raw", "Backlit", "Frontlit", "Unlit", "Classic"};
const char* const kPromptStyles[] = {"Auto", "Xbox", "PlayStation", "Nintendo", "Keyboard"};

// Standing frames run clockwise from facing down; walk cycles are +8 and +16.
enum Dir { kDown = 0, kLeft = 2, kUp = 4, kRight = 6 };

struct Canvas {
    std::vector<std::uint32_t> px = std::vector<std::uint32_t>(kW * kH);
    void fill(int x, int y, int w, int h, std::uint32_t c) {
        for (int j = std::max(y, 0); j < std::min(y + h, kH); ++j)
            for (int i = std::max(x, 0); i < std::min(x + w, kW); ++i) px[j * kW + i] = c;
    }
    // Draws img with its top-left at (x, y); tint != 0 recolours opaque pixels.
    void draw(const m3assets::Image& img, int x, int y, std::uint32_t tint = 0) {
        for (int j = std::max(0, -y); j < img.h && y + j < kH; ++j)
            for (int i = std::max(0, -x); i < img.w && x + i < kW; ++i) {
                const std::uint32_t c = img.px[j * img.w + i];
                if (c >> 24) px[(y + j) * kW + x + i] = tint ? tint : c;
            }
    }
    // Opaque blit of a kW x kH window of a larger image.
    void blit_view(const m3assets::Image& img, int sx, int sy) {
        for (int j = 0; j < kH && sy + j < img.h; ++j)
            std::copy_n(&img.px[(sy + j) * img.w + sx], std::min(kW, img.w - sx), &px[j * kW]);
    }
};

// Letter by letter, in the outlines of the remaster; they hold the letters of every language.
char32_t next_letter(const std::string& s, std::size_t& at) {
    const unsigned char c = static_cast<unsigned char>(s[at++]);
    int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    char32_t out = more ? c & (0x3F >> more) : c;
    for (; more && at < s.size(); --more) out = out << 6 | (static_cast<unsigned char>(s[at++]) & 63);
    return out;
}
const opening::Letter& letter_of(char32_t c) {
    if (c < 128) return opening::letters[c >= 32 && c < 127 ? c - 32 : 0];
    const auto* i = std::lower_bound(std::begin(opening::more), std::end(opening::more), c, [](const auto& q, char32_t to) { return q.c < to; });
    return i == std::end(opening::more) || i->c != c ? opening::letters['?' - 32] : i->letter;
}

// What lies over the village: windows, lines of text, boxes. It is noted down as a list, which is
// drawn at the size of the display, and only when it is no longer the same.
struct Sheet {
    struct Item {
        enum Kind { Window, Box, Arrow, Text } kind;
        int x, y, w, h;
        std::uint32_t color, rim;
        std::string words;
        bool operator==(const Item&) const = default;
    };
    std::vector<Item> items, shown;
    int k = 0;
    std::vector<std::uint32_t> px;  // 0xAARRGGBB, straight alpha
    // Letters as high as those of the game's font, set a little narrower.
    static constexpr float kEm = 7.0f / opening::capital, kWide = kEm * .97f;
    // Japanese letters fill their squares, and would touch from line to line.
    static constexpr float scale(char32_t c) { return c >= 0x2E80 ? .86f : 1.f; }
    static float wide_of(char32_t c) { return letter_of(c).wide * kWide * scale(c); }

    void blend(int x, int y, std::uint32_t c, float a) {
        if (a <= 0 || unsigned(x) >= unsigned(kW * k) || unsigned(y) >= unsigned(kH * k)) return;
        std::uint32_t& d = px[std::size_t(y) * kW * k + x];
        const float under = (d >> 24) / 255.f, all = a + under * (1 - a);
        std::uint32_t out = std::uint32_t(all * 255 + .5f) << 24;
        for (int s : {0, 8, 16}) out |= std::uint32_t(((c >> s & 255) * a + (d >> s & 255) * under * (1 - a)) / all + .5f) << s;
        d = out;
    }
    void round_box(float l, float t, float r, float b, float radius, std::uint32_t c) {
        const float x0 = l * k, y0 = t * k, x1 = r * k, y1 = b * k, q = radius * k;
        for (int y = int(y0); y < int(y1 + 1); ++y)
            for (int x = int(x0); x < int(x1 + 1); ++x) {
                const float u = std::abs(x + .5f - (x0 + x1) / 2) - ((x1 - x0) / 2 - q), v = std::abs(y + .5f - (y0 + y1) / 2) - ((y1 - y0) / 2 - q);
                const float away = std::hypot(std::max(u, 0.f), std::max(v, 0.f)) + std::min(std::max(u, v), 0.f) - q;
                blend(x, y, c, std::clamp(.5f - away, 0.f, 1.f));
            }
    }
    // True if the picture changed.
    bool draw(int size) {
        if (size == k && items == shown) return false;
        k = size;
        shown = items;
        px.assign(std::size_t(kW * k) * kH * k, 0);
        for (const Item& i : items) {
            const float x = float(i.x), y = float(i.y);
            if (i.kind == Item::Window) {
                round_box(x + 1, y + 1, x + i.w - 1, y + i.h - 1, 4, 0xFF000000u);
                round_box(x + 2.5f, y + 2.5f, x + i.w - 2.5f, y + i.h - 2.5f, 3, i.rim);
                round_box(x + 4.5f, y + 4.5f, x + i.w - 4.5f, y + i.h - 4.5f, 2, i.color);
            } else if (i.kind == Item::Box) {
                round_box(x, y, x + i.w, y + i.h, 1, i.color);
            } else if (i.kind == Item::Arrow) {
                // w: 1 points right, -1 left. As wide and high as the seven rows it had.
                const float l = x * k, mid = (y + .5f) * k, wide = 4.6f * k, high = 3.6f * k;
                for (int py = int(mid - high) - 1; py <= int(mid + high) + 1; ++py)
                    for (int q = -1; q <= int(wide) + 1; ++q) {
                        const float in = i.w > 0 ? q + .5f : wide - q - .5f, edge = high * (1 - in / wide) - std::abs(py + .5f - mid);
                        blend(int(l) + q, py, i.color, std::clamp(edge * .8f + .5f, 0.f, 1.f) * std::clamp(in + .5f, 0.f, 1.f));
                    }
            } else {
                float at = x;
                const float wide = kWide * (i.w ? i.w / 1000.f : 1);
                for (std::size_t n = 0; n < i.words.size();) {
                    const char32_t c = next_letter(i.words, n);
                    const auto& letter = letter_of(c);
                    const float size = scale(c);
                    const auto q = opening::draw({0, letter.mark, at, y + (size < 1 ? 7.1f : 7.6f), wide * size / 1000, kEm * size / 1000, 0}, float(k), 0, 0);
                    for (int v = 0; v < q.h; ++v) for (int u = 0; u < q.w; ++u) blend(q.x + u, q.y + v, i.color, q.cover[std::size_t(v) * q.w + u]);
                    at += letter.wide * wide * size;
                }
            }
        }
        return true;
    }
};

struct Ui {
    Sheet cv;
    std::uint32_t paper = 0xFFFFFFFFu, rim = 0xFFFFFFFFu;  // of the chosen window flavor
    static float across(const std::string& words) {
        float w = 0;
        for (std::size_t n = 0; n < words.size();) w += Sheet::wide_of(next_letter(words, n));
        return w;
    }
    int width(const std::string& s) const { return int(std::ceil(across(m3languages::say(s)))); }
    // Words longer than their room are set narrower.
    void text(const std::string& s, int x, int y, std::uint32_t color = kInk, int room = 0) {
        const std::string words = m3languages::say(s);
        const float wide = room ? across(words) : 0;
        cv.items.push_back({Sheet::Item::Text, x, y, wide > room ? std::max(600, int(room * 1000 / wide)) : 0, 0, color, 0, words});
    }
    void window(int x, int y, int w, int h) { cv.items.push_back({Sheet::Item::Window, x, y, w, h, paper, rim, {}}); }
    void box(int x, int y, int w, int h, std::uint32_t color) { cv.items.push_back({Sheet::Item::Box, x, y, w, h, color, 0, {}}); }
    std::string fit(std::string s, int limit) const {
        s = m3languages::say(s);
        float remaining = float(limit);
        for (std::size_t i = 0; i < s.size();) {
            const std::size_t from = i;
            remaining -= Sheet::wide_of(next_letter(s, i));
            if (remaining < 0) { s.resize(from); break; }
        }
        return s;
    }
    void text_right(const std::string& s, int right, int y, std::uint32_t color = kInk) {
        text(s, right - width(s), y, color);
    }
    // Right-pointing triangle. Callers pass the text's y + 4, the middle of its capitals.
    void cursor(int x, int y, std::uint32_t color = kInk) {
        cv.items.push_back({Sheet::Item::Arrow, x, y, 1, 0, color, 0, {}});
    }
    void cursor_left(int x, int y, std::uint32_t color) {
        cv.items.push_back({Sheet::Item::Arrow, x, y, -1, 0, color, 0, {}});
    }
    // "< value >" right-aligned at `right`, used for adjustable settings.
    void choice(const std::string& v, int right, int y, bool active) {
        const std::uint32_t c = active ? kHot : kInk;
        if (!active) { text_right(v, right, y, c); return; }
        cursor(right - 4, y + 4, c);
        text_right(v, right - 8, y, c);
        cursor_left(right - 8 - width(v) - 8, y + 4, c);
    }
};

enum class Input { None, Up, Down, Left, Right, Confirm, Back, PrevPage, NextPage };

Input map_key(SDL_Keycode k) {
    switch (k) {
        case SDLK_UP: case SDLK_w: return Input::Up;
        case SDLK_DOWN: case SDLK_s: return Input::Down;
        case SDLK_LEFT: case SDLK_a: return Input::Left;
        case SDLK_RIGHT: case SDLK_d: return Input::Right;
        case SDLK_RETURN: case SDLK_x: case SDLK_SPACE: return Input::Confirm;
        case SDLK_ESCAPE: case SDLK_z: case SDLK_BACKSPACE: return Input::Back;
        case SDLK_q: case SDLK_PAGEUP: return Input::PrevPage;
        case SDLK_e: case SDLK_PAGEDOWN: return Input::NextPage;
        default: return Input::None;
    }
}

Input map_button(Uint8 b) {
    switch (b) {
        case SDL_CONTROLLER_BUTTON_DPAD_UP: return Input::Up;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return Input::Down;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return Input::Left;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return Input::Right;
        case SDL_CONTROLLER_BUTTON_A: case SDL_CONTROLLER_BUTTON_START: return Input::Confirm;
        case SDL_CONTROLLER_BUTTON_B: case SDL_CONTROLLER_BUTTON_BACK: return Input::Back;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return Input::PrevPage;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return Input::NextPage;
        default: return Input::None;
    }
}

// The left stick drives menus like the D-pad: one step per push past the threshold.
struct Stick {
    bool held[2] = {false, false};
    Input input(const SDL_ControllerAxisEvent& a) {
        if (a.axis != SDL_CONTROLLER_AXIS_LEFTX && a.axis != SDL_CONTROLLER_AXIS_LEFTY) return Input::None;
        const int k = a.axis == SDL_CONTROLLER_AXIS_LEFTY;
        if (std::abs(a.value) < 12000) { held[k] = false; return Input::None; }
        if (held[k] || std::abs(a.value) < 20000) return Input::None;
        held[k] = true;
        if (k) return a.value < 0 ? Input::Up : Input::Down;
        return a.value < 0 ? Input::Left : Input::Right;
    }
};

struct Step { Point at; Dir dir; };

// Moves the leader 1px per frame toward the next point of the current pass.
struct Walker {
    int pass = 0, target = 1;
    Point at = kPasses[0].pts[0];
    Dir dir = kRight;
    std::deque<Step> history;
    void tick() {
        const Point t = kPasses[pass].pts[target];
        if (at.x == t.x && at.y == t.y && ++target == kPasses[pass].count) {
            pass = (pass + 1) % kPassCount;  // everyone is out of view: start the next road
            target = 1;
            at = kPasses[pass].pts[0];
            history.clear();
        }
        const Point n = kPasses[pass].pts[target];
        if (n.x != at.x) { dir = n.x > at.x ? kRight : kLeft; at.x += n.x > at.x ? 1 : -1; }
        else if (n.y != at.y) { dir = n.y > at.y ? kDown : kUp; at.y += n.y > at.y ? 1 : -1; }
        history.push_front({at, dir});
        if (history.size() > std::size_t(kFollowGap * kPartySize)) history.pop_back();
    }
    Step member(int k) const {
        const std::size_t i = std::size_t(k * kFollowGap);
        return i < history.size() ? history[i] : (history.empty() ? Step{at, dir} : history.back());
    }
};

// Names an SDL gamepad source ("a", "leftshoulder", "lefty-") the way the
// connected controller labels it.
std::string pad_name(const std::string& src, SDL_GameControllerType type) {
    const bool ps = type == SDL_CONTROLLER_TYPE_PS3 || type == SDL_CONTROLLER_TYPE_PS4 ||
                    type == SDL_CONTROLLER_TYPE_PS5;
    const bool nin = type == SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO;
    struct Row { const char *sdl, *xbox, *playstation, *nintendo; };
    // SDL names face buttons by position, so Nintendo's labels are swapped.
    static const Row kRows[] = {
        {"a", "A", "Cross", "B"},          {"b", "B", "Circle", "A"},
        {"x", "X", "Square", "Y"},         {"y", "Y", "Triangle", "X"},
        {"leftshoulder", "LB", "L1", "L"}, {"rightshoulder", "RB", "R1", "R"},
        {"triggerleft", "LT", "L2", "ZL"}, {"triggerright", "RT", "R2", "ZR"},
        {"lefttrigger+", "LT", "L2", "ZL"}, {"righttrigger+", "RT", "R2", "ZR"},
        {"triggerleft+", "LT", "L2", "ZL"}, {"triggerright+", "RT", "R2", "ZR"},
        {"lefttrigger", "LT", "L2", "ZL"}, {"righttrigger", "RT", "R2", "ZR"},
        {"back", "View", "Share", "-"},    {"start", "Menu", "Options", "+"},
        {"guide", "Xbox", "PS", "Home"},   {"leftstick", "LS", "L3", "LS"},
        {"rightstick", "RS", "R3", "RS"},  {"dpup", "D-Up", "D-Up", "D-Up"},
        {"dpdown", "D-Down", "D-Down", "D-Down"},
        {"dpleft", "D-Left", "D-Left", "D-Left"},
        {"dpright", "D-Right", "D-Right", "D-Right"},
        {"leftx-", "LS Left", "LS Left", "LS Left"},
        {"leftx+", "LS Right", "LS Right", "LS Right"},
        {"lefty-", "LS Up", "LS Up", "LS Up"},
        {"lefty+", "LS Down", "LS Down", "LS Down"},
    };
    for (const Row& r : kRows)
        if (src == r.sdl) return ps ? r.playstation : nin ? r.nintendo : r.xbox;
    return src.empty() ? "-" : src;
}

std::string assist_pad_label(int binding, SDL_GameControllerType type) {
    if (binding <= 0) return "-";
    if (binding < 100) {
        const char* s = SDL_GameControllerGetStringForButton(static_cast<SDL_GameControllerButton>(binding - 1));
        return pad_name(s ? s : "", type);
    }
    const int encoded = binding - 100;
    const int code = encoded / 2;
    const bool pos = (encoded & 1) != 0;
    const char* ax = SDL_GameControllerGetStringForAxis(static_cast<SDL_GameControllerAxis>(code));
    if (!ax) return "-";
    std::string raw = ax;
    if (code != SDL_CONTROLLER_AXIS_TRIGGERLEFT && code != SDL_CONTROLLER_AXIS_TRIGGERRIGHT)
        raw += pos ? "+" : "-";
    return pad_name(raw, type);
}

std::string assist_key_label(int sc) {
    if (sc <= 0 || sc >= SDL_NUM_SCANCODES) return "-";
    const char* name = SDL_GetScancodeName(static_cast<SDL_Scancode>(sc));
    return (name && *name) ? name : "-";
}

// Gamepad binds live in input.ini through recomp-ui's per-controller store.
struct Pads {
    std::string path, guid;
    SDL_GameControllerType type = SDL_CONTROLLER_TYPE_UNKNOWN;
    void refresh() {
        guid.clear();
        for (int i = 0; i < SDL_NumJoysticks(); ++i)
            if (SDL_IsGameController(i)) {
                char buf[64];
                SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(i), buf, sizeof buf);
                guid = buf;
                type = SDL_GameControllerTypeForIndex(i);
                break;
            }
    }
#if defined(GBAGAME_RECOMP_UI)
    bool available() const { return !guid.empty(); }
    std::string label(int b) const {
        char out[64] = {};
        rui_pad_binds_label(&kGbaPadSpec, path.c_str(), guid.c_str(), b, out, sizeof out);
        return pad_name(out, type);
    }
    void set(int b, int kind, int code, int dir) {
        rui_pad_binds_set(&kGbaPadSpec, path.c_str(), guid.c_str(), b, kind, code, dir);
    }
    void reset() { rui_pad_binds_reset(&kGbaPadSpec, path.c_str(), guid.c_str()); }
#else
    bool available() const { return false; }
    std::string label(int) const { return "-"; }
    void set(int, int, int, int) {}
    void reset() {}
#endif
};

enum class Page { Main, Settings, Controls, Mods, Account, Updates };
const char* const kItems[] = {"Play", "Settings", "Controls", "Mods", "Account", "Bonus", "Quit"};
constexpr int kItemCount = 7, kBonusItem = 5;
constexpr int kSettingRows = 15;  // Language, 12 options, Import a save, Change game files
constexpr int kLanguageSetting = 13, kLookSetting = 14;  // the art style, for the HD view
constexpr int kControlRows = m3settings::kButtonCount + 3;  // GBA + rewind + fast-forward + reset
constexpr int kControlPitch = 9;

// Shared layout: the renderer and the mouse hit-tests use the same rows.
constexpr int kPx = 8, kPy = 26, kLabelX = kPx + 18, kValueRight = kPx + 38 * 8 - 14, kHintY = kPy + 136;
constexpr int kRowPitch = 10;
constexpr int kSettingTop = kPy + 8;
constexpr int kControlTop = kPy + 16;
constexpr int kModTop = kPy + 10;
constexpr int kModPitch = 13;
constexpr int kModVisible = 7;

constexpr int kAccountTop = kPy + 72, kUpdateTop = kPy + 35;
constexpr int kNoteLines = 5;
constexpr const char* kFieldViews[] = {"HD Remaster", "Classic 3:2", "Wide 16:10", "Wide 16:9"};
int field_view(const m3settings::Settings& st) {
    return st.hd2d ? 0 : st.view_width == 284 ? 3 : st.view_width == 256 ? 2 : 1;
}

// Smooth motion only shows on a display of 100 Hz or more (m3_smooth.cpp).
int display_hz(SDL_Window* win) {
    SDL_DisplayMode mode{};
    const int index = SDL_GetWindowDisplayIndex(win);
    return SDL_GetCurrentDisplayMode(index < 0 ? 0 : index, &mode) == 0 ? mode.refresh_rate : 0;
}

void apply_display(SDL_Window* win, int mode) {
    SDL_SetWindowFullscreen(win, mode == 1 ? SDL_WINDOW_FULLSCREEN_DESKTOP : mode == 2 ? SDL_WINDOW_FULLSCREEN : 0);
}

}  // namespace

Result run(const m3assets::Rom& rom, m3settings::Settings& st, const std::string& dir, bool bonus, int own, bool welcome) {
    const auto speaking = [&] { return own == m3languages::kOwn || st.language.empty() ? own : m3languages::named(st.language); };
    m3languages::speak(speaking());
    const m3assets::Image scene = rom.map(kSceneMap, kSceneWidthTiles);
    if (scene.w < kW || scene.h < kH) return Result::Play;  // can't draw the launcher; just boot
    if (SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) return Result::Play;
    // As large as the desktop's own things: 125 % there is 125 % here.
    float dpi = 96;
#if defined(_WIN32)
    if (SDL_GetDisplayDPI(0, &dpi, nullptr, nullptr) != 0 || dpi < 96) dpi = 96;
#endif
    SDL_Window* win = SDL_CreateWindow("MOTHER 3", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                       int(kW * 4 * dpi / 96), int(kH * 4 * dpi / 96), SDL_WINDOW_RESIZABLE);
    SDL_Renderer* ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : nullptr;
    SDL_Texture* tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, kW, kH) : nullptr;
    if (!tex) {
        if (ren) SDL_DestroyRenderer(ren);
        if (win) SDL_DestroyWindow(win);
        SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER);
        return Result::Play;  // fall back to booting the game rather than blocking the player
    }
    SDL_RenderSetLogicalSize(ren, kW, kH);
    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_NONE);
    // The village and what lies over it, each as fine as the display.
    SDL_Texture *live = nullptr, *over = nullptr;
    int live_w = 0, over_k = 0;
    apply_display(win, st.fullscreen);
    for (int i = 0; i < SDL_NumJoysticks(); ++i)
        if (SDL_IsGameController(i)) SDL_GameControllerOpen(i);
    Pads pads{dir + "/input.ini", {}};
    pads.refresh();
#if defined(GBAGAME_RECOMP_UI)
    rui_pad_binds_init(&kGbaPadSpec, pads.path.c_str());
#endif

    // Windows are rebuilt whenever the flavor changes.
    int built_flavor = -1;
    constexpr int kBarH = 24, kPageW = 38 * 8, kPageH = 19 * 8, kBoxW = 28 * 8, kBoxH = 7 * 8;
    constexpr int kTonguePitch = 12, kTongueTop = 50;
    Ui ui;
    auto build_windows = [&] {
        const m3assets::Image bar = rom.window(kW / 8, 3, st.flavor * 6);
        ui.rim = bar.px[4 * bar.w + bar.w / 2];
        ui.paper = bar.px[12 * bar.w + bar.w / 2];
        built_flavor = st.flavor;
    };

    // Test hooks: M3_LAUNCHER_PAGE opens a page; M3_LAUNCHER_SHOT saves the canvas and quits;
    // M3_LAUNCHER_PADS="frame:button,..." (SDL button numbers) presses controller buttons.
    const char* shot = std::getenv("M3_LAUNCHER_SHOT");
    const char* pad_script = std::getenv("M3_LAUNCHER_PADS");
    const int shot_frame = std::getenv("M3_LAUNCHER_SHOT_FRAME") ? std::atoi(std::getenv("M3_LAUNCHER_SHOT_FRAME")) : 150;
    Page page = Page::Main;
    int cursor_at = 0;
    if (const char* p = std::getenv("M3_LAUNCHER_PAGE")) {
        page = static_cast<Page>(std::clamp(std::atoi(p), 0, 5));
        cursor_at = page == Page::Updates ? kItemCount : static_cast<int>(page);
    }

    std::vector<int> item_x;
    const auto lay_out = [&] {
        int all = 0;
        for (int i = 0; i < kItemCount; ++i) if (i != kBonusItem || bonus) all += ui.width(kItems[i]);
        const int gap = std::min(16, (kW - 22 - all) / (kItemCount - 2 + bonus));
        item_x.clear();
        for (int i = 0, x = 14; i < kItemCount; ++i) {  // same column as the page text below
            item_x.push_back(x);
            if (i != kBonusItem || bonus) x += ui.width(kItems[i]) + gap;
        }
    };
    lay_out();

    // The languages that can be made from the player's file, each by its own name.
    std::vector<int> tongues;
    for (int i = 0; i < m3languages::kCount; ++i) if (own != m3languages::kOwn && (i == own || m3languages::packed(dir, i))) tongues.push_back(i);
    bool choosing = welcome && tongues.size() > 1;
    int tongue_row = 0;
    const auto find_tongue = [&] { tongue_row = int(std::find(tongues.begin(), tongues.end(), speaking()) - tongues.begin()); if (tongue_row == int(tongues.size())) tongue_row = 0; };
    const auto speak = [&](int language) {
        st.language = m3languages::kAll[language].code;
        m3languages::speak(language);
        lay_out();
    };
    find_tongue();

    // Party sprite frames, decoded from the ROM once each (the walk cycles a few).
    std::map<std::pair<int, int>, m3assets::Image> sprite_frames;
    auto sprite_frame = [&](int sprite, int f) -> const m3assets::Image& {
        auto it = sprite_frames.find({sprite, f});
        if (it == sprite_frames.end()) it = sprite_frames.emplace(std::make_pair(sprite, f), rom.sprite_frame(sprite, f)).first;
        return it->second;
    };

    Walker walker;
    Stick stick;
    int row = 0, frame = 0, since = 0;
    double ticks_due = 0;  // 60 Hz steps owed to the party walk
    Uint64 last_tick = SDL_GetPerformanceCounter();
    bool capturing = false, running = true, using_pad = false, using_mouse = false;
    Result result = Result::Quit;

    std::vector<m3mods::Mod> mods;
    int mods_scroll = 0;
    m3discord::Config discord_cfg = m3discord::load_config(dir);
    m3discord::Session discord_session;
    if (!discord_cfg.client_id.empty()) discord_session = m3discord::load_session(dir);
    m3updater::Config upd_cfg = m3updater::load_config(dir);
    m3updater::State upd_state;
    upd_state.patch_notes = m3updater::load_local_notes(dir);
    bool update_prompt = false;
    int prompt_row = 0;
    int notes_scroll = 0;
    auto open_mods = [&] {
        mods = m3mods::list(dir);
        m3mods::classify(dir, rom.bytes(), mods);
        mods_scroll = 0;
    };
    m3extras::set(m3extras::kLook, st.extras[m3extras::kLook]);
    if (page == Page::Mods) open_mods();
    auto leave_page = [&] {
        if (page == Page::Mods) m3mods::save_enabled(dir, mods);
        else if (page == Page::Account) m3discord::cancel_login();
        else if (page == Page::Settings || page == Page::Controls) m3settings::save(dir, st);
        page = Page::Main;
        capturing = false;
    };
    auto open_page = [&](Page p) {
        page = p;
        cursor_at = p == Page::Updates ? kItemCount : static_cast<int>(p);
        row = 0;
        if (p == Page::Mods) open_mods();
        if (p == Page::Updates) notes_scroll = 0;
    };
    // Keep the last two file actions accessible while hiding Stretch for HD.
    // With the HD view, picture and sound are the remaster's own: no Field view,
    // Audio or Stretch rows.
    auto setting_index = [&](int row) { const int i = row - 1; return !row ? kLanguageSetting : st.hd2d ? (!i ? kLookSetting : i < 8 ? i - 1 : i == 8 ? 8 : i + 2) : i; };
    auto setting_rows = [&] { return st.hd2d ? kSettingRows - 3 : kSettingRows - 1; };
    // Bottom-of-page help in the labels of whatever the player last pressed.
    auto hint = [&](const char* confirm) {
        if (using_mouse) {
            if (page == Page::Settings)
                return std::string("Click arrows to change   Right-click Back");
            return std::string("Click ") + confirm + "   Right-click Back   Wheel Select";
        }
        if (!using_pad) return std::string("X ") + confirm + "    Z Back    Q / E Page";
        return pad_name("a", pads.type) + " " + confirm + "    " + pad_name("b", pads.type) + " Back    " +
               pad_name("leftshoulder", pads.type) + " / " + pad_name("rightshoulder", pads.type) + " Page";
    };
    auto setting_value = [&](int i) -> std::string {
        switch (i) {
            case 0: return kFlavors[st.flavor];
            case 1: return kDisplayModes[st.fullscreen];
            case 2: return std::to_string(st.scale) + "x";
            case 3: return st.sharp_filter ? "Sharp" : "Pixel";
            case 4:
                for (int s = 0; s < 5; ++s)
                    if (st.screen == kScreens[s]) return kScreenNames[s];
                return kScreenNames[0];
            case 5: return std::to_string(st.volume) + "%";
            case 6: return kPromptStyles[st.prompt_style];
            case 7: return kFieldViews[field_view(st)];
            case 8:
                return st.smooth == 2 ? "Smooth (always)" : !st.smooth ? "60"
                    : display_hz(win) == 0 ? "Smooth"
                    : display_hz(win) >= 100 ? std::to_string(display_hz(win)) + " (smooth)"
                                             : "Smooth (needs 100 Hz+)";
            case 9: return st.audio == m3settings::kAudioOriginal ? "Original"
                          : st.audio == m3settings::kAudioHqPatch ? "HQ patch (legacy)" : "Doorknob";
            case 10: return st.fill_display ? "Stretch" : "Keep ratio";
            case kLookSetting: return m3extras::kLooks[st.extras[m3extras::kLook]];
            case kLanguageSetting: return own == m3languages::kOwn ? "As in your file" : m3languages::kAll[std::max(0, speaking())].name;
            default: return "";
        }
    };
    auto change_setting = [&](int delta) {
        switch (setting_index(row)) {
            case 0: st.flavor = (st.flavor + 7 + delta) % 7; break;
            case 1: st.fullscreen = (st.fullscreen + 3 + delta) % 3; apply_display(win, st.fullscreen); break;
            case 2: st.scale = std::clamp(st.scale + delta, 1, 10); break;
            case 3: st.sharp_filter = !st.sharp_filter; break;
            case 4: {
                int i = 0;
                while (i < 5 && st.screen != kScreens[i]) ++i;
                st.screen = kScreens[((i % 5) + 5 + delta) % 5];
                break;
            }
            case 5: st.volume = std::clamp(st.volume + delta * 10, 0, 100); break;
            case 6: st.prompt_style = (st.prompt_style + 5 + delta) % 5; break;
            case 7: {
#if defined(_WIN32)
                const int view = (field_view(st) + 4 + delta) % 4;
#else
                const int view = (field_view(st) + 2 + delta) % 3 + 1;
#endif
                st.hd2d = view == 0;
                st.view_width = view == 3 ? 284 : view == 2 ? 256 : 240;
                st.widescreen = st.view_width > 240;
                break;
            }
            case 8: st.smooth = (st.smooth + 3 + delta) % 3; break;
            case 9: st.audio = (st.audio + 3 + delta) % 3; break;
            case 10: st.fill_display = !st.fill_display; break;
            case kLookSetting:
                st.extras[m3extras::kLook] = (st.extras[m3extras::kLook] + 3 + delta) % 3;
                m3extras::set(m3extras::kLook, st.extras[m3extras::kLook]);
                break;
            case kLanguageSetting:
                if (tongues.size() < 2) break;
                find_tongue();
                speak(tongues[std::size_t((tongue_row + int(tongues.size()) + delta) % int(tongues.size()))]);
                break;
        }
    };

    auto item_at = [&](int x, int y) {
        if (y >= kH - 24 && y < kH && x >= 4 && x < 22 + ui.width("Updates")) return kItemCount;
        if (y >= 0 && y < 24)
            for (int i = 0; i < kItemCount; ++i)
                if ((i != kBonusItem || bonus) && x >= item_x[i] - 8 && x < item_x[i] + ui.width(kItems[i]) + 6) return i;
        return -1;
    };
    auto list_row = [](int y, int top, int pitch, int count) {
        if (y < top) return -1;
        const int i = (y - top) / pitch;
        return i < count ? i : -1;
    };
    auto hover = [&](int x, int y) {
        if (choosing) {
            if (x < (kW - kBoxW) / 2 || x >= (kW + kBoxW) / 2) return false;
            const int i = list_row(y, kTongueTop, kTonguePitch, int(tongues.size()));
            if (i >= 0) tongue_row = i;
            return i >= 0;
        }
        if (update_prompt) {
            if (x < (kW - kBoxW) / 2 || x >= (kW + kBoxW) / 2) return false;
            const int i = list_row(y, (kH - kBoxH) / 2 + 23, 12, 2);
            if (i >= 0) prompt_row = i;
            return i >= 0;
        }
        if (page == Page::Main) {
            int tab = item_at(x, y);
            if (tab >= 0) cursor_at = tab;
            return tab >= 0;
        }
        if (x < kPx || x >= kPx + 38 * 8) return false;
        int i = -1;
        if (page == Page::Settings) i = list_row(y, kSettingTop, kRowPitch, setting_rows());
        if (page == Page::Controls) i = list_row(y, kControlTop, kControlPitch, kControlRows);
        if (page == Page::Account) i = list_row(y, kAccountTop, 13, 3);
        if (page == Page::Updates) i = list_row(y, kUpdateTop, 12, 2);
        if (page == Page::Mods) {
            const int v = list_row(y, kModTop, kModPitch, kModVisible);
            if (v >= 0 && mods_scroll + v < int(mods.size())) i = mods_scroll + v;
            if (list_row(y, kModTop + kModPitch * kModVisible + 4, 12, 1) == 0) i = int(mods.size());
        }
        if (i >= 0) row = i;
        return i >= 0;
    };

    while (running) {
        SDL_Event e;
        while (running && SDL_PollEvent(&e)) {
            // The renderer's hidden window keeps SDL from turning a closed window into SDL_QUIT.
            if (e.type == SDL_QUIT || (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_CLOSE &&
                                       e.window.windowID == SDL_GetWindowID(win))) { running = false; break; }
            if (e.type == SDL_CONTROLLERDEVICEADDED) { SDL_GameControllerOpen(e.cdevice.which); pads.refresh(); }
            if (e.type == SDL_CONTROLLERDEVICEREMOVED) pads.refresh();

            if (capturing) {
                const int b = row;
                const int assist = b - m3settings::kButtonCount;
                if (b < 0 || b >= kControlRows - 1) {
                    capturing = false;
                } else if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                    const auto key = e.key.keysym.scancode;
                    if (key != SDL_SCANCODE_ESCAPE) {
                        if (assist >= 0) st.assist_keys[assist] = int(key);
                        else st.keys[b] = SDL_GetScancodeName(key);
                    }
                    capturing = false;
                } else if (e.type == SDL_CONTROLLERBUTTONDOWN) {
                    if (assist >= 0) st.assist_pads[assist] = e.cbutton.button + 1;
                    else pads.set(b, 1, e.cbutton.button, 0);
                    capturing = false;
                } else if (e.type == SDL_CONTROLLERAXISMOTION) {
                    const int axis = e.caxis.axis;
                    const bool trigger = axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT ||
                                         axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
                    if ((trigger ? e.caxis.value : std::abs(e.caxis.value)) > 20000) {
                        const bool positive = e.caxis.value > 0;
                        if (assist >= 0) st.assist_pads[assist] = 100 + axis * 2 + int(positive);
                        else pads.set(b, 2, axis, positive ? 1 : -1);
                        capturing = false;
                    }
                } else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_RIGHT) {
                    capturing = false;
                }
                continue;
            }

            // SDL_RenderSetLogicalSize has already mapped events onto our canvas.
            Input in = Input::None;
            if (e.type == SDL_MOUSEMOTION) {
                using_mouse = true;
                hover(e.motion.x, e.motion.y);
                continue;
            }
            if (e.type == SDL_KEYDOWN && !e.key.repeat) in = map_key(e.key.keysym.sym);
            else if (e.type == SDL_CONTROLLERBUTTONDOWN) in = map_button(e.cbutton.button);
            else if (e.type == SDL_CONTROLLERAXISMOTION) in = stick.input(e.caxis);
            else if (e.type == SDL_MOUSEWHEEL) {
                using_mouse = true;
                const int dy = e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.y : e.wheel.y;
                if (page == Page::Updates) {
                    notes_scroll = std::clamp(notes_scroll - dy, 0, std::max(0, int(upd_state.patch_notes.size()) - kNoteLines));
                    continue;
                }
                if (dy) in = dy > 0 ? Input::Up : Input::Down;
            } else if (e.type == SDL_MOUSEBUTTONDOWN) {
                using_mouse = true;
                if (e.button.button == SDL_BUTTON_RIGHT) in = Input::Back;
                if (e.button.button == SDL_BUTTON_LEFT) {
                    const int x = e.button.x, y = e.button.y;
                    if (x < 0 || x >= kW || y < 0 || y >= kH) continue;
                    const int tab = item_at(x, y);
                    if (!update_prompt && !choosing && tab >= 0 && (page == Page::Main || tab < kItemCount)) {
                        if (page != Page::Main && page != Page::Updates && tab == static_cast<int>(page)) continue;
                        if (page != Page::Main) leave_page();
                        cursor_at = tab;
                        in = Input::Confirm;
                    } else if (hover(x, y)) {
                        in = Input::Confirm;
                        if (page == Page::Settings && row < setting_rows() - 2) {
                            const int left = kValueRight - 16 - ui.width(setting_value(setting_index(row)));
                            if (x >= left - 4 && x <= left + 8) in = Input::Left;
                        }
                    }
                }
            }
            if (in == Input::None) continue;
            using_pad = e.type == SDL_CONTROLLERBUTTONDOWN || e.type == SDL_CONTROLLERAXISMOTION;
            if (e.type == SDL_KEYDOWN || using_pad) using_mouse = false;

            if (choosing) {
                const int count = int(tongues.size());
                if (in == Input::Up || in == Input::Left) tongue_row = (tongue_row + count - 1) % count;
                if (in == Input::Down || in == Input::Right) tongue_row = (tongue_row + 1) % count;
                if (in == Input::Confirm) speak(tongues[std::size_t(tongue_row)]), m3settings::save(dir, st);
                if (in == Input::Confirm || in == Input::Back) choosing = false;
                continue;
            }

            if (in == Input::PrevPage || in == Input::NextPage) {
                if (update_prompt) continue;
                const int count = static_cast<int>(Page::Updates);
                const int step = in == Input::NextPage ? 1 : -1;
                const int at = page == Page::Main ? (step > 0 ? 0 : 1) : static_cast<int>(page);
                if (page != Page::Main) leave_page();
                open_page(static_cast<Page>((at - 1 + step + count) % count + 1));
                continue;
            }

            switch (page) {
                case Page::Main:
                    if (in == Input::Left || in == Input::Up) cursor_at = (cursor_at + kItemCount) % (kItemCount + 1);
                    if (in == Input::Right || in == Input::Down) cursor_at = (cursor_at + 1) % (kItemCount + 1);
                    if (cursor_at == kBonusItem && !bonus) cursor_at += in == Input::Left || in == Input::Up ? -1 : 1;
                    if (in == Input::Back) cursor_at = kItemCount - 1;
                    if (in == Input::Confirm) {
                        if (cursor_at == 0) { result = Result::Play; running = false; }
                        else if (cursor_at == kBonusItem) { result = Result::Bonus; running = false; }
                        else if (cursor_at == kItemCount - 1) running = false;
                        else if (cursor_at == kItemCount) open_page(Page::Updates);
                        else open_page(static_cast<Page>(cursor_at));
                    }
                    break;
                case Page::Settings:
                    if (in == Input::Up) row = (row + setting_rows() - 1) % setting_rows();
                    if (in == Input::Down) row = (row + 1) % setting_rows();
                    if (in == Input::Left) change_setting(-1);
                    if (in == Input::Confirm && row == setting_rows() - 1) {
                        leave_page();
                        result = Result::ChangeFiles;
                        running = false;
                    } else if (in == Input::Confirm && row == setting_rows() - 2) {
                        m3setup::import_save(m3setup::save_path(dir, st, own, speaking()));
                    } else if (in == Input::Confirm && setting_index(row) == kLanguageSetting && tongues.size() > 1) {
                        find_tongue();
                        choosing = true;
                    } else if (in == Input::Right || in == Input::Confirm) change_setting(1);
                    if (in == Input::Back) leave_page();
                    break;
                case Page::Controls:
                    if (in == Input::Up) row = (row + kControlRows - 1) % kControlRows;
                    if (in == Input::Down) row = (row + 1) % kControlRows;
                    if (in == Input::Back) leave_page();
                    else if (in == Input::Confirm && row == kControlRows - 1) {
                        const auto defaults = m3settings::defaults();
                        st.keys = defaults.keys;
                        st.assist_keys = defaults.assist_keys;
                        st.assist_pads = defaults.assist_pads;
                        pads.reset();
                    } else if (in == Input::Confirm) capturing = true;
                    break;
                case Page::Mods: {  // rows: each mod, then "Open mods folder"
                    const int rows = static_cast<int>(mods.size()) + 1;
                    if (in == Input::Up) row = (row + rows - 1) % rows;
                    if (in == Input::Down) row = (row + 1) % rows;
                    if (in == Input::Back) leave_page();
                    else if (in == Input::Confirm && row == rows - 1) {
                        const std::string url = m3paths::file_url(m3mods::folder(dir));
                        SDL_OpenURL(url.c_str());
                    } else if (in == Input::Confirm && mods[row].valid) {
                        mods[row].enabled = !mods[row].enabled;
                    }
                    break;
                }
                case Page::Account: {
                    constexpr int kAccRows = 3;
                    if (in == Input::Up) row = (row + kAccRows - 1) % kAccRows;
                    if (in == Input::Down) row = (row + 1) % kAccRows;
                    if (in == Input::Back) {
                        leave_page();
                    } else if (in == Input::Confirm) {
                        if (row == 0) {
                            discord_cfg = m3discord::load_config(dir);
                            if (!discord_cfg.client_id.empty()) m3discord::begin_login(dir);
                        } else if (row == 1) {
                            discord_cfg = m3discord::load_config(dir);
                            if (!discord_cfg.client_id.empty() && discord_session.signed_in) m3discord::begin_refresh(dir);
                        } else if (row == 2 && discord_session.signed_in) {
                            m3discord::cancel_login();
                            m3discord::clear_session(dir);
                            discord_session = m3discord::Session{};
                        }
                    }
                    break;
                }
                case Page::Updates: {
                    if (update_prompt) {
                        if (in == Input::Up || in == Input::Down) prompt_row = 1 - prompt_row;
                        if (in == Input::Back) update_prompt = false;
                        if (in == Input::Confirm) {
                            update_prompt = false;
                            if (prompt_row == 1 && upd_state.can_install()) m3updater::begin_install(dir, upd_state);
                            else if (prompt_row == 1 && !upd_state.release_url.empty())
                                upd_state.status = SDL_OpenURL(upd_state.release_url.c_str()) == 0
                                    ? "Opened the release page." : "Could not open the release page.";
                        }
                        break;
                    }
                    const int max_scroll = std::max(0, static_cast<int>(upd_state.patch_notes.size()) - kNoteLines);
                    if (in == Input::Up) {
                        if (row > 0) --row;
                        else notes_scroll = std::max(0, notes_scroll - 1);
                    }
                    if (in == Input::Down) {
                        if (row < 1) ++row;
                        else notes_scroll = std::min(max_scroll, notes_scroll + 1);
                    }
                    if (in == Input::Back) leave_page();
                    else if (in == Input::Confirm) {
                        if (row == 0) {
                            upd_cfg = m3updater::load_config(dir);
                            notes_scroll = 0;
                            if (!upd_state.checking && !upd_state.installing && !upd_state.installed) {
                                upd_state.patch_notes = m3updater::load_local_notes(dir);
                                m3updater::begin_check(upd_cfg, upd_state);
                            }
#if defined(_WIN32)
                        } else if (row == 1 && upd_state.installed) {
                            if (m3update::start_game(dir)) running = false;
                            else upd_state.status = "Close the launcher and open the game again.";
#endif
                        } else if (row == 1 && !upd_state.installing && !upd_state.release_url.empty()) {
                            if (ui.width(upd_state.host) <= kBoxW - 24) {
                                update_prompt = true;
                                prompt_row = 0;
                            } else upd_state.status = "Release host is too long to display.";
                        }
                    }
                    break;
                }
            }
        }
        m3discord::poll(dir, discord_session);
        m3updater::poll(upd_state);
        if (built_flavor != st.flavor) build_windows();

        // The party walks 60 steps a second whatever the display's refresh rate:
        // vsync alone ran it 4x fast on a 240 Hz screen. A stall skips ahead at most 4.
        const Uint64 now = SDL_GetPerformanceCounter();
        ticks_due = std::min(ticks_due + double(now - last_tick) * 60.0 / double(SDL_GetPerformanceFrequency()), 4.0);
        last_tick = now;
        if (ticks_due < 1.0) SDL_Delay(1);  // in case vsync isn't on
        for (; ticks_due >= 1.0; ticks_due -= 1.0) {
            walker.tick();
            ++frame;
            for (const char* q = pad_script; q && *q;) {
                char* end;
                const long at = std::strtol(q, &end, 10), button = *end == ':' ? std::strtol(end + 1, &end, 10) : -1;
                if (at == frame && button >= 0) {
                    SDL_Event ev{};
                    ev.type = SDL_CONTROLLERBUTTONDOWN;
                    ev.cbutton.button = static_cast<Uint8>(button);
                    SDL_PushEvent(&ev);
                }
                q = *end == ',' ? end + 1 : nullptr;
            }
        }
        const int cam_x = std::clamp(kCamera.x, 0, scene.w - kW);
        const int cam_y = std::clamp(kCamera.y, 0, scene.h - kH);
        ui.cv.items.clear();

        // Back-to-front by feet position so nearer members overlap farther ones.
        std::vector<int> order(kPartySize);
        for (int k = 0; k < kPartySize; ++k) order[k] = kPartySize - 1 - k;
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
            return walker.member(a).at.y < walker.member(b).at.y;
        });
        // One shared step clock keeps the party in step; each sprite's ROM walk cycle gives its frames.
        const int walk_step = frame / 11;
        std::vector<m3hd2d::Figure> party;
        for (int k : order) {
            const Step s = walker.member(k);
            const int f = kParty[k].stride ? s.dir + kParty[k].stride[walk_step % 4]
                                           : rom.walk_frame(kParty[k].sprite, s.dir, walk_step);
            const m3assets::Image& art = sprite_frame(kParty[k].sprite, f);
            party.push_back({art.px.data(), art.w, art.h, s.at.x - 32, s.at.y - 48});
        }
        int out_w = kW, out_h = kH;
        SDL_GetRendererOutputSize(ren, &out_w, &out_h);
        const int fine = std::clamp(int(std::ceil(std::min(out_w / float(kW), out_h / float(kH)))), 2, 12);
        unsigned wide = 0, high = 0;
#if defined(_WIN32)
        bool flat = false;
        const std::uint32_t* place = m3hd2d::village(rom.bytes().data(), rom.bytes().size(), kSceneMap, cam_x, cam_y,
                                                     fine <= 3 ? 1 : fine <= 6 ? 2 : 4, frame / 60.f, party.data(), int(party.size()), wide, high, flat);
#else
        const bool flat = true;  // the HD view is built for Windows only
        const std::uint32_t* place = nullptr;
#endif

        ui.window(0, 0, kW, kBarH);
        for (int i = 0; i < kItemCount; ++i) {
            if (i == cursor_at && page == Page::Main) ui.cursor(item_x[i] - 10, 11);
            if (i != kBonusItem || bonus) ui.text(kItems[i], item_x[i], 7, i == cursor_at ? kInk : (page == Page::Main ? kInk : kDim));
        }

        if (page == Page::Main) {
            const int by = kH - kBarH;
            ui.window(0, by, kW, kBarH);
            const std::string upd_lbl = !upd_state.release_url.empty() ? "Update!" : "Updates";
            if (cursor_at == kItemCount) ui.cursor(6, by + 11);
            ui.text(upd_lbl, 16, by + 7, !upd_state.release_url.empty() ? kHot : kInk);
            const int ver_x = 16 + ui.width(upd_lbl) + 8;
            const std::string ver_str = "HD Remaster";
            ui.text(ui.fit(ver_str, kW - 8 - ver_x), ver_x, by + 7, kDim);
        } else if (page == Page::Settings) {
            ui.window(kPx, kPy, kPageW, kPageH);
            const char* labels[kSettingRows] = {
                "Window flavor", "Display", "Window size", "Scaling", "Screen colors", "Volume",
                "Button prompts", "Field view", "Frame rate", "Audio", "Window fit",
                "Import a save file (.sav, .srm)", "Change game files (ROM, BIOS)", "Language", "Art style"};
            for (int i = 0; i < setting_rows(); ++i) {
                const int y = kSettingTop + i * kRowPitch;
                const int setting = setting_index(i);
                if (i == row) ui.cursor(kLabelX - 10, y + 4);
                const auto v = setting_value(setting);
                ui.text(labels[setting], kLabelX, y, kInk, kValueRight - kLabelX - (v.empty() ? 0 : ui.width(v) + 26));
                if (!v.empty()) ui.choice(v, kValueRight, y, i == row);
            }
            ui.text(hint("Change"), kLabelX, kHintY, kDim);
        } else if (page == Page::Controls) {
            ui.window(kPx, kPy, kPageW, kPageH);
            const int key_x = kPx + 100, pad_x = kPx + 200;
            ui.text("GBA", kLabelX, kPy + 5, kDim);
            ui.text("Keyboard", key_x, kPy + 5, kDim);
            ui.text(pads.available() ? "Controller" : "No controller", pad_x, kPy + 5, kDim);
            for (int i = 0; i < kControlRows; ++i) {
                const int y = kControlTop + i * kControlPitch;
                const std::uint32_t c = i == row ? kHot : kInk;
                if (i == row) ui.cursor(kLabelX - 10, y + 4);
                if (i == kControlRows - 1) { ui.text("Reset all to defaults", kLabelX, y, c); continue; }
                const int assist = i - m3settings::kButtonCount;
                const char* label = assist < 0 ? m3settings::kButtonLabels[i] : assist ? "Fast-forward" : "Rewind";
                ui.text(label, kLabelX, y, c);
                if (capturing && i == row) { ui.text("Press a key or button...", key_x, y, kHot); continue; }
                ui.text(assist < 0 ? st.keys[i] : assist_key_label(st.assist_keys[assist]), key_x, y, c);
                const auto binding = assist < 0 ? pads.label(i) : assist_pad_label(st.assist_pads[assist], pads.type);
                ui.text(pads.available() ? binding : "-", pad_x, y, c);
            }
            // The runtime reads the left stick directly, so it isn't a bind.
            ui.text_right("Left stick always moves", kValueRight, kControlTop + (kControlRows - 1) * kControlPitch, kDim);
            ui.text(capturing ? std::string("Escape cancels") : hint("Rebind"), kLabelX, kHintY, kDim);
        } else if (page == Page::Updates) {
            ui.window(kPx, kPy, kPageW, kPageH);
            ui.text("Updates", kLabelX, kPy + 6, kHot);
            ui.text(ui.fit("HD Remaster   " + upd_cfg.build_version, kValueRight - kLabelX),
                    kLabelX, kPy + 18, kInk);

            const char* act0 = upd_state.checking ? "Checking..." : "Check for updates";
            const std::string act1_str = upd_state.installed ? "Restart now"
                : upd_state.installing ? "Installing... " + std::to_string(upd_state.percent) + "%"
                : upd_state.can_install() ? "Install v" + upd_state.latest_version
                : upd_state.release_url.empty()
                ? "Open release page" : "Open release page (v" + upd_state.latest_version + ")";
            if (row == 0) ui.cursor(kLabelX - 10, kPy + 39);
            ui.text(act0, kLabelX, kUpdateTop, upd_cfg.manifest_url.empty() ? kDim : row == 0 ? kHot : kInk);
            if (row == 1) ui.cursor(kLabelX - 10, kPy + 51);
            ui.text(ui.fit(act1_str, kValueRight - kLabelX), kLabelX, kUpdateTop + 12,
                    upd_state.release_url.empty() ? kDim : row == 1 ? kHot : kInk);

            ui.text("Patch notes", kLabelX, kPy + 62, kDim);
            const int total_notes = static_cast<int>(upd_state.patch_notes.size());
            for (int i = 0; i < kNoteLines; ++i) {
                const int idx = notes_scroll + i;
                if (idx >= total_notes) break;
                ui.text(ui.fit(upd_state.patch_notes[idx], kValueRight - kLabelX), kLabelX, kPy + 73 + i * 9, kInk);
            }

            const std::string st_msg = upd_cfg.manifest_url.empty()
                ? "No update source configured." : ui.fit(upd_state.status, 265);
            ui.text(st_msg, kLabelX, kHintY - 11, kDim);
            ui.text(hint("Select"), kLabelX, kHintY, kDim);
            if (update_prompt) {
                const int ux = (kW - kBoxW) / 2, uy = (kH - kBoxH) / 2;
                ui.window(ux, uy, kBoxW, kBoxH);
                ui.text(upd_state.host, ux + 12, uy + 8, kHot);
                for (int i = 0; i < 2; ++i) {
                    const int ry = uy + 24 + i * 12;
                    if (i == prompt_row) ui.cursor(ux + 12, ry + 4);
                    ui.text(i == 0 ? "Cancel" : upd_state.can_install() ? "Download and install" : "Open in browser", ux + 22, ry, i == prompt_row ? kHot : kInk);
                }
            }
        } else if (page == Page::Account) {
            ui.window(kPx, kPy, kPageW, kPageH);
            ui.text("Discord account (optional)", kLabelX, kPy + 8, kHot);
            const std::string acct = discord_session.signed_in
                ? (discord_session.global_name + " (@" + discord_session.username + ")")
                : "Not linked";
            const std::string server_str = !discord_session.signed_in ? "-"
                : (discord_session.in_guild ? "Joined" : "Not in server");
            const std::string role_str = !discord_session.signed_in ? "Unverified"
                : (discord_session.is_playtester ? "Verified Playtester" : "Standard Member");
            ui.text("Account:", kLabelX, kPy + 24, kDim);
            ui.text(ui.fit(acct, kValueRight - kLabelX - 64), kLabelX + 64, kPy + 24, discord_session.signed_in ? kInk : kDim);
            ui.text("Server:", kLabelX, kPy + 36, kDim);
            ui.text(server_str, kLabelX + 64, kPy + 36, discord_session.in_guild ? kInk : kDim);
            ui.text("Status:", kLabelX, kPy + 48, kDim);
            ui.text(role_str, kLabelX + 64, kPy + 48, discord_session.is_playtester ? kHot : kInk);
            const char* actions[] = {
                discord_session.signed_in ? "Re-link Discord account" : "Sign in with Discord",
                "Refresh playtester role",
                "Sign out / Unlink account"
            };
            for (int i = 0; i < 3; ++i) {
                const int y = kAccountTop + i * 13;
                if (i == row) ui.cursor(kLabelX - 10, y + 4);
                const bool available = !discord_cfg.client_id.empty() && (i == 0 || discord_session.signed_in);
                ui.text(actions[i], kLabelX, y, !available ? kDim : i == row ? kHot : kInk);
            }
            const std::string st_msg = discord_cfg.client_id.empty()
                ? "Discord is optional and unconfigured." : ui.fit(m3discord::status_text(), 265);
            ui.text(st_msg, kLabelX, kHintY - 14, kDim);
            ui.text(hint("Select"), kLabelX, kHintY, kDim);
        } else {  // Mods
            ui.window(kPx, kPy, kPageW, kPageH);
            const int count = static_cast<int>(mods.size());
            if (row < count) mods_scroll = std::clamp(mods_scroll, row - kModVisible + 1, row);
            if (count == 0) {
                ui.text("No mods yet. Put .ips, .bps or .ups", kLabelX, kPy + 12, kDim);
                ui.text("patches in the mods folder.", kLabelX, kPy + 24, kDim);
            }
            for (int v = 0; v < std::min(kModVisible, count); ++v) {
                const int i = mods_scroll + v;
                if (i >= count) break;
                const int y = kModTop + v * kModPitch;
                const m3mods::Mod& m = mods[i];
                if (i == row) ui.cursor(kLabelX - 10, y + 4);
                ui.box(kLabelX, y + 2, 8, 8, kInk);  // checkbox
                ui.box(kLabelX + 1, y + 3, 6, 6, m.enabled ? kHot : 0xFFF4EEE8u);
                const std::string name = ui.fit(m.file, 170);
                ui.text(name, kLabelX + 12, y, m.valid ? kInk : kDim);
                if (!m.valid) ui.text_right("doesn't fit this ROM", kValueRight, y, kDim);
                else if (m.changes_code) ui.text_right("slower", kValueRight, y, kDim);
            }
            const int y_open = kModTop + kModVisible * kModPitch + 4;
            if (row == count) ui.cursor(kLabelX - 10, y_open + 4);
            ui.text("Open mods folder", kLabelX, y_open);
            ui.text("Slower: changes game code, runs in compatibility mode.", kLabelX, kHintY - 12, kDim);
            ui.text(hint("Toggle"), kLabelX, kHintY, kDim);
        }

        if (choosing) {
            const int count = int(tongues.size()), x = (kW - kBoxW) / 2;
            ui.window(x, kTongueTop - 20, kBoxW, count * kTonguePitch + 46);
            // In each one's own words once it is pointed at.
            const int now = m3languages::spoken();
            m3languages::speak(tongues[std::size_t(tongue_row)]);
            ui.text("Language", x + 12, kTongueTop - 13, kDim);
            const auto& chosen = m3languages::kAll[tongues[std::size_t(tongue_row)]];
            if (*chosen.by) {
                ui.text("Fan translation by", x + 12, kTongueTop + count * kTonguePitch + 2, kDim);
                ui.text(chosen.by, x + 12, kTongueTop + count * kTonguePitch + 12, kDim, kBoxW - 24);
            }
            m3languages::speak(now);
            for (int i = 0; i < count; ++i) {
                const auto& one = m3languages::kAll[tongues[std::size_t(i)]];
                const int y = kTongueTop + i * kTonguePitch + 2;
                if (i == tongue_row) ui.cursor(x + 12, y + 4);
                ui.text(one.name, x + 24, y, i == tongue_row ? kHot : kInk);
            }
        }

        if (flat) {
            // No graphics card for it: the village as the cartridge draws it.
            Canvas cv;
            cv.blit_view(scene, cam_x, cam_y);
            for (const auto& f : party) {
                m3assets::Image art{f.w, f.h, {f.pixel, f.pixel + f.w * f.h}};
                cv.draw(art, f.x - cam_x, f.y - cam_y);
            }
            SDL_UpdateTexture(tex, nullptr, cv.px.data(), kW * 4);
        } else if (place) {
            if (!live || live_w != int(wide)) {
                if (live) SDL_DestroyTexture(live);
                live = SDL_CreateTexture(ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, int(wide), int(high));
                if (live) SDL_SetTextureScaleMode(live, SDL_ScaleModeLinear);
                live_w = int(wide);
            }
            if (live) SDL_UpdateTexture(live, nullptr, place, int(wide) * 4);
            if (!since) since = frame;
        }
        if (ui.cv.draw(fine) || !over) {
            if (over && over_k != fine) { SDL_DestroyTexture(over); over = nullptr; }
            if (!over) over = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, kW * fine, kH * fine);
            over_k = fine;
            if (over) {
                SDL_SetTextureScaleMode(over, SDL_ScaleModeLinear);
                SDL_SetTextureBlendMode(over, SDL_BLENDMODE_BLEND);
                SDL_UpdateTexture(over, nullptr, ui.cv.px.data(), kW * fine * 4);
            }
        }
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        if (flat) SDL_RenderCopy(ren, tex, nullptr, nullptr);
        else if (place && live) {
            // It comes out of the dark once it is built.
            const Uint8 light = Uint8(std::clamp((frame - since + 1) * 8, 0, 255));
            SDL_SetTextureColorMod(live, light, light, light);
            SDL_RenderCopy(ren, live, nullptr, nullptr);
        }
        if (over) SDL_RenderCopy(ren, over, nullptr, nullptr);

        if (shot && frame >= shot_frame) {
            if (SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, out_w, out_h, 32, SDL_PIXELFORMAT_ARGB8888)) {
                SDL_RenderSetLogicalSize(ren, 0, 0);
                SDL_RenderReadPixels(ren, nullptr, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch);
                SDL_SaveBMP(s, shot);
                SDL_FreeSurface(s);
            }
            result = Result::Quit;
            running = false;
        }
        SDL_RenderPresent(ren);
    }
    if (page != Page::Main && !shot) leave_page();  // closing the window keeps edits

#if defined(_WIN32)
    m3hd2d::leave_village();
#endif
    if (live) SDL_DestroyTexture(live);
    if (over) SDL_DestroyTexture(over);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER);
    return result;
}

}  // namespace m3launcher
