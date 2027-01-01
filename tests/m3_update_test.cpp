// An update replaces the program, keeps what belongs to the player, and puts
// everything back when one file cannot be replaced.
#include "m3_update_install.h"
#include "m3_updater.h"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;

static void put(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}
static std::string get(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

int main() {
    const fs::path base = fs::temp_directory_path() / "m3 update test", game = base / "game", made = base / "made";
    fs::remove_all(base);
    const fs::path pack = made / "Mother3Recomp-v9.0.0-windows-x64";
    const auto release = [&] {
        fs::remove_all(made);
        put(pack / "Mother3Recomp.exe", "new program");
        put(pack / "assets/img/icon.png", "new icon");
        put(pack / "zlast.dll", "new library");
        put(pack / "config.ini", "default settings");
        put(pack / "keybinds.ini", "default keys");
    };
    release();
    put(game / "Mother3Recomp.exe", "old program");
    put(game / "zlast.dll", "old library");
    put(game / "config.ini", "my settings");
    put(game / "saves/mother3.sav", "my save");
    put(game / "rom.cfg", "my rom");

    assert(m3update::find_release(base / "nothing").empty());
    assert(m3update::find_release(made) == pack && m3update::find_release(pack) == pack);
    std::string error;
    assert(m3update::install(pack, game, &error));
    assert(get(game / "Mother3Recomp.exe") == "new program" && get(game / "assets/img/icon.png") == "new icon");
    assert(get(game / "config.ini") == "my settings" && get(game / "saves/mother3.sav") == "my save");
    assert(get(game / "rom.cfg") == "my rom" && get(game / "keybinds.ini") == "default keys");
    assert(get(game / "update/previous/Mother3Recomp.exe") == "old program");

    m3updater::Config cfg;
    cfg.build_version = "1.0.8";
    const auto answer = [&](const char* tag, const char* host, const char* digest) {
        m3updater::State st;
        m3updater::read_answer(std::string("{\"tag_name\":\"") + tag +
            "\",\"html_url\":\"https://github.com/a/b/releases/tag/x\",\"body\":\"## News\\n- One **thing**\",\"assets\":["
            "{\"name\":\"x-android.apk\",\"browser_download_url\":\"https://github.com/x\",\"digest\":\"sha256:00\"},"
            "{\"name\":\"x-windows-x64.zip\",\"size\":123,\"browser_download_url\":\"https://" + host + "/a/b.zip\",\"digest\":\"" + digest + "\"}]}", cfg, st);
        return st;
    };
    const std::string good = "sha256:" + std::string(64, 'a');
    auto st = answer("v1.0.9", "github.com", good.c_str());
    assert(st.latest_version == "1.0.9" && st.can_install() && st.size == 123);
    assert(st.patch_notes.size() == 2 && st.patch_notes[0] == "News" && st.patch_notes[1] == "- One thing");
    assert(answer("v1.0.8", "github.com", good.c_str()).latest_version.empty());
    assert(!answer("v1.0.9", "github.com", "").can_install());            // nothing to check it against
    assert(!answer("v1.0.9", "example.com", good.c_str()).can_install());

#if defined(_WIN32)
    put(base / "abc.txt", "abc");
    assert(m3update::sha256(base / "abc.txt") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    assert(m3update::sha256(base / "missing").empty());
    assert(!m3update::unzip(base / "abc.txt", base / "out"));
    // A real zip goes in while the program it replaces is running.
    release();
    fs::remove(game / "Mother3Recomp.exe");
    wchar_t system[MAX_PATH];
    assert(GetSystemDirectoryW(system, MAX_PATH));
    fs::copy_file(fs::path(system) / "ping.exe", game / "Mother3Recomp.exe");
    STARTUPINFOW start{};
    start.cb = sizeof start;
    PROCESS_INFORMATION running{};
    std::wstring line = L"game -n 30 127.0.0.1";
    assert(CreateProcessW((game / "Mother3Recomp.exe").c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                          nullptr, nullptr, &start, &running));
    const std::string pack_zip = (fs::path(system) / "tar.exe").string() + " -a -cf \"" + (base / "new.zip").string() + "\" -C \"" + made.string() + "\" .";
    assert(std::system(pack_zip.c_str()) == 0);
    assert(m3update::unzip(base / "new.zip", base / "out"));
    assert(m3update::install(m3update::find_release(base / "out"), game, &error));
    assert(get(game / "Mother3Recomp.exe") == "new program" && get(game / "config.ini") == "my settings");
    assert(WaitForSingleObject(running.hProcess, 0) == WAIT_TIMEOUT);  // it runs on
    TerminateProcess(running.hProcess, 0);
    WaitForSingleObject(running.hProcess, 5000);
    CloseHandle(running.hThread);
    CloseHandle(running.hProcess);
    // A file held open cannot be renamed: everything goes back.
    release();
    put(game / "Mother3Recomp.exe", "old program");
    put(game / "zlast.dll", "old library");
    {
        std::ifstream held(game / "zlast.dll", std::ios::binary);
        assert(!m3update::install(pack, game, &error) && error.find("zlast.dll") != std::string::npos);
    }
    assert(get(game / "Mother3Recomp.exe") == "old program" && get(game / "zlast.dll") == "old library");
#endif
    fs::remove_all(base);
    std::puts("update: ok");
}
