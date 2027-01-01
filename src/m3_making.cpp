#include "m3_making.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "m3_chapter.h"
#include "m3_looks.h"
#include "m3_page.h"
#include "m3_places.h"
#include "runtime_arm.h"

namespace m3making {
namespace {
using namespace m3page;
View g_view;

struct Spot { int chapter, map, left, top; };
constexpr Spot kSpots[] = {
    {0, 21, 144, 304}, {0, 14, 208, 169}, {1, 1, 264, 250}, {1, 301, 136, 40}, {1, 110, 128, 81}, {2, 10, 264, 145}, {2, 18, 255, 225},
    {2, 80, 94, 456}, {3, 29, 8, 220}, {3, 30, 210, 377}, {3, 123, 184, 32}, {4, 48, 165, 145}, {4, 91, 81, 424}, {4, 379, 537, 88},
    {5, 56, 230, 250}, {5, 58, 33, 144}, {7, 188, 280, 190}, {7, 228, 238, 145}, {7, 385, 56, 48}, {8, 255, 136, 50},
    {8, 429, 202, 234}, {8, 655, 136, 48}, {8, 885, 136, 65}};
struct Person { int chapter, id; const char* name; };
constexpr Person kPeople[] = {{0, 3, "Lucas"}, {0, 5, "Claus"}, {0, 1, "Flint"}, {0, 29, "Hinawa"}, {0, 9, "Boney"}, {1, 89, "Pigmask"}, {2, 15, "Duster"},
    {2, 14, "Wess"}, {2, 11, "Kumatora"}, {3, 18, "Salsa"}, {3, 17, "Fassad"}, {4, 4, "Lucas, three years later"}, {4, 13, "Violet"}, {4, 92, "Clayman"}, {7, 93, "Mr. Saturn"}};

class MakingOf final : public Page {
    bool people = false, all = false, clay = false, glide = true;
    int spot = 0, person = 0, reached = 0, frames = 0, facing = 0;
    float split = .5f;

    int count() const { return people ? int(std::size(kPeople)) : int(std::size(kSpots)); }
    int chapter(int i) const { return people ? kPeople[i].chapter : kSpots[i].chapter; }
    int& at() { return people ? person : spot; }
    void move(int by) {
        int& i = at();
        do i = (i + by + count()) % count();
        while (!all && chapter(i) > reached);
        frames = 0;
        glide = !people;
    }
    void show_it() {
        g_view.people = people;
        g_view.map = kSpots[spot].map;
        g_view.left = kSpots[spot].left;
        g_view.top = kSpots[spot].top;
        g_view.split = split;
        g_view.clay = clay;
        g_view.who = kPeople[person].id;
        g_view.facing = facing;
        g_view.step = frames / 8 % 240 < 120 ? frames / 8 : -1;  // walks for a while, then stands
    }

public:
    void open() override {
        reached = m3chapter::at([](std::uint32_t a) { return bus_read_u8(0x02000000 + a); }).chapter;
        g_view = {};
        g_view.on = true;
        frames = 0;
        glide = true;
        if (chapter(at()) > reached) at() = 0;
        show_it();
    }
    void leave() override { g_view.on = false; }
    void frame(std::uint16_t pressed) override {
        if (pressed & B) return close();
        if (pressed & (L | R)) people = !people, move(1), move(-1);
        if (pressed & Down) move(1);
        if (pressed & Up) move(-1);
        if (pressed & Start) {
            all = !all;
            if (!all && chapter(at()) > reached) move(1);
        }
        const std::uint16_t down = std::uint16_t(~host_keys() & 0x3FF);
        if (g_view.ready) ++frames;
        if (people) {
            // Half of the eight ways they can face.
            if (pressed & Right) facing = (facing + 6) % 8;
            if (pressed & Left) facing = (facing + 2) % 8;
        } else {
            if (pressed & A) clay = !clay;
            if (pressed & Select) glide = !glide, frames = 0;
            if (down & (Left | Right)) {
                glide = false;
                split = std::clamp(split + (down & Right ? .008f : -.008f), 0.f, 1.f);
            }
            // By itself the line wanders from one side to the other.
            if (glide) split += (.5f - .38f * std::cos(float(frames) / 95) - split) * .06f;
        }
        show_it();
    }
    void draw(const Pen& p) const override {
        using gbarecomp::OverlayAlign;
        // The plans it was all built after.
        const auto& [kPaper, kRim, kInk, kDim, kHot, kShade] = m3looks::kPlans;
        const auto tag = [&](float x, float y, const char* words, bool hot = false) {
            const float wide = p.width(words, 7) + 10;
            p.box(x - wide / 2, y, wide, 11, kPaper, 1);
            p.frame(x - wide / 2, y, wide, 11, 1, .5f, kRim);
            p.text(x, y + 2, 7, hot ? kHot : kInk, words, OverlayAlign::Center);
        };
        char line[96];
        if (people) {
            const Person& who = kPeople[person];
            p.frame(5, 5, 310, 170, 0, .8f, kRim);
            p.frame(7, 7, 306, 166, 0, .4f, kRim);
            // Measured as on a plan, from one to the next.
            for (int i = 0; i < 2; ++i) {
                const float from = 92 + 100 * float(i), to = from + 36;
                p.line(from, 92, to, 92, .5f, kRim);
                p.line(to - 4, 90, to, 92, .5f, kRim), p.line(to - 4, 94, to, 92, .5f, kRim);
            }
            p.text(160, 11, 12, kHot, who.name, OverlayAlign::Center);
            std::snprintf(line, sizeof line, "%d of %d", person + 1, int(std::size(kPeople)));
            p.text(160, 25, 7, kDim, line, OverlayAlign::Center);
            const char* titles[] = {"Original", "Form, light and shade", "Now"};
            for (int i = 0; i < 3; ++i) p.text(60 + 100 * float(i), 137, 8, kInk, titles[i], OverlayAlign::Center);
            if (g_view.counted == who.id) {
                std::snprintf(line, sizeof line, "%d colors", g_view.before);
                p.text(60, 147, 7, kDim, line, OverlayAlign::Center);
                std::snprintf(line, sizeof line, "%d colors, the same pixels", g_view.now);
                p.text(260, 147, 7, kDim, line, OverlayAlign::Center);
            }
            p.text(160, 162, 7, kDim, all ? "Up/Down Next    Left/Right Turn    L R Places    START Hide later ones    B Leave" : "Up/Down Next    Left/Right Turn    L R Places    START Show later ones    B Leave", OverlayAlign::Center);
            return;
        }
        const std::string name = m3places::name(kSpots[spot].map);
        if (!g_view.ready) p.text(160, 84, 10, kRim, name.c_str(), OverlayAlign::Center);
        else {
            const float edge = 320 * split;
            if (edge > 46) tag(std::min(edge / 2, 160.f), 8, "Original");
            if (edge < 274) tag(std::max((320 + edge) / 2, 160.f), 8, clay ? "Form, light and shade" : "Now");
        }
        std::snprintf(line, sizeof line, "%s%s%d of %d", name.c_str(), name.empty() ? "" : "   ", spot + 1, int(std::size(kSpots)));
        tag(160, 150, line);
        tag(160, 164, all ? "Up/Down Next    Left/Right Slide    A Colors    L R People    START Hide later ones    B Leave" : "Up/Down Next    Left/Right Slide    A Colors    L R People    START Show later ones    B Leave");
    }
} g_making;
}  // namespace
View& view() { return g_view; }
void open() { show(&g_making); }
}  // namespace m3making
