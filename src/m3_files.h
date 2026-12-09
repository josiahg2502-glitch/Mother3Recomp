// Small file helpers shared by the desktop launcher, settings and bezel.
#pragma once
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace m3files {

// Writes `size` bytes to `path` through a temporary file in the same folder
// and a rename, so a crash or a full disk mid-write leaves the old file whole
// instead of a truncated one. False (old file untouched) on any failure.
inline bool write_atomically(const std::filesystem::path& path, const void* data, std::size_t size) {
    std::filesystem::path temp = path;
    temp += ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
        out.flush();
        if (!out) {
            out.close();
            std::error_code ignored;
            std::filesystem::remove(temp, ignored);
            return false;
        }
    }
    std::error_code ec;
    std::filesystem::rename(temp, path, ec);  // replaces `path` (MoveFileEx with REPLACE_EXISTING on Windows)
    if (ec) {
        std::error_code ignored;
        std::filesystem::remove(temp, ignored);
        return false;
    }
    return true;
}

inline bool write_atomically(const std::filesystem::path& path, const std::string& text) {
    return write_atomically(path, text.data(), text.size());
}

}  // namespace m3files
