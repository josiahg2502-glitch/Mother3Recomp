#include "../src/m3_words.h"

#include <cstdio>

static int failed = 0;
#define CHECK(x) do { if (!(x)) std::printf("line %d: %s\n", __LINE__, #x), failed = 1; } while (0)

static std::vector<unsigned> coded(const char* words) {
    std::vector<unsigned> out;
    for (; *words; ++words) out.push_back(*words == ' ' ? 64 : unsigned(*words - 32));
    return out;
}
static std::vector<unsigned> operator+(std::vector<unsigned> a, const std::vector<unsigned>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}
static std::vector<std::string> shown(std::vector<unsigned> m) {
    m.push_back(0xFFFF);
    return m3words::lines([&](std::uint32_t at) { return m[at / 2]; }, 0);
}

int main() {
    using V = std::vector<unsigned>;
    using S = std::vector<std::string>;
    // A pause has a value of its own, and both lines and paragraphs begin with a mark or spaces.
    CHECK((shown(coded("@Oh...") + V{0xFF04, 24} + coded(" Where?") + V{0xFF03, 0xFF00} + coded("  To the") + V{0xFF01} + coded("  north.")) ==
           S{"Oh... Where?", "To the", "north."}));
    CHECK((shown(coded("@Go?") + V{0xFF03, 0xFF00, 0xFF06, 2, 0xE8} + coded("Yes") + V{0xE9} + coded("No") + V{0xFF02}) == S{"Go?", "Yes  /  No"}));
    CHECK((shown(coded("@Go?") + V{0xFF01, 0xFF06, 3} + coded("  ") + V{0xE5} + coded("Here") + V{0xE4, 0xFF01} + coded("  ") + V{0xE5} + coded("There") + V{0xE4}) ==
           S{"Go?", "Here  /  There"}));
    CHECK(shown({}).empty());
    CHECK(shown(coded("@Welcome. ") + V{0xEC}) == S{"Welcome."});
    const auto name = coded("Flint") + V{0xFFFF, 3};
    CHECK(m3words::name([&](std::uint32_t at) { return name[at / 2]; }, 0) == "Flint");
    if (!failed) std::puts("ok");
    return failed;
}
