#include "m3_photo.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <future>
#include <system_error>
#include <utility>

#include "hd2d/darkroom.hpp"
#include "m3_hd2d.h"
#include "m3_looks.h"
#include "m3_page.h"
#include "m3_places.h"
#include "m3_png.h"
#include "runtime_arm.h"

namespace m3photo {
namespace {
using namespace m3page;
View g_view;
std::filesystem::path g_folder;
std::future<bool> g_write;
int g_due = 0, g_detail = 0;  // frames left to take the picture in; the detail to go back to
bool g_taken = false;

constexpr const char* kLooks[] = {"Natural", "Vivid", "Warm", "Cool", "Old photo", "Black and white"};
constexpr const char* kFrames[] = {"None", "White border", "Postcard", "Wide screen"};
constexpr const char* kBlurs[] = {"Off", "Soft", "Strong"};
constexpr const char* kWords[] = {"Hidden", "Shown"};
struct Row {
    const char* label;
    const char* const* names;
    int count;
};
constexpr Row kRows[] = {{"Look", kLooks, darkroom::looks}, {"Frame", kFrames, darkroom::frames}, {"Soft background", kBlurs, 3}, {"Words and windows", kWords, 2}};
constexpr int kRowCount = int(std::size(kRows));

std::filesystem::path fresh_name() {
    const std::time_t now = std::time(nullptr);
    char name[64];
    std::strftime(name, sizeof name, "MOTHER 3 %Y-%m-%d %H-%M-%S", std::localtime(&now));
    std::error_code e;
    auto path = g_folder / (std::string(name) + ".png");
    for (int i = 2; std::filesystem::exists(path, e); ++i) path = g_folder / (std::string(name) + " " + std::to_string(i) + ".png");
    return path;
}

class Photo final : public Page {
    bool options = false, bare = false;
    int row = 0, flash = 0, said = 0;
    std::string words;

    int value(int r) const { return std::array{g_view.look, g_view.frame, g_view.blur, int(g_view.words)}[std::size_t(r)]; }
    void change(int by) {
        const int now = (value(row) + by + kRows[row].count) % kRows[row].count;
        if (row == 0) g_view.look = now;
        else if (row == 1) g_view.frame = now;
        else if (row == 2) g_view.blur = now;
        else g_view.words = now != 0;
    }

public:
    void open() override {
        g_view.on = true;
        g_view.x = g_view.y = 0;
        g_view.near_by = 1;
        const int map = bus_read_u16(0x0200C3AC);
        g_view.place = map > 0 && map < 1000 ? m3places::name(map) : "";
        options = bare = false;
        row = 0;
        flash = said = 0;
    }
    void leave() override {
        g_view.on = false;
        if (g_due || g_taken) m3hd2d::set_detail(g_detail);
        g_due = 0;
        g_taken = false;
    }
    void frame(std::uint16_t pressed) override {
        if (flash) --flash;
        if (said) --said;
        if (std::exchange(g_taken, false)) flash = 18, m3hd2d::set_detail(g_detail);
        if (g_write.valid() && g_write.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            words = g_write.get() ? "Saved in the photos folder" : "The picture could not be saved";
            said = 150;
        }
        if (pressed & B) {
            if (bare) return void(bare = false);
            if (options) return void(options = false);
            if (g_due) return;
            return close();
        }
        if (pressed & A && !g_due && !g_write.valid()) {
            // Always in 4K, whatever the game is played at.
            g_detail = m3hd2d::detail_now();
            m3hd2d::set_detail(4);
            g_due = 8;
        }
        if (pressed & Select) bare = !bare;
        if (pressed & Start) options = !options, bare = false;
        const std::uint16_t down = std::uint16_t(~host_keys() & 0x3FF);
        if (options) {
            if (pressed & Up) row = (row + kRowCount - 1) % kRowCount;
            if (pressed & Down) row = (row + 1) % kRowCount;
            if (pressed & Right) change(1);
            if (pressed & Left) change(-1);
        } else {
            const float step = 1.5f / g_view.near_by;
            if (down & Right) g_view.x += step;
            if (down & Left) g_view.x -= step;
            if (down & Down) g_view.y += step;
            if (down & Up) g_view.y -= step;
        }
        if (down & R) g_view.near_by = std::min(3.f, g_view.near_by * 1.015f);
        if (down & L) g_view.near_by = std::max(1.f, g_view.near_by / 1.015f);
    }
    void draw(const Pen& p) const override {
        using gbarecomp::OverlayAlign;
        if (flash) return p.box(-200, -200, 720, 580, {255, 255, 255, std::uint8_t(flash * 12)});
        if (bare) return;
        const auto& [kPaper, kRim, kInk, kDim, kHot, kShade] = m3looks::kCamera;
        // What one sees through a camera: the corners of the picture, and its middle.
        if (!g_view.frame) for (const float x : {7.f, 313.f})
            for (const float y : {7.f, 155.f}) {
                const float in = x < 160 ? 1.f : -1.f, down = y < 80 ? 1.f : -1.f;
                for (const auto& [thick, c] : {std::pair{2.2f, gbarecomp::OverlayColor{0, 0, 0, 90}}, std::pair{1.f, gbarecomp::OverlayColor{255, 255, 255, 220}}}) {
                    p.line(x - in * thick / 2, y, x + in * 14, y, thick, c);
                    p.line(x, y - down * thick / 2, x, y + down * 11, thick, c);
                }
            }
        if (!options) {
            p.ring(160, 81, 5, .7f, {255, 255, 255, 120});
            for (const float d : {-1.f, 1.f}) p.line(160 + d * 7, 81, 160 + d * 12, 81, .7f, {255, 255, 255, 120}), p.line(160, 81 + d * 7, 160, 81 + d * 12, .7f, {255, 255, 255, 120});
        }
        if (options) {
            m3looks::screen(p, 14, 13, 142, 9 + 12 * kRowCount);
            for (int i = 0; i < kRowCount; ++i) {
                const float y = 18 + 12 * float(i);
                if (i == row) p.box(17, y - 1.5f, 136, 12, kShade, 2);
                p.text(21, y, 8, kInk, kRows[i].label);
                p.text(149, y, 8, i == row ? kHot : kDim, kRows[i].names[value(i)], OverlayAlign::Right);
            }
        }
        const char* help = options ? "Up/Down Choose    Left/Right Change    START Back    A Take it" : "A Take it    L R Nearer    START Look and frame    SELECT Hide this    B Leave";
        if (said || g_write.valid() || g_due) help = said ? words.c_str() : "Saving...";
        const float wide = p.width(help, 7) + 14;
        m3looks::screen(p, 160 - wide / 2, 163, wide, 12);
        p.text(160, 165, 7, kInk, help, OverlayAlign::Center);
    }
} g_photo;
}  // namespace

View& view() { return g_view; }
void start(std::filesystem::path folder) { g_folder = std::move(folder); }
void open() { show(&g_photo); }
void tick() {
    if (asked.exchange(false) && !shown()) open();
}
void finish() {
    if (g_write.valid()) g_write.wait();
}

void soften(Image& picture) {
    if (g_view.blur) darkroom::soften(picture.pixel, picture.w, picture.h, float(g_view.blur));
}
void develop(std::vector<std::uint32_t>& pixel, int w, int h, bool field) {
    View& v = g_view;
    if (!field) darkroom::nearer(pixel, w, h, v.x, v.y, v.near_by);
    // In the field this comes before the words. A fight has its cards everywhere.
    if (v.blur && !field && !v.words) darkroom::soften(pixel, w, h, float(v.blur));
    darkroom::tone(pixel, w, h, v.look);
    darkroom::frame(pixel, w, h, v.frame, v.place);
    if (!g_due || (w < 3840 && --g_due)) return;
    g_due = 0;
    g_taken = true;
    g_write = std::async(std::launch::async, [copy = pixel, w, h, path = fresh_name()] {
        std::error_code e;
        std::filesystem::create_directories(path.parent_path(), e);
        const auto bytes = m3png::encode(copy.data(), w, h);
        std::ofstream f(path, std::ios::binary);
        f.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
        f.close();
        return bool(f);
    });
}
}  // namespace m3photo
