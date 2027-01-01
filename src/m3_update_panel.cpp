#include "m3_update_panel.h"

#include <algorithm>
#include <cstdio>

#include "host_overlay.h"
#include "m3_updater.h"

namespace m3update {
namespace {
struct Panel {
    bool on = false;
    std::string dir;
    std::uint16_t keys = 0;  // active low; starts as all held, so a held key is no press
    double sample = 0;       // sound owed, in fractions of a frame
    m3updater::State state;
} g;
bool busy() { return g.state.checking || g.state.installing; }
}  // namespace

void open_panel(const std::string& dir) {
    g.on = true;
    g.dir = dir;
    g.keys = 0;
    // What an earlier visit started goes on.
    if (!busy() && !g.state.installed) m3updater::begin_check(m3updater::load_config(dir), g.state);
}

std::size_t panel_frame(std::uint16_t keys, std::int16_t* stereo, std::size_t max, std::uint32_t rate) {
    if (!g.on) return 0;
    m3updater::poll(g.state);
    const std::uint16_t pressed = std::uint16_t(~keys & g.keys & 0x3FF);  // up before, down now
    g.keys = keys;
    if (pressed & 2) g.on = false;
    else if ((pressed & 1) && !busy()) {
        if (g.state.can_install()) m3updater::begin_install(g.dir, g.state);
        else g.on = false;
    }
    g.sample += rate / 59.7275;
    const std::size_t n = std::min(max, std::size_t(g.sample));
    g.sample -= double(n);
    std::fill_n(stereo, 2 * n, std::int16_t(0));
    return n;
}

void render_panel(gbarecomp::HostOverlay* overlay) {
    using namespace gbarecomp;
    if (!overlay || !g.on) return;
    // The game's window: paper, white rim, dark ink. Sizes in 180ths of the height.
    constexpr OverlayColor kPaper{0xE7, 0xD6, 0xCE, 255}, kRim{255, 255, 255, 255}, kInk{0x38, 0x30, 0x40, 255},
        kDim{0x8A, 0x7F, 0x86, 255}, kHot{0xC0, 0x30, 0x4A, 255};
    const float w = float(overlay->drawable_width()), h = float(overlay->drawable_height()), u = h / 180;
    const auto at = OverlaySpace::Drawable;
    const float ww = 210 * u, wh = 66 * u, x = (w - ww) / 2, y = (h - wh) / 2;
    overlay->fill_rect(x - 2 * u, y - 2 * u, ww + 4 * u, wh + 4 * u, 4 * u, kRim, at);
    overlay->fill_rect(x, y, ww, wh, 3 * u, kPaper, at);
    const auto line = [&](float row, float size, OverlayColor c, const char* text) {
        overlay->text(w / 2, y + row * u, size * u, c, text, OverlayAlign::Center, at);
    };
    const auto& st = g.state;
    line(8, 10, kInk, st.status.c_str());
    if (st.installing) {
        overlay->fill_rect(x + 25 * u, y + 29 * u, 160 * u, 7 * u, 0, {0xCF, 0xBD, 0xB5, 255}, at);
        overlay->fill_rect(x + 25 * u, y + 29 * u, 1.6f * u * float(st.percent), 7 * u, 0, kHot, at);
    } else if (st.can_install()) {
        char text[96];
        std::snprintf(text, sizeof text, "%.0f MB. Saves and settings stay as they are.", double(st.size) / 1e6);
        line(28, 8, kDim, text);
    } else if (!st.release_url.empty() && !st.installed) line(28, 8, kDim, "Get it from the project's page on GitHub.");
    line(48, 8, kDim, busy() ? "B goes back to the game." : st.can_install() ? "A installs it. B leaves." : "Press A to go on.");
}

}  // namespace m3update
