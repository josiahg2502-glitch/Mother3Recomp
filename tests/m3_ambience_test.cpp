// What the added sounds do to the game's own: nothing where there is nothing to hear, the right
// side for what stands to the right, and a light echo that dies away.
#include "m3_ambience.h"
#include "m3_extras.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

constexpr std::uint32_t kRate = 65536;
static void check(bool ok, const char* what) {
    if (ok) return;
    std::fprintf(stderr, "m3_ambience_test: %s\n", what);
    std::exit(1);
}
struct Level { double left = 0, right = 0; int most = 0; };
// Runs for a while with the same news every frame of the game; the game itself plays `tone`.
static Level run(float seconds, const m3ambience::Heard* heard, int tone = 0) {
    std::vector<std::int16_t> block(2 * 1097);
    Level l;
    const int blocks = int(seconds * 59.7f);
    for (int b = 0; b < blocks; ++b) {
        for (int i = 0; i < 1097; ++i) block[2 * i] = block[2 * i + 1] = std::int16_t(tone * std::sin(.03 * i + 2e-7 * double(b * 1097 + i) * (b * 1097 + i)));
        if (heard) m3ambience::hear(*heard);
        m3ambience::mix(block.data(), 1097, kRate);
        for (int i = 0; i < 1097; ++i) {
            l.left += double(block[2 * i]) * block[2 * i];
            l.right += double(block[2 * i + 1]) * block[2 * i + 1];
            l.most = std::max({l.most, std::abs(int(block[2 * i])), std::abs(int(block[2 * i + 1]))});
        }
    }
    l.left = std::sqrt(l.left / (blocks * 1097.));
    l.right = std::sqrt(l.right / (blocks * 1097.));
    return l;
}

int main() {
    std::vector<std::int16_t> own(4000), kept;
    for (std::size_t i = 0; i < own.size(); ++i) own[i] = std::int16_t(i * 37 % 30011 - 15000);
    kept = own;
    const m3ambience::Heard nothing;
    m3ambience::hear(nothing);
    m3ambience::mix(own.data(), own.size() / 2, kRate);
    check(own == kept, "the game's sound changed where nothing is to be heard");

    for (int k = 0; k < m3ambience::kKinds; ++k) {
        m3ambience::silence();
        m3ambience::Heard h;
        h.loud[k] = {.2f, 1.f};
        run(2, &h);
        const Level l = run(4, &h);
        std::printf("kind %d: left %.0f right %.0f peak %d\n", k, l.left, l.right, l.most);
        check(l.right > 2.2 * l.left, "a source on the right is not louder there");
        check(l.right > 90 && l.right < 1100 && l.most < 9000, "a source is too faint or too loud");
        run(4, nullptr);
        check(run(1, nullptr).most <= 2, "it goes on after the news stopped");
        m3extras::set(m3extras::kPlaces, 0);
        check(run(3, &h).most <= 2, "it can not be switched off");
        m3extras::set(m3extras::kPlaces, 1);
    }

    // Loading a save can leave us without a field report until the next scene.
    m3ambience::Heard waterfall;
    waterfall.loud[m3ambience::kFall] = {1, 1};
    run(.3f, &waterfall);
    m3ambience::silence();
    check(run(.2f, nullptr).most == 0, "the previous field came back after a load");

    double tail[2];
    for (int big = 0; big < 2; ++big) {
        m3ambience::silence();
        m3ambience::Heard h;
        h.echo = .5f;
        h.size = float(big);
        run(1, &h);
        const Level dry = run(1, nullptr, 0), with = run(2, &h, 8000);
        std::printf("with echo: %.0f of 5657, peak %d\n", with.left, with.most);
        check(dry.most <= 1, "an echo of nothing");
        check(with.left > 8000 / std::sqrt(2.) * .75 && with.left < 8000 / std::sqrt(2.) * 1.3 && with.most < 12000, "the echo drowns the sound");
        const double first = run(.25f, &h).left;
        std::printf("echo %d: %.0f\n", big, first);
        check(first > 20, "no echo");
        tail[big] = run(.25f, &h).left;
        run(3, &h);
        check(run(.5f, &h).most <= 2, "the echo does not end");
        run(1, &h, 8000);
        run(2, &nothing);
        check(run(.5f, &h).most == 0, "the old room echoed again on reentry");
    }
    std::printf("tail: chamber %.0f, hall %.0f\n", tail[0], tail[1]);
    check(tail[1] > tail[0], "a hall answers no longer than a chamber");
    std::puts("m3_ambience_test: passed");
}
