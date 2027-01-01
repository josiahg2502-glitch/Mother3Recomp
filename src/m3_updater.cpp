#include "m3_updater.h"
#include "m3_update_install.h"
#include "mini_json.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <charconv>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <memory>
#include <sstream>
#include <string_view>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>
#endif

namespace m3updater {
namespace {

constexpr std::size_t kMaxManifest = 512 * 1024, kMaxPackage = 512u * 1024 * 1024;
constexpr const char* kReleases = "https://api.github.com/repos/josiahg2502-glitch/Mother3Recomp/releases/latest";
std::future<State> pending;  // Only touched on the launcher thread.
std::atomic<int> progress{0};
std::atomic<bool> stop{false};
struct Leaving { ~Leaving() { stop = true; } } leaving;  // goes before `pending`, which waits for its thread

std::string trim(const std::string& s) {
    const auto start = s.find_first_not_of(" \t\r\n");
    return start == std::string::npos ? "" : s.substr(start, s.find_last_not_of(" \t\r\n") - start + 1);
}

StrVec wrap_lines(const std::string& text) {
    StrVec lines;
    std::istringstream input(text);
    std::string line;
    while (std::getline(input, line)) {
        line = trim(line);
        while (line.size() > 42) {
            auto split = line.rfind(' ', 42);
            if (split == std::string::npos) split = 42;
            lines.push_back(line.substr(0, split));
            line = trim(line.substr(split));
        }
        lines.push_back(line);
    }
    return lines;
}

using Version = std::array<unsigned, 3>;
bool parse_version(std::string_view text, Version& version) {
    if (!text.empty() && text.front() == 'v') text.remove_prefix(1);
    if (text.size() > 32) return false;
    for (std::size_t i = 0; i < version.size(); ++i) {
        const auto [ptr, error] = std::from_chars(text.data(), text.data() + text.size(), version[i]);
        if (error != std::errc{}) return false;
        text.remove_prefix(ptr - text.data());
        if (i + 1 == version.size()) return text.empty();
        if (text.empty() || text.front() != '.') return false;
        text.remove_prefix(1);
    }
    return false;
}

std::string https_host(const std::string& url) {
    if (url.size() > 2048 || url.compare(0, 8, "https://") != 0) return {};
    for (unsigned char c : url)
        if (c <= 32 || c >= 127 || c == '\\' || c == '"' || c == '#' || c == '<' || c == '>') return {};
    const auto slash = url.find('/', 8);
    if (slash == std::string::npos) return {};
    const auto host = url.substr(8, slash - 8);
    if (host.empty() || host.size() > 253 || host.front() == '.' || host.back() == '.' ||
        host.find("..") != std::string::npos || host.find('.') == std::string::npos ||
        host.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-") != std::string::npos)
        return {};
    return host;
}

// Older manifests point at a binary. Only surface its GitHub releases page.
std::string release_page(const std::string& download) {
    if (https_host(download) != "github.com") return {};
    const auto releases = download.find("/releases/");
    if (releases == std::string::npos) return {};
    return download.substr(0, releases) + "/releases";
}

// GitHub's answer about the latest release.
void parse_github(const std::string& body, const Config& cfg, State& result) {
    gbarecomp::json::Value root;
    Version latest{}, local{};
    const bool read = gbarecomp::json::parse(body, root);
    const std::string tag = root.str("tag_name");
    if (!read || !parse_version(tag, latest) || (!cfg.build_version.empty() && !parse_version(cfg.build_version, local))) {
        result.status = "Could not read the latest release.";
        return;
    }
    if (!cfg.build_version.empty() && latest <= local) {
        result.status = "This is the newest version.";
        return;
    }
    const std::string page = root.str("html_url");
    result.host = https_host(page);
    if (result.host != "github.com") {
        result.host.clear();
        result.status = "Could not read the latest release.";
        return;
    }
    result.release_url = page;
    result.latest_version = tag.front() == 'v' ? tag.substr(1) : tag;
    std::string notes = root.str("body");
    std::erase_if(notes, [](char c) { return c == '#' || c == '*' || c == '`'; });
    if (!trim(notes).empty()) result.patch_notes = wrap_lines(notes);
    if (const auto* assets = root.get("assets"); assets && assets->is_array())
        for (const auto& a : assets->array) {
            const std::string url = a.str("browser_download_url"), digest = a.str("digest");
            if (!a.str("name").ends_with("-windows-x64.zip") || https_host(url) != "github.com") continue;
            if (digest.size() != 71 || !digest.starts_with("sha256:") ||
                digest.find_first_not_of("0123456789abcdef", 7) != std::string::npos) continue;
            result.download_url = url;
            result.sha256 = digest.substr(7);
            result.size = a.integer("size", 0);
        }
    result.status = "Version " + result.latest_version + " is out.";
}

void parse_manifest(const std::string& body, const Config& cfg, State& result) {
    std::istringstream in(body);
    std::string line, remote, page, download, notes;
    while (std::getline(in, line)) {
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const auto key = trim(line.substr(0, eq));
        const auto value = trim(line.substr(eq + 1));
        if (key == "latest_version") remote = value;
        else if (key == "release_url") page = value;
        else if (key == "download_url") download = value;
        else if (key == "notes") notes = value;
    }
    Version latest{}, local{};
    if (!parse_version(remote, latest) || (!cfg.build_version.empty() && !parse_version(cfg.build_version, local))) {
        result.status = "Invalid version. Expected X.Y.Z.";
        return;
    }
    if (!cfg.build_version.empty() && latest <= local) {
        result.status = "No newer release found.";
        return;
    }
    if (page.empty()) page = release_page(download);
    result.host = https_host(page);
    if (result.host.empty()) {
        result.status = "Missing or invalid HTTPS release page.";
        return;
    }
    if (!notes.empty()) {
        std::replace(notes.begin(), notes.end(), '|', '\n');
        result.patch_notes = wrap_lines(notes);
    }
    result.release_url = page;
    result.latest_version = remote.front() == 'v' ? remote.substr(1) : remote;
    result.status = "Release found on " + result.host;
}

#if defined(_WIN32)
// Gets a page, or with `package` a release file, which GitHub hands over from its own storage.
bool fetch(const std::string& url, const std::string& host, std::string* page, std::ofstream* package, long long expected) {
    using Handle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
    Handle session(WinHttpOpen(L"Mother3Recomp-HD", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                               WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0), WinHttpCloseHandle);
    if (!session || !WinHttpSetTimeouts(session.get(), 5000, 5000, 5000, 5000)) return false;
    const std::wstring server(host.begin(), host.end());
    const std::wstring path(url.begin() + 8 + host.size(), url.end());
    Handle connection(WinHttpConnect(session.get(), server.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0), WinHttpCloseHandle);
    if (!connection) return false;
    Handle request(WinHttpOpenRequest(connection.get(), L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                      WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE), WinHttpCloseHandle);
    DWORD disable = (package ? 0 : WINHTTP_DISABLE_REDIRECTS) | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    if (!request || !WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof(disable)) ||
        !WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.get(), nullptr)) return false;
    DWORD status = 0, size = sizeof(status);
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX) || status != 200)
        return false;
    char buffer[65536];
    DWORD received = 0;
    if (package) {
        wchar_t at[4096];
        size = sizeof at;
        if (!WinHttpQueryOption(request.get(), WINHTTP_OPTION_URL, at, &size)) return false;
        std::string from;
        for (const wchar_t* c = at; *c; ++c) from += *c < 128 ? char(*c) : '?';
        from = https_host(from);
        if (from != "github.com" && !from.ends_with(".githubusercontent.com")) return false;
        long long got = 0;
        while (!stop && WinHttpReadData(request.get(), buffer, sizeof buffer, &received)) {
            if (!received) return got > 0 && package->flush().good();
            got += received;
            if (got > static_cast<long long>(kMaxPackage) || !package->write(buffer, received)) return false;
            if (expected > 0) progress = int(std::min(99ll, got * 100 / expected));
        }
        return false;
    }
    std::string& body = *page;
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (std::chrono::steady_clock::now() < until && WinHttpReadData(request.get(), buffer, sizeof(buffer), &received)) {
        if (received == 0) return !body.empty();
        if (body.size() + received > kMaxManifest) return false;
        body.append(buffer, received);
    }
    return false;
}

State fetch_and_install(const std::string& dir, State st) {
    namespace fs = std::filesystem;
    const fs::path game(dir), work = game / "update", zip = work / "new.zip", unpacked = work / "new";
    std::error_code e;
    const auto clear = [&] { fs::remove(zip, e); fs::remove_all(unpacked, e); };
    clear();
    fs::create_directories(work, e);
    bool got = false;
    {
        std::ofstream out(zip, std::ios::binary);
        got = out && fetch(st.download_url, https_host(st.download_url), nullptr, &out, st.size);
    }
    st.installing = false;
    if (!got) st.status = "The download did not finish.";
    else if (m3update::sha256(zip) != st.sha256) st.status = "The download was damaged. Nothing was changed.";
    else if (!m3update::unzip(zip, unpacked)) st.status = "Could not unpack the new version.";
    else if (const fs::path release = m3update::find_release(unpacked); release.empty()) st.status = "The package has no game in it.";
    else if (m3update::install(release, game, &st.status)) {
        st.installed = true;
        st.status = "Installed. It starts with the next launch.";
    }
    clear();
    return st;
}
#endif

}  // namespace

void read_answer(const std::string& body, const Config& cfg, State& result) {
    if (const auto at = body.find_first_not_of(" \t\r\n"); at != std::string::npos && body[at] == '{') parse_github(body, cfg, result);
    else parse_manifest(body, cfg, result);
}

Config load_config(const std::string& dir) {
    Config cfg;
    cfg.manifest_url = kReleases;
#if defined(MOTHER3_VERSION)
    cfg.build_version = MOTHER3_VERSION;
#endif
    std::ifstream in(dir + "/update.ini");
    std::string line;
    while (std::getline(in, line)) {
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const auto key = trim(line.substr(0, eq));
        const auto value = trim(line.substr(eq + 1));
        if (key == "manifest_url") cfg.manifest_url = value;
        if (key == "build_version") cfg.build_version = value;
    }
    return cfg;
}

StrVec load_local_notes(const std::string& dir) {
    std::ifstream in(dir + "/patch_notes.txt");
    if (in) {
        std::ostringstream text;
        text << in.rdbuf();
        auto lines = wrap_lines(text.str());
        if (!lines.empty()) return lines;
    }
    return {"The HD view in eight languages",
#if defined(_WIN32)
            "Doorknob stereo audio",
#else
            "Doorknob, Original and HQ audio",
#endif
            "Mouse and controller launcher controls",
            "Updates from the project's releases"};
}

void begin_check(const Config& cfg, State& st) {
    if (pending.valid() || st.installed) return;
    st.release_url.clear();
    st.download_url.clear();
    st.sha256.clear();
    st.host.clear();
    st.latest_version.clear();
#if defined(_WIN32)
    const std::string host = https_host(cfg.manifest_url);
    if (host.empty()) {
        st.status = "Set an HTTPS manifest_url in update.ini.";
        return;
    }
    st.status = "Checking for updates...";
    try {
        pending = std::async(std::launch::async, [cfg, host] {
            State result;
            std::string body;
            if (fetch(cfg.manifest_url, host, &body, nullptr, 0)) read_answer(body, cfg, result);
            else result.status = "Could not reach the update server.";
            return result;
        });
        st.checking = true;
    } catch (const std::system_error&) {
        st.status = "Could not start the update check.";
    }
#else
    (void)cfg;
    st.status = "Update checks require Windows.";
#endif
}

void begin_install(const std::string& dir, State& st) {
    if (pending.valid() || !st.can_install()) return;
#if defined(_WIN32)
    st.installing = true;
    st.percent = 0;
    progress = 0;
    st.status = "Downloading...";
    try {
        pending = std::async(std::launch::async, fetch_and_install, dir, st);
    } catch (const std::system_error&) {
        st.installing = false;
        st.status = "Could not start the download.";
    }
#else
    (void)dir;
#endif
}

void poll(State& st) {
    st.percent = progress;
    if (!pending.valid() || pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    auto next = pending.get();
    if (next.patch_notes.empty()) next.patch_notes = std::move(st.patch_notes);
    st = std::move(next);
}

}  // namespace m3updater
