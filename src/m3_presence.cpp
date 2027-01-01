#include "m3_languages.h"
#include "m3_presence.h"

#define SDL_MAIN_HANDLED
#include "SDL.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include "windows.h"
#endif

#include "atomic"
#include "cstdio"
#include "cstdint"
#include "cstring"
#include "ctime"
#include "fstream"
#include "string"

#include "gba_bus.h"
#include "host_overlay.h"
#include "m3_chapter.h"
#include "runtime_bus_bridge.h"

namespace m3presence {
namespace {

constexpr std::uint32_t kMapIdAddr = 0x0200C3ACu;  // the copy at 0x020281E4 is overwritten by a battle

constexpr const char* kDefaultDiscordClientId = "";

std::atomic_bool g_enabled{true};
int g_last_map = -1;
int g_last_chapter = -1;
bool g_last_enabled = false;
std::int64_t g_start_epoch = 0;

std::string load_discord_client_id() {
    std::string cfg_path = "config.ini";
    if (char* base = SDL_GetBasePath()) {
        cfg_path = std::string(base) + "config.ini";
        SDL_free(base);
    }
    std::ifstream f(cfg_path);
    std::string line;
    while (std::getline(f, line)) {
        const auto pos = line.find_first_not_of(" \t");
        const auto eq = line.find('=');
        if (pos == std::string::npos || eq == std::string::npos || pos >= eq) continue;
        const auto end = line.find_last_not_of(" \t", eq - 1);
        if (line.substr(pos, end + 1 - pos) != "discord_client_id") continue;
        std::string val = line.substr(eq + 1);
        while (!val.empty() && (val.front() == ' ' || val.front() == '\t' || val.front() == '"')) val.erase(val.begin());
        while (!val.empty() && (val.back() == ' ' || val.back() == '\t' || val.back() == '\r' || val.back() == '\n' || val.back() == '"')) val.pop_back();
        if (!val.empty() && val.find_first_not_of("0123456789")==std::string::npos) return val;
    }
    return kDefaultDiscordClientId;
}

#if defined(_WIN32)
HANDLE g_pipe = INVALID_HANDLE_VALUE;
bool g_discord_handshaken = false;
bool g_discord_ready = false;
bool g_sent_initial_activity = false;
Uint32 g_next_connect_ms = 0;
int g_nonce = 1;

void discord_close() {
    if (g_pipe != INVALID_HANDLE_VALUE) {
        CloseHandle(g_pipe);
        g_pipe = INVALID_HANDLE_VALUE;
    }
    g_discord_handshaken = false;
    g_discord_ready = false;
    g_sent_initial_activity = false;
}

bool discord_write_frame(std::uint32_t opcode, const char* json, std::uint32_t len) {
    if (g_pipe == INVALID_HANDLE_VALUE) return false;
    std::uint32_t hdr_op = opcode;
    std::uint32_t hdr_len = len;
    DWORD written = 0;
    if (!WriteFile(g_pipe, &hdr_op, 4, &written, nullptr) || written != 4) {
        discord_close();
        return false;
    }
    if (!WriteFile(g_pipe, &hdr_len, 4, &written, nullptr) || written != 4) {
        discord_close();
        return false;
    }
    if (len > 0 && (!WriteFile(g_pipe, json, len, &written, nullptr) || written != len)) {
        discord_close();
        return false;
    }
    FlushFileBuffers(g_pipe);
    return true;
}

void discord_drain_incoming() {
    if (g_pipe == INVALID_HANDLE_VALUE) return;
    DWORD avail = 0;
    while (PeekNamedPipe(g_pipe, nullptr, 0, nullptr, &avail, nullptr) && avail >= 8) {
        std::uint32_t op = 0, len = 0;
        DWORD read_bytes = 0;
        if (!ReadFile(g_pipe, &op, 4, &read_bytes, nullptr) || read_bytes != 4) {
            discord_close();
            return;
        }
        if (!ReadFile(g_pipe, &len, 4, &read_bytes, nullptr) || read_bytes != 4) {
            discord_close();
            return;
        }
        if (len > 65536u) {
            discord_close();
            return;
        }
        std::string msg(len, '\0');
        if (len > 0 && (!ReadFile(g_pipe, &msg.front(), len, &read_bytes, nullptr) || read_bytes != len)) {
            discord_close();
            return;
        }
        if (op == 2u) {
            std::fprintf(stderr, "m3-discord: closed by Discord (%s)\n", msg.c_str());
            discord_close();
            return;
        }
        if (msg.find("\"READY\"") != std::string::npos) {
            g_discord_ready = true;
            std::fprintf(stderr, "m3-discord: connected and READY!\n");
        } else if (msg.find("\"ERROR\"") != std::string::npos) {
            std::fprintf(stderr, "m3-discord: error response: %s\n", msg.c_str());
        }
    }
}

bool discord_ensure_connected() {
    discord_drain_incoming();
    if (g_pipe != INVALID_HANDLE_VALUE && g_discord_handshaken) return g_discord_ready;

    const Uint32 now = SDL_GetTicks();
    if (now < g_next_connect_ms) return false;
    g_next_connect_ms = now + 4000u;

    const std::string client_id = load_discord_client_id();
    if (client_id.empty()) return false;

    for (int i = 0; i < 10; ++i) {
        std::string pipe_name(64, '\0');
        std::snprintf(&pipe_name.front(), pipe_name.size(), "\\\\.\\pipe\\discord-ipc-%d", i);
        HANDLE h = CreateFileA(pipe_name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            g_pipe = h;
            break;
        }
    }
    if (g_pipe == INVALID_HANDLE_VALUE) return false;

    std::string handshake(256, '\0');
    const int n = std::snprintf(&handshake.front(), handshake.size(),
                                "{\"v\":1,\"client_id\":\"%s\"}", client_id.c_str());
    if (n <= 0 || !discord_write_frame(0u, handshake.c_str(), std::uint32_t(n))) {
        discord_close();
        return false;
    }
    g_discord_handshaken = true;
    g_discord_ready = false;
    g_sent_initial_activity = false;
    std::fprintf(stderr, "m3-discord: sent handshake for client_id=%s\n", client_id.c_str());
    return false;
}

std::string json_escape(const std::string& src) {
    std::string out;
    out.reserve(src.size() + 8);
    for (unsigned char c : src) {
        if (c == '"' || c == '\\') {
            out.push_back('\\');
            out.push_back(char(c));
        } else if (c >= 0x20u) {
            out.push_back(char(c));
        }
    }
    return out;
}

void discord_update_activity(const std::string& details, const std::string& state) {
    if (!discord_ensure_connected()) return;

    const std::string esc_details = json_escape(details);
    const std::string esc_state = json_escape(state);

    const DWORD pid = GetCurrentProcessId();
    std::string payload(1024, '\0');
    const int n = std::snprintf(
        &payload.front(), payload.size(),
        "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":%lu,\"activity\":{"
        "\"details\":\"%s\","
        "\"state\":\"%s\","
        "\"timestamps\":{\"start\":%lld}"
        "}},\"nonce\":\"m3-%d\"}",
        static_cast<unsigned long>(pid),
        esc_details.c_str(),
        esc_state.c_str(),
        static_cast<long long>(g_start_epoch),
        g_nonce++);

    if (n > 0 && discord_write_frame(1u, payload.c_str(), std::uint32_t(n))) {
        g_sent_initial_activity = true;
    }
}
#else
void discord_close() {}
bool discord_ensure_connected() { return false; }
void discord_update_activity(const std::string&, const std::string&) {}
#endif

std::uint16_t ew16(const std::uint8_t* ew, std::uint32_t addr) {
    const std::uint32_t o = (addr - 0x02000000u) & 0x3FFFFu;
    return std::uint16_t(*(ew + o) | (*(ew + o + 1) << 8));
}

const char* chapter_name(int ch) {
    switch (ch) {
        case 0: return "Prologue";
        case 1: return "Chapter 1";
        case 2: return "Chapter 2";
        case 3: return "Chapter 3";
        case 4: return "Chapter 4";
        case 5: return "Chapter 5";
        case 6: return "Chapter 6";
        case 7: return "Chapter 7";
        case 8: return "Chapter 8";
        default: return nullptr;
    }
}

SDL_Window* find_game_window() {
    if (SDL_Window* w = SDL_GetKeyboardFocus()) return w;
    if (SDL_Window* w = SDL_GetMouseFocus()) return w;
    for (Uint32 id = 1; id <= 128; ++id) {
        // The 3D view's own window is hidden, belongs to another thread and is not the game's.
        if (SDL_Window* w = SDL_GetWindowFromID(id); w && !(SDL_GetWindowFlags(w) & SDL_WINDOW_HIDDEN)) return w;
    }
    return nullptr;
}

}  // namespace

bool enabled() {
    return g_enabled.load(std::memory_order_relaxed);
}

void set_enabled(bool on) {
    g_enabled.store(on, std::memory_order_relaxed);
    if (!on) {
        if (SDL_Window* win = find_game_window()) {
            SDL_SetWindowTitle(win, "MOTHER 3");
        }
        discord_close();
        g_last_map = -1;
        g_last_chapter = -1;
        g_last_enabled = false;
    }
}

void tick() {
const bool on = g_enabled.load(std::memory_order_relaxed);
if (!on) {
g_last_enabled = false;
return;
}
if (g_start_epoch == 0) {
g_start_epoch = std::int64_t(std::time(nullptr));
}
gba::GbaBus* bus = gbarecomp::active_bus();
if (!bus) return;
const std::uint8_t* ew = bus->ewram_ptr();
if (!ew) return;
const int map_id = int(ew16(ew, kMapIdAddr));
const int chapter = m3chapter::at([ew](std::uint32_t at) { return ew[at]; }).chapter;
SDL_Window* win = find_game_window();
if (!win) return;
const bool title_dirty = (on != g_last_enabled || (map_id > 0) != (g_last_map > 0) || g_last_map < 0 || chapter != g_last_chapter);
#if defined(_WIN32)
const bool discord_ready_now = discord_ensure_connected();
const bool discord_dirty = discord_ready_now && (title_dirty || !g_sent_initial_activity);
#else
const bool discord_dirty = false;
#endif
if (!title_dirty && !discord_dirty) return;
g_last_enabled = on;
g_last_map = map_id;
g_last_chapter = chapter;
std::string title(256, '\0');
std::string discord_details(128, '\0');
std::string discord_state(128, '\0');
const char* ch_str = chapter_name(chapter);
if (map_id <= 0) {
std::snprintf(&title.front(), title.size(), "MOTHER 3 — %s", m3languages::say("Title Screen"));
std::snprintf(&discord_details.front(), discord_details.size(), "Title Screen");
std::snprintf(&discord_state.front(), discord_state.size(), "Selecting a Save File");
} else {
// The game keeps no name for a map, so only the chapter is told.
const char* where = ch_str ? ch_str : "In the game";
std::snprintf(&title.front(), title.size(), ch_str ? "MOTHER 3 — %s" : "MOTHER 3", m3languages::say(where));
std::snprintf(&discord_details.front(), discord_details.size(), "%s", where);
std::snprintf(&discord_state.front(), discord_state.size(), "On the Nowhere Islands");
}
if (title_dirty) {
SDL_SetWindowTitle(win, title.c_str());
}
if (discord_dirty) {
discord_update_activity(discord_details.c_str(), discord_state.c_str());
}
}
void render_overlay(gbarecomp::HostOverlay*) {
}
}  // namespace m3presence
