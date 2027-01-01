// Test aid: with M3_PAGES=<folder> the row of the F11 menu named in <folder>/do is chosen, or one
// of the extras set to the number after its name, and what
// the pages draw is written to <folder>/page.txt, so that runs without a window can look at them.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include "m3_combo.h"
#include "m3_extras.h"
#include "m3_page.h"

namespace m3page {
namespace {
using namespace gbarecomp;
struct Trace final : HostOverlay {
    static constexpr int W = 1280, H = 720;
    std::ofstream out;
    void put(const char* what, std::initializer_list<float> v, OverlayColor c) {
        out << what;
        for (float f : v) out << ' ' << f;
        out << ' ' << int(c.r) << ' ' << int(c.g) << ' ' << int(c.b) << ' ' << int(c.a);
    }
    int drawable_width() const override { return W; }
    int drawable_height() const override { return H; }
    PresentationLayout game_rect() const override { return {}; }
    int view_width() const override { return 320; }
    int view_height() const override { return 180; }
    float drawable_px_per_mm() const override { return 4; }
    Insets safe_insets() const override { return {}; }
    std::uint32_t now = 0;
    std::uint32_t host_ms() const override { return now; }
    void to_drawable(float x, float y, OverlaySpace, float* dx, float* dy) const override { *dx = x, *dy = y; }
    void line(float x0, float y0, float x1, float y1, float t, OverlayColor c, OverlaySpace) override {
        put("line", {x0, y0, x1, y1, t}, c), out << '\n';
    }
    void polyline(const OverlayPoint* p, std::size_t n, float t, OverlayColor c, OverlaySpace s) override {
        for (std::size_t i = 1; i < n; i++) line(p[i - 1].x, p[i - 1].y, p[i].x, p[i].y, t, c, s);
    }
    void fill_rect(float x, float y, float w, float h, float r, OverlayColor c, OverlaySpace) override {
        put("rect", {x, y, w, h, r}, c), out << '\n';
    }
    void stroke_rect(float x, float y, float w, float h, float r, float t, OverlayColor c, OverlaySpace) override {
        put("frame", {x, y, w, h, r, t}, c), out << '\n';
    }
    void fill_circle(float x, float y, float r, OverlayColor c, OverlaySpace) override { put("dot", {x, y, r}, c), out << '\n'; }
    void stroke_circle(float x, float y, float r, float t, OverlayColor c, OverlaySpace) override {
        put("ring", {x, y, r, t}, c), out << '\n';
    }
    void arc(float x, float y, float r, float t, float from, float to, OverlayColor c, OverlaySpace s) override {
        constexpr int kSteps = 16;
        const auto at = [&](int i) {
            const float a = 6.2831853f * (from + (to - from) * float(i) / kSteps - .25f);
            return OverlayPoint{x + r * std::cos(a), y + r * std::sin(a)};
        };
        for (int i = 0; i < kSteps; ++i) line(at(i).x, at(i).y, at(i + 1).x, at(i + 1).y, t, c, s);
    }
    bool text_supported() const override { return true; }
    void text(float x, float y, float size, OverlayColor c, const char* words, OverlayAlign align, OverlaySpace) override {
        put("text", {x, y, size, float(int(align))}, c), out << ' ' << words << '\n';
    }
    float text_width(const char* words, float size, OverlaySpace) const override {
        return .52f * size * float(std::char_traits<char>::length(words));
    }
};
}  // namespace

void trace(int (*action)(const char*)) {
    static const char* folder = std::getenv("M3_PAGES");
    if (!folder) return;
    const std::filesystem::path dir = folder;
    std::error_code none;
    if (std::string key; std::filesystem::exists(dir / "do", none)) {
        int value = -1;
        std::ifstream(dir / "do") >> key >> value;
        std::filesystem::remove(dir / "do", none);
        if (key == "m3.beat_pulse") m3combo::set_pulse(value > 0);
        else if (value < 0 && !key.empty()) action(key.c_str());
        for (int i = 0; value >= 0 && i < m3extras::kCount; ++i)
            if (key == m3extras::kItems[i].ui) m3extras::set(i, value);
    }
    static std::uint32_t drawn = 0;
    Trace t;
    t.now = ++drawn * 50 / 3;
    t.out.open(dir / "page.txt");
    m3combo::render_overlay(&t);
    render_overlay(&t);
}
}  // namespace m3page
