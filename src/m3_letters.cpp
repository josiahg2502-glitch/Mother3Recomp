#include "m3_letters.h"

#include "hd2d/sheet.hpp"
#include "m3_words.h"

namespace m3letters {
namespace {
const char* g_font = nullptr;
}

void learn(const std::uint8_t* rom) {
    m3words::alphabet.clear();
    bool cyrillic = false;
    for (const char16_t c : Sheet::numbered(rom)) {
        std::string one;
        if (c == Sheet::kSign) {}
        else if (const auto several = Sheet::apart(c); !several.empty()) one.assign(several.begin(), several.end());
        else if (c < 0x80) one = char(c);
        else if (c < 0x800) one = {char(0xC0 | c >> 6), char(0x80 | (c & 63))};
        else one = {char(0xE0 | c >> 12), char(0x80 | (c >> 6 & 63)), char(0x80 | (c & 63))};
        cyrillic |= c >= 0x400 && c < 0x500;
        m3words::alphabet.push_back(std::move(one));
    }
    m3words::japanese = Sheet::isJapanese(rom);
    g_font = m3words::japanese ? "M3Japanese.ttf" : cyrillic ? "M3Cyrillic.ttf" : nullptr;
}
const char* font() { return g_font; }
bool original(const std::uint8_t* rom) { return Sheet::isJapanese(rom); }
bool by_rows(const std::uint8_t* rom) { return Sheet::byRows(rom); }
}  // namespace m3letters
