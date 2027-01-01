#pragma once
#include <string>
#include <vector>

namespace m3updater {

using StrVec = std::vector<std::string>;

struct Config {
    std::string manifest_url;
    std::string build_version;
};

struct State {
    bool checking = false;
    std::string latest_version;
    std::string release_url;
    std::string host;
    std::string status = "Select Check for updates to connect.";
    StrVec patch_notes;
    // The Windows package of that release and its published checksum.
    std::string download_url, sha256;
    long long size = 0;
    bool installing = false, installed = false;
    int percent = 0;
    bool can_install() const { return !download_url.empty() && !sha256.empty() && !installing && !installed; }
};

Config load_config(const std::string& dir);
StrVec load_local_notes(const std::string& dir);
void begin_check(const Config& cfg, State& st);
// Reads the answer of the update source: GitHub's latest release, or a list of key = value lines.
void read_answer(const std::string& body, const Config& cfg, State& result);
// Downloads the release, checks it and puts it into the game's folder. poll() follows it.
void begin_install(const std::string& dir, State& st);
void poll(State& st);

}  // namespace m3updater
