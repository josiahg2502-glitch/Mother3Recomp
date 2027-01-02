// Launcher settings, stored in the same files the runtime and the classic
// launcher use: config.ini [Launcher] and keybinds.ini [player1].
#pragma once
#include <array>
#include <string>
#include "m3_extras.h"
#include <vector>

namespace m3settings {

// GBA buttons in input.ini / RuiPadSpec order.
constexpr int kButtonCount = 10;
extern const char* const kButtonKeys[kButtonCount];   // ini key names
extern const char* const kButtonLabels[kButtonCount]; // display names

// Audio modes (Doorknob D25). Doorknob: the shadow mixer renders the music
// cleaner and falls back to the game's own mix whenever they disagree; the
// game itself runs unchanged. Original: the game's own mix. HQ patch: the
// legacy built-in HQ audio patch (changes the game's RNG and RAM layout).
constexpr int kAudioDoorknob = 0;
constexpr int kAudioOriginal = 1;
constexpr int kAudioHqPatch = 2;

struct Settings {
    std::string language;    // code of m3_languages.h; empty: what the player's own file holds
    std::string old_save;    // the language of the save from before they had one each
    int flavor = 0;          // window flavor 0..6 (Plain .. Melon)
    int fullscreen = 1;      // 0 windowed, 1 borderless, 2 exclusive
    int scale = 6;           // window size multiplier when windowed
    bool sharp_filter = true;
    std::string screen = "raw";  // raw, backlit, frontlit, unlit, classic
    int volume = 100;            // 0..100
    int view_width = 240;        // 240 native, 256 = 16:10, 284 = 16:9
    bool fill_display = false;   // optional for non-HD views
    bool widescreen = false;     // Android setup still uses the legacy flag
#if defined(_WIN32)
    bool hd2d = true;            // HD field view takes priority over legacy widescreen
#else
    bool hd2d = false;
#endif
    int prompt_style = 0;        // in-game buttons: 0 auto, 1 Xbox, 2 PlayStation, 3 Nintendo, 4 keyboard
    int smooth = 1;              // smooth motion: 0 off, 1 on 100 Hz+ displays, 2 always
    int audio = 0;               // Doorknob D25: kAudioDoorknob, kAudioOriginal or kAudioHqPatch
    bool show_launcher = true;   // show the MOTHER 3 launcher window at startup
    bool mouse_controls = false;  // EarthBound-style mouse controls
    int mouse_cursor = 0;        // 0 Feather, 1 Dot, 2 Default
    bool mouse_rings = true;     // directional tether and rings when dragging
    bool live_title = true;      // show live chapter & room location in window title
    int hd_detail = 1;           // HD field view: 1 = 540p, 2 = 1080p, 4 = 2160p
    bool hd_auto = true;         // and 540p where the computer cannot keep up
    bool hdr = false;            // lights brighter than white on an HDR display
    bool life = true;            // butterflies, leaves, smoke and footprints in the HD field
    int camera_zoom = 0;         // 0 = 1.0x Normal, 1 = 1.25x Medium, 2 = 1.5x Wide
    bool skip_logos = false;      // auto-skip boot logo splash screens to title
    bool autosave = true;        // keep the position on entering a map, in a slot of its own
    int combo_delay = 0;         // ms the beat of a battle song moves back, to where it is heard
    bool beat_pulse = false;     // a mark on the beat in fights
    int battle_speed = 1;        // fights at 1 to 4 times the speed
    bool quick = false;          // shorter fades and faster saving
    int black_bars = 2;          // 0 = None, 1 = Less, 2 = Default
    std::array<int, m3extras::kCount> extras = [] {  // m3_extras.h
        std::array<int, m3extras::kCount> v{};
        for (int i = 0; i < m3extras::kCount; ++i) v[i] = m3extras::kItems[i].standard;
        return v;
    }();
    std::array<std::string, kButtonCount> keys;  // SDL scancode names
    std::array<int, 2> assist_keys = {30, 31};   // SDL scancodes: Rewind (1), Fast-Forward (2)
    std::array<int, 2> assist_pads = {109, 111};     // encoded pad button/trigger: Rewind, Fast-Forward
};

Settings defaults();
int usual_detail();  // of the HD view, by the processor
// dir is the folder next to the executable (where the runtime reads them).
Settings load(const std::string& dir);
void save(const std::string& dir, const Settings& s);
// Command-line flags that apply the settings to the game.
std::vector<std::string> game_args(const Settings& s);

}  // namespace m3settings
