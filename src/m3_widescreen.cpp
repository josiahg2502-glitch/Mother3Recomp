#include "m3_widescreen.h"
#include "m3_objpos.h"

#include <SDL.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <iterator>

#include "gba_bus.h"
#include "gba_ppu.h"
#include "mod_function_hooks.h"
#include "mod_runtime.h"
#include "runtime_arm.h"
#include "runtime_bus_bridge.h"

extern "C" volatile int g_m3_battle_no_bars;

namespace m3widescreen {
namespace {

// Field state (English v1.3; found by matching VRAM against the ROM maps).
constexpr std::uint32_t kCamera = 0x02001004;     // s16 x, s16 y: world px of the screen's top-left
constexpr std::uint32_t kLayerPtrs = 0x02005C5C;  // 3 x u32: decompressed layer 0..2 (u16 per 16px cell)
constexpr std::uint32_t kTileDataPtr = 0x02009C88;  // u32: 0x300 x 8-byte 16px tile definitions
constexpr std::uint32_t kGame = 0x02005C00;  // gGame
constexpr std::uint32_t kMapId = kGame + 0x67AC;  // u16 current map (indexes the map info tables)
// Per layer, gGame+0x1C + 4*layer (MapLayerInfo): width in bits 0-2 and height
// in bits 3-5, in 256px units minus one; bits 6-7 == 3 loop it horizontally,
// and the next byte's bits 0-1 == 3 vertically.
constexpr std::uint32_t kLayerInfo = kGame + 0x1C;
// Per layer, gGame+0x58B0 + 0x38*layer: u16 16px column and row of the screen's
// top-left, then (+8, +10) the fine scroll; bit 4 of +0x35 also loops the layer.
// For the scenery layers this is the camera; a sky or weather layer drifts on
// its own (the clouds of map 12 scroll with the wind).
constexpr std::uint32_t kLayerScroll = kGame + 0x58B0;
constexpr std::uint32_t kMapLoops = kGame + 0x11;  // bit 5 horizontally, bit 4 vertically

struct Field {
    bool ok = false;
    bool bg_ok[4] = {};  // which field BGs this model reproduces
    std::uint32_t layer[3] = {};
    std::uint32_t tiles = 0;
    int width = 0, height = 0;  // in 16px cells
    int map = -1;
    // A layer can be a sky, weather or parallax backdrop with its own size,
    // scroll and looping instead of part of the scenery; then it is "detached".
    bool detached[3] = {};
    int lw[3] = {}, lh[3] = {};  // layer sizes in 16px cells
    bool loop_x[3] = {}, loop_y[3] = {};
    bool on[3] = {};  // the layer's BG is enabled
};
Field g;  // written by tick(), read by the provider (both on the game thread)

bool same_field_model(const Field& a, const Field& b) {
    if (a.ok != b.ok || a.tiles != b.tiles || a.width != b.width || a.height != b.height || a.map != b.map)
        return false;
    for (int i = 0; i < 4; ++i)
        if (a.bg_ok[i] != b.bg_ok[i]) return false;
    for (int L = 0; L < 3; ++L)
        if (a.layer[L] != b.layer[L] || a.detached[L] != b.detached[L] || a.lw[L] != b.lw[L] ||
            a.lh[L] != b.lh[L] || a.loop_x[L] != b.loop_x[L] || a.loop_y[L] != b.loop_y[L] || a.on[L] != b.on[L])
            return false;
    return true;
}
std::atomic_int g_black_bars_mode{2};
bool g_state_loaded = false;  // state_loaded() asks tick() to validate now
bool g_field_now = false, g_battle_now = false;  // what the frame being rendered shows (frame_start)
int g_misses = 0;  // consecutive failed checks of the field still in use
int g_margin_left = 0, g_margin_right = 0;  // margin widths of the widened view, set by tick()
int g_margin_top = 0, g_margin_bottom = 0;   // rows above and below the native 160

bool in_ewram(std::uint32_t a) { return a >= 0x02000000u && a < 0x02040000u; }

// Field data lives in EWRAM. The provider runs for every margin pixel of every
// layer, so read the bus's backing store directly instead of paying a bus_read_*
// bridge call (MMIO bookkeeping, BIOS sync, read override) per access.
const std::uint8_t* ewram_at(std::uint32_t a, std::uint32_t n) {
    if (!in_ewram(a) || !in_ewram(a + n - 1)) return nullptr;
    gba::GbaBus* bus = gbarecomp::active_bus();
    return bus ? bus->ewram_ptr() + (a - 0x02000000u) : nullptr;
}
std::uint8_t ew8(std::uint32_t a) {
    const std::uint8_t* p = ewram_at(a, 1);
    return p ? p[0] : bus_read_u8(a);
}
std::uint16_t ew16(std::uint32_t a) {
    const std::uint8_t* p = ewram_at(a, 2);
    return p ? static_cast<std::uint16_t>(p[0] | (p[1] << 8)) : bus_read_u16(a);
}
std::uint32_t ew32(std::uint32_t a) {
    const std::uint8_t* p = ewram_at(a, 4);
    return p ? (p[0] | (p[1] << 8) | (p[2] << 16) | (std::uint32_t(p[3]) << 24)) : bus_read_u32(a);
}

const std::uint8_t* io() {
    gba::GbaBus* bus = gbarecomp::active_bus();
    return bus ? bus->io().raw() : nullptr;
}

std::uint16_t io16(const std::uint8_t* r, int off) { return static_cast<std::uint16_t>(r[off] | (r[off + 1] << 8)); }

// World position of the screen's top-left for BG `bg`: the scroll registers hold
// the camera's low 4 bits (the game rebases its ring every 16px), the camera
// variable the rest. Snapping to the scroll keeps the sub-tile phase exact even
// when the variable lags a frame.
void camera(const std::uint8_t* r, int bg, int* x, int* y) {
    const int lx = io16(r, 0x10 + 4 * bg) & 15, ly = io16(r, 0x12 + 4 * bg) & 15;
    const int cx = static_cast<std::int16_t>(ew16(kCamera));
    const int cy = static_cast<std::int16_t>(ew16(kCamera + 2));
    auto snap = [](int var, int low) {
        const int d = var - low;
        return low + 16 * ((d >= 0 ? d + 8 : d - 8) / 16);
    };
    *x = snap(cx, lx);
    *y = snap(cy, ly);
}

int snap16(int var, int low) {
    const int d = var - low;
    return low + 16 * ((d >= 0 ? d + 8 : d - 8) / 16);
}

// Like camera(), for the BG showing a layer (BG n shows layer n - 1): a
// detached layer scrolls by its own column/row, again snapped to the scroll
// registers.
void origin(const Field& f, const std::uint8_t* r, int bg, int* x, int* y) {
    if (!f.detached[bg - 1]) {
        camera(r, bg, x, y);
        return;
    }
    const std::uint32_t sc = kLayerScroll + 0x38u * (bg - 1);
    const int lx = io16(r, 0x10 + 4 * bg) & 15, ly = io16(r, 0x12 + 4 * bg) & 15;
    *x = snap16(16 * ew16(sc) + (ew16(sc + 8) & 15), lx);
    *y = snap16(16 * ew16(sc + 2) + (ew16(sc + 10) & 15), ly);
}

// The BG whose camera the rooms and the native view follow: one showing scenery
// (some rooms turn BG2 off and keep their scenery on BG3).
int scenery_bg(const Field& f, const std::uint8_t* r) { return !f.detached[1] && (io16(r, 0) & 0x400) ? 2 : 3; }

// BG text entry for world 8px tile (tx, ty) of `layer`, or -1 outside the map.
int entry_at(const Field& f, int layer, int tx, int ty) {
    const bool own = f.detached[layer];
    const int w = own ? f.lw[layer] : f.width, h = own ? f.lh[layer] : f.height;
    if (own && f.loop_x[layer]) tx = ((tx % (2 * w)) + 2 * w) % (2 * w);
    if (own && f.loop_y[layer]) ty = ((ty % (2 * h)) + 2 * h) % (2 * h);
    if (!f.layer[layer] || tx < 0 || ty < 0 || tx >= 2 * w || ty >= 2 * h) return -1;
    const std::uint16_t cell = ew16(f.layer[layer] + 2u * std::uint32_t((ty >> 1) * w + (tx >> 1)));
    const int t = cell & 0x3FF;
    if (t >= 0x300) return 0;
    const int sub = (cell >> 10) & 15, hf = (cell >> 14) & 1, vf = (cell >> 15) & 1;
    const std::uint32_t def = f.tiles + 8u * std::uint32_t(t);
    const int vis = ew16(def + 2);
    const int q = (((ty & 1) ^ vf) << 1) | ((tx & 1) ^ hf);
    if (!(vis & (1 << q))) return 0;
    const int mt = ew8(def + 4 + q);
    return ((t >> 6) * 64 + (mt & 0x3F)) | ((((mt >> 6) & 1) ^ hf) << 10) | ((((mt >> 7) & 1) ^ vf) << 11) | (sub << 12);
}

// True when no layer draws anything in 16px cell (cx, cy): the void between
// rooms. A cell is blank when each of its 8px parts is hidden or uses VRAM
// tile 0 (the empty tile); map tile 0 itself can be real ground outdoors.
bool void_cell(const Field& f, int cx, int cy) {
    if (cx < 0 || cy < 0 || cx >= f.width || cy >= f.height) return true;
    for (int L = 0; L < 3; ++L)
        for (int q = 0; q < 4 && f.on[L] && !f.detached[L]; ++q) {  // a detached or hidden layer isn't scenery
            const int e = entry_at(f, L, 2 * cx + (q & 1), 2 * cy + (q >> 1));
            if (e > 0 && (e & 0x3FF) != 0) return false;
        }
    return true;
}

// void_cell() for the live field, memoized for one rendered frame: in_room()
// asks about the same few cells for every margin pixel of every layer. A 32x32
// direct-mapped window covers the screen plus margins without collisions.
std::uint32_t g_field_gen = 0;  // bumped by tick() whenever g changes
std::uint32_t g_frame = 0;      // bumped by frame_start() as each widened frame renders
bool void_cell_live(int cx, int cy) {
    struct Slot { int cx, cy; std::uint64_t frame; std::uint32_t gen; bool is_void; };
    static Slot s_slot[32 * 32];
    static bool s_init = false;
    if (!s_init) {
        for (Slot& e : s_slot) e = {0, 0, ~std::uint64_t{0}, 0, false};
        s_init = true;
    }
    gba::GbaPpu* ppu = gbarecomp::active_ppu();
    const std::uint64_t frame = ppu ? ppu->frame_count() : 0;
    Slot& e = s_slot[((cy & 31) << 5) | (cx & 31)];
    if (e.cx != cx || e.cy != cy || e.frame != frame || e.gen != g_field_gen)
        e = {cx, cy, frame, g_field_gen, void_cell(g, cx, cy)};
    return e.is_void;
}

// Share of BG `bg`'s visible 240x160 that this field model reproduces from VRAM.
double visible_match(const Field& f, const std::uint8_t* r, const std::uint8_t* vram, int bg, int* samples) {
    int ok = 0, total = 0;
    {
        const int cnt = io16(r, 0x08 + 2 * bg);
        const std::uint32_t screen = ((cnt >> 8) & 31) * 0x800u;
        const int hofs = io16(r, 0x10 + 4 * bg), vofs = io16(r, 0x12 + 4 * bg);
        int cx, cy;
        origin(f, r, bg, &cx, &cy);
        for (int y = 0; y < 160; y += 8)
            for (int x = 0; x < 240; x += 8) {
                const int mine = entry_at(f, bg - 1, (cx + x) >> 3, (cy + y) >> 3);
                if (mine < 0) continue;
                const std::uint32_t at = screen + 2u * std::uint32_t((((y + vofs) >> 3) & 31) * 32 + (((x + hofs) >> 3) & 31));
                const int ring = vram[at] | (vram[at + 1] << 8);
                if (!mine && !ring) continue;
                ++total;
                ok += mine == ring;
            }
    }
    *samples = total;
    return total ? double(ok) / total : 0.0;
}

// The field's BG setup: mode 0, BG2 and/or BG3 on (BG1 optional), 256x256 4bpp
// text maps. Battles look the same but keep BG2/BG3 at screen blocks 29/28.
bool field_layout(const std::uint8_t* r) {
    const int dispcnt = io16(r, 0);
    if ((dispcnt & 7) != 0 || (dispcnt & 0x0C00) == 0) return false;
    for (int bg = 1; bg <= 3; ++bg) {
        const int cnt = io16(r, 0x08 + 2 * bg);
        if ((cnt >> 14) != 0 || (cnt & 0x80)) return false;
    }
    return ((io16(r, 0x0C) >> 8) & 31) != 29 || ((io16(r, 0x0E) >> 8) & 31) != 28;
}

// Scores the model per BG. The scenery layers on BG2 and BG3 must match (at
// least one must be on); BG1 and detached layers join only when they also
// match (or are empty), so a layer we can't reproduce is left blank in the
// margins rather than drawn wrong. A BG that is off isn't drawn and says nothing.
bool score(Field& f, const std::uint8_t* r, const std::uint8_t* vram, double need, int* samples_out) {
    int samples_all = 0;
    bool ok = true, scenery = false;
    for (int bg = 1; bg <= 3; ++bg) {
        f.bg_ok[bg] = false;
        if (!(io16(r, 0) & (0x100 << bg))) continue;
        scenery |= bg >= 2 && !f.detached[bg - 1];
        int samples = 0;
        const double m = visible_match(f, r, vram, bg, &samples);
        // A detached layer says nothing about the scenery width under test.
        if (!f.detached[bg - 1]) samples_all += samples;
        f.bg_ok[bg] = f.layer[bg - 1] && (samples == 0 || m >= need);
        if (bg >= 2 && !f.detached[bg - 1] && samples > 0 && m < need) ok = false;
    }
    *samples_out = samples_all;
    return ok && scenery && samples_all > 0;
}

// Interior maps pack several rooms; a margin point belongs to this one only if
// the path from the nearest native pixel out to it never crosses the void:
// along the native row to its column, then along that column to its row.
bool in_room(int cx, int cy, int hx, int y) {
    const int wx = (cx + hx) >> 4, wy = (cy + y) >> 4;
    const int ex = (cx + std::clamp(hx, 0, 239)) >> 4, ey = (cy + std::clamp(y, 0, 159)) >> 4;
    for (int c = ex; c != wx; c += wx < ex ? -1 : 1)
        if (void_cell_live(c, ey)) return false;
    for (int c = ey; c != wy; c += wy < ey ? -1 : 1)
        if (void_cell_live(wx, c)) return false;
    return !void_cell_live(wx, wy);
}

// Pixels of one margin, counted from its outer edge, that fall outside the map or room.
int void_width(int cx, int cy, int y, bool left) {
    const int m = left ? g_margin_left : g_margin_right;
    for (int d = 1; d <= m; ++d)
        if (!in_room(cx, cy, left ? -d : 239 + d, y)) return m - d + 1;
    return 0;
}

// A parallax backdrop on BG3 (layer 2 looping on its own) fills the void
// natively, so the margins need no centring black there.
bool backdrop() { return g.detached[2] && (g.loop_x[2] || g.loop_y[2]) && g.bg_ok[3]; }

// When the camera sits at a map edge (cutscenes often park it there) one margin is
// void. Voiding the same width on the other side (black in most maps) keeps the
// native picture centred instead of looking shoved sideways; it shrinks evenly as
// the camera moves on.
// Rows above and below the native screen follow its first and last row.
int black_width(int cx, int cy, int y) {
    const int mode = g_black_bars_mode.load(std::memory_order_relaxed);
    if (!mode || backdrop()) return 0;
    // Valid while the camera, the validated field (its generation covers the
    // map, layers and width) and the margins it measures are unchanged.
    static int s_cx = -100000, s_cy = 0, s_left = -1, s_right = -1;
    static std::uint32_t s_gen = ~0u;
    static int s_width[160];  // Zoom can push a margin past 127 columns.
    y = std::clamp(y, 0, 159);
    if (cx != s_cx || cy != s_cy || g_field_gen != s_gen || g_margin_left != s_left ||
        g_margin_right != s_right) {
        s_cx = cx, s_cy = cy, s_gen = g_field_gen, s_left = g_margin_left, s_right = g_margin_right;
        std::fill(std::begin(s_width), std::end(s_width), -1);
    }
    if (s_width[y] < 0)
        s_width[y] = std::max(void_width(cx, cy, y, true), void_width(cx, cy, y, false));
    // Cache only the measured width. The user can change mode without moving.
    if (mode == 1) {
        const int pct = g_margin_top >= 40 ? 15 : g_margin_top >= 20 ? 25 : 40;
        return s_width[y] * pct / 100;
    }
    return s_width[y];
}

// Window effects (the circle wipe, spotlight reveals) live inside WIN0/WIN1, which
// the game keeps within the native 240 columns, so the margins are outside every
// window and show only what WINOUT lets through there. The plain field never
// enables a window.
bool hidden_outside_windows(const std::uint8_t* r, int layer_bit) {
    return (io16(r, 0) & 0x6000) && !(io16(r, 0x4A) & layer_bit);
}

bool in_black(int cx, int cy, int hx, int y) {
    const int b = black_width(cx, cy, y);
    return b && (hx < -g_margin_left + b || hx >= 240 + g_margin_right - b);
}

// A sprite's position and size in native-relative pixels. OAM X is 9 bits and
// Y 8 bits, so the hardware reads X 256..511 and Y 160..255 as left of and
// above the screen. The margins reach past those limits (X up to 319 when the
// right margin is 80 wide), so a value is read as right of or below the
// screen when that is where it lands in the view; both readings can't.
bool obj_box(std::uint16_t attr0, std::uint16_t attr1, int* sx, int* sy, int* w, int* h) {
    static const int kW[3][4] = {{8, 16, 32, 64}, {16, 32, 32, 64}, {8, 8, 16, 32}};
    static const int kH[3][4] = {{8, 16, 32, 64}, {8, 8, 16, 32}, {16, 32, 32, 64}};
    const int shape = (attr0 >> 14) & 3, size = (attr1 >> 14) & 3;
    if (shape > 2) return false;
    const int doubled = (attr0 & 0x300) == 0x300 ? 2 : 1;  // affine double-size box
    *w = kW[shape][size] * doubled;
    *h = kH[shape][size] * doubled;
    if (objpos::told(attr0, attr1)) {
        const objpos::View seen{g_margin_left, g_margin_right, g_margin_top, g_margin_bottom};
        *sx = objpos::x(attr1, *w, seen);
        *sy = objpos::y(attr0, attr1, *h, seen);
        return true;
    }
    *sx = attr1 & 0x1FF;
    *sy = attr0 & 0xFF;
    if (*sx >= 256 && (*sx >= 240 + g_margin_right || *sx - 512 + *w > -g_margin_left)) *sx -= 512;
    if (*sy >= 160 + g_margin_bottom) *sy -= 256;
    return true;
}

// True when a sprite whose box reaches into a margin belongs there: its feet
// stand on the native screen, or in this room and outside the centring black.
bool obj_shows_in_margin(int sx, int sy, int w, int h) {
    const std::uint8_t* r = io();
    if (!r) return false;
    const int px = std::clamp(sx + w / 2, -64, 303);
    const int py = std::clamp(sy + h - 1, -g_margin_top, 159 + g_margin_bottom);  // feet
    if (px >= 0 && px < 240 && py >= 0 && py < 160) return true;
    int cx, cy;
    camera(r, scenery_bg(g, r), &cx, &cy);
    return in_room(cx, cy, px, py) && !in_black(cx, cy, px, py) && !hidden_outside_windows(r, 0x10);
}

// Sprites reaching into a margin from another room (furniture next door, parked
// actors) are moved off the canvas; sprites in this room show as usual.
int place_obj(int, std::uint16_t attr0, std::uint16_t attr1, std::uint16_t, int* out_sx) {
    if (!g_field_now) return 0;
    int sx, sy, w, h;
    if (!obj_box(attr0, attr1, &sx, &sy, &w, &h)) return 0;
    const bool native = sx >= 0 && sx + w <= 240;  // within the native columns
    *out_sx = native || obj_shows_in_margin(sx, sy, w, h) ? sx : 100000;  // else off every canvas
    return 1;
}

// Text and numbers drawn over a BG0 window (the HP/PP boxes that SELECT slides
// up from the bottom) are sprites, and the window carries more of them just
// off screen (the meter's next digits). Above and below the screen such a
// sprite keeps the hardware's reading, cut at the edge like on the GBA, when
// BG0 is opaque under it: on the edge row (the window there continues below,
// see extend_solid_edge) or in its own rows (a window not up to the edge
// yet). Bars that cover the whole edge row are the exception.
std::uint32_t bg0_entry_at(const std::uint8_t* r, int hx, int y);
int bg0_color_at(const std::uint8_t* r, const std::uint8_t* vram, int hx, int y);
bool covering_edge_row(const std::uint8_t* r, const std::uint8_t* vram, int y, std::uint16_t* fill);

// Status windows against the bottom edge (the HP/PP boxes SELECT slides up,
// at most 100 px wide each) are drawn g_margin_bottom rows lower, with their
// interface sprites (place_obj_y): on the GBA they rest cut by the screen's
// bottom edge and slide in from it, and so they do against the widened view's
// bottom edge instead of stopping 10 rows short of it. The rows they leave
// above show what is behind them. frame_start() finds them every frame.
struct SlidingWindow { int left, right, top, offset; };
SlidingWindow g_sliding[8];
int g_sliding_count = 0;

int slide_bg(int, int x, int y, int* source_x, int* source_y) {
    for (int i = 0; i < g_sliding_count; ++i) {
        const SlidingWindow& w = g_sliding[i];
        if (!w.offset || x < w.left || x > w.right || y < w.top || y >= 160 + g_margin_bottom) continue;
        const int from = y - w.offset;
        if (from < w.top) return -1;
        *source_x = x;
        *source_y = from;
        return 1;
    }
    return 0;
}

// Windows against the top or bottom edge (the HP/PP boxes SELECT slides up, a
// menu) go on past it on the GBA, off screen, but the game draws only their
// visible rows. Above and below the screen they continue from their own
// tiles: the rest of the tile row the edge cuts through (those tiles' lower
// pixels are in VRAM, e.g. the bottom of the "PP" line), then the side
// borders and the interior, which repeat vertically. Per frame and edge, the
// two BG0 entries for each tilemap column (bits 0-4), or -1. A run of opaque
// edge pixels counts only when its side border tiles repeat one tile inwards
// (a plain stretch of a bordered window, not its top border or a corner);
// the interior is the commonest inner tile over its visible rows.
struct WindowColumns {
    std::uint64_t frame = ~std::uint64_t{0};
    std::int32_t cut[32];   // the tile row the edge cuts through
    std::int32_t fill[32];  // the rows past it
};
const WindowColumns& window_columns(const std::uint8_t* r, const std::uint8_t* vram, bool top) {
    static WindowColumns s_cols[2];
    // A restored snapshot can repeat a frame counter with different VRAM.
    const std::uint64_t frame = g_frame;
    WindowColumns& c = s_cols[top ? 0 : 1];
    if (c.frame == frame) return c;
    c.frame = frame;
    std::fill(std::begin(c.cut), std::end(c.cut), -1);
    std::fill(std::begin(c.fill), std::end(c.fill), -1);
    const int ey = top ? 0 : 159, step = top ? 8 : -8;
    const int hofs = io16(r, 0x10) & 0x1FF;
    auto entry = [&](int hx, int y) {
        const std::uint32_t at = bg0_entry_at(r, hx, y);
        return static_cast<std::int32_t>(vram[at] | (vram[at + 1] << 8));
    };
    for (int hx = 0; hx < 240;) {
        if (!bg0_color_at(r, vram, hx, ey)) { ++hx; continue; }
        const int a = hx;
        while (hx < 240 && bg0_color_at(r, vram, hx, ey)) ++hx;
        const int b = hx - 1;
        if (b - a < 23) continue;  // narrower than a bordered window
        if (entry(a, ey) != entry(a, ey + step) || entry(b, ey) != entry(b, ey + step)) continue;
        const int ta = (a + hofs) >> 3, tb = (b + hofs) >> 3;
        if (tb - ta < 2) continue;
        // The interior: the commonest inner tile over the window's visible rows.
        std::int32_t interior = -1;
        int best = 0, rows = 0;
        for (int y = ey; y >= 0 && y < 160 && rows < 8 && bg0_color_at(r, vram, a, y); y += step, ++rows) {
            for (int t = ta + 1; t < tb; ++t) {
                const std::int32_t e = entry(t * 8 - hofs, y);
                int n = 0;
                for (int y2 = ey, k = 0; k <= rows; y2 += step, ++k)
                    for (int u = ta + 1; u < tb; ++u) n += entry(u * 8 - hofs, y2) == e;
                if (n > best) best = n, interior = e;
            }
        }
        if (interior < 0 || best < tb - ta - 1) continue;  // not even one row's worth
        for (int t = ta; t <= tb; ++t) {
            c.cut[t & 31] = entry(std::clamp(t * 8 - hofs, a, b), ey);
            c.fill[t & 31] = t == ta ? entry(a, ey) : t == tb ? entry(b, ey) : interior;
        }
    }
    return c;
}

// The BG0 entry continuing the window at margin pixel (hx, y), or -1.
std::int32_t window_entry(const std::uint8_t* r, const std::uint8_t* vram, int hx, int y) {
    const bool top = y < 0;
    const int ey = top ? 0 : 159;
    if (!bg0_color_at(r, vram, hx, ey)) return -1;
    const WindowColumns& c = window_columns(r, vram, top);
    const int vofs = io16(r, 0x12) & 0x1FF, col = ((hx + (io16(r, 0x10) & 0x1FF)) >> 3) & 31;
    return ((y + vofs) >> 3) == ((ey + vofs) >> 3) ? c.cut[col] : c.fill[col];
}

// For a sprite above or below the screen: 0 when it isn't over a window,
// 1 over a window that continues there (the window's own name and digits:
// drawn whole), 2 over one that doesn't (cut at the edge, like on the GBA).
int window_state(int sx, int w, bool top) {
    const std::uint8_t* r = io();
    gba::GbaBus* bus = gbarecomp::active_bus();
    if (!r || !bus || !(io16(r, 0) & 0x100)) return 0;  // BG0 off
    const std::uint8_t* vram = bus->vram_ptr();
    std::uint16_t fill;
    if (covering_edge_row(r, vram, top ? -1 : 160, &fill)) return 0;  // a bar: BG0 continues
    bool over = false, continued = true;
    for (int hx = std::max(sx, 0); hx < std::min(sx + w, 240); ++hx) {
        if (!bg0_color_at(r, vram, hx, top ? 0 : 159)) continue;
        over = true;
        if (window_entry(r, vram, hx, top ? -1 : 160) < 0) continued = false;
    }
    return !over ? 0 : continued ? 1 : 2;
}

// The rows above and below the native screen draw only sprites this accepts:
// field sprites reaching there whose feet are in this room. Everything else
// keeps the hardware's reading and stays within the native rows.
int place_obj_y(int, std::uint16_t attr0, std::uint16_t attr1, std::uint16_t attr2, int* out_sy) {
    if (!g_field_now || (!g_margin_top && !g_margin_bottom)) return 0;
    int sx, sy, w, h;
    if (!obj_box(attr0, attr1, &sx, &sy, &w, &h)) return 0;
    // Interface sprites over a status window move down with it (g_sliding).
    if (((attr2 >> 10) & 3) == 0) {
        for (int i = 0; i < g_sliding_count; ++i) {
            const SlidingWindow& box = g_sliding[i];
            if (box.offset && sx + w > box.left && sx <= box.right && sy + h > box.top - 16 && sy < 160 + g_margin_bottom) {
                *out_sy = sy + box.offset;
                return 1;
            }
        }
    }
    if (sy >= 0 && sy + h <= 160) return 0;  // within the native rows
    // A sprite with its full position never shows where only its low bits point.
    const bool elsewhere = objpos::told(attr0, attr1) && (sy + h <= 0 || sy >= 160);
    *out_sy = 100000;
    if (sy + h <= -g_margin_top || sy >= 160 + g_margin_bottom) return elsewhere;  // in neither margin
    // Interface sprites (OBJ priority 0: names and digits over BG0 windows)
    // show above and below the screen only over a window continuing there;
    // the game parks the hidden box's name just off screen (Y 161-163).
    // People and objects follow the field rules whatever window is near:
    // where a window covers them it does so by layer priority, as on the GBA.
    const bool interface = ((attr2 >> 10) & 3) == 0;
    const int window = interface ? window_state(sx, w, sy < 0) : 0;
    if (interface && window != 1) return elsewhere;
    if (window == 0 && !obj_shows_in_margin(sx, sy, w, h)) return elsewhere;
    *out_sy = sy;
    return 1;
}

// The field culls actors against the native screen: the sprite code builds a
// {camera, 240x160} rect and asks one of two overlap tests (rect, pos, size)
// whether an actor's box touches it. Actors outside never reach OAM, so they
// vanished at the old screen edge while the scenery around them showed. While
// the field is widened, answer those tests against the wider view.
// 0x08035820 also serves looping maps (gGame+0x11 bit 5 horizontally, bit 4
// vertically): an actor before the view's left (top) edge still counts when
// the view runs past the map's far edge and wraps onto it. That test is
// reproduced with the game's own 16-bit arithmetic and the 240 it has built
// in replaced by the widened width; the map size comes from the actor's own
// layer when it has one (+0xCB bit 7, layer in +0xBD bits 5-6), else from the
// main layer (gGame+0x0E bits 6-7).
constexpr std::uint32_t kOverlap = 0x080357D0;
constexpr std::uint32_t kOverlapLooping = 0x08035820;
constexpr const char* kCullHooks[] = {"m3.widescreen.cull", "m3.widescreen.cull-looping"};

objpos::View g_cull_reach;
objpos::View widest_view() {
    return {std::max(g_margin_left, g_cull_reach.left), std::max(g_margin_right, g_cull_reach.right),
            std::max(g_margin_top, g_cull_reach.up), std::max(g_margin_bottom, g_cull_reach.down)};
}

int layer_px(int index, bool height) {  // sub_0801A61C / sub_0801A638
    const int info = ew8(kLayerInfo + 4u * index);
    return 256 * (((height ? info >> 3 : info) & 7) + 1);
}

int overlap_view(std::uint32_t addr, int, ArmCpuState* cpu) {
    if (!g_field_now) return 0;
    const std::uint32_t rect = cpu->R[0], pos = cpu->R[1], size = cpu->R[2], actor = cpu->R[3];
    if (bus_read_u16(rect + 4) != 240 || bus_read_u16(rect + 6) != 160) return 0;  // not the view
    auto s16 = [](std::uint32_t a) { return static_cast<int>(static_cast<std::int16_t>(bus_read_u16(a))); };
    // The HD view shows still more map, and at a map's edge most of it on one
    // side. Sprites that far out keep their full position (file_piece).
    const auto [left, right, top, bottom] = widest_view();
    const int x = s16(rect) - left, w = 240 + left + right;
    const int y = s16(rect + 2) - top, h = 160 + top + bottom;
    const int px = s16(pos), py = s16(pos + 2);
    const int half_w = bus_read_u16(size) >> 1, box_h = bus_read_u16(size + 2);
    const int loops = addr == kOverlapLooping ? ew8(kMapLoops) : 0;
    auto map_px = [actor](bool height) {
        const bool own = actor && (bus_read_u8(actor + 0xCB) >> 7);
        return layer_px(own ? (bus_read_u8(actor + 0xBD) >> 5) & 3 : ew8(kGame + 0x0E) >> 6, height);
    };
    auto wrapped = [](int view, int extent, int map) {  // where the wrapped part of the view ends
        return static_cast<int>(static_cast<std::uint16_t>(extent - (map - view)));
    };
    bool hit = true;
    if (x > px + half_w) hit = (loops & 0x20) && px < wrapped(x, w, map_px(false));
    hit = hit && x + w >= px - half_w;
    if (hit && y > py) hit = (loops & 0x10) && py < wrapped(y, h, map_px(true));
    hit = hit && y + h >= py - box_h;
    cpu->R[0] = hit;
    cpu->R[15] = cpu->R[14] & ~1u;  // return to the caller
    return 1;
}

// The routines that draw the field's actors know where on the screen an actor
// stands in 16 bits and cut that to the nine bits of x and eight of y OAM has.
// Each is told apart by where it takes the position from. file_piece then finds
// every piece's full position next to its actor's.
enum class Takes { Pointer, R3Stack, R2R3, Stack };
struct Drawer { const char* id; std::uint32_t addr; Takes takes; };
constexpr Drawer kDrawers[] = {
    {"m3.widescreen.draw-1", 0x08031970, Takes::Pointer}, {"m3.widescreen.draw-2", 0x08031AB8, Takes::Pointer},
    {"m3.widescreen.draw-3", 0x08031C34, Takes::Pointer}, {"m3.widescreen.draw-4", 0x08031DE0, Takes::Pointer},
    {"m3.widescreen.draw-5", 0x08031FCC, Takes::Pointer}, {"m3.widescreen.draw-6", 0x08032128, Takes::Pointer},
    {"m3.widescreen.draw-7", 0x080322D8, Takes::Pointer}, {"m3.widescreen.draw-8", 0x080324D0, Takes::R3Stack},
    {"m3.widescreen.draw-9", 0x08032748, Takes::R3Stack}, {"m3.widescreen.draw-10", 0x08032888, Takes::R2R3},
    {"m3.widescreen.draw-11", 0x08032958, Takes::Stack},
};
constexpr const char* kFileHook = "m3.widescreen.file-piece";
constexpr const char* kRotateHook = "m3.widescreen.pieces-rotate";
constexpr std::uint32_t kFilePiece = 0x08032DAC, kRotatePieces = 0x08032E20;
constexpr std::uint32_t kPieces = 0x030038F0, kPieceCount = 0x020281D8;
struct Stand { bool known = false; int x = 0, y = 0; };
Stand g_stand;  // of the actor being drawn

int actor_drawn(std::uint32_t addr, int, ArmCpuState* cpu) {
    g_stand.known = false;
    if (!g_field_now) return 0;
    auto s16 = [](std::uint32_t v) { return static_cast<int>(static_cast<std::int16_t>(v)); };
    const std::uint32_t sp = cpu->R[13];
    for (const Drawer& d : kDrawers) {
        if (d.addr != addr) continue;
        switch (d.takes) {
        case Takes::Pointer: g_stand = {true, s16(bus_read_u16(cpu->R[1])), s16(bus_read_u16(cpu->R[1] + 2))}; break;
        case Takes::R3Stack: g_stand = {true, s16(cpu->R[3]), s16(bus_read_u16(sp))}; break;
        case Takes::R2R3: g_stand = {true, s16(cpu->R[2]), s16(cpu->R[3])}; break;
        case Takes::Stack: g_stand = {true, s16(bus_read_u16(sp)), s16(bus_read_u16(sp + 4))}; break;
        }
    }
    return 0;
}

int file_piece(std::uint32_t, int, ArmCpuState* cpu) {
    const std::uint32_t from = cpu->R[14] & ~1u;  // menus file pieces here too
    if (!g_field_now || !g_stand.known || from < 0x08031970 || from >= 0x08032A30) return 0;
    const std::uint32_t n = bus_read_u16(kPieceCount);
    if (n > 127) return 0;
    const std::uint32_t at = kPieces + 8 * n;
    const std::uint16_t attr0 = bus_read_u16(at), attr1 = bus_read_u16(at + 2);
    const objpos::View view = widest_view();
    const std::uint16_t told = objpos::tell(attr0, attr1, g_stand.x, g_stand.y, view);
    bus_write_u16(at + 2, told);
    // The widened picture of the PPU asks place_obj and place_obj_y instead.
    const bool native = !(g_margin_left | g_margin_right | g_margin_top | g_margin_bottom);
    if (native && objpos::ghost(attr0, told, view)) bus_write_u16(at, static_cast<std::uint16_t>(attr0 | objpos::kAway));
    return 0;
}

// Turns the last pieces filed into rotated ones, which need those bits. Where
// what is left cannot tell the place, they are left out.
int pieces_rotate(std::uint32_t, int, ArmCpuState* cpu) {
    const std::uint32_t count = bus_read_u16(kPieceCount), n = bus_read_u16(cpu->R[13]);
    const objpos::View view = widest_view();
    for (std::uint32_t i = count > n ? count - n : 0; i < count && i < 128; ++i) {
        const std::uint32_t at = kPieces + 8 * i;
        const std::uint16_t attr0 = bus_read_u16(at), attr1 = bus_read_u16(at + 2);
        if (!objpos::told(attr0, attr1)) continue;
        const auto size = objpos::size(attr0, attr1);
        const int x = objpos::x(attr1, size.w, view), y = objpos::y(attr0, attr1, size.h, view);
        const bool clear = x >= -136 && x < 376 && y >= -88 && y < 168;
        bus_write_u16(at, static_cast<std::uint16_t>((objpos::away(attr0, attr1) ? attr0 & ~objpos::kAway : attr0) | (clear ? 0u : 0xC000u)));
        bus_write_u16(at + 2, static_cast<std::uint16_t>(attr1 & ~0xE00u));
    }
    return 0;
}

GBA_MOD_CONSTRUCTOR(register_cull_hooks) {
    gba_mod_register_function_entry_plugin(kCullHooks[0], kOverlap, 1, &overlap_view);
    gba_mod_register_function_entry_plugin(kCullHooks[1], kOverlapLooping, 1, &overlap_view);
    for (const Drawer& d : kDrawers) gba_mod_register_function_entry_plugin(d.id, d.addr, 1, &actor_drawn);
    gba_mod_register_function_entry_plugin(kFileHook, kFilePiece, 1, &file_piece);
    gba_mod_register_function_entry_plugin(kRotateHook, kRotatePieces, 1, &pieces_rotate);
}

// BG0 carries text boxes, menus and the cinematic letterbox bars. A bar is a
// row of solid one-colour tiles, so a side margin continues BG0 only where the
// native screen edge shows that colour (side_fill); text boxes (bordered,
// transparent edges) stay put. Above and below the screen BG0 continues only when it covers
// the whole edge row (a bar, or a text box or menu against that edge): those
// rows then take a solid tile of that row, so scenery the box hid natively
// doesn't peek out past it.
std::uint32_t bg0_entry_at(const std::uint8_t* r, int hx, int y) {
    const int cnt = io16(r, 0x08), hofs = io16(r, 0x10) & 0x1FF, vofs = io16(r, 0x12) & 0x1FF;
    return ((cnt >> 8) & 31) * 0x800u + 2u * std::uint32_t((((y + vofs) >> 3) & 31) * 32 + (((hx + hofs) >> 3) & 31));
}

bool solid_tile(const std::uint8_t* r, const std::uint8_t* vram, int hx, int y, std::uint16_t* out) {
    const std::uint32_t at = bg0_entry_at(r, hx, y);
    const std::uint16_t entry = static_cast<std::uint16_t>(vram[at] | (vram[at + 1] << 8));
    const std::uint8_t* tile = vram + ((io16(r, 0x08) >> 2) & 3) * 0x4000u + (entry & 0x3FFu) * 32u;
    const std::uint8_t first = tile[0];
    if ((first & 15) == 0 || (first >> 4) != (first & 15)) return false;
    for (int i = 1; i < 32; ++i)
        if (tile[i] != first) return false;
    *out = entry;
    return true;
}

// BG0's colour (palette bank and index) at native pixel (hx, y); 0 is transparent.
int bg0_color_at(const std::uint8_t* r, const std::uint8_t* vram, int hx, int y) {
    const std::uint32_t at = bg0_entry_at(r, hx, y);
    const std::uint16_t entry = static_cast<std::uint16_t>(vram[at] | (vram[at + 1] << 8));
    int px = (hx + (io16(r, 0x10) & 0x1FF)) & 7, py = (y + (io16(r, 0x12) & 0x1FF)) & 7;
    if (entry & 0x400) px = 7 - px;
    if (entry & 0x800) py = 7 - py;
    const std::uint8_t pair = vram[((io16(r, 0x08) >> 2) & 3) * 0x4000u + (entry & 0x3FFu) * 32u + py * 4 + (px >> 1)];
    const int index = (px & 1) ? pair >> 4 : pair & 15;
    return index ? ((entry >> 12) << 4) | index : 0;
}

// A side margin continues BG0 on native row y when the edge tile is solid, or
// when the edge pixel has the colour of a solid tile further along the row (a
// menu bar whose edge tiles carry a frame line).
bool side_fill(const std::uint8_t* r, const std::uint8_t* vram, int ex, int y, std::uint16_t* out) {
    if (solid_tile(r, vram, ex, y, out)) return true;
    const int color = bg0_color_at(r, vram, ex, y);
    if (!color) return false;
    for (int k = 1; k < 30; ++k) {
        const int hx = ex == 0 ? 8 * k : 239 - 8 * k;
        if (solid_tile(r, vram, hx, y, out) && bg0_color_at(r, vram, hx, y) == color) return true;
    }
    return false;
}

// For the top (y < 0) or bottom edge row: whether BG0 is opaque along all of
// it, and a solid tile on it to continue with. Computed once per frame.
bool covering_edge_row(const std::uint8_t* r, const std::uint8_t* vram, int y, std::uint16_t* fill) {
    struct Edge { std::uint64_t frame = ~std::uint64_t{0}; bool covers = false; std::uint16_t fill = 0; };
    static Edge s_edge[2];
    gba::GbaPpu* ppu = gbarecomp::active_ppu();
    const std::uint64_t frame = ppu ? ppu->frame_count() : 0;
    Edge& e = s_edge[y < 0 ? 0 : 1];
    if (e.frame != frame) {
        e = {frame, false, 0};
        const int ey = y < 0 ? 0 : 159, vofs = io16(r, 0x12) & 0x1FF;
        const std::uint32_t chars = ((io16(r, 0x08) >> 2) & 3) * 0x4000u;
        bool covers = true, found = false;
        for (int hx = 0; hx < 240 && covers; ++hx) {
            const std::uint32_t at = bg0_entry_at(r, hx, ey);
            const std::uint16_t entry = static_cast<std::uint16_t>(vram[at] | (vram[at + 1] << 8));
            int px = (hx + (io16(r, 0x10) & 0x1FF)) & 7, py = (ey + vofs) & 7;
            if (entry & 0x400) px = 7 - px;
            if (entry & 0x800) py = 7 - py;
            const std::uint8_t pair = vram[chars + (entry & 0x3FFu) * 32u + py * 4 + (px >> 1)];
            covers = ((px & 1) ? pair >> 4 : pair & 15) != 0;
            if (covers && !found && (hx & 7) == 0) found = solid_tile(r, vram, hx, ey, &e.fill);
        }
        e.covers = covers && found;
    }
    *fill = e.fill;
    return e.covers;
}

int extend_solid_edge(const std::uint8_t* r, int hx, int y, std::uint16_t* out) {
    gba::GbaBus* bus = gbarecomp::active_bus();
    if (!bus) return gba::kWsTilemapUnavailable;
    const std::uint8_t* vram = bus->vram_ptr();
    const int cnt = io16(r, 0x08);
    if ((cnt >> 14) != 0 || (cnt & 0x80)) return gba::kWsTilemapUnavailable;
    const int ex = std::clamp(hx, 0, 239), ey = std::clamp(y, 0, 159);
    if (y < 0 || y >= 160) {
        std::uint16_t fill;
        if (!covering_edge_row(r, vram, y, &fill)) {
            // A window against the edge continues past it (window_columns).
            const std::int32_t e = hx >= 0 && hx < 240 ? window_entry(r, vram, hx, y) : -1;
            if (e < 0) return gba::kWsTilemapUnavailable;
            *out = static_cast<std::uint16_t>(e);
            return gba::kWsTilemapReplace;
        }
        if (hx >= 0 && hx < 240) {
            *out = fill;
            return gba::kWsTilemapReplace;
        }
    }
    return side_fill(r, vram, ex, ey, out) ? gba::kWsTilemapReplace : gba::kWsTilemapUnavailable;
}

// Battles: BG2/BG3 are tiling background patterns (with per-line distortion),
// so the 256px ring's wrap is their true continuation; BG0/BG1 are the text
// box and HUD and never extend. WIN0 hides the background behind the text and
// HUD rows natively, so margins follow the same rows.
bool battle_layout(const std::uint8_t* r) {
    const int dispcnt = io16(r, 0);
    if ((dispcnt & 7) != 0 || (dispcnt & 0x0C00) != 0x0C00) return false;
    return ((io16(r, 0x0C) >> 8) & 31) == 29 && ((io16(r, 0x0E) >> 8) & 31) == 28 &&
           (io16(r, 0x0C) >> 14) == 0 && (io16(r, 0x0E) >> 14) == 0;
}

int provide_battle(const std::uint8_t* r, int bg, int y) {
    if (bg != 2 && bg != 3) return gba::kWsTilemapUnavailable;
    const int dispcnt = io16(r, 0);
    const int mode = g_black_bars_mode.load(std::memory_order_relaxed);
    if (mode && (dispcnt & 0x2000)) {  // WIN0 spans the native width; extend it across the margins
        const int v = io16(r, 0x44);
        int top = v >> 8, bottom = v & 0xFF;
        if (mode == 1 && top < bottom && bottom <= 160) {
            top = top * 40 / 100;
            bottom = 160 - (160 - bottom) * 40 / 100;
        }
        const bool inside = top <= bottom ? (y >= top && y < bottom) : (y >= top || y < bottom);
        const int mask = inside ? io16(r, 0x48) : io16(r, 0x4A);
        if (!(mask & (1 << bg))) return gba::kWsTilemapUnavailable;
    }
    return gba::kWsTilemapKeepWrapped;
}

// Weather on BG1 is alpha-blended over the scenery. When it is a detached
// layer exactly 256px wide (the rain of map 11) the BG ring holds all of it, so
// the ring's wrap is its true continuation even where the model can't match it
// (rain moves on its own). Anything else BG1 shows that the model can't explain
// (a text box) stays blank.
bool blended_overlay(const std::uint8_t* r) {
    const int bldcnt = io16(r, 0x50);
    return ((bldcnt >> 6) & 3) == 1 && (bldcnt & 0x02);
}

// What a margin pixel of one field layer shows, from that row's cameras.
struct RowView {
    std::uint32_t frame = ~0u;
    std::uint32_t gen = 0;
    int y = 0;
    bool hidden[4] = {};                   // per BG, outside every window it shows in
    int black_left = 0, black_right = 0;   // margin columns the centring black covers
    int room_cx[4] = {}, room_cy[4] = {};  // per BG, the camera its rooms are measured in
    int org_x[4] = {}, org_y[4] = {};      // per BG, the world position of its top-left
};

int provide_field(const std::uint8_t* r, const RowView& v, int bg, int hx, int y, std::uint16_t* out) {
    if (bg == 0) return extend_solid_edge(r, hx, y, out);
    if (bg == 1 && !g.bg_ok[1] && g.detached[0] && g.lw[0] == 16 && blended_overlay(r))
        return gba::kWsTilemapKeepWrapped;
    if (!g.bg_ok[bg]) return gba::kWsTilemapUnavailable;
    // The void, another room or past the map shows what the game puts in an
    // empty cell: entry 0, the layer's tile 0 (usually clear, a dark fill in
    // some caves and buildings), so the margins match the void on screen.
    *out = 0;
    if (!g.detached[bg - 1] && !in_room(v.room_cx[bg], v.room_cy[bg], hx, y)) return gba::kWsTilemapReplace;
    const int e = entry_at(g, bg - 1, (v.org_x[bg] + hx) >> 3, (v.org_y[bg] + y) >> 3);
    if (e > 0) *out = static_cast<std::uint16_t>(e);
    return gba::kWsTilemapReplace;
}

// The PPU asks for every margin pixel of every layer, a row at a time. Along a
// row the cameras are fixed, and the answer changes only where the pixel enters
// another 8px tile of the layer or another 16px room cell (in_room depends on
// nothing else once the row is fixed), so both are kept.
int provide(int bg, int hx, int y, std::uint16_t* out) {
    if (!g_field_now) {
        const std::uint8_t* r = g_battle_now ? io() : nullptr;
        return r ? provide_battle(r, bg, y) : gba::kWsTilemapUnavailable;
    }
    if (bg > 3) return gba::kWsTilemapUnavailable;
    static RowView s_row;
    if (s_row.frame != g_frame || s_row.gen != g_field_gen || s_row.y != y) {
        const std::uint8_t* r = io();
        if (!r) return gba::kWsTilemapUnavailable;
        s_row.frame = g_frame;
        s_row.gen = g_field_gen;
        s_row.y = y;
        for (int b = 0; b <= 3; ++b) s_row.hidden[b] = hidden_outside_windows(r, 1 << b);
        int cx, cy;
        camera(r, scenery_bg(g, r), &cx, &cy);
        const int black = black_width(cx, cy, y);
        s_row.black_left = -g_margin_left + black;
        s_row.black_right = 240 + g_margin_right - black;
        for (int b = 1; b <= 3; ++b) {
            camera(r, g.detached[b - 1] ? scenery_bg(g, r) : b, &s_row.room_cx[b], &s_row.room_cy[b]);  // rooms are in scenery coordinates
            origin(g, r, b, &s_row.org_x[b], &s_row.org_y[b]);
        }
    }
    if (s_row.hidden[bg]) return gba::kWsTilemapUnavailable;
    // The centring black voids the scenery, as in provide_field; a detached
    // layer (a sky, a backdrop, a cave's dark fill) goes on regardless of rooms.
    if ((bg == 0 || !g.detached[bg - 1]) && (hx < s_row.black_left || hx >= s_row.black_right)) {
        if (bg == 0 || !g.bg_ok[bg]) return gba::kWsTilemapUnavailable;
        *out = 0;
        return gba::kWsTilemapReplace;
    }
    // BG0 answers per side (and, above and below the screen, once for the rest).
    const int cell = bg == 0 ? (hx < 0 ? -1 : hx >= 240 ? -2 : -3) : (s_row.room_cx[bg] + hx) >> 4;
    // Above and below the screen BG0's native columns are answered per pixel:
    // a window continues only under its own opaque edge pixels.
    const int tile = bg == 0 ? (cell == -3 && (y < 0 || y >= 160) ? hx : 0) : (s_row.org_x[bg] + hx) >> 3;
    struct Memo {
        std::uint32_t frame = ~0u;
        std::uint32_t gen = 0;
        int y = 0, cell = 0, tile = 0, action = 0;
        std::uint16_t entry = 0;
    };
    static Memo s_memo[4];
    Memo& m = s_memo[bg];
    if (m.frame != g_frame || m.gen != g_field_gen || m.y != y || m.cell != cell || m.tile != tile) {
        const std::uint8_t* r = io();
        if (!r) return gba::kWsTilemapUnavailable;
        m = {g_frame, g_field_gen, y, cell, tile, 0, 0};
        m.action = provide_field(r, s_row, bg, hx, y, &m.entry);
    }
    *out = m.entry;
    return m.action;
}

void frame_start();

}  // namespace

void install() {
    gba::g_ws_tilemap_provider = &provide;
    gba::g_ws_obj_attr_x_provider = &place_obj;
    gba::g_ws_obj_attr_y_provider = &place_obj_y;
    gba::g_ws_authored_margin_layers = 1;
    gba::g_ws_pillarbox = 1;  // until the field validates
    gba::g_ws_frame_start = &frame_start;
}

namespace {
// The game's camera stops at the map's edges with the native 240x160 inside the
// map. The widened view stops there too: near an edge the native picture slides
// towards it inside the canvas instead of the margins showing the void past the
// map (which then took matching black on the other side, a black frame in the
// corners). A map narrower than the canvas shows whole, centred, with the same
// black on both sides. Looping maps, battles and other screens keep it centred.
void place_native_view(gba::GbaPpu* ppu) {
    const int spare_x = static_cast<int>(ppu->render_width()) - 240;
    const int spare_y = static_cast<int>(ppu->render_height()) - 160;
    int left = static_cast<int>(ppu->view_extra_left()), top = static_cast<int>(ppu->view_extra_top());
    const std::uint8_t* r = io();
    const bool placed = g_field_now && r;
    if (placed) {
        int cx, cy;
        camera(r, scenery_bg(g, r), &cx, &cy);
        const int loops = ew8(kMapLoops), map_w = 16 * g.width, map_h = 16 * g.height;
        if (!(loops & 0x20) && map_w >= 240 + spare_x) left = std::clamp(left, cx + 240 + spare_x - map_w, cx);
        else if (!(loops & 0x20) && map_w > 240) left = cx + (240 + spare_x - map_w) / 2;
        if (!(loops & 0x10) && map_h >= 160 + spare_y) top = std::clamp(top, cy + 160 + spare_y - map_h, cy);
        else if (!(loops & 0x10) && map_h > 160) top = cy + (160 + spare_y - map_h) / 2;
        left = std::clamp(left, 0, spare_x);
        top = std::clamp(top, 0, spare_y);
    }
    gba::g_ws_native_view_left = placed ? left : -1;
    gba::g_ws_native_view_top = placed ? top : -1;
    g_margin_left = left;
    g_margin_right = spare_x - left;
    g_margin_top = top;
    g_margin_bottom = spare_y - top;
}

// Each rendered frame: what it shows is settled by now (the game wrote its
// scroll during vblank), so the placement matches the scroll it renders with.
// Whether it is the validated field, a battle or neither is read from its own
// registers, so a switch (a battle starting) takes effect on its first frame
// rather than at the next field check.
void frame_start() {
    ++g_frame;
    const std::uint8_t* r = io();
    g_field_now = g.ok && r && field_layout(r);
    g_battle_now = !g_field_now && r && battle_layout(r);
    g_m3_battle_no_bars = g_battle_now && black_bars_mode() == 0;
    gba::g_ws_pillarbox = g_field_now || g_battle_now ? 0 : 1;
    if (gba::GbaPpu* ppu = gbarecomp::active_ppu()) place_native_view(ppu);
    g_sliding_count = 0;
    gba::g_ws_bg_xy_provider = nullptr;
    gba::GbaBus* bus = gbarecomp::active_bus();
    if (!g_field_now || !r || !bus || !g_margin_bottom || !(io16(r, 0) & 0x100)) return;
    const int cnt = io16(r, 0x08);
    if ((cnt >> 14) != 0 || (cnt & 0x80)) return;
    const std::uint8_t* vram = bus->vram_ptr();
    for (int x = 0; x < 240 && g_sliding_count < 8;) {
        if (!bg0_color_at(r, vram, x, 159)) { ++x; continue; }
        const int left = x;
        while (x < 240 && bg0_color_at(r, vram, x, 159)) ++x;
        const int right = x - 1;
        if (right - left < 23 || right - left > 100) continue;
        // The window's top, scanning up its middle column.
        int top = 159;
        const int middle = (left + right) / 2;
        while (top > 96 && bg0_color_at(r, vram, middle, top - 1)) --top;
        g_sliding[g_sliding_count++] = {left, right, top, g_margin_bottom};
    }
    bool moving = false;
    for (int i = 0; i < g_sliding_count; ++i) moving |= g_sliding[i].offset != 0;
    if (moving) {
        gba::g_ws_bg_xy_provider_layers = 1;
        gba::g_ws_bg_xy_provider = &slide_bg;
    }
}

// A layer is detached when its size or looping differs from the scenery's: a
// sky on layer 0, a parallax backdrop or a narrower layer on 1 or 2 (for those
// only widths compare: the scenery's height comes from its buffer size).
void set_detached(Field& f) {
    for (int L = 0; L < 3; ++L)
        f.detached[L] = f.layer[L] && (f.loop_x[L] || f.loop_y[L] || f.lw[L] != f.width || (L == 0 && f.lh[L] != f.height));
}
}  // namespace

// After a state load (the suspend state on launch, a save slot) the PPU seeds
// only the native centre from the snapshot, and the frames shown until the
// next full render kept black margins: they popped in two frames late.
// Validate the field now and render the whole frame, margins included.
void state_loaded() {
    ++g_field_gen;
    g_state_loaded = true;
    tick();
    gba::GbaPpu* ppu = gbarecomp::active_ppu();
    gba::GbaBus* bus = gbarecomp::active_bus();
    const std::uint8_t* r = io();
    if (!ppu || !bus || !r || ppu->render_width() <= 240 || !g.ok) return;
    frame_start();
    ppu->latch_framebuffer(io16(r, 0), r, bus->vram_ptr(), bus->oam_ptr(), bus->pal_ptr());
}

int black_bars_mode() { return g_black_bars_mode.load(std::memory_order_relaxed); }
void set_cull_reach(int left, int right, int up, int down) {
    g_cull_reach = {std::max(left, 0), std::max(right, 0), std::max(up, 0), std::max(down, 0)};
}

void set_black_bars_mode(int mode) {
    g_black_bars_mode.store(std::clamp(mode, 0, 2), std::memory_order_relaxed);
}

bool in_field() {
    const auto* ppu = gbarecomp::active_ppu();
    if (!ppu) return false;
    if (ppu->render_width() > 240) return g_field_now || g_battle_now;
    // Native 3:2 does not run frame_start, but zoom still needs to detect entry.
    const auto* r = io();
    return r && (battle_layout(r) || (field_layout(r) && in_ewram(ew32(kTileDataPtr))));
}

void tick() {
    // Only for a widened view; at 240px the PPU path stays untouched. run_game()
    // clears every widescreen hook at startup, so (re)install from here.
    gba::GbaPpu* ppu = gbarecomp::active_ppu();
    if (!ppu) return;
    if (ppu->render_width() <= 240) {
        const auto* r = io();
        g_m3_battle_no_bars = r && battle_layout(r) && black_bars_mode() == 0;
        if (gba::g_ws_tilemap_provider == &provide) {
            // Zoom can switch back to native mid-session. Do not leave the old
            // widened sprite culling or window offsets active in a menu.
            g_field_now = g_battle_now = false;
            g_sliding_count = 0;
            gba::g_ws_bg_xy_provider = nullptr;
            gba::g_ws_native_view_left = gba::g_ws_native_view_top = -1;
        }
        return;
    }
    if (gba::g_ws_tilemap_provider != &provide) install();
    // Hooks start disabled and a launch disables them again; at 240px they stay off.
    const auto enable = [](const char* id) {
        if (!gba_mod_function_hook_enabled(id)) gba_mod_set_function_hook_enabled(id, 1);
    };
    for (const char* id : kCullHooks) enable(id);
    for (const Drawer& d : kDrawers) enable(d.id);
    enable(kFileHook);
    enable(kRotateHook);
    // Checked every third frame; for half a second after a map change (or a
    // state load) every frame, so a map entered through a fade has its
    // margins as it fades in.
    static int s_map = -1, s_fast = 0, s_skip = 0;
    if (const int map = ew16(kMapId); map != s_map || g_state_loaded) s_map = map, s_fast = 30;
    g_state_loaded = false;
    if (s_fast > 0) {
        --s_fast;
    } else if (s_skip > 0) {
        --s_skip;
        return;
    }
    s_skip = 2;
    gba::GbaBus* bus = gbarecomp::active_bus();
    const std::uint8_t* r = io();
    if (!bus || !r) return;
    const std::uint8_t* vram = bus->vram_ptr();

    Field f;
    f.map = ew16(kMapId);
    for (int L = 0; L < 3; ++L) f.layer[L] = ew32(kLayerPtrs + 4u * L), f.on[L] = io16(r, 0) & (0x200 << L);
    f.tiles = ew32(kTileDataPtr);
    for (int L = 0; L < 3; ++L) {
        const int info = ew8(kLayerInfo + 4u * L), loops = L == 0 ? ew8(kMapLoops) : 0;  // a looping map loops layer 0's own way
        const bool own_loop = ew8(kLayerScroll + 0x38u * L + 0x35) & 0x10;
        f.lw[L] = 16 * ((info & 7) + 1);
        f.lh[L] = 16 * (((info >> 3) & 7) + 1);
        f.loop_x[L] = (info >> 6) == 3 || own_loop || (loops & 0x20);
        f.loop_y[L] = (ew8(kLayerInfo + 4u * L + 1) & 3) == 3 || own_loop || (loops & 0x10);
    }
    // Layers are consecutive equal-size buffers; a map may leave layer 0 out (null).
    int cells = 0;
    for (int L = 0; L < 2; ++L)
        if (f.layer[L] && f.layer[L + 1] > f.layer[L]) cells = static_cast<int>((f.layer[L + 1] - f.layer[L]) / 2);
    const bool sane = field_layout(r) && in_ewram(f.layer[1]) && in_ewram(f.layer[2]) &&
                      (!f.layer[0] || in_ewram(f.layer[0])) && in_ewram(f.tiles) && cells > 0;
    bool ok = false;
    if (sane) {
        int samples = 0;
        const bool same = g.width && g.map == f.map && g.layer[0] == f.layer[0] && g.layer[1] == f.layer[1];
        if (same) {  // keep the known width while it still reproduces the screen
            f.width = g.width;
            f.height = g.height;
            set_detached(f);
            ok = score(f, r, vram, 0.85, &samples) && samples >= 60;
        }
        // New map (or lost it): find the width that reproduces the screen. The
        // layers' own sizes come first: a screen of one repeated tile (a dark
        // cave) also matches narrower widths, which then cut the map short.
        auto try_width = [&](int w) {
            if (ok || w < 8 || cells % w) return;
            Field t = f;
            t.width = w;
            t.height = cells / w;
            set_detached(t);
            if (t.detached[1] && t.detached[2]) return;  // no scenery at this width
            if (score(t, r, vram, 0.9, &samples) && samples >= 150) f = t, ok = true;
        };
        for (int L : {1, 2, 0}) try_width(f.lw[L]);
        for (int w = 8; w <= 256; ++w) try_width(w);
    }
    // A validated field can fail one check mid-scroll; keep it for a couple of
    // ticks so the margins don't flash black, but still drop it on a real change.
    const bool same_field = g.ok && g.map == f.map && g.layer[0] == f.layer[0] && g.layer[1] == f.layer[1];
    if (ok) {
        g_misses = 0;
    } else if (sane && same_field && ++g_misses < 3) {
        f = g;
        ok = true;
    }
    f.ok = ok;
    if (!ok) f.width = f.height = 0;
    static bool s_sane = false;
    if (ok != g.ok || f.map != g.map || f.width != g.width || sane != s_sane)
        SDL_Log("m3-widescreen: map %d field=%d sane=%d width=%d layers %s%dx%d %s%dx%d %s%dx%d dispcnt=%04x bgcnt=%04x,%04x,%04x",
                f.map, ok, sane, f.width, f.detached[0] ? "detached " : "", f.lw[0], f.lh[0], f.detached[1] ? "detached " : "",
                f.lw[1], f.lh[1], f.detached[2] ? "detached " : "", f.lw[2], f.lh[2], io16(r, 0), io16(r, 0x0A), io16(r, 0x0C),
                io16(r, 0x0E));
    s_sane = sane;
    // Only a change invalidates the caches keyed on it (black_width spans frames).
    if (!same_field_model(f, g)) ++g_field_gen;
    g = f;
}

}  // namespace m3widescreen
