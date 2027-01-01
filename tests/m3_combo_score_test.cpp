#include "../src/m3_combo_score.h"

#include <cstdio>
#include <string>

static int failed = 0;
#define CHECK(x) do { if (!(x)) std::printf("line %d: %s\n", __LINE__, #x), failed = 1; } while (0)

int main() {
    using namespace m3score;
    Round r;
    CHECK(r.score() == 0 && r.longest() == 0);
    r.hit(true);
    CHECK(r.attacks == 1 && r.hits[0] == 1 && r.score() == 10);
    for (int i = 0; i < 20; ++i) r.hit(false);
    CHECK(r.hits[0] == kHits && r.score() == 2000);
    r.hit(true);
    r.hit(false);
    CHECK(r.attacks == 2 && r.hits[1] == 2 && r.score() == 2030 && r.longest() == kHits);
    for (int i = 0; i < 20; ++i) r.hit(true);
    CHECK(r.attacks == kAttacks);
    Round none;
    none.hit(false);  // no attack has begun
    CHECK(none.score() == 0);

    const auto path = std::filesystem::temp_directory_path() / "m3_combo_score_test.txt";
    std::filesystem::remove(path);
    Table t;
    t.load(path);
    CHECK(t.best.empty() && t.add(7, r) && t.best[7].score == r.score());
    Round low;
    low.hit(true);
    CHECK(!t.add(7, low) && t.best[7].score == r.score());
    CHECK(t.add(9, low));
    Table again;
    again.load(path);
    CHECK(again.best.size() == 2 && again.best[7].score == r.score() && again.best[7].hits == kHits && again.best[9].hits == 1);
    std::ofstream(path) << "7 99999999 3\n-4 1 1\n8 40 2\nnonsense";
    again.load(path);
    CHECK(again.best.size() == 1 && again.best[8].score == 40);
    std::filesystem::remove(path);
    return failed;
}
