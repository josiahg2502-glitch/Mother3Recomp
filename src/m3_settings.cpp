#include "m3_settings.h"
#include "m3_files.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <map>
#include <thread>
#include <utility>

namespace m3settings {

const char* const kButtonKeys[kButtonCount] = {"up", "down", "left", "right", "a",
                                               "b",  "l",    "r",    "start", "select"};
const char* const kButtonLabels[kButtonCount] = {"Up", "Down", "Left", "Right", "A",
                                                 "B",  "L",    "R",    "START", "SELECT"};
namespace {

// Same defaults as the runtime (host_window.cpp kDefaultBinds), as scancode names.
const char* const kDefaultKeys[kButtonCount] = {"Up", "Down", "Left", "Right", "X",
                                                "Z",  "C",    "V",    "Return", "Right Shift"};
const char* const kScreens[] = {"raw", "backlit", "frontlit", "unlit", "classic"};

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string trim(const std::string& s) {
    const auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return {};
    return s.substr(b, s.find_last_not_of(" \t\r\n") - b + 1);
}

std::vector<std::string> read_lines(const std::string& path) {
    std::vector<std::string> lines;
    std::ifstream f(path, std::ios::binary);
    for (std::string l; std::getline(f, l);) {
        if (lines.empty() && l.size() >= 3 &&
            static_cast<unsigned char>(l[0]) == 0xEF &&
            static_cast<unsigned char>(l[1]) == 0xBB &&
            static_cast<unsigned char>(l[2]) == 0xBF) {
            l.erase(0, 3);
        }
        if (!l.empty() && l.back() == '\r') l.pop_back();
        lines.push_back(l);
    }
    return lines;
}

// key -> value for one section (keys lowercased).
std::map<std::string, std::string> read_section(const std::string& path, const std::string& section) {
    std::map<std::string, std::string> out;
    bool in = false;
    for (const auto& raw : read_lines(path)) {
        const std::string l = trim(raw);
        if (l.empty() || l[0] == '#' || l[0] == ';') continue;
        if (l.front() == '[') { in = lower(l) == "[" + lower(section) + "]"; continue; }
        const auto eq = l.find('=');
        if (in && eq != std::string::npos) out[lower(trim(l.substr(0, eq)))] = trim(l.substr(eq + 1));
    }
    return out;
}

// Rewrites only the given keys of one section; every other line is kept.
void write_section(const std::string& path, const std::string& section,
                   const std::vector<std::pair<std::string, std::string>>& kv) {
    std::vector<std::string> lines = read_lines(path);
    std::vector<bool> done(kv.size(), false);
    int sec_start = -1, sec_end = -1;
    for (int i = 0; i < static_cast<int>(lines.size()); ++i) {
        const std::string l = trim(lines[i]);
        if (!l.empty() && l.front() == '[') {
            if (sec_start >= 0 && sec_end < 0) sec_end = i;
            if (lower(l) == "[" + lower(section) + "]") sec_start = i;
            continue;
        }
        if (sec_start < 0 || sec_end >= 0) continue;
        const auto eq = l.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = lower(trim(l.substr(0, eq)));
        for (std::size_t k = 0; k < kv.size(); ++k)
            if (key == lower(kv[k].first)) { lines[i] = kv[k].first + " = " + kv[k].second; done[k] = true; }
    }
    std::vector<std::string> missing;
    for (std::size_t k = 0; k < kv.size(); ++k)
        if (!done[k]) missing.push_back(kv[k].first + " = " + kv[k].second);
    if (sec_start < 0) {
        if (!lines.empty() && !trim(lines.back()).empty()) lines.push_back("");
        lines.push_back("[" + section + "]");
        lines.insert(lines.end(), missing.begin(), missing.end());
    } else {
        int at = sec_end < 0 ? static_cast<int>(lines.size()) : sec_end;
        while (at > sec_start + 1 && trim(lines[at - 1]).empty()) --at;  // before trailing blanks
        lines.insert(lines.begin() + at, missing.begin(), missing.end());
    }
    std::string text;
    for (const auto& l : lines) text += l + "\n";
    m3files::write_atomically(path, text);
}

int to_int(const std::map<std::string, std::string>& m, const char* key, int fallback, int lo, int hi) {
    const auto it = m.find(key);
    if (it == m.end() || it->second.empty()) return fallback;
    return std::clamp(std::atoi(it->second.c_str()), lo, hi);
}

}  // namespace

// 1080p draws four times the pixels, so older processors start at 540p.
int usual_detail() { return std::thread::hardware_concurrency() >= 8 ? 2 : 1; }

Settings defaults() {
    Settings s;
    for (int i = 0; i < kButtonCount; ++i) s.keys[i] = kDefaultKeys[i];
    return s;
}

Settings load(const std::string& dir) {
    Settings s = defaults();
    const auto cfg = read_section(dir + "/config.ini", "Launcher");
    if (auto it = cfg.find("m3_language"); it != cfg.end()) s.language = lower(it->second);
    if (auto it = cfg.find("m3_old_save"); it != cfg.end()) s.old_save = lower(it->second);
    s.flavor = to_int(cfg, "m3_window_flavor", s.flavor, 0, 6);
    s.fullscreen = to_int(cfg, "fullscreen", s.fullscreen, 0, 2);
    s.scale = to_int(cfg, "scale", s.scale, 1, 10);
    s.sharp_filter = to_int(cfg, "sharp_filter", 1, 0, 1) != 0;
    s.volume = to_int(cfg, "volume", s.volume, 0, 100);
    s.prompt_style = to_int(cfg, "m3_button_prompts", s.prompt_style, 0, 4);
    const bool legacy_wide = to_int(cfg, "m3_widescreen", 0, 0, 1) != 0;
#if defined(__ANDROID__)
    // The Android activity edits the widescreen switch, even when an
    // in-game setting previously wrote a desktop aspect ratio.
    s.view_width = legacy_wide ? 284 : 240;
#else
    s.view_width = to_int(cfg, "m3_view_width", legacy_wide ? 284 : 240, 240, 284);
#endif
    if (s.view_width != 256 && s.view_width != 284) s.view_width = 240;
    s.widescreen = s.view_width > 240;
    s.fill_display = to_int(cfg, "m3_fill_display", 0, 0, 1) != 0;
#if defined(_WIN32)
    s.hd2d = true;               // the remaster has one look and one sound
#endif
    // Off was the default under the old name, so an old 0 is no choice of the player's.
    s.smooth = to_int(cfg, "m3_smooth", std::max(1, to_int(cfg, "m3_smooth_120", 1, 0, 2)), 0, 2);
#if defined(_WIN32)
    s.audio = kAudioDoorknob;
#else
    // Doorknob D25: m3_audio picks the mode (default Doorknob). An older
    // config with only m3_hq_audio=1 keeps the HQ patch it asked for.
    if (cfg.count("m3_audio"))
        s.audio = to_int(cfg, "m3_audio", kAudioDoorknob, 0, 2);
    else {
        const int old_mode = to_int(cfg, "m3_hq_audio", 0, 0, 2);
        if (old_mode == 1) s.audio = kAudioHqPatch;
        else if (old_mode == 2) s.audio = kAudioOriginal;
    }
#endif
    s.show_launcher = to_int(cfg, "m3_show_launcher", 1, 0, 1) != 0;
    s.mouse_controls = to_int(cfg, "m3_mouse_controls", 0, 0, 1) != 0;
    s.mouse_cursor = to_int(cfg, "m3_mouse_cursor", 0, 0, 2);
    s.mouse_rings = to_int(cfg, "m3_mouse_rings", 1, 0, 1) != 0;
    s.live_title = to_int(cfg, "m3_live_title", 1, 0, 1) != 0;
    s.hd_detail = to_int(cfg, "m3_hd_detail", usual_detail(), 1, 4);
    if (s.hd_detail == 3) s.hd_detail = 2;
    s.hd_auto = to_int(cfg, "m3_hd_auto", s.hd_detail <= 2, 0, 1) != 0;
    s.camera_zoom = to_int(cfg, "m3_camera_zoom", 0, 0, 2);
    s.hdr = to_int(cfg, "m3_hdr", 0, 0, 1) != 0;
    s.life = to_int(cfg, "m3_life", 1, 0, 1) != 0;
    s.skip_logos = to_int(cfg, "m3_skip_logos", 0, 0, 1) != 0;
    s.autosave = to_int(cfg, "m3_autosave", 1, 0, 1) != 0;
    s.quick = to_int(cfg, "m3_quick", 0, 0, 1) != 0;
    s.combo_delay = to_int(cfg, "m3_combo_delay", 0, 0, 250);
    s.beat_pulse = to_int(cfg, "m3_beat_pulse", 0, 0, 1) != 0;
    s.battle_speed = to_int(cfg, "m3_battle_speed", 1, 1, 4);
    s.black_bars = to_int(cfg, "m3_black_bars", 2, 0, 2);
    for (int i = 0; i < m3extras::kCount; ++i)
        s.extras[i] = to_int(cfg, m3extras::kItems[i].key, m3extras::kItems[i].standard, 0, m3extras::kItems[i].most);
    s.assist_keys[0] = to_int(cfg, "assist_rewind_key", 30, 0, 512);
    s.assist_keys[1] = to_int(cfg, "assist_fast_key", 31, 0, 512);
    s.assist_pads[0] = to_int(cfg, "assist_rewind_pad", 109, 0, 512);
    s.assist_pads[1] = to_int(cfg, "assist_fast_pad", 111, 0, 512);
    if (auto it = cfg.find("screen"); it != cfg.end())
        for (const char* name : kScreens)
            if (lower(it->second) == name) s.screen = name;
    const auto keys = read_section(dir + "/keybinds.ini", "player1");
    for (int i = 0; i < kButtonCount; ++i)
        if (auto it = keys.find(kButtonKeys[i]); it != keys.end() && !it->second.empty()) s.keys[i] = it->second;
    return s;
}

void save(const std::string& dir, const Settings& s) {
    write_section(dir + "/config.ini", "Launcher",
                  {{"m3_window_flavor", std::to_string(s.flavor)},
                   {"m3_language", s.language},
                   {"m3_old_save", s.old_save},
                   {"fullscreen", std::to_string(s.fullscreen)},
                   {"scale", std::to_string(s.scale)},
                   {"sharp_filter", s.sharp_filter ? "1" : "0"},
                   {"screen", s.screen},
                   {"volume", std::to_string(s.volume)},
                   {"m3_button_prompts", std::to_string(s.prompt_style)},
                   {"m3_view_width", std::to_string(s.view_width)},
                   {"m3_fill_display", s.fill_display ? "1" : "0"},
                   {"m3_widescreen", s.widescreen ? "1" : "0"},
#if defined(_WIN32)
                   {"m3_hd2d", s.hd2d ? "1" : "0"},
#endif
                   {"m3_smooth", std::to_string(s.smooth)},
                   {"m3_audio", std::to_string(s.audio)},
                   {"m3_hq_audio", s.audio == kAudioHqPatch ? "1" : "0"},
                   {"m3_show_launcher", s.show_launcher ? "1" : "0"},
                   {"m3_mouse_controls", s.mouse_controls ? "1" : "0"},
                   {"m3_mouse_cursor", std::to_string(s.mouse_cursor)},
                   {"m3_mouse_rings", s.mouse_rings ? "1" : "0"},
                   {"m3_live_title", s.live_title ? "1" : "0"},
                   {"m3_hd_detail", std::to_string(s.hd_detail)},
                   {"m3_hd_auto", s.hd_auto ? "1" : "0"},
                   {"m3_camera_zoom", std::to_string(s.camera_zoom)},
                   {"m3_skip_logos", s.skip_logos ? "1" : "0"},
                   {"m3_autosave", s.autosave ? "1" : "0"},
                   {"m3_quick", s.quick ? "1" : "0"},
                   {"m3_combo_delay", std::to_string(s.combo_delay)},
                   {"m3_hdr", s.hdr ? "1" : "0"},
                   {"m3_life", s.life ? "1" : "0"},
                   {"m3_beat_pulse", s.beat_pulse ? "1" : "0"},
                   {"m3_battle_speed", std::to_string(s.battle_speed)},
                   {"m3_black_bars", std::to_string(s.black_bars)},
                   {"assist_rewind_key", std::to_string(s.assist_keys[0])},
                   {"assist_fast_key", std::to_string(s.assist_keys[1])},
                   {"assist_rewind_pad", std::to_string(s.assist_pads[0])},
                   {"assist_fast_pad", std::to_string(s.assist_pads[1])}});
    std::vector<std::pair<std::string, std::string>> extras;
    for (int i = 0; i < m3extras::kCount; ++i) extras.emplace_back(m3extras::kItems[i].key, std::to_string(s.extras[i]));
    write_section(dir + "/config.ini", "Launcher", extras);
    std::vector<std::pair<std::string, std::string>> keys;
    for (int i = 0; i < kButtonCount; ++i) keys.emplace_back(kButtonKeys[i], s.keys[i]);
    write_section(dir + "/keybinds.ini", "player1", keys);
}

std::vector<std::string> game_args(const Settings& s) {
    std::vector<std::string> args = {"--fullscreen=" + std::to_string(s.fullscreen), "--scale",
                                      std::to_string(s.scale), "--sharp-filter", s.sharp_filter ? "1" : "0",
                                      "--screen", s.screen, "--volume", std::to_string(s.volume)};
    if (s.hd2d || s.view_width > 240)
        args.insert(args.end(), {"--view-width", s.hd2d ? "320" : std::to_string(s.view_width)});
    if (!s.hd2d && s.fill_display) args.insert(args.end(), {"--fill-display", "1"});
    return args;
}

}  // namespace m3settings
