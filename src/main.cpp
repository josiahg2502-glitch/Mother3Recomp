// Mother3Recomp — native host for the statically recompiled
// MOTHER 3 (A3UJ) + MOTHER 3 Fan Translation v1.3 (English) and
// High-Quality Sound Mixing Mod (m4a_hq_mixer).
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <atomic>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <utility>
#include <set>
#include <string>
#include <vector>

#include "runtime.h"
#include "runtime_arm.h"
#include "view_config.h"
#include "mother3_runtime_hooks.h"
#include "m3_languages.h"
#include "recomp_runtime_ui.h"
#include "sha1.h"
#include "m3_assets.h"
#include "m3_launcher.h"
#include "m3_settings.h"
#include "m3_setup.h"
#include "m3_smooth.h"
#include "m3_bonus.h"
#include "m3_extras.h"
#include "m3_rumble.h"
#include "host_window.h"
#include "touch_input.h"
#if defined(_WIN32)
#include "m3_hd2d.h"
#include "m3_switch.h"
#include "m3_ambience.h"
#include "m3_hdr.h"
#endif
#include "gba_ppu.h"
#include "gba_bus.h"
#include "gba_io.h"
#include "runtime_bus_bridge.h"
#include "m3_widescreen.h"
#include "m3_mouse.h"
#include "m3_combo.h"
#include "m3_ease.h"
#include "m3_handy.h"
#include "m3_comfort.h"
#include "m3_devwarp.h"
#include "m3_effects.h"
#include "m3_update_panel.h"
#include "m3_quick.h"
#include "m3_rush.h"
#include "m3_page.h"
#include "m3_gallery.h"
#include "m3_music.h"
#include "m3_log.h"
#include "m3_making.h"
#include "m3_photo.h"
#include "m3_recap.h"
#include "m3_theater.h"
#include "m3_presence.h"
#include "recomp_runtime_ui.h"
#include "m3_letters.h"
#include "m3_native.h"
#if !defined(__ENVIRONMENT_IPHONE_OS_VERSION_MIN_REQUIRED__)
#define SDL_MAIN_HANDLED
#endif
#include <SDL.h>
#include <cstring>
#if defined(MOTHER3_RETROACHIEVEMENTS)
#include "retroachievements.h"
#endif
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__ANDROID__)
#include <algorithm>
#include <limits>
#include <jni.h>
#include <SDL.h>
#include "ips_patch.h"
#include "mobile_platform.h"
#elif defined(__APPLE__)
#include <TargetConditionals.h>
#if TARGET_OS_IPHONE
#include <algorithm>
#include "mobile_platform.h"
#endif
#elif defined(__linux__)
#include <sys/resource.h>
#include <unistd.h>
#endif

#if defined(GBAGAME_RECOMP_UI)
#include "game_launcher_boot.h"
#endif

#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
#define M3_MOBILE 1
#endif

extern "C" const unsigned kDispatchTableLen;

#if defined(_WIN32)
// The linker sends the engine's last step on the game's sound through here (--wrap in CMakeLists.txt).
extern "C" {
void __real_gba_mod_audio_mix_stereo_at_rate(std::int16_t* dst, std::size_t frames, std::uint32_t rate);
void __wrap_gba_mod_audio_mix_stereo_at_rate(std::int16_t* dst, std::size_t frames, std::uint32_t rate) {
    m3ambience::mix(dst, frames, rate);
    __real_gba_mod_audio_mix_stereo_at_rate(dst, frames, rate);
}
}
#endif

namespace {
// The widescreen field model is checked at vblank, when the game's scroll
// state, layer offsets and VRAM agree. Checked mid-frame it could catch a sky
// layer mid-update (the clouds rebase every 16 px) and drop it for a tick,
// so clouds flickered at the old screen edges. RunOptions::vblank_frame has
// one owner; whatever was installed before runs after.
std::atomic_int g_camera_zoom{0};
}
extern "C" volatile int g_m3_pending_volume;
namespace {
void (*g_next_vblank)() = nullptr;
void (*g_next_state_loaded)(const char*) = nullptr;
bool g_m3_view_dirty = false;
std::string m3_exe_dir() {
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
    // mobile_prepare_process selects writable app storage. SDL's base path
    // can point at a read-only bundle or an APK instead.
    return ".";
#endif
#if defined(_WIN32) // falls back to SDL_GetBasePath on Mac/IOS
    std::string buf(4096, '\0');
    const DWORD len = GetModuleFileNameA(nullptr, &buf.front(), DWORD(buf.size()));
    if (len > 0 && len < DWORD(buf.size())) {
        std::string d = buf.substr(0, len);
        const auto slash = d.find_last_of("/\\");
        if (slash != std::string::npos) return d.substr(0, slash);
    }
#endif
    if (char* base = SDL_GetBasePath()) {
        std::string d(base);
        SDL_free(base);
        while (!d.empty() && (d.back() == '/' || d.back() == '\\')) d.pop_back();
        if (!d.empty()) return d;
    }
    return ".";
}

int mother3_ui_action(const char* key);
bool g_prev_in_field = true;
int g_last_saved_vol = -1;
void mother3_vblank() {
    m3widescreen::tick();  // native field camera, once per VBlank
    m3devwarp::tick();
    m3effects::tick();
    m3comfort::tick();
    m3rumble::tick(m3comfort::scroll());
    m3quick::tick();
    m3combo::tick(m3comfort::game_speed());
    if (int ms; m3combo::take_result(&ms)) {
        m3combo::set_delay(ms);
        auto s = m3settings::load(m3_exe_dir());
        s.combo_delay = ms;
        m3settings::save(m3_exe_dir(), s);
    }
    if (auto* bus = gbarecomp::active_bus()) {
#if defined(M3_MOBILE)
        // Elsewhere input_frame does this; here it would take the touches from the on-screen buttons.
        if (!m3page::shown()) m3handy::frame(bus->io().host_keyinput());
#endif
        m3page::tick(bus->io().host_keyinput());
        m3bonus::tick(bus->io().host_keyinput());
    }
    m3theater::tick();
    m3log::tick();
    m3recap::tick();
    m3rush::tick();
#if defined(_WIN32)
    m3photo::tick();
#endif
    if (g_next_vblank && !m3page::aside()) g_next_vblank();  // what a page shows is no progress
    m3page::trace(&mother3_ui_action);
#if defined(_WIN32)
    m3hd2d::watch();
#endif
}

const char* const kMother3CursorChoices[] = {"Feather", "Dot", "Default"};
const char* const kMother3SpeedChoices[] = {"Normal", "2x", "3x", "4x"};
const char* const kMother3ZoomChoices[] = {"1.0x Normal", "1.25x Medium", "1.5x Wide"};
#if defined(_WIN32)
const char* const kMother3DetailChoices[] = {"Auto", "540p", "1080p", "4K"};
const char* const kMother3SmoothChoices[] = {"60", "Fast screens", "Always"};
#endif
const char* const kMother3BlackBarChoices[] = {"None", "Less", "Default"};

const RecompRuntimeUiItem kMother3ExtraUiItems[] = {
    {"m3.autosave", "Save Anywhere", "Autosave",
     "Keep your position whenever you enter a new map. It has a slot of its own.",
     RECOMP_RUNTIME_UI_BOOL, 0, 1, 1, nullptr, 0, nullptr},
    {"m3.battle_speed", "Speed", "Battle speed",
     "Music speeds up too, so combos get harder to time.",
     RECOMP_RUNTIME_UI_CHOICE, 0, 3, 1, kMother3SpeedChoices, 4, nullptr},
    {"m3.quick", "Speed", "Quick menus and saving",
     "Doors, menus and saving take less time. Music stays the same.",
     RECOMP_RUNTIME_UI_BOOL, 0, 1, 1, nullptr, 0, nullptr},
    {"m3.tap_along", "Combos", "Tap along",
     "Tap to a beat, and the combo timing is set for you.",
     RECOMP_RUNTIME_UI_ACTION, 0, 0, 0, nullptr, 0, nullptr},
    {"m3.combo_delay", "Combos", "Combo timing (ms)",
     "Moves the beat to when you hear it. 0 is the original.",
     RECOMP_RUNTIME_UI_INT, 0, m3combo::kMaxDelay, 10, nullptr, 0, nullptr},
    {"m3.beat_pulse", "Accessibility", "See the beat",
     "Rings close in on two marks, which light up on the beat of a fight. No need to hear it.",
     RECOMP_RUNTIME_UI_BOOL, 0, 1, 1, nullptr, 0, nullptr},
    {"m3.mouse_controls", "Mouse", "Mouse controls",
     "Drag to move, click to talk or confirm, right-click to cancel.",
     RECOMP_RUNTIME_UI_BOOL, 0, 1, 1, nullptr, 0, nullptr},
    {"m3.mouse_cursor", "Mouse", "Mouse cursor",
     "Choose the mouse cursor style (Feather, Dot, or Default Windows cursor).",
     RECOMP_RUNTIME_UI_CHOICE, 0, 2, 1, kMother3CursorChoices, 3, nullptr},
    {"m3.mouse_rings", "Mouse", "Mouse drag rings",
     "Show the anchor ring and directional tether when left-click dragging.",
     RECOMP_RUNTIME_UI_BOOL, 0, 1, 1, nullptr, 0, nullptr},
    {"m3.skip_logos", "System", "Skip intro logos",
     "Automatically skip the startup logo screens straight to the title screen.",
     RECOMP_RUNTIME_UI_BOOL, 0, 1, 1, nullptr, 0, nullptr},
    {"m3.show_launcher", "System", "Show launcher on boot",
     "Show the launcher at startup. Holding Shift always shows it.",
     RECOMP_RUNTIME_UI_BOOL, 0, 1, 1, nullptr, 0, nullptr},
    {"m3.black_bars", "Graphics", "Battle black bars",
     "Control battle screen black bars (None, Less, or Default).",
     RECOMP_RUNTIME_UI_CHOICE, 0, 2, 1, kMother3BlackBarChoices, 3, nullptr},
    {"m3.camera_zoom", "Graphics", "Camera zoom",
     "Zoom out the field camera to see more of the map around your party (1.0x, 1.25x, or 1.5x).",
     RECOMP_RUNTIME_UI_CHOICE, 0, 2, 1, kMother3ZoomChoices, 3, nullptr},
#if defined(_WIN32)
    {"m3.hd_detail", "Graphics", "HD field resolution",
     "Auto lowers it where the computer is too slow. 4K needs a strong graphics card.",
     RECOMP_RUNTIME_UI_CHOICE, 0, 3, 1, kMother3DetailChoices, 4, nullptr},
    {"m3.smooth", "Graphics", "Smooth motion",
     "Draws a picture for every refresh of a screen of 100 Hz or more, such as 120 or 144.",
     RECOMP_RUNTIME_UI_CHOICE, 0, 2, 1, kMother3SmoothChoices, 3, nullptr},
    {"m3.original", "Graphics", "Original graphics",
     "The game as it looked in 2006. F12 or the right stick switches at any time.",
     RECOMP_RUNTIME_UI_BOOL, 0, 1, 1, nullptr, 0, nullptr},
    {"m3.hdr", "Graphics", "HDR lights",
     "Lamps and lit windows shine brighter. Needs HDR turned on in Windows.",
     RECOMP_RUNTIME_UI_BOOL, 0, 1, 1, nullptr, 0, nullptr},
    {"m3.life", "Graphics", "Living world",
     "Butterflies, falling leaves, chimney smoke and footprints in snow.",
     RECOMP_RUNTIME_UI_BOOL, 0, 1, 1, nullptr, 0, nullptr},
#endif
    {"m3.music", "Extras", "Music room",
     "Every song by chapter, and the beat of the battle songs. The game waits where it is.",
     RECOMP_RUNTIME_UI_ACTION, 0, 0, 0, nullptr, 0, nullptr},
    {"m3.gallery", "Extras", "Battle Memory gallery",
     "Every foe you have met, from the front and behind, with its attacks and its song.",
     RECOMP_RUNTIME_UI_ACTION, 0, 0, 0, nullptr, 0, nullptr},
#if defined(_WIN32)
    {"m3.photo", "Extras", "Photo mode (F10)",
     "The game waits while you choose the view, a look and a frame. Pictures are saved in 4K.",
     RECOMP_RUNTIME_UI_ACTION, 0, 0, 0, nullptr, 0, nullptr},
    {"m3.practice", "Extras", "Combo practice",
     "Hit to the beat of a sleeping foe's song. Eight attacks a round, long combos score most.",
     RECOMP_RUNTIME_UI_ACTION, 0, 0, 0, nullptr, 0, nullptr},
    {"m3.rush", "Extras", "Boss rush",
     "The story's great fights in a row with your party of now. Your game stays as it is.",
     RECOMP_RUNTIME_UI_ACTION, 0, 0, 0, nullptr, 0, nullptr},
    {"m3.making", "Extras", "Making-of gallery",
     "Places and people: the original beside the remaster, and the light and shade between.",
     RECOMP_RUNTIME_UI_ACTION, 0, 0, 0, nullptr, 0, nullptr},
#endif
    {"m3.recap", "Extras", "Where was I?",
     "The chapter, the place, what happened before and what was said last.",
     RECOMP_RUNTIME_UI_ACTION, 0, 0, 0, nullptr, 0, nullptr},
    {"m3.log", "Extras", "Past dialogue",
     "What has been said so far, by chapter and place, to read again.",
     RECOMP_RUNTIME_UI_ACTION, 0, 0, 0, nullptr, 0, nullptr},
    {"m3.theater", "Extras", "Scene theater",
     "The scenes you have seen, played again by the game. New ones are added as you go.",
     RECOMP_RUNTIME_UI_ACTION, 0, 0, 0, nullptr, 0, nullptr},
    {"m3.live_title", "System", "Live location title",
     "Display the current chapter and area name in the window title bar.",
     RECOMP_RUNTIME_UI_BOOL, 0, 1, 1, nullptr, 0, nullptr},
#if defined(_WIN32)
    {"m3.update", "System", "Check for updates",
     "Look for a new version of the port and install it.",
     RECOMP_RUNTIME_UI_ACTION, 0, 0, 0, nullptr, 0, nullptr},
#endif
    {"m3.quit_game", "Quit", "Quit game", "Flush saves and close MOTHER 3 (asks for confirmation).",
     RECOMP_RUNTIME_UI_ACTION, 0, 0, 0, nullptr, 0, nullptr},
};

#if defined(_WIN32)
void set_hdr(bool on) {
    m3hdr::set_enabled(on);
    gbarecomp::HostWindow::set_present_hook(on ? m3hdr::present : nullptr);
}
#endif

// Rows that would change nothing here. On a phone there is no mouse or window title, the Activity
// is the launcher, and the view has a fixed size.
bool row_works(const char* key) {
#if defined(M3_MOBILE)
    for (const char* k : {"m3.mouse_controls", "m3.mouse_cursor", "m3.mouse_rings", "m3.skip_logos", "m3.show_launcher",
                          "m3.live_title", "m3.camera_zoom"})
        if (!std::strcmp(key, k)) return false;
#endif
    (void)key;
    return true;
}

// The menu's own rows, then the extras, each beside its section.
const std::vector<RecompRuntimeUiItem>& ui_items() {
    static const auto items = [] {
        std::vector<RecompRuntimeUiItem> v;
        for (const auto& i : kMother3ExtraUiItems)
            if (row_works(i.key)) v.push_back(i);
        for (const auto& e : m3extras::kItems) {
            if (!m3extras::works(m3extras::Extra(&e - m3extras::kItems.data()))) continue;
            auto at = std::find_if(v.rbegin(), v.rend(), [&](const auto& i) { return !std::strcmp(i.section, e.section); });
            auto place = at == v.rend() ? v.end() - 1 : at.base();
            if (const int n = int(&e - m3extras::kItems.data()); n < m3extras::kFirst)
                place = std::find_if(v.begin(), v.end(), [&](const auto& i) { return !std::strcmp(i.section, e.section); }) + n;
            v.insert(place, {e.ui, e.section, e.label, e.help, e.names ? RECOMP_RUNTIME_UI_CHOICE : RECOMP_RUNTIME_UI_BOOL, 0,
                             e.most, 1, e.names, e.names ? std::size_t(e.most + 1) : 0, nullptr});
        }
        return v;
    }();
    return items;
}

int mother3_ui_get(const char* key, int* value_out) {
    if (!key || !value_out) return 0;
    for (int i = 0; i < m3extras::kCount; ++i)
        if (std::strcmp(key, m3extras::kItems[i].ui) == 0) {
            *value_out = m3extras::get(m3extras::Extra(i));
            return 1;
        }
    if (std::strcmp(key, "m3.mouse_controls") == 0) {
        *value_out = m3mouse::enabled() ? 1 : 0;
        return 1;
    }
    if (std::strcmp(key, "m3.mouse_cursor") == 0) {
        *value_out = m3mouse::cursor_style();
        return 1;
    }
    if (std::strcmp(key, "m3.mouse_rings") == 0) {
        *value_out = m3mouse::show_rings() ? 1 : 0;
        return 1;
    }
    if (std::strcmp(key, "m3.skip_logos") == 0) {
        *value_out = m3mouse::skip_logos() ? 1 : 0;
        return 1;
    }
    if (std::strcmp(key, "m3.show_launcher") == 0) {
        *value_out = m3settings::load(m3_exe_dir()).show_launcher ? 1 : 0;
        return 1;
    }
    if (std::strcmp(key, "m3.black_bars") == 0) {
        *value_out = m3widescreen::black_bars_mode();
        return 1;
    }
    if (std::strcmp(key, "m3.camera_zoom") == 0) {
        *value_out = g_camera_zoom.load(std::memory_order_relaxed);
        return 1;
    }
    if (std::strcmp(key, "m3.hd_detail") == 0) {
        const auto s = m3settings::load(m3_exe_dir());
        *value_out = s.hd_auto ? 0 : 1 + s.hd_detail / 2;
        return 1;
    }
#if defined(_WIN32)
    if (std::strcmp(key, "m3.original") == 0) {
        *value_out = m3switch::original() ? 1 : 0;
        return 1;
    }
    if (std::strcmp(key, "m3.smooth") == 0) {
        *value_out = m3settings::load(m3_exe_dir()).smooth;
        return 1;
    }
    if (std::strcmp(key, "m3.hdr") == 0) {
        *value_out = m3hdr::enabled() ? 1 : 0;
        return 1;
    }
    if (std::strcmp(key, "m3.life") == 0) {
        *value_out = m3hd2d::life() ? 1 : 0;
        return 1;
    }
#endif
    if (std::strcmp(key, "m3.combo_delay") == 0) {
        *value_out = m3combo::delay();
        return 1;
    }
    if (std::strcmp(key, "m3.beat_pulse") == 0) {
        *value_out = m3combo::pulse() ? 1 : 0;
        return 1;
    }
    if (std::strcmp(key, "m3.autosave") == 0) {
        *value_out = m3comfort::autosave() ? 1 : 0;
        return 1;
    }
    if (std::strcmp(key, "m3.battle_speed") == 0) {
        *value_out = m3comfort::battle_speed() - 1;
        return 1;
    }
    if (std::strcmp(key, "m3.quick") == 0) {
        *value_out = m3quick::enabled() ? 1 : 0;
        return 1;
    }
    if (std::strcmp(key, "m3.live_title") == 0) {
        *value_out = m3presence::enabled() ? 1 : 0;
        return 1;
    }
    return 0;
}

int mother3_ui_set(const char* key, int value) {
    if (!key) return 0;
    for (int i = 0; i < m3extras::kCount; ++i)
        if (std::strcmp(key, m3extras::kItems[i].ui) == 0) {
            m3extras::set(i, value);
            auto s = m3settings::load(m3_exe_dir());
            s.extras[i] = m3extras::get(m3extras::Extra(i));
            m3settings::save(m3_exe_dir(), s);
            return 1;
        }
    if (std::strcmp(key, "m3.combo_delay") == 0) {
        m3combo::set_delay(value);
        auto s = m3settings::load(m3_exe_dir());
        s.combo_delay = m3combo::delay();
        m3settings::save(m3_exe_dir(), s);
        return 1;
    }
    if (std::strcmp(key, "m3.beat_pulse") == 0) {
        m3combo::set_pulse(value != 0);
        auto s = m3settings::load(m3_exe_dir());
        s.beat_pulse = value != 0;
        m3settings::save(m3_exe_dir(), s);
        return 1;
    }
    if (std::strcmp(key, "m3.autosave") == 0) {
        m3comfort::set_autosave(value != 0);
        auto s = m3settings::load(m3_exe_dir());
        s.autosave = value != 0;
        m3settings::save(m3_exe_dir(), s);
        return 1;
    }
    if (std::strcmp(key, "m3.battle_speed") == 0) {
        m3comfort::set_battle_speed(value + 1);
        auto s = m3settings::load(m3_exe_dir());
        s.battle_speed = m3comfort::battle_speed();
        m3settings::save(m3_exe_dir(), s);
        return 1;
    }
    if (std::strcmp(key, "m3.mouse_controls") == 0) {
        m3mouse::set_enabled(value != 0);
        auto s = m3settings::load(m3_exe_dir());
        s.mouse_controls = (value != 0);
        m3settings::save(m3_exe_dir(), s);
        return 1;
    }
    if (std::strcmp(key, "m3.mouse_cursor") == 0) {
        m3mouse::set_cursor_style(value);
        auto s = m3settings::load(m3_exe_dir());
        s.mouse_cursor = value;
        m3settings::save(m3_exe_dir(), s);
        return 1;
    }
    if (std::strcmp(key, "m3.skip_logos") == 0) {
        m3mouse::set_skip_logos(value != 0);
        auto s = m3settings::load(m3_exe_dir());
        s.skip_logos = (value != 0);
        m3settings::save(m3_exe_dir(), s);
        return 1;
    }
    if (std::strcmp(key, "m3.mouse_rings") == 0) {
        m3mouse::set_show_rings(value != 0);
        auto s = m3settings::load(m3_exe_dir());
        s.mouse_rings = (value != 0);
        m3settings::save(m3_exe_dir(), s);
        return 1;
    }
    if (std::strcmp(key, "m3.show_launcher") == 0) {
        auto s = m3settings::load(m3_exe_dir());
        s.show_launcher = (value != 0);
        m3settings::save(m3_exe_dir(), s);
        return 1;
    }
    if (std::strcmp(key, "m3.black_bars") == 0) {
        m3widescreen::set_black_bars_mode(value);
        auto s = m3settings::load(m3_exe_dir());
        s.black_bars = value;
        m3settings::save(m3_exe_dir(), s);
        return 1;
    }
    if (std::strcmp(key, "m3.camera_zoom") == 0) {
        g_camera_zoom.store(value, std::memory_order_relaxed);
        g_m3_view_dirty = true;
#if defined(_WIN32)
        m3hd2d::set_zoom(value);
#endif
        auto s = m3settings::load(m3_exe_dir());
        s.camera_zoom = value;
        m3settings::save(m3_exe_dir(), s);
        return 1;
    }
#if defined(_WIN32)
    if (std::strcmp(key, "m3.original") == 0) {
        m3switch::set_original(value != 0);
        return 1;
    }
    if (std::strcmp(key, "m3.smooth") == 0) {
        m3smooth::enable(value);
        auto s = m3settings::load(m3_exe_dir());
        s.smooth = value;
        m3settings::save(m3_exe_dir(), s);
        return 1;
    }
    if (std::strcmp(key, "m3.hdr") == 0) {
        set_hdr(value != 0);
        auto s = m3settings::load(m3_exe_dir());
        s.hdr = (value != 0);
        m3settings::save(m3_exe_dir(), s);
        return 1;
    }
    if (std::strcmp(key, "m3.life") == 0) {
        m3hd2d::set_life(value != 0);
        auto s = m3settings::load(m3_exe_dir());
        s.life = (value != 0);
        m3settings::save(m3_exe_dir(), s);
        return 1;
    }
    if (std::strcmp(key, "m3.hd_detail") == 0) {
        auto s = m3settings::load(m3_exe_dir());
        s.hd_auto = value == 0;
        s.hd_detail = value == 0 ? m3settings::usual_detail() : value >= 3 ? 4 : value;
        m3hd2d::set_automatic(s.hd_auto);
        m3hd2d::set_detail(s.hd_detail);
        m3settings::save(m3_exe_dir(), s);
        return 1;
    }
#endif
    if (std::strcmp(key, "m3.quick") == 0) {
        m3quick::set_enabled(value != 0);
        auto s = m3settings::load(m3_exe_dir());
        s.quick = value != 0;
        m3settings::save(m3_exe_dir(), s);
        return 1;
    }
    if (std::strcmp(key, "m3.live_title") == 0) {
        m3presence::set_enabled(value != 0);
        auto s = m3settings::load(m3_exe_dir());
        s.live_title = (value != 0);
        m3settings::save(m3_exe_dir(), s);
        return 1;
    }
    return 0;
}

int mother3_ui_action(const char* key) {
    if (key && !m3page::available) {
        const auto& items = ui_items();
        const auto at = std::find_if(items.begin(), items.end(), [&](const auto& i) { return !std::strcmp(i.key, key); });
        if (at != items.end() && !std::strcmp(at->section, "Extras")) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "MOTHER 3", "The Extras do not work with this version of the game. They need the original or one of its translations.", nullptr);
            return 1;
        }
    }
    if (key && std::strcmp(key, "m3.tap_along") == 0) {
        m3combo::start_test();
        return 2;
    }
    if (key && std::strcmp(key, "m3.music") == 0) {
        m3music::open();
        return 2;
    }
    if (key && std::strcmp(key, "m3.practice") == 0) {
        m3gallery::open_practice();
        return 2;
    }
    if (key && std::strcmp(key, "m3.rush") == 0) {
        m3rush::open();
        return 2;
    }
    if (key && std::strcmp(key, "m3.gallery") == 0) {
        m3gallery::open();
        return 2;
    }
#if defined(_WIN32)
    if (key && std::strcmp(key, "m3.making") == 0) {
        m3making::open();
        return 2;
    }
    if (key && std::strcmp(key, "m3.photo") == 0) {
        m3photo::open();
        return 2;
    }
#endif
    if (key && std::strcmp(key, "m3.recap") == 0) {
        m3recap::open();
        return 2;
    }
    if (key && std::strcmp(key, "m3.log") == 0) {
        m3log::open();
        return 2;
    }
    if (key && std::strcmp(key, "m3.theater") == 0) {
        m3theater::open();
        return 2;
    }
    if (key && std::strcmp(key, "m3.update") == 0) {
        m3update::open_panel(m3_exe_dir());
        return 2;
    }
    if (key && std::strcmp(key, "m3.quit_game") == 0) {
        const SDL_MessageBoxButtonData buttons[] = {
            { SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel" },
            { SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Quit" },
        };
        const SDL_MessageBoxData msgbox = {
            SDL_MESSAGEBOX_WARNING,
            nullptr,
            "Quit MOTHER 3",
            "Any unsaved progress will be lost. Are you sure you want to quit?",
            2,
            buttons,
            nullptr
        };
        int button_id = 0;
        if (SDL_ShowMessageBox(&msgbox, &button_id) == 0 && button_id == 1) {
            SDL_Event ev{};
            ev.type = SDL_QUIT;
            SDL_PushEvent(&ev);
        }
        return 1;
    }
    return 0;
}

#if defined(M3_MOBILE)
// What the pages and the combo test show. Without it they would hold the game on an unchanged picture.
void (*g_next_overlay)(gbarecomp::HostOverlay*) = nullptr;
void mother3_mobile_overlay(gbarecomp::HostOverlay* overlay) {
    m3combo::render_overlay(overlay);
    m3bonus::render_overlay(overlay);
    m3page::render_overlay(overlay);
    if (g_next_overlay) g_next_overlay(overlay);  // RetroAchievements notices, on top
}
#endif

void (*g_next_ext_view)(const gbarecomp::ExtendedViewFrameInfo*) = nullptr;
void mother3_extended_view(const gbarecomp::ExtendedViewFrameInfo* info) {
    const bool field_now = m3widescreen::in_field();
    if (field_now != g_prev_in_field) {
        g_prev_in_field = field_now;
        if (g_camera_zoom.load(std::memory_order_relaxed) > 0) {
            g_m3_view_dirty = 1;
        }
    }
    const int pending_vol = g_m3_pending_volume;
    if (pending_vol >= 0) {
        g_m3_pending_volume = -1;
        if (g_last_saved_vol < 0) {
            g_last_saved_vol = m3settings::load(m3_exe_dir()).volume;
        }
        if (pending_vol != g_last_saved_vol) {
            g_last_saved_vol = pending_vol;
            const std::string d = m3_exe_dir();
            auto s = m3settings::load(d);
            s.volume = pending_vol;
            m3settings::save(d, s);
        }
    }
    m3presence::tick();
    if (g_next_ext_view) g_next_ext_view(info);
}

// A 320px view also grows 10 rows above and below the native 160: 320x180 is
// 16:9 and a whole 6x of a 1920x1080 handheld panel, so the picture fills the
// screen with no borders. The field model supplies those rows like the side
// margins; other screens keep them black.
void mother3_view_geometry(gbarecomp::ViewGeometry* g, int dw, int dh) {
    if (!g) return;
    if (g->height != 160) return;
    if (g->width == 320) {
        g->height = 180;
        g->extra_top = 10;
        g->extra_bottom = 10;
        return;
    }
    const int zoom = m3widescreen::in_field() ? g_camera_zoom.load(std::memory_order_relaxed) : 0;
    if (zoom <= 0) return;

    const bool wide = (g->width > 240);
    int target_h = (zoom == 1) ? 216 : 270;
    int target_w = wide ? ((zoom == 1) ? 384 : 480) : ((zoom == 1) ? 324 : 405);
    if (wide && dw > 0 && dh > 0) {
        target_w = (target_h * dw + dh / 2) / dh;
        if ((target_w & 1) != 0) ++target_w;
        if (target_w < 240) target_w = 240;
    }

    target_w = std::clamp(target_w, 240, int(gba::GbaPpu::kMaxRenderWidth));
    const int extra_w = target_w - 240;
    const int extra_h = target_h - 160;
    g->width = target_w;
    g->height = target_h;
    g->extra_left = extra_w / 2;
    g->extra_right = extra_w - g->extra_left;
    g->extra_top = extra_h / 2;
    g->extra_bottom = extra_h - g->extra_top;
}

constexpr const char* kEnglishSha1 = "306fb8874533b0fd0796208faa8bed2db4ae77fb";
constexpr const char* kHqAudioSha1 = "4ffe71ce5c5e1e8d9be5fbd09968b60787169b21";
constexpr const char* kJapanSha1   = "4f0f493e12c2a8c61b2d809af03f7abf87a85776";

std::string arg_value(const std::vector<std::string>& args, const char* flag) {
    for (std::size_t i = 1; i + 1 < args.size(); ++i)
        if (args[i] == flag) return args[i + 1];
    return {};
}

// First line of a path file the classic launcher writes (rom.cfg / bios.cfg).
std::string cfg_path(const std::string& name) {
    std::FILE* f = std::fopen(name.c_str(), "rb");
    if (!f) return {};
    char line[1024] = {};
    if (!std::fgets(line, sizeof line, f)) line[0] = 0;
    std::fclose(f);
    std::string s = line;
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
    return s;
}

std::vector<std::uint8_t> read_file(const std::string& path) {
    std::vector<std::uint8_t> out;
    if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
        std::uint8_t buf[1 << 16];
        for (std::size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) out.insert(out.end(), buf, buf + n);
        std::fclose(f);
    }
    return out;
}

// The chosen language with a save and quick saves of its own.
void keep_language(std::vector<std::string>& args, const std::string& dir, m3settings::Settings& settings, const m3setup::Files& files) {
    const std::string save = m3setup::save_path(dir, settings, files.own, files.language);
    std::error_code ec;
    if (arg_value(args, "--state-dir").empty() && save.find("mother3_en_v13") == std::string::npos) {
        const auto folder = std::filesystem::path(dir) / "saves" / m3languages::kAll[files.language].code;
        std::filesystem::create_directories(folder, ec);
        args.insert(args.end(), {"--state-dir", folder.string()});
    }
    if (arg_value(args, "--save-path").empty()) args.insert(args.end(), {"--save-path", save});
    if (arg_value(args, "--rom").empty()) args.insert(args.end(), {"--rom", files.rom_path});
}

// The game-owned launcher is the only launcher: on first run (or from Settings >
// Change game files) it asks for the BIOS and ROM itself and applies a language
// patch to a Japanese ROM. --no-launcher skips it; --classic-launcher still opens
// the old setup launcher on request. Returns false when the player quits.
bool m3_launcher_preboot(std::vector<std::string>& args) {
    for (auto it = args.begin(); it != args.end();) {
        if (*it == "--no-launcher") {
            // rom.cfg names the player's own file, which may hold another language than the one played.
            m3setup::Files files;
            if (const std::string dir = m3_exe_dir(); arg_value(args, "--rom").empty() && m3setup::load(dir, &files)) {
                auto settings = m3settings::load(dir);
                if (!settings.language.empty() && m3setup::speak(dir, &files, m3languages::named(settings.language))) keep_language(args, dir, settings, files);
            }
            return true;
        }
        if (*it == "--classic-launcher") { args.erase(it); return true; }
        if (*it == "--m3-launcher") it = args.erase(it); else ++it;
    }
    // Config files live next to the executable, where the runtime reads them.
    std::string dir = args[0];
    const auto slash = dir.find_last_of("/\\");
    dir = slash == std::string::npos ? "." : dir.substr(0, slash);
    m3setup::Files files;
    if (const std::string rom = arg_value(args, "--rom"); !rom.empty()) {  // typed paths win
        files.rom_path = rom;
        files.rom = read_file(rom);
        files.bios_path = arg_value(args, "--bios");
        if (files.bios_path.empty()) {
            files.bios_path = cfg_path(dir + "/bios.cfg");
            if (!files.bios_path.empty() && files.bios_path[0] != '/' && files.bios_path.find(':') == std::string::npos)
                files.bios_path = dir + "/" + files.bios_path;  // relative to the game folder, like rom.cfg
        }
        files.drawable = m3assets::Rom(files.rom).ok();
    } else if (!m3setup::load(dir, &files) && !m3setup::choose(dir, &files, false)) {
        return false;  // the player cancelled setup
    }
    m3settings::Settings settings = m3settings::load(dir);
    const bool typed = !arg_value(args, "--rom").empty();
    if (typed) files.own = files.language = m3languages::of(gba::sha1(files.rom.data(), files.rom.size()).hex());
    // The original comes up in the language of this PC, and the launcher asks.
    const auto greet = [&] {
        if (std::exchange(files.fresh, false) && files.own == m3languages::named("ja") && settings.language.empty()) {
            if (const int system = m3languages::of_system(); m3languages::packed(dir, system)) settings.language = m3languages::kAll[system].code;
            return true;
        }
        return false;
    };
    bool welcome = !typed && greet();
    m3setup::save_path(dir, settings, files.own, files.language);  // whose the old save is, before anything changes
    bool force_launcher = false;
#if defined(_WIN32)
    force_launcher = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0; // If toggle launcher is off, this checks if the user is holding shift on boot to override the toggle
#endif
    if (settings.show_launcher || force_launcher)
    for (;;) {
        m3assets::Rom rom(files.drawable ? files.rom : std::vector<std::uint8_t>{});
        if (!rom.ok()) {  // its sprite/font/map tables aren't laid out like English v1.3
            std::fprintf(stderr, "m3-launcher: can't draw from '%s'; starting the game directly.\n",
                         files.rom_path.c_str());
            break;
        }
        if (typed) settings.language.clear();
        const m3launcher::Result result = m3launcher::run(rom, settings, dir,
            m3native::same_engine(files.rom.data(), files.rom.size()), typed ? m3languages::kOwn : files.own, std::exchange(welcome, false));
        if (result == m3launcher::Result::Quit) return false;
        if (result == m3launcher::Result::Bonus) m3bonus::at_start();
        if (result == m3launcher::Result::Play || result == m3launcher::Result::Bonus) break;
        if (m3setup::choose(dir, &files, true)) {  // cancelling keeps the current files
            settings.language.clear();
            welcome = greet();
        }
    }
    if (!typed) {
        if (!settings.language.empty() && !m3setup::speak(dir, &files, m3languages::named(settings.language)))
            std::fprintf(stderr, "m3-languages: could not make '%s' from '%s'\n", settings.language.c_str(), files.source_path.c_str());
        keep_language(args, dir, settings, files);
        m3settings::save(dir, settings);
    }
    if (arg_value(args, "--rom").empty()) args.insert(args.end(), {"--rom", files.rom_path});
    if (arg_value(args, "--bios").empty() && !files.bios_path.empty())
        args.insert(args.end(), {"--bios", files.bios_path});
    // Right after argv[0], so flags typed on the command line still win.
    const auto flags = m3settings::game_args(settings);
    args.insert(args.begin() + 1, flags.begin(), flags.end());
    args.push_back("--no-launcher");
    return true;
}

}

static void configure_audio(const m3settings::Settings& settings) {
    // Doorknob D25: the Audio setting turns the shadow mixer on (with the
    // D21 lower-latency buffering) or off. Values already in the
    // environment win, so test scripts and old shortcuts keep working.
    // Android starts the game again in the same process, so a value set here
    // for an earlier game is ours to change, not the environment's.
    const bool doorknob = settings.audio == m3settings::kAudioDoorknob;
    static std::set<std::string> ours;
    auto set_default = [](const char* name, const char* value) {  // null: back to the engine's own
        if (std::getenv(name) && !ours.count(name)) return;
#if defined(_WIN32)
        _putenv_s(name, value ? value : "");
#else
        if (value) setenv(name, value, 1);
        else unsetenv(name);
#endif
        if (value) ours.insert(name);
        else ours.erase(name);
    };
    set_default("GBARECOMP_AUDIO_SHADOW", doorknob ? "1" : "0");
    set_default("GBARECOMP_AUDIO_TARGET_MS", doorknob ? "60" : nullptr);  // 40 ran dry at the first hitch of a busy PC
    set_default("GBARECOMP_AUDIO_SAMPLES", doorknob ? "512" : nullptr);
    set_default("GBARECOMP_AUDIO_PREROLL_MS", doorknob ? "0" : nullptr);
    std::fprintf(stderr, "[mother3:audio] %s\n",
                 doorknob ? "Doorknob (shadow mixer, low-latency buffering)"
                 : settings.audio == m3settings::kAudioHqPatch ? "HQ patch (legacy)"
                   : "Original");
}

int mother3_main(int argc, char** argv) {
#if defined(__APPLE__)
    setenv("GBARECOMP_AUDIO_TARGET_MS", "16", 0);
    setenv("GBARECOMP_AUDIO_SAMPLES", "256", 0);
    setenv("GBARECOMP_AUDIO_PREROLL_MS", "120", 0);
#endif
#if defined(__linux__) && !defined(__ANDROID__)
    // Generated guest calls require the same stack budget as the Windows build.
    struct rlimit stack;
    constexpr rlim_t required_stack = 256u * 1024u * 1024u;
    if (getrlimit(RLIMIT_STACK, &stack) == 0 && stack.rlim_cur != RLIM_INFINITY && stack.rlim_cur < required_stack) {
        stack.rlim_cur = required_stack;
        if (setrlimit(RLIMIT_STACK, &stack) != 0) {
            std::fprintf(stderr, "Could not reserve the game stack; raise the process stack limit.\n");
            return 1;
        }
        if (!std::getenv("MOTHER3_STACK_REEXEC")) {
            setenv("MOTHER3_STACK_REEXEC", "1", 1);
            execv("/proc/self/exe", argv);
            std::fprintf(stderr, "mother3: could not restart with the larger stack\n");
        }
    }
#endif
#if defined(_WIN32)
    // Every pixel of the display is the game's own: otherwise Windows draws it smaller on a scaled
    // desktop and stretches the picture, which blurs all of it.
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
    // The bezel hooks SDL through SDL_DYNAMIC_API, which SDL loads with LoadLibraryA:
    // a folder path with characters outside the ANSI code page, a path over MAX_PATH,
    // or a DLL blocked by antivirus makes SDL pop up an error on every launch. Hand it
    // the 8.3 short path and set the variable only once a test load has worked.
    wchar_t exe_path[32768];
    const DWORD exe_len = GetModuleFileNameW(nullptr, exe_path, 32768);
    if (exe_len > 0 && exe_len < 32768) {
        std::wstring hook(exe_path, exe_len);
        hook = hook.substr(0, hook.find_last_of(L'\\') + 1) + L"mother3_bezel.dll";
        wchar_t short_path[MAX_PATH];
        const DWORD short_len = GetFileAttributesW(hook.c_str()) == INVALID_FILE_ATTRIBUTES
            ? 0 : GetShortPathNameW(hook.c_str(), short_path, MAX_PATH);
        char ansi[MAX_PATH * 4];
        BOOL lossy = FALSE;
        const bool utf8 = GetACP() == CP_UTF8;  // the manifest's activeCodePage (Windows 10 1903+)
        const int ansi_len = short_len > 0 && short_len < MAX_PATH
            ? WideCharToMultiByte(CP_ACP, utf8 ? 0 : WC_NO_BEST_FIT_CHARS, short_path, -1, ansi, sizeof ansi,
                                  nullptr, utf8 ? nullptr : &lossy)
            : 0;
        HMODULE probe = ansi_len > 0 && !lossy ? LoadLibraryA(ansi) : nullptr;
        if (probe) {
            FreeLibrary(probe);
            _putenv_s("SDL_DYNAMIC_API", ansi);
        } else if (short_len > 0) {
            std::fprintf(stderr, "mother3: bezel unavailable (mother3_bezel.dll could not be loaded from this folder)\n");
        }
    }
#endif
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            std::printf(
                "Mother3Recomp [--bios <path>] [--rom <path>] [game.toml]\n\n"
                "Windowed play opens the launcher first; --no-launcher skips it once and\n"
                "--classic-launcher opens the original setup launcher.\n"
                "F10 toggles the bezel, F11 opens the menu, Escape exits.\n");
            return 0;
        }
    }

    if (kDispatchTableLen == 0) {
#if defined(_WIN32)
        _putenv_s("GBARECOMP_FORCE_INTERP", "1");
#else
        setenv("GBARECOMP_FORCE_INTERP", "1", 1);
#endif
    }
    mother3_install_runtime_hooks();

    gbarecomp::RunOptions opts;
    opts.builtin_game_name = "MOTHER 3";
    opts.builtin_rom_sha1 = kEnglishSha1;
    opts.allow_rom_sha1_mismatch = true;
    opts.native_code_check = &m3native::attach;
    opts.alt_rom_sha1 = kHqAudioSha1;
    opts.runtime_menu_scancode = 68;  // F11; Escape remains the exit key.
    opts.launcher_region = "Japan + fan translations";
    opts.launcher_boxart = "assets/img/boxart_mother3.tga";  // drawn by tools/make_logo_art.py
    opts.launcher_game_config = "game.toml";
    opts.launcher_save_path = "saves/mother3_en_v13.sav";
    opts.launcher_expose_widescreen = false;
    opts.launcher_expose_adaptive_view = false;
    opts.widescreen_view_width = 284;
    // Apply HQ audio in memory after the selected language patch is loaded.
    opts.launcher_enable_rom_patches = true;
    opts.launcher_source_rom_sha1 = kJapanSha1;
    opts.launcher_required_patch_sha1 = nullptr;
    opts.launcher_accept_patched_rom = true;   // supported patched language images work directly
    opts.rom_post_load_hook = &mother3_rom_post_load;
    opts.launcher_rom_patch_note =
        "The Doorknob mixer plays the music. "
        "IPS, IPS32, BPS or UPS language patches can be selected here.";

    // PC conveniences: rewind + fast-forward, save states, sharper scaling.
    opts.expose_assist_tools = true;
    opts.save_state_slot_count = 10;
    opts.assist_tools_enabled_by_default = true;
    opts.assist_fast_forward_multiplier_default = 4;
    opts.rewind_history_seconds = 30;
    opts.launcher_expose_sharp_filter = true;
    opts.launcher_default_sharp_filter = true;
    opts.freely_resizable_window = true;
    opts.max_view_width = 512;  // ceiling only; --view-width + mother3_view_geometry pick the size
    opts.view_geometry = &mother3_view_geometry;
    opts.runtime_ui_theme = "mother3";  // the runtime menu after the game's own windows
#if defined(_WIN32)
    // Its letters are those of the remaster.
    static const std::string menu_font = m3_exe_dir() + "/assets/fonts/LatoLatin-Regular.ttf";
    opts.runtime_ui_font = menu_font.c_str();
    opts.runtime_ui_more_font = [] {
        static std::string more;
        const char* name = m3letters::font();
        more = name ? m3_exe_dir() + "/assets/fonts/" + name : std::string();
        return more.c_str();
    };
#endif

    std::vector<std::string> args(argv, argv + argc);
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
    // App-private storage becomes the working directory, diagnostics go to
    // android-runtime.log and the APK payload's game.toml is appended.
    gbarecomp::MobileProcessOptions mobile;
    mobile.game_config = "variants/mother3en/game.toml";
    mobile.program_name = "./Mother3Recomp";
    gbarecomp::mobile_prepare_process(args, mobile);
    // The setup Activity is Android's launcher: it already ran, and it stores
    // the same config.ini [Launcher] keys the desktop launcher writes.
    args.erase(std::remove(args.begin(), args.end(), std::string("--no-launcher")), args.end());
    // Handhelds get the full-screen 320x180 view (see mother3_view_geometry).
    opts.max_view_width = 320;
    const auto mobile_settings = m3settings::load(m3_exe_dir());
    configure_audio(mobile_settings);
    if (mobile_settings.widescreen) args.insert(args.begin() + 1, {"--view-width", "320"});
    opts.orientation = gbarecomp::RunOptions::Orientation::Landscape;
    opts.resume_suspend_state_on_launch = true;
    opts.ui_touch_friendly = true;
    // OpenSL ES stops its AudioTrack whenever the 2-block queue runs dry, which chops the
    // sound on devices that deny the low-latency path; SDL's Java AudioTrack driver blocks instead.
#if defined(__ANDROID__)
    SDL_SetHint(SDL_HINT_AUDIODRIVER, "android");
#endif
    opts.touch_pad_default = 1;
    // A pixel font (SIL OFL) for the runtime menu, read from the APK's assets.
    opts.runtime_ui_font = "payload/fonts/pixelify_sans.ttf";
    // Enable touch fast-forward and runtime assist controls on mobile.
    opts.expose_assist_tools = true;
    opts.assist_tools_enabled_by_default = true;
#if defined(MOTHER3_RETROACHIEVEMENTS)
    // No-op unless the setup screen stored RetroAchievements credentials.
    mother3::ra_install(opts, MOTHER3_ROM_FILE);
#endif
#else
    if (!m3_launcher_preboot(args)) return 0;
    {
        std::string dir = args[0];
        const auto slash = dir.find_last_of("/\\");
        dir = slash == std::string::npos ? "." : dir.substr(0, slash);
        const auto settings = m3settings::load(dir);
#if defined(_WIN32)
        // The runtime resolves the save path relative to game.toml. A desktop
        // shortcut may start in another directory, including one with its own
        // game.toml. A later explicit config or positional argument still wins.
        const auto config = dir + "/game.toml";
        if (argc == 1 || GetFileAttributesA(config.c_str()) != INVALID_FILE_ATTRIBUTES)
            args.insert(args.begin() + 1, {"--config", config});
        // Keep quick-saves with this build. An explicit slot directory wins.
        if (arg_value(args, "--state-dir").empty())
            args.insert(args.begin() + 1, {"--state-dir", dir + "/saves"});
        if (settings.hd2d) {
            opts.max_view_width = 320;
            if (arg_value(args, "--view-width").empty())
                args.insert(args.begin() + 1, {"--view-width", "320"});
            opts.rom_post_load_hook = [](std::uint8_t* rom, std::size_t size, const char* hash) {
                m3page::available = m3native::same_engine(rom, size);
                m3languages::speak(hash ? m3languages::of(hash) : m3languages::kOwn);
                recomp_runtime_ui_translate = [](const char* english) { return m3languages::say(english); };
                if (m3page::available) m3letters::learn(rom), m3bonus::attach(rom, m3languages::say("Bonus"));
                // What is said in another language has a file of its own.
                if (m3page::available && hash && std::strncmp(hash, "306fb887", 8) && std::strncmp(hash, "4ffe71ce", 8))
                    m3log::start(std::filesystem::path(m3_exe_dir()) / ("story-log-" + std::string(hash, 8) + ".txt"));
                m3hd2d::load(m3page::available ? rom : nullptr, size);
                return mother3_rom_post_load(rom, size, hash);
            };
            m3switch::install();
            opts.render_field = &m3hd2d::render;
            opts.render_between = &m3hd2d::between;
            opts.begin_between = &m3hd2d::begin;
            opts.follow_between = &m3hd2d::follow;
            opts.field_is_argb = &m3hd2d::argb;
        } else if (settings.view_width > 240 && arg_value(args, "--view-width").empty()) {
            args.insert(args.begin() + 1, {"--view-width", std::to_string(settings.view_width)});
        }
#endif
        const char* force = std::getenv("M3_SMOOTH");
        m3smooth::enable(force ? std::atoi(force) : settings.smooth);
        configure_audio(settings);
#if defined(_WIN32)
        // Programs at work in the background must not make the picture stutter or the sound crackle.
        if (std::find(args.begin(), args.end(), "--no-window") == args.end())
            SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);
#endif
    }
#if defined(GBAGAME_RECOMP_UI)
    if (game_launcher_preboot(args, opts)) return 0;
#endif
#endif
    g_next_state_loaded = opts.savestate_loaded;
    opts.savestate_loaded = [](const char* path) {
        m3widescreen::state_loaded();
        m3comfort::state_loaded();
        m3combo::state_loaded();
        const bool page_restore = !path && m3page::aside();
        m3page::state_loaded();
        m3bonus::state_loaded(page_restore);
        m3theater::state_loaded(page_restore);
        m3log::state_loaded();
#if defined(_WIN32)
        m3ambience::silence();
#endif
        m3quick::state_loaded();
        m3handy::state_loaded();
        m3mouse::state_loaded();
        if (g_next_state_loaded) g_next_state_loaded(path);
    };
    opts.consume_view_change = []() {
        const bool dirty = g_m3_view_dirty;
        g_m3_view_dirty = false;
        return dirty;
    };
    g_next_vblank = opts.vblank_frame;
    opts.vblank_frame = &mother3_vblank;
    g_next_ext_view = opts.extended_view_frame;
    opts.extended_view_frame = &mother3_extended_view;
    {
        const auto saved = m3settings::load(m3_exe_dir());
        m3mouse::set_enabled(saved.mouse_controls);
        m3mouse::set_cursor_style(saved.mouse_cursor);
        m3mouse::set_show_rings(saved.mouse_rings);
        m3presence::set_enabled(saved.live_title);
        m3mouse::set_skip_logos(saved.skip_logos);
        m3widescreen::set_black_bars_mode(saved.black_bars);
        m3comfort::set_autosave(saved.autosave);
        m3combo::set_delay(saved.combo_delay);
        m3combo::set_pulse(saved.beat_pulse);
        m3comfort::set_battle_speed(saved.battle_speed);
        m3quick::set_enabled(saved.quick);
        for (int i = 0; i < m3extras::kCount; ++i) m3extras::set(i, saved.extras[i]);
        g_camera_zoom.store(saved.camera_zoom, std::memory_order_relaxed);
#if defined(_WIN32)
        m3hd2d::set_zoom(saved.camera_zoom);
        m3hd2d::set_automatic(saved.hd_auto);
        m3hd2d::set_detail(saved.hd_detail);
        m3hd2d::set_life(saved.life);
        set_hdr(saved.hdr);
#endif
        if (saved.camera_zoom > 0) g_m3_view_dirty = true;
    }
    gbarecomp::g_host_keys = &m3ease::keys;
#if defined(M3_MOBILE)
    g_next_overlay = opts.host_overlay;
    opts.host_overlay = &mother3_mobile_overlay;
#else
    m3mouse::install();
    opts.input_frame = [](const gbarecomp::TouchFrameInfo* frame) -> std::uint16_t {
        if (m3page::shown()) return 0x3FF;
        m3handy::frame(frame->host_keyinput);
        return m3mouse::input_frame(frame);
    };
    opts.host_overlay = [](gbarecomp::HostOverlay* overlay) {
        m3mouse::render_overlay(overlay);
        m3presence::render_overlay(overlay);
        m3combo::render_overlay(overlay);
        m3update::render_panel(overlay);
        m3bonus::render_overlay(overlay);
        m3page::render_overlay(overlay);
    };
#endif
    opts.pause_in_menu = true;
    opts.hold_frame = [](std::uint16_t keys, std::int16_t* stereo, std::size_t max, std::uint32_t rate) {
        const std::size_t n = m3update::panel_frame(keys, stereo, max, rate);
        return n ? n : m3combo::test_frame(keys, stereo, max, rate);
    };
    opts.save_section = "Save Anywhere";
    opts.speed_section = "Speed";
    opts.game_speed = &m3comfort::game_speed;
    opts.autosave_request = &m3comfort::autosave_request;
    opts.preserve_cartridge_on_restore = true;  // Frog saves live outside Save Anywhere and rewind.
    opts.aside_request = [] {
        const int page = m3page::request();
        return page || m3page::shown() ? page : m3theater::request();
    };
    opts.aside_state = &m3theater::moment;
    m3page::stand_in_keys = [](int keys) { if (auto* bus = gbarecomp::active_bus()) bus->io().stand_in_keys(keys); };
    m3theater::start(std::filesystem::path(m3_exe_dir()) / "scenes");
    {
        const std::string states = arg_value(args, "--state-dir");
        m3bonus::start(states.empty() ? std::filesystem::path(m3_exe_dir()) / "saves" : std::filesystem::path(states));
    }
    m3log::start(std::filesystem::path(m3_exe_dir()) / "story-log.txt");
    m3recap::start(std::filesystem::path(m3_exe_dir()) / "last-played.txt");
    m3gallery::start(std::filesystem::path(m3_exe_dir()) / "combo-scores.txt");
    m3rush::start(std::filesystem::path(m3_exe_dir()) / "boss-rush.txt");
#if defined(_WIN32)
    m3photo::start(std::filesystem::path(m3_exe_dir()) / "photos");
#endif
    opts.ui_extra_items = ui_items().data();
    opts.ui_extra_item_count = ui_items().size();
    opts.ui_get = &mother3_ui_get;
    opts.ui_set = &mother3_ui_set;
    opts.ui_action = &mother3_ui_action;
    std::vector<char*> av;
    av.reserve(args.size());
    for (auto& arg : args) av.push_back(arg.data());
    const int result = gbarecomp::run_game(static_cast<int>(av.size()), av.data(), opts);
#if defined(_WIN32)
    m3hd2d::load(nullptr, 0);  // waits for the map builder while its threads still run
#endif
    m3theater::finish();
    m3recap::finish();
#if defined(_WIN32)
    m3photo::finish();
#endif
#if defined(MOTHER3_RETROACHIEVEMENTS)
    mother3::ra_shutdown();
#endif
    return result;
}

#if defined(__ANDROID__)
// The setup Activity applies a language patch to the imported Japanese ROM.
extern "C" JNIEXPORT jbyteArray JNICALL
Java_org_gbarecomp_GbaNative_applyRomPatch(JNIEnv* env, jclass, jbyteArray source, jbyteArray patch) {
    if (!source || !patch) return nullptr;
    std::vector<std::uint8_t> source_bytes(static_cast<std::size_t>(env->GetArrayLength(source)));
    std::vector<std::uint8_t> patch_bytes(static_cast<std::size_t>(env->GetArrayLength(patch)));
    env->GetByteArrayRegion(source, 0, static_cast<jsize>(source_bytes.size()),
                            reinterpret_cast<jbyte*>(source_bytes.data()));
    env->GetByteArrayRegion(patch, 0, static_cast<jsize>(patch_bytes.size()),
                            reinterpret_cast<jbyte*>(patch_bytes.data()));
    if (env->ExceptionCheck()) return nullptr;
    std::uint8_t* output = nullptr;
    std::size_t output_size = 0;
    if (!rom_patch_apply(source_bytes.data(), source_bytes.size(), patch_bytes.data(), patch_bytes.size(),
                         &output, &output_size))
        return nullptr;
    if (output_size > static_cast<std::size_t>(std::numeric_limits<jsize>::max())) {
        std::free(output);
        return nullptr;
    }
    jbyteArray result = env->NewByteArray(static_cast<jsize>(output_size));
    if (result)
        env->SetByteArrayRegion(result, 0, static_cast<jsize>(output_size), reinterpret_cast<const jbyte*>(output));
    std::free(output);
    return env->ExceptionCheck() ? nullptr : result;
}
#endif

#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
extern "C" int SDL_main(int argc, char** argv) {
#if defined(__ANDROID__)
    // Pin the recompiled game thread to big performance cores on all Android phones.
    setenv("GBARECOMP_BIG_CORES", "1", 0);
#endif
#if defined(MOTHER3_TUNE_RG556)
    // Anbernic RG556 preset (build option MOTHER3_TUNE_RG556). Its Unisoc T820
    // grants OpenSL ES the low-latency path, so the Java AudioTrack fallback
    // chosen below for other phones is not needed; battle combos are timed to
    // the music, so the audio cushion is trimmed too. The game thread stays
    // on the Cortex-A76 cluster instead of drifting to a Cortex-A55, where
    // frames arrive late. setenv(..., 0) keeps any value from the environment,
    // and an SDL_AUDIODRIVER variable outranks the SDL_SetHint() default.
    setenv("SDL_AUDIODRIVER", "openslES", 0);
    setenv("GBARECOMP_AUDIO_SAMPLES", "512", 0);
    setenv("GBARECOMP_AUDIO_TARGET_MS", "40", 0);
    setenv("GBARECOMP_AUDIO_PREROLL_MS", "120", 0);
    setenv("GBARECOMP_BIG_CORES", "1", 0);
#endif
    // The generated guest calls need a deeper stack than SDLActivity's thread.
    const int result = gbarecomp::mobile_run_with_stack(mother3_main, argc, argv);
#if defined(__ANDROID__)
    if (std::FILE* status = std::fopen("android-exit-code", "w")) {  // read by the setup Activity
        std::fprintf(status, "%d", result);
        std::fclose(status);
    }
#endif
    return result;
}
#else
int main(int argc, char** argv) { return mother3_main(argc, argv); }
#endif
