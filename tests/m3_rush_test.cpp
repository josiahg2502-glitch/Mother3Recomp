#include "../src/m3_rush_table.h"

#include <set>

static int failed = 0;
#define CHECK(x) do { if (!(x)) std::printf("line %d: %s\n", __LINE__, #x), failed = 1; } while (0)

int main() {
    using namespace m3rush;
    std::set<int> groups;
    for (const Boss& b : kBosses) {
        CHECK(b.group >= 1 && b.group <= 64);
        groups.insert(b.group);
    }
    CHECK(int(groups.size()) == kCount);

    const auto path = std::filesystem::temp_directory_path() / "m3-rush-test.txt";
    std::filesystem::remove(path);
    Record r;
    r.load(path);
    CHECK(!r.ended && !r.won && !r.frames);
    r.ended = true;
    CHECK(r.add(3, 5000) && !r.add(3, 100) && !r.add(2, 100));
    CHECK(r.won == 3 && !r.frames);
    CHECK(r.add(kCount, 90000) && !r.add(kCount, 90000) && r.add(kCount, 80000) && !r.add(kCount - 1, 1));
    Record again;
    again.load(path);
    CHECK(again.ended && again.won == kCount && again.frames == 80000);
    std::ofstream(path) << "1 99 5\n";
    again.load(path);
    CHECK(!again.ended && !again.won);
    std::filesystem::remove(path);
    CHECK(clock(0) == "0:00" && clock(3600) == "1:00" && clock(36000) == "10:02");
    if (!failed) std::puts("ok");
    return failed;
}
