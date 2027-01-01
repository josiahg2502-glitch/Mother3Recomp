#include "m3_update_install.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <system_error>
#include <utility>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>
#endif

namespace fs = std::filesystem;

namespace m3update {
namespace {
constexpr const char* kProgram = "Mother3Recomp.exe";
}

bool is_players(const fs::path& relative) {
    if (relative.empty()) return false;
    std::string top = relative.begin()->string();
    std::transform(top.begin(), top.end(), top.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    for (const char* own : {"config.ini", "keybinds.ini", "input.ini", "update.ini", "rom.cfg", "bios.cfg", "saves", "mods", "update"})
        if (top == own) return true;
    const fs::path kind = relative.extension();
    return kind == ".sav" || kind == ".srm" || kind == ".state" || kind == ".gba";
}

fs::path find_release(const fs::path& unpacked) {
    std::error_code e;
    if (fs::is_regular_file(unpacked / kProgram, e)) return unpacked;
    for (fs::directory_iterator it(unpacked, e), end; !e && it != end; it.increment(e))
        if (it->is_directory(e) && fs::is_regular_file(it->path() / kProgram, e)) return it->path();
    return {};
}

bool install(const fs::path& release, const fs::path& game, std::string* error) {
    const fs::path previous = game / "update" / "previous";
    std::error_code e;
    fs::remove_all(previous, e);
    std::vector<fs::path> files;
    e.clear();
    for (fs::recursive_directory_iterator it(release, e), end; !e && it != end; it.increment(e)) {
        if (it->is_symlink(e)) continue;
        if (it->is_regular_file(e)) files.push_back(it->path().lexically_relative(release));
    }
    if (e || files.empty()) {
        if (error) *error = "The new version could not be read.";
        return false;
    }
    // Everything is on the new files' own drive first; from there on it is only renames.
    std::vector<std::pair<fs::path, bool>> done;  // and whether there was one before
    const auto undo = [&] {
        for (auto it = done.rbegin(); it != done.rend(); ++it) {
            std::error_code ignore;
            fs::remove(game / it->first, ignore);
            if (it->second) fs::rename(previous / it->first, game / it->first, ignore);
        }
    };
    for (const auto& file : files) {
        const fs::path to = game / file;
        e.clear();
        const bool there = fs::exists(to, e);
        if (there && is_players(file)) continue;
        fs::create_directories(to.parent_path(), e);
        if (there) {
            fs::create_directories((previous / file).parent_path(), e);
            fs::rename(to, previous / file, e);
        }
        if (!e) {
            done.emplace_back(file, there);
            fs::rename(release / file, to, e);
        }
        if (e) {
            undo();
            if (error) *error = "Could not replace " + file.filename().string() + ". Nothing was changed.";
            return false;
        }
    }
    return true;
}

#if defined(_WIN32)
std::string sha256(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    BCRYPT_ALG_HANDLE kind = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::array<unsigned char, 32> out{};
    bool ok = in && BCryptOpenAlgorithmProvider(&kind, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0 &&
              BCryptCreateHash(kind, &hash, nullptr, 0, nullptr, 0, 0) >= 0;
    std::vector<char> part(1 << 18);
    while (ok && in) {
        in.read(part.data(), std::streamsize(part.size()));
        if (in.gcount()) ok = BCryptHashData(hash, reinterpret_cast<PUCHAR>(part.data()), ULONG(in.gcount()), 0) >= 0;
    }
    ok = ok && in.eof() && BCryptFinishHash(hash, out.data(), ULONG(out.size()), 0) >= 0;
    if (hash) BCryptDestroyHash(hash);
    if (kind) BCryptCloseAlgorithmProvider(kind, 0);
    std::string text;
    if (ok) for (unsigned char b : out) text += "0123456789abcdef"[b >> 4], text += "0123456789abcdef"[b & 15];
    return text;
}

namespace {
bool run(const fs::path& program, std::wstring line, const fs::path& in, bool wait) {
    STARTUPINFOW start{};
    start.cb = sizeof start;
    PROCESS_INFORMATION made{};
    if (!CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, FALSE, wait ? CREATE_NO_WINDOW : 0, nullptr,
                        in.c_str(), &start, &made))
        return false;
    DWORD code = 0;
    if (wait) {
        code = 1;
        if (WaitForSingleObject(made.hProcess, 120000) == WAIT_OBJECT_0) GetExitCodeProcess(made.hProcess, &code);
        else TerminateProcess(made.hProcess, 1);
    }
    CloseHandle(made.hThread);
    CloseHandle(made.hProcess);
    return code == 0;
}
}  // namespace

// Windows' own tar reads zip files, and refuses paths that lead out of the folder.
bool unzip(const fs::path& zip, const fs::path& into) {
    wchar_t system[MAX_PATH];
    if (!GetSystemDirectoryW(system, MAX_PATH)) return false;
    std::error_code e;
    fs::create_directories(into, e);
    const fs::path tar = fs::path(system) / "tar.exe";
    return !e && run(tar, L"\"" + tar.wstring() + L"\" -xf \"" + fs::absolute(zip).wstring() + L"\"", into, true);
}

bool start_game(const fs::path& game) {
    const fs::path program = fs::absolute(game / kProgram);
    return run(program, L"\"" + program.wstring() + L"\"", game, false);
}
#endif

}  // namespace m3update
