#pragma once
#include <cstdint>
#include <string>
#include <vector>

// The game's words as text: letters are ASCII less 32, 64 is a space, and everything from 0xFF00
// on steers the message window. Other languages have letters of their own, see m3_letters.cpp.
namespace m3words {
inline std::vector<std::string> alphabet;  // each in UTF-8, by its number; an empty one has no name
inline bool japanese = false;
// How many values follow a control code.
inline constexpr int follows(unsigned code) {
    switch (code) {
        case 0xFF04: case 0xFF05: case 0xFF06: case 0xFF08: case 0xFF0C: case 0xFF20: case 0xFF21: case 0xFF22:
        case 0xFF23: case 0xFF24: case 0xFF25: case 0xFF42: case 0xFF43: case 0xFF80: case 0xFFE1: return 1;
        case 0xFF26: return 2;
        default: return 0;
    }
}
inline std::string letter(unsigned code) {
    if (!alphabet.empty()) return code < alphabet.size() ? alphabet[code] : std::string();
    return code < 95 ? std::string(1, code != 64 ? char(code + 32) : ' ') : std::string();
}

template <class Read>  // address -> 16 bits
std::string name(const Read& read, std::uint32_t at, int most = 24) {
    std::string words;
    for (int i = 0; i < most; ++i) {
        const unsigned c = read(at + 2 * std::uint32_t(i));
        if (c >= 0xFF00) break;
        words += letter(c);
    }
    while (!words.empty() && words.back() == ' ') words.pop_back();
    return words;
}

// A message in the lines it is shown in. A choice comes last, on a line of its own.
template <class Read>
std::vector<std::string> lines(const Read& read, std::uint32_t at, int most = 0x800) {
    std::vector<std::string> out(1);
    bool choice = false;
    const auto trim = [](std::string& line) { while (!line.empty() && line.back() == ' ') line.pop_back(); };
    const auto next = [&] { if (out.back().find_first_not_of(' ') != std::string::npos) out.emplace_back(); };
    for (int i = 0; i < most; ++i) {
        const unsigned c = read(at + 2 * std::uint32_t(i));
        if (c == 0xFFFF) break;
        if (c >= 0xFF00) {
            i += follows(c);
            if (c == 0xFF06) next(), choice = true;
            else if (!choice && c <= 0xFF01) next();
            continue;
        }
        if (choice && !japanese && (c == 0xE5 || c == 0xE8 || c == 0xE9) && !out.back().empty()) trim(out.back()), out.back() += "  /  ";
        const std::string one = letter(c);
        if (one.empty() || (japanese ? one == "\u25C6" : c == 32)) continue;  // the dot before a paragraph
        if (one == " " && (out.back().empty() || (choice && out.back().back() == ' '))) continue;
        out.back() += one;
    }
    for (auto& line : out) trim(line);
    while (!out.empty() && out.back().empty()) out.pop_back();
    return out;
}

// A foe by its number. The translations have a list with longer names than the original's.
template <class Read>
std::string foe(const Read& read, unsigned id) {
    constexpr std::uint32_t kLong = 0x08D23494, kTexts = 0x08D1EE78, kList = kTexts + 4 + 4 * 7;
    if (read(kLong) == 20) return name(read, kLong + 4 + 40 * id, 20);
    const std::uint32_t at = kTexts + (read(kList) | read(kList + 2) << 16), most = read(at);
    return most && most < 40 ? name(read, at + 4 + 2 * most * id, int(most)) : std::string();
}
}  // namespace m3words
