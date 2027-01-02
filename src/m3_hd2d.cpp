#include "m3_hd2d.h"
#include "m3_bonus.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <map>
#include <optional>
#include <memory>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "gba_bus.h"
#include "gba_ppu.h"
#include "host_window.h"
#include "m3_ease.h"
#include "runtime_bus_bridge.h"
#include "m3_chapter.h"
#include "m3_effects.h"
#include "m3_extras.h"
#include "m3_page.h"
#include "m3_photo.h"
#include "m3_smooth.h"
#include "m3_switch.h"
#include "m3_widescreen.h"
#include "hd2d/scene.hpp"
#include "hd2d/gpu3d.hpp"
#include "hd2d/heard.hpp"
#include "hd2d/battle.hpp"
#include "hd2d/swirl.hpp"
#include "hd2d/page.hpp"
#include "hd2d/plate.hpp"
#include "hd2d/making.hpp"

namespace m3hd2d {
namespace {
struct Renderer {
    Cartridge cart;
    FieldFrame input;
    Scene scene;
    gpu3d::Renderer gpu;
    BattleStage battle;
    Swirl swirl;
    MenuPage page;
    Sheet sheet;                 // its windows and letters, or those of the saved games
    Plate plate;
    Making making;
    int kept_map = -1;      // where the last clean field picture was taken
    bool page_open = false;
    int page_map = -1;
    // What the menu pages stand before: the last picture of the place that was not fading and had no speech over it.
    std::shared_ptr<const Image> backdrop;
    int backdrop_map = -1;
    float backdrop_light = 0;
    std::uint64_t backdrop_frame = 0;
    void keep(const FieldFrame& f, const std::shared_ptr<const Image>& shown, int map, std::uint64_t frame) {
        swirl.keep(f, scene, shown);
        kept_map = map;
        float light = 0;
        for (std::size_t i = 0; i < f.screen.pixel.size(); i += 7) light += Swirl::gray(f.screen.pixel[i]);
        const bool settled = !scene.dialog && (light >= .9f * backdrop_light || frame - backdrop_frame > 90);
        if (backdrop && map == backdrop_map && !settled) return;
        backdrop = swirl.field;
        backdrop_map = map;
        backdrop_light = light;
        backdrop_frame = frame;
    }
    // Finished field pictures. One is free again once neither the display, the
    // menus nor the sweep into a fight hold it.
    std::array<std::vector<std::uint8_t>, 5> guest;  // what `input` looks at
    using Picture = std::shared_ptr<Image>;
    std::vector<Picture> pictures;
    Picture output, middle, latest;            // the frame, a moment before it, and whichever was drawn last
    Picture dark;                              // a black one
    std::vector<Color> fight_middle;           // a moment before the frame of a fight
    bool argb = false;                         // the last picture handed out is one of these, not RGB24
    Picture take() {
        auto free = std::find_if(pictures.begin(), pictures.end(), [](const Picture& p) { return p.use_count() == 1; });
        if (free == pictures.end()) free = pictures.insert(free, std::make_shared<Image>());
        auto& s = scene.frame;
        if ((*free)->w != s.w || (*free)->h != s.h) **free = Image(s.w, s.h);
        (*free)->pixel.swap(s.pixel);
        return *free;
    }
    const std::uint8_t* show(const std::vector<Color>& pixel) {
        argb = true;
        return reinterpret_cast<const std::uint8_t*>(pixel.data());
    }
    const std::uint8_t* show(const Picture& p) { return show(p->pixel); }
    int held = 0;                              // frames the last field picture has stood in for a new one
    bool between_shown = false;                // since the last frame
    bool field_shown = false;                  // the last picture was the field
    // What the player has switched on, before anything is drawn.
    void choose(const FieldFrame& f) {
        static const char* as = std::getenv("M3_CHAPTER");  // test aid
        scene.watery = m3extras::get(m3extras::kWater) != 0;
        scene.keyed = m3extras::get(m3extras::kScenes) != 0;
        scene.timed = m3extras::get(m3extras::kTimes) != 0;
        scene.airy = m3extras::get(m3extras::kWeather) != 0;
        scene.windy = m3extras::get(m3extras::kWind) != 0;
        scene.textSize = m3extras::get(m3extras::kTextSize);
        const auto& v = m3photo::view();
        if (v.on) scene.shot = {true, v.words, v.x, v.y, v.near_by, &m3photo::soften};
        else scene.shot = {};
        scene.chapter = as ? std::atoi(as) : m3chapter::at([&](std::uint32_t at) { return f.ram.get(at); }).chapter;
    }
    // The player chose another look: what was built for the last one is built again.
    void restyle() {
        look::letters = m3extras::get(m3extras::kLetters);
        look::stage = m3extras::get(m3extras::kStage);
        look::figures = m3extras::get(m3extras::kFigures);
        if (look::chosen.exchange(m3extras::get(m3extras::kLook)) == m3extras::get(m3extras::kLook)) return;
        if (loading.valid()) stale.push_back(std::move(loading));
        arrived.reset();
        loading_map = vetted = -1;
        scene.stage.id = -1;
        plate.restyle();
    }
    heard::Sounds sounds;
    void listen() {
        std::vector<std::array<float, 2>> fires;
        if (heard::burning(scene.stage.id))
            for (const auto& a : scene.actors)
                if (heard::fiery(a.art)) fires.push_back({a.left + a.art.w * .5f, float(a.foot)});
        if (m3page::shown()) m3ambience::hear({});  // the game is only a backdrop
        else m3ambience::hear(sounds.at(scene.stage, scene.cx, scene.cy, fires));
    }
    bool fight_shown = false;                  // or the stage of a fight
    bool trace = std::getenv("M3_HD2D_TRACE") != nullptr;
    int last_map = -1;
    bool last_hd = false;
    struct Prepared {
        Stage stage;
        Image panorama, valleyImg;
        std::vector<int> shore;
        int skyLight = -1;
        gpu3d::Ready gpu;
    };
    // One job at a time. The future is destroyed before the immutable ROM.
    std::future<Prepared> loading;
    std::unique_ptr<Prepared> arrived;  // built, and on its way to the graphics card
    int loading_map = -1;

    Renderer(const std::uint8_t* rom, std::size_t size)
        : cart(rom, size) {}

    // Story events edit the map in RAM, and layer 0 can turn from scenery into
    // an effect. Once such a change settles, rebuild off the game thread.
    std::uint64_t seen_key = 0;
    int seen_frames = 0;
    std::array<Color, 256> seen_palette{};
    // Test aid: rebuild at once, for runs that draw a single frame.
    bool sync = std::getenv("M3_HD2D_SYNC") != nullptr;
    // Flames, sparks and water that the game animates by exchanging cells are no change of the
    // map: a cell that keeps turning over stays as it was built, and is painted as it is now.
    struct Restless {
        int map = -1, built_for = -1, frame = 0;
        std::array<Bytes, 3> built, next, last;      // the cells of the map shown, of the one on its way, and of the last frame
        std::array<std::vector<std::uint8_t>, 3> turns;
        std::array<std::vector<int>, 3> when;
        Cartridge::Painter painter;
    } restless;
    void calm(LiveMap& live) {
        auto& r = restless;
        const int map = scene.stage.id;
        if (r.map != map) {
            r.map = map;
            for (int l = 0; l < 3; ++l) r.last[l].clear(), r.turns[l].clear(), r.when[l].clear();
        }
        ++r.frame;
        scene.flips.clear();
        const auto now = live.cells;
        std::vector<std::array<int, 2>> places;
        for (int l = 0; l < 3; ++l) {
            const auto& cells = now[l];
            const size_t n = cells.size() / 2;
            if (r.turns[l].size() != n) r.turns[l].assign(n, 0), r.when[l].assign(n, 0);
            else if (r.last[l].size() == cells.size() && r.last[l] != cells)
                for (size_t i = 0; i < n; ++i) {
                    if (cells[2 * i] == r.last[l][2 * i] && cells[2 * i + 1] == r.last[l][2 * i + 1]) continue;
                    auto& turns = r.turns[l][i];
                    if (turns < 3) turns = r.frame - r.when[l][i] > 90 ? 1 : turns + 1;
                    r.when[l][i] = r.frame;
                }
            r.last[l] = cells;
            if (r.built_for != map || r.built[l].size() != cells.size()) continue;
            for (size_t i = 0; i < n; ++i) {
                if (r.turns[l][i] < 3 || (cells[2 * i] == r.built[l][2 * i] && cells[2 * i + 1] == r.built[l][2 * i + 1])) continue;
                live.cells[l][2 * i] = r.built[l][2 * i];
                live.cells[l][2 * i + 1] = r.built[l][2 * i + 1];
                if (r.painter.id != map) r.painter.open(cart, map);
                if (l || !live.veil) places.push_back({int(i) % r.painter.across(l), int(i) / r.painter.across(l)});
            }
        }
        std::sort(places.begin(), places.end());
        places.erase(std::unique(places.begin(), places.end()), places.end());
        for (auto [x, y] : places)
            scene.flips.push_back({scene.stage.margin + 16 * x, 16 * y, r.painter.cell(now, x, y, live.veil, scene.stage.tones)});
    }
    // The colors on the display, or the brighter ones a fade is on its way to.
    // Unless the display shows them darkened, all by the same share, these are left from another place.
    std::array<Color, 256> goal(const std::array<Color, 256>& now) const {
        auto then = now;
        double have = 0, want = 1, off = 0;
        for (int i = 16; i < 256; ++i) {
            then[i] = gba_scene::expandBgr555(std::uint16_t(input.ram.u16(0xf088 + 2 * i)));
            for (int s : {0, 8, 16}) have += now[i] >> s & 255, want += then[i] >> s & 255;
        }
        const double share = have / want;
        for (int i = 16; i < 256; ++i) for (int s : {0, 8, 16}) off += std::abs((now[i] >> s & 255) - share * (then[i] >> s & 255));
        return share > .15 && share < 1 && off < .2 * have ? then : now;
    }
    // For how many frames the map has been as bright as it is. While a fade runs, step by step, its
    // colors are nobody's; those of moving water rise and fall and leave the whole as it was.
    std::array<Color, 256> lit{};
    int steady = 0;
    void watch(const std::array<Color, 256>& now) {
        double all = 1, change = 0;
        for (int i = 1; i < 256; ++i) {
            const double w = scene.stage.usage[i];
            all += w;
            for (int s : {0, 8, 16}) change += w * (int(now[i] >> s & 255) - int(lit[i] >> s & 255));
        }
        steady = std::abs(change) > .5 * all ? 0 : steady + 1;
        lit = now;
    }
    bool edited(LiveMap& live) {
        if (sideOn(scene.stage.id)) return false;  // drawn from its separate layers
        if (!(input.io.u16(0) & 0xf00)) return false;  // the screen is off, which says nothing about a layer
        if (!Scene::readMap(input.ram, live.cells)) return false;
        // A mirror's glass stays glass while a fade borrows the blending.
        live.veil = live.cells[0].size() && (Scene::veiled(input) || (scene.stage.room && scene.stage.veil.w));
        if (!(input.io.u16(0) & 0x400)) live.cells[1].clear();  // the game hides this layer
        if (!(input.io.u16(0) & 0x200)) live.cells[0].clear(), live.veil = false;  // nor does it show this one
        calm(live);
        const auto key = LiveMap::key(live.cells, live.veil);
        std::array<Color, 256> palette{};
        for (int i = 0; i < 256; ++i) palette[i] = gba_scene::expandBgr555(std::uint16_t(input.pal.u16(2 * i)));
        // Props are found by their cartridge colors, so a field that has any
        // keeps those and follows the palette through Scene::tint instead.
        // The black between two places is not a color of the map.
        const bool dark = std::none_of(palette.begin(), palette.end(), [](Color c) { return ((c >> 16 & 255) | (c >> 8 & 255) | (c & 255)) > 80; });
        // Nor are those of the sweep into a fight, which drains the map under blended panes.
        const bool sweeping = (input.io.u16(0) & 0x100) && (input.io.u16(0x50) & 0xc1) == 0x41;
        watch(palette);
        const bool repaint = steady >= 8 && !dark && !sweeping && scene.stage.scenery.empty() && !scene.stage.illustrated && scene.repainted(palette) >= .2f && !scene.washed(palette) &&
            // Halfway through a fade, or out of plain gray, colors are not yet their own.
            scene.target(input, palette) == palette && scene.variety(palette) > .3 * scene.variety(scene.stage.palette);
        live.palette = palette;
        live.goal = goal(palette);
        live.repaint = repaint;
        const auto late = LiveMap::filled(scene.stage.palette, scene.stage.usage, live.goal);
        if (key == scene.stage.key && !repaint && std::none_of(late.begin(), late.end(), [](bool b) { return b; })) return seen_frames = std::min(seen_frames, 0), false;
        int moving = 0;
        if (repaint) for (int i = 0; i < 256; ++i) moving += scene.stage.usage[i] && Scene::differs(palette[i], seen_palette[i]);
        seen_palette = palette;
        if ((!sync && key != seen_key) || moving > 24)
            return seen_key = key, seen_frames = std::min(seen_frames, 0), false;
        return ++seen_frames >= 4 || sync;
    }

    // The file menu has the maps of both saves at hand. The first one is the map
    // the player most likely goes on with. 0 when the game shows anything else.
    // Not before the title is over: its picture takes a map's place on the graphics card.
    bool title_seen = false, titled = false;
    int saved_map() const {
        constexpr int kSaves = 0x50c0, kMark = 0x334d, kEach = 0x64;
        if (!titled || input.ram.u16(0xc3ac) || input.ram.u16(kSaves + 2) != kMark) return 0;
        const int first = input.ram.u16(kSaves + 0x12);
        return first ? first : input.ram.u16(kSaves + 0x12 + kEach);
    }
    // The story may change a map in the dark before it shows. Then the map as the game
    // holds it is built, and only that one is seen. Returns whether to wait for it.
    int vetted = -1;                // the map this was asked of
    bool revised = false;           // the changed one is on its way
    std::uint64_t vet_key = 0;
    std::vector<std::future<Prepared>> stale;  // builds nobody waits for any more
    bool vet(int map, bool visible) {
        std::erase_if(stale, [](auto& f) { return f.wait_for(std::chrono::seconds(0)) == std::future_status::ready; });
        if (map <= 0 || map >= 1000 || sync) return false;
        if (map == vetted) return revised = revised && (loading.valid() ? loading_map == map : arrived && arrived->stage.id == map);
        revised = false;
        if (!visible) return false;
        LiveMap live;
        if (last_map < 0 || sideOn(map) || !Scene::readMap(input.ram, live.cells)) return vetted = map, false;
        live.veil = live.cells[0].size() && (Scene::veiled(input) || topLayer(map) == Top::glass);
        if (!(input.io.u16(0) & 0x400)) live.cells[1].clear();
        if (!(input.io.u16(0) & 0x200)) live.cells[0].clear(), live.veil = false;
        if (live.cells[2].empty()) return vetted = map, false;
        const auto now = LiveMap::key(live.cells, live.veil), key = now == cart.key(map) ? 0 : now;
        // What is at hand or on its way may be this very version: the stored one, or the one seen here last.
        const bool coming = loading.valid() ? loading_map == map : arrived && arrived->stage.id == map;
        for (int i = 0; i < 256; ++i) live.goal[i] = gba_scene::expandBgr555(std::uint16_t(input.pal.u16(2 * i)));
        live.goal = goal(live.goal);
        if (!key) known.erase(map);
        if (coming ? loading_key == key : scene.stage.id == map ? stage_key == key : !key)
            return vetted = map, revised = coming && key;
        if (std::exchange(vet_key, now) != now) return true;  // perhaps it is not all there yet
        vetted = map;
        if (trace) std::fprintf(stderr, "[mother3:hd2d] map %d is not as %s, building the game's own\n", map, known.count(map) ? "before" : "stored");
        if (loading.valid()) stale.push_back(std::move(loading));
        arrived.reset();
        if (key) known[map] = {key, live};
        try { launch(map, key ? std::optional<LiveMap>(std::move(live)) : std::nullopt, key); }
        catch (const std::system_error&) { loading_map = -1; return false; }
        return revised = true;
    }
    std::uint64_t loading_key = 0, stage_key = 0;  // which version of its map: 0 the stored one
    std::map<int, std::pair<std::uint64_t, LiveMap>> known;  // the maps the story changed, as last seen
    void launch(int map, std::optional<LiveMap> live, std::uint64_t key) {
        loading_map = map;
        loading_key = key;
        restless.next = live ? live->cells : cart.stored(map);
        seen_frames = -600;  // a map that cannot be rebuilt is not retried every frame
        const bool needSky = (map == 14 || map == 21) && scene.skyLight != scene.light;
        loading = std::async(std::launch::async, [this, map, light = scene.light, needSky, res = scene.res, live = std::move(live)] {
            Prepared out;
            try {
                out.stage.build(map, cart.field(map, 0, live ? &*live : nullptr), light);
                out.gpu = gpu3d::Ready(out.stage, light);
                if (out.stage.relief.w) out.stage.relief.prepare((map == 21 ? 2 : 3) * res);
                if (needSky) {
                    out.panorama = ridge::landscape(light);
                    out.valleyImg = ridge::valley(light);
                    out.shore.resize(out.panorama.w);
                    for (int u = 0; u < out.panorama.w; ++u)
                        out.shore[u] = int(14 * std::sin(.018f * u) + 7 * std::sin(.036f * u));
                    out.skyLight = light;
                }
            } catch (const std::exception&) {
                return Prepared{};
            }
            return out;
        });
    }
    // The map on the display is still on its way.
    bool waiting(int map) const {
        if (revised && map == vetted) return true;
        return scene.stage.id != map && (loading.valid() ? loading_map == map : arrived && arrived->stage.id == map);
    }

    void prepare(int map, bool displaying, bool visible, bool ahead = false) {
        if (map <= 0 || map >= 1000 || (ahead && map == scene.stage.id)) return;
        if (sync && displaying && map != scene.stage.id) scene.stage.build(map, cart.field(map), scene.light), restless.built = cart.stored(map), restless.built_for = map, scene.flips.clear();
        LiveMap live;
        const bool rebuild = map == scene.stage.id;
        if (sync && rebuild) {  // what was on its way is this map or none
            if (loading.valid()) loading.wait(), loading = {}, loading_map = -1;
            arrived.reset();
        }
        if (rebuild && !loading.valid() && !arrived && !edited(live)) return;
        if (rebuild && sync) {
            // Built beside the old one: the graphics card tells them apart by where they lie.
            try { Stage fresh; fresh.build(map, cart.field(map, 0, &live), scene.light); scene.stage = std::move(fresh); restless.built = live.cells; restless.built_for = map; scene.flips.clear(); }
            catch (const std::exception&) {}  // the game is still writing this map
            return;
        }
        if (loading.valid()) {
            if (loading.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
            arrived = std::make_unique<Prepared>(loading.get());
            loading_map = -1;
        }
        if (arrived && arrived->stage.id != map) arrived.reset();
        if (arrived) {
            // A few milliseconds in each frame while the old picture stands, more
            // in the dark between maps or if the new map is already due: all at once
            // would hold up the game, and its sound with it.
            // While the file menu is up there is time enough.
            if (!gpu.fill(arrived->stage, arrived->gpu, ahead ? 3 : !visible ? 8 : scene.stage.id != map || revised ? 10 : 3)) return;
            auto& ready = *arrived;
            scene.actors.clear();
            scene.stage = std::move(ready.stage);
            restless.built = std::move(restless.next);
            restless.built_for = map;
            scene.flips.clear();
            stage_key = loading_key;
            gpu.show();
            seen_frames = 0;
            if (ready.skyLight == scene.light && !ready.panorama.pixel.empty()) {
                const int slot = std::clamp(ready.skyLight, 0, 2);
                scene.skySlots[slot] = {true, ready.panorama, ready.valleyImg, ready.shore};
                scene.panorama = std::move(ready.panorama);
                scene.valleyImg = std::move(ready.valleyImg);
                scene.shore = std::move(ready.shore);
                scene.skyLight = ready.skyLight;
            }
            arrived.reset();
            return;
        }
        if (rebuild ? live.cells[2].empty() : displaying || loading_map == map) return;
        // The game publishes the next map ID during its fade. Decode the
        // fixed scenery (and highland alpine panorama) then, without touching
        // live game or audio memory.
        if (trace && rebuild) std::fprintf(stderr, "[mother3:hd2d] map %d changed (%s), building it anew\n", map, live.repaint ? "colors" : "tiles");
        try {
            if (const auto last = known.find(map); !rebuild && last != known.end()) launch(map, last->second.second, last->second.first);
            else if (!rebuild) launch(map, std::nullopt, 0);
            else {
                const auto now = LiveMap::key(live.cells, live.veil);
                launch(map, std::move(live), now == cart.key(map) ? 0 : now);
            }
        } catch (const std::system_error&) {
            // If no worker is available, the normal field load still works.
        }
    }
};
struct Village {
    Cartridge cart;
    gpu3d::Renderer gpu;
    Scene home;
    std::future<Stage> building;               // destroyed before the cartridge it reads
    Village(const std::uint8_t* rom, std::size_t size, int map) : cart(rom, size) {
        look::chosen = m3extras::get(m3extras::kLook);
        build(map);
    }
    void build(int map) {
        building = std::async(std::launch::async, [this, map] {
            Stage made;
            made.build(map, cart.field(map), 0);
            return made;
        });
    }
};
std::unique_ptr<Village> opening_place;
[[maybe_unused]] const std::string& shaders_kept = gpu3d::keptIn() = "recomp_cache";  // where the runtime keeps what it builds
std::unique_ptr<Renderer> renderer;
int zoom_level = 0;
int detail = 1;

void resize() {
    // Until the first picture says exactly how far it reaches (Scene::reach).
    const int side = renderer ? 56 + 40 * zoom_level : 0;
    m3widescreen::set_cull_reach(side, side, renderer ? 30 : 0, renderer ? 10 : 0);
    if (!renderer) return;
    auto& s = renderer->scene;
    if (!s.paint3d) s.paint3d = [r = renderer.get()](Scene& scene, float time) { return r->gpu.draw(scene, time); };
    if (!s.fetch3d) s.fetch3d = [r = renderer.get()](Scene& scene) { return r->gpu.fetch(scene); };
    // 4K is for the graphics card. The CPU view stops at 1080p.
    const int res = renderer->gpu.ready() ? detail : std::min(detail, 2);
    const int w = (960 + 240 * zoom_level) * res;
    if (s.width == w && s.res == res) return;
    s.res = res;
    s.width = w;
    s.height = w * 9 / 16;
    s.frame = Image(s.width, s.height);
    renderer->output = renderer->middle = renderer->latest = nullptr;
    renderer->pictures.clear();
}
}

// Widen the field in both axes while keeping a rigid sprite pixel grid.
void set_zoom(int level) {
    zoom_level = std::clamp(level, 0, 2);
    resize();
}

// 1 = 960x540, 2 = 1920x1080, 4 = 3840x2160 (at 1.0x camera zoom).
int detail_now() { return detail; }
static bool automatic = false;
static int behind = 0;  // pictures that took too long, less those that did not
void set_automatic(bool on) { automatic = on; }
void set_detail(int level) {
    behind = 0;
    detail = level >= 4 ? 4 : std::clamp(level, 1, 2);
    resize();
}
namespace {
// How long the pictures of one frame took. A 60th of a second has to hold the game and its sound as well,
// and where most frames of four seconds did not fit, a smaller picture is the better one.
float spent = 0;
struct Timed {
    bool counts = true;
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    ~Timed() { if (counts) spent += std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count(); }
};
void keep_up() {
    static const float limit = [] { const char* ms = std::getenv("M3_HD2D_LIMIT"); return ms ? float(std::atof(ms)) : 13.0f; }();
    const bool late = std::exchange(spent, 0.0f) > limit;
    if (!automatic || detail <= 1 || m3photo::view().on) return;
    behind = std::max(0, behind + (late ? 1 : -1));
    if (behind < 240) return;
    std::fprintf(stderr, "[mother3:hd2d] the pictures take too long, so they are drawn in 540p from here\n");
    set_detail(1);
}
}  // namespace

// The small life added to the field: see life.hpp.
static std::atomic_bool life_on{true};
void set_life(bool on) { life_on = on; }
bool life() { return life_on; }

void load(const std::uint8_t* rom, std::size_t size) {
    renderer.reset();
    if (rom && size == 33554432)
        renderer = std::make_unique<Renderer>(rom, size);
    // The opening window has the graphics card ready already.
    if (renderer && opening_place) renderer->gpu = std::move(opening_place->gpu);
    opening_place.reset();
    // The PPU then records which layer drew each pixel.
    if (renderer) gba::g_ppu_record_motion = 1;
    if (renderer) gbarecomp::HostWindow::set_parallel_rows([](int rows, void (*work)(void*, int, int), void* job) {
        parallel::rows(rows, [=](int from, int to) { work(job, from, to); });
    });
    resize();
    if (!rom && !size) return;  // Normal shutdown releases the renderer.
    std::fprintf(stderr, "[mother3:hd2d] %s\n", renderer ? "field renderer ready"
                                                       : "unsupported cartridge, using native graphics");
}

const std::uint32_t* village(const std::uint8_t* rom, std::size_t size, int map, int left, int top, int res, float time,
                             const Figure* figures, int count, unsigned& width, unsigned& height, bool& failed) {
    failed = size != 33554432;
    if (failed) return nullptr;
    if (!opening_place) opening_place = std::make_unique<Village>(rom, size, map);
    Village& v = *opening_place;
    if (look::chosen.exchange(m3extras::get(m3extras::kLook)) != m3extras::get(m3extras::kLook)) v.build(map);
    if (v.building.valid()) {
        if (v.building.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return nullptr;
        v.home.stage = v.building.get();
    }
    if (failed = !v.gpu.ready(); failed) return nullptr;
    auto& s = v.home;
    s.paint3d = [&v](Scene& scene, float t) { return v.gpu.draw(scene, t); };
    s.light = 0;
    s.still = true;
    s.res = res;
    if (s.width != 960 * res) s.width = 960 * res, s.height = 540 * res, s.frame = Image(s.width, s.height);
    s.left = left + 40;
    s.top = top + 10;
    s.actors.clear();
    for (int i = 0; i < count; ++i) {
        const Figure& f = figures[i];
        int l = f.w, t = f.h, r = 0, b = 0;
        for (int y = 0; y < f.h; ++y) for (int x = 0; x < f.w; ++x)
            if (f.pixel[y * f.w + x] >> 24) l = std::min(l, x), t = std::min(t, y), r = std::max(r, x + 1), b = std::max(b, y + 1);
        if (r <= l) continue;
        Image art(r - l, b - t);
        for (int y = t; y < b; ++y) for (int x = l; x < r; ++x) art.pixel[(y - t) * art.w + x - l] = f.pixel[y * f.w + x];
        s.actors.push_back(Surface{f.x + l, f.y + t, f.y + b, 0, 1.f, std::move(art), true});
    }
    s.drawField(time);
    width = unsigned(s.width);
    height = unsigned(s.height);
    return s.frame.pixel.data();
}
void leave_village() {
    // Its land goes; the graphics card stays ready for the game.
    if (!opening_place) return;
    if (opening_place->building.valid()) opening_place->building.wait();
}

namespace {
const std::uint8_t* remaster(const std::uint8_t* rgb, unsigned& width, unsigned& height) {
    auto* bus = gbarecomp::active_bus();
    auto* ppu = gbarecomp::active_ppu();
    if (!renderer || !bus || !ppu || !rgb || width != 320 || height != 180) return nullptr;
    auto& r = *renderer;
    r.field_shown = r.fight_shown = r.argb = false;
    // With moments in between, the frame itself is drawn only if it is shown after all: between(1) does that.
    // Drawn here as well, one late picture would cost the next frame two.
    r.scene.lazy = std::exchange(r.between_shown, false) || m3smooth::wanted();
    r.restyle();
    auto& f = r.input;
    // Copies: the last moment of this frame is completed after the guest has run on.
    const auto own = [](std::vector<std::uint8_t>& to, const std::uint8_t* from, std::size_t n) -> FieldFrame::RegionView {
        to.assign(from, from + n);
        return {to.data(), n};
    };
    f.ram = own(r.guest[0], bus->ewram_ptr(), 0x40000);
    f.io = own(r.guest[1], bus->io().raw(), 0x400);
    // The guest can upload its next pose during VBlank. Use the same
    // tile and palette generation as the OAM and the native pixels.
    const auto* video = ppu->latched_video();
    f.pal = own(r.guest[2], video ? video + 0x18000 : bus->pal_ptr(), 0x400);
    f.video = own(r.guest[3], video ? video : bus->vram_ptr(), 0x18000);
    f.objects = own(r.guest[4], ppu->latched_tags() ? ppu->latched_oam() : bus->oam_ptr(), 0x400);

    // The native viewport can move towards either margin at a map edge.
    // Keep the entire dialogue and sprite grid on the same pixel origin.
    const int x0 = std::clamp(ppu->latched_native_left() < 0 ? int(ppu->view_extra_left())
                                                            : ppu->latched_native_left(), 0, int(width) - 240);
    const int y0 = std::clamp(ppu->latched_native_top() < 0 ? int(ppu->view_extra_top())
                                                           : ppu->latched_native_top(), 0, int(height) - 160);
    if (auto& v = m3making::view(); v.on && m3page::shown()) {
        const auto paint = [&r](Scene& scene, float t) { return r.gpu.draw(scene, t); };
        if (v.people) r.making.person(v, r.cart, detail);
        else r.making.place(r.plate, v, r.cart, detail, float(ppu->frame_count()) / 59.7275f, paint);
        width = unsigned(r.making.out.w);
        height = unsigned(r.making.out.h);
        return r.show(r.making.out.pixel);
    }
    if (auto& b = m3page::backdrop(); b.map && !b.cinema && m3page::shown()) {
        r.making.ground(r.plate, b, r.cart, detail, float(ppu->frame_count()) / 59.7275f, [&r](Scene& scene, float t) { return r.gpu.draw(scene, t); });
        width = unsigned(r.making.out.w);
        height = unsigned(r.making.out.h);
        return r.show(r.making.out.pixel);
    }
    const int map = f.ram.u16(0xc3ac);  // the copy at 0x281e4 is overwritten by a battle
    const auto* tags = ppu->latched_tags();
    const auto* lines = ppu->latched_motion_lines();
    f.tags.resize(tags && lines ? 240 * 160 : 0);
    if (!f.tags.empty()) {
        for (int y = 0; y < 160; ++y) std::copy_n(tags + (y + y0) * width + x0, 240, &f.tags[y * 240]);
        for (int i = 0; i < 4; ++i) {
            f.hofs[i] = lines[80].hofs[i];
            f.vofs[i] = lines[80].vofs[i];
        }
        // The land may ripple, every line by itself, again and again down the screen. Everything else goes by its middle.
        constexpr int kPeriod = 32, kFrom = 32;
        f.sway.clear();
        const auto aside = [&](int y) { return ((lines[y].hofs[3] - lines[80].hofs[3] + 256) & 511) - 256; };
        bool ripples = !page(map) && !BattleStage::layout(f);
        int sum = 0, most = 0;
        for (int y = kFrom; y < kFrom + 2 * kPeriod && ripples; ++y) {
            sum += aside(y), most = std::max(most, std::abs(aside(y)));
            ripples = aside(y) == aside(y + kPeriod) || y >= kFrom + kPeriod;
            for (int i : {1, 2}) ripples = ripples && (!(f.io.u16(0) & 0x100 << i) || lines[y].hofs[i] - lines[80].hofs[i] == lines[y].hofs[3] - lines[80].hofs[3]);
        }
        if (ripples && most) {
            const int middle = int(std::lround(sum / float(2 * kPeriod)));
            for (int y = 0; y < kPeriod; ++y) f.sway.push_back(aside(kFrom + y) - middle);
            for (int& h : f.hofs) h = (h + middle) & 511;
        }
        r.scene.sheet.learn(r.cart);
        r.battle.panels.learn(r.cart);
        f.talk.resize(160);
        for (int y = 0; y < 160; ++y) f.talk[y] = {lines[y].hofs[0], lines[y].vofs[0]};
        f.waves.resize(page(map) ? 160 : 0);
        for (std::size_t y = 0; y < f.waves.size(); ++y) f.waves[y] = {lines[y].hofs[2], lines[y].vofs[2], lines[y].hofs[3], lines[y].vofs[3]};
    }
    for (int y = 0; y < 160; ++y) {
        auto* src = rgb + 3 * ((y + y0) * width + x0);
        auto* dst = &f.screen.pixel[y * 240];
        for (int x = 0; x < 240; ++x, src += 3)
            dst[x] = 0xff000000u | (src[0] << 16) | (src[1] << 8) | src[2];
    }
    // Everything that is neither field nor fight fills the display as well.
    static unsigned long long flat_from = 0, flat_last = 0;
    auto plate = [&]() -> const std::uint8_t* {
        // Test aid: every stretch without the HD view, unless the screen is dark anyway.
        if (r.trace) {
            const auto now = (unsigned long long)ppu->frame_count();
            std::size_t lit = 0;
            for (Color c : f.screen.pixel) lit += (c & 0xffffff) != 0;
            if (lit > 400) {
                if (now != flat_last + 1) flat_from = now, std::fprintf(stderr, "[mother3:flat] from %llu map=%d display=%04x why=%s %d held=%d\n", now, map, f.io.u16(0), r.scene.why, r.scene.whyValue, r.held);
                flat_last = now;
                if ((now - flat_from) % 30 == 29) std::fprintf(stderr, "[mother3:flat] still %llu\n", now);
            }
        }
        const float time = float(ppu->frame_count()) / 59.7275f;
        r.plate.prepare(r.cart, 3 * detail);
        const auto paint = [&r](Scene& scene, float t) { return r.gpu.draw(scene, t); };
        const bool live = r.gpu.ready();
        const Image open = map ? Image() : Plate::unbarred(f.screen);
        if (Plate::isTitle(f.screen) || r.plate.leaves(f)) {
            auto& menu = r.plate.pages;
            menu.extra = true;
            menu.extraLit = m3bonus::chosen();
            r.plate.drawTitle(map ? f.screen : open, 3 * detail, time, live && r.plate.view(1, detail, paint));
            m3bonus::title(menu.choices, menu.choice);
        }
        else if (live && tags && Plate::isNaming(f)) {
            const auto place = Plate::place(f);
            const bool ready = r.plate.view(place.map == 1 ? 0 : 2, detail, paint, place.map, &r.cart);
            r.plate.drawNaming(f, 3 * detail, time, place, ready);
        }
        else if (const int look = m3extras::get(m3extras::kCards); tags && look && Roll::is(f)) {
            r.plate.drawCredits(f, 3 * detail, double(ppu->frame_count()), [&](int place) { return live && look > 1 && r.plate.view(2, detail, paint, place, &r.cart); }, r.cart);
        }
        else if (const int chapter = look ? Roll::chapter(f) : 0) {
            const auto& place = Plate::backdrop(Roll::number(chapter));
            const bool ready = live && look > 1 && r.plate.view(2, detail, paint, place.map, &r.cart, place.light);
            r.plate.drawCard(f, chapter, 3 * detail, time, ready);
        }
        else if (look && map == 232 && r.plate.ends(f.screen, 3 * detail)) {
            // The credits come next, and their first picture has no time to wait.
            if (live && look > 1) r.plate.place(Roll::photos[0].map, r.cart);
        }
        else r.plate.draw(map ? f.screen : open, 3 * detail, Plate::isBeaten(f) ? &f : nullptr, map && tags ? &f : nullptr);
        width = r.plate.width;
        height = r.plate.height;
        return r.plate.out.data();
    };
    if (!map && Plate::isTitle(f.screen)) r.titled = false, r.title_seen = true, r.scene.stage = Stage{};
    else if (r.title_seen) r.titled = true;
    const int saved = r.sync ? 0 : r.saved_map();
    if (saved) r.prepare(saved, false, false, true);
    if (tags && lines && BattleStage::layout(f)) {
        std::array<BattleStage::Line, 160> scroll;
        for (int y = 0; y < 160; ++y)
            scroll[y] = {{lines[y].hofs[2], lines[y].hofs[3]}, {lines[y].vofs[2], lines[y].vofs[3]}};
        r.battle.bright = m3extras::get(m3extras::kBattleLight) != 0;
        r.battle.bare = m3photo::view().on && !m3photo::view().words;
        const bool drawn = r.battle.draw(f, scroll, 3 * detail, ppu->frame_count(), r.scene.lazy, {m3effects::number(), m3effects::count()});
        if (r.trace && (map != r.last_map || drawn != r.last_hd))
            std::fprintf(stderr, "[mother3:hd2d] frame=%llu battle view=%s %s group=%u\n", (unsigned long long)ppu->frame_count(),
                         drawn ? "HD" : "native", r.battle.why, unsigned(f.ram.u16(0x47ea)));
        r.last_map = map;
        r.last_hd = drawn;
        r.kept_map = -1;
        if (!drawn) return plate();
        width = r.battle.width;
        height = r.battle.height;
        r.fight_shown = true;
        return r.show(r.battle.out);
    }
    const bool sounds = tags && Plate::isSounds(f);
    // The makers' logos come on white, with nothing of a map around: no page of the menu does.
    // They fade to black when they are skipped, and stay what they are until then.
    const Color corner = f.screen.pixel[0];
    static bool logo = false;
    if ((corner >> 8 & 255) > 200 && (corner & 255) > 200) logo = true;
    else if (map || (!(corner & 0xffffff) && !opening::Pages::find(f.screen))) logo = false;
    if (!map && !sounds && logo) return plate();
    if (tags && lines && (sounds || MenuPage::layout(f))) {
        r.last_map = map;
        r.last_hd = false;
        const bool kept = map == r.kept_map && !sounds;
        if (Plate::isNaming(f) || Plate::isBeaten(f) || Plate::isTitle(f.screen) || r.plate.leaves(f)) return plate();
        const bool panels = r.page.open(f);
        r.sheet.learn(r.cart);
        std::array<Sheet::Scroll, 160> scroll;
        for (int y = 0; y < 160; ++y)
            for (int n = 0; n < 4; ++n) scroll[y].h[n] = lines[y].hofs[n], scroll[y].v[n] = lines[y].vofs[n];
        const bool fine = r.sheet.update(f, scroll, r.page.bare, 3 * detail);
        // The map of a saved game is there before its picture is gone.
        if (!kept && fine && (!map || sounds || r.plate.last == Plate::files)) {
            const float time = float(ppu->frame_count()) / 59.7275f;
            r.plate.prepare(r.cart, 3 * detail);
            if ((!map || sounds) && r.plate.names.update(f, 3 * detail) && (sounds || r.plate.names.said)) r.plate.names.lay(r.sheet);
            const auto paint = [&r](Scene& scene, float t) { return r.gpu.draw(scene, t); };
            r.plate.drawFiles(r.sheet, 3 * detail, time, r.gpu.ready() && r.plate.view(1, detail, paint));
            width = r.plate.width;
            height = r.plate.height;
            return r.plate.out.data();
        }
        // The menu of a saved state may be up before its place was ever seen: then that is built for it.
        const bool menu = map && !sounds && MenuPage::menu(f);
        if (!kept && !panels && !menu) return plate();
        if (const bool other = std::exchange(r.page_map, map) != map; !std::exchange(r.page_open, true) || (other && !kept)) {
            r.page.field(kept && r.backdrop ? *r.backdrop : Image());
            r.page.there = kept ? 1.f : 0.f;
        }
        if (!kept && menu && r.page.there <= 0) r.plate.prepare(r.cart, 3 * detail);
        if (!kept && menu && r.page.there <= 0 && r.gpu.ready() &&
            r.plate.view(2, detail, [&r](Scene& scene, float t) { return r.gpu.draw(scene, t); }, map, &r.cart)) {
            r.page.field(r.plate.from(int16_t(f.ram.u16(0x1004)), int16_t(f.ram.u16(0x1006)), float(ppu->frame_count()) / 59.7275f));
            r.page.there = .05f;
        }
        else if (r.page.there > 0) r.page.there = std::min(1.f, r.page.there + .05f);
        r.page.draw(f, 3 * detail, fine ? &r.sheet : nullptr);
        width = r.page.width;
        height = r.page.height;
        return r.page.out.data();
    }
    r.page_open = false;
    // The credits have a window of their own, which is no curtain, and none of the map around them.
    if (tags && Roll::is(f)) {
        r.last_map = map;
        r.last_hd = false;
        r.held = 0;
        return plate();
    }
    bool hd = false;
    const bool displaying = map && f.ram.u32(0x9c88) == 0x02009c8c && Scene::showsField(f);
    const bool vetting = !saved && r.vet(map, displaying);
    if (!saved) r.prepare(map, displaying && (r.sync || r.last_map < 0), displaying);
    if (displaying && Plate::isCard(f)) {
        r.last_map = map;
        r.last_hd = false;
        r.held = 0;
        return plate();
    }
    if (displaying && !vetting && !(r.loading.valid() && r.loading_map == map && r.scene.stage.id != map)) {
        if (r.swirl.begins(f) && r.last_hd && r.latest && map == r.last_map) {
            width = r.scene.width;
            height = r.scene.height;
            return r.show(r.latest);
        }
        if (tags && r.swirl.draw(f)) {
            r.last_map = map;
            width = r.swirl.field->w;
            height = r.swirl.field->h;
            return r.swirl.out.data();
        }
        r.choose(f);
        hd = r.scene.render(r.cart, f, float(ppu->frame_count()) / 59.7275f);
        const auto& reach = r.scene.reach;
        m3widescreen::set_cull_reach(reach.left, reach.right, reach.up, reach.down);
    }
    // A map that is not ready as it appears does not show its flat self first. After
    // another place that one stands a moment longer, after a dark screen it stays dark.
    if (!hd && displaying && (vetting || r.waiting(map)) && r.held < 240) {
        ++r.held;
        width = r.scene.width;
        height = r.scene.height;
        if (r.last_hd && r.latest) return r.show(r.latest);
        // Between two places the game shows black, or white after a flash.
        const bool white = std::all_of(f.screen.pixel.begin(), f.screen.pixel.end(), [](Color c) { return (c & 0xff) > 200 && (c >> 8 & 0xff) > 200 && (c >> 16 & 0xff) > 200; });
        if (!r.dark || r.dark->w != int(width) || r.dark->h != int(height)) {
            r.dark = std::make_shared<Image>(int(width), int(height));
        }
        std::fill(r.dark->pixel.begin(), r.dark->pixel.end(), white ? f.screen.pixel[0] : 0xff000000u);
        return r.show(r.dark);
    }
    // The story just changed the map, and the new one is being built. The last
    // picture stands until then, so the view does not flip to the flat one and back.
    if (hd) r.held = 0;
    else if (displaying && r.last_hd && map == r.last_map && r.latest &&
             std::strcmp(r.scene.why, "scene") == 0 && r.held < (r.loading.valid() || r.arrived ? 240 : 20)) {
        ++r.held;
        width = r.scene.width;
        height = r.scene.height;
        return r.show(r.latest);
    }
    // The game switches a layer off for a frame or two while it changes something. Unless the
    // screen goes dark, that is no reason to leave the view.
    else if (!displaying && map && map == r.last_map && r.last_hd && r.latest && r.held < 3 && !(f.io.u16(0) & 0x87) &&
             std::count_if(f.screen.pixel.begin(), f.screen.pixel.end(), [](Color c) { return (c & 0xffffff) != 0; }) > 9600) {
        ++r.held;
        width = r.scene.width;
        height = r.scene.height;
        return r.show(r.latest);
    }
    static const char* last_why = "";
    static unsigned last_display = 0;
    if (r.trace && (map != r.last_map || hd != r.last_hd || std::exchange(last_why, r.scene.why) != r.scene.why || std::exchange(last_display, f.io.u16(0)) != f.io.u16(0))) {
        std::fprintf(stderr, "[mother3:hd2d] frame=%llu map=%d display=%04x bg=%04x,%04x,%04x,%04x crop=%d,%d camera=%d,%d view=%s %s %d renderer=%s\n",
                     (unsigned long long)ppu->frame_count(), map, f.io.u16(0), f.io.u16(8), f.io.u16(10), f.io.u16(12), f.io.u16(14), x0, y0,
                     int16_t(f.ram.u16(0x1004)), int16_t(f.ram.u16(0x1006)), hd ? "HD" : "native", r.scene.why, r.scene.whyValue,
                     !hd ? "native" : r.scene.solid ? "gpu" : "layers");
    }
    r.last_map = map;
    r.last_hd = hd;
    if (!hd) return plate();
    r.plate.last = Plate::none;
    r.field_shown = true;
    r.listen();
    if (!r.scene.pending) r.output = nullptr, r.latest = r.output = r.take();
    // A picture without the pause strip, for the sweep into a fight and the menu pages.
    if (r.scene.window.empty() && !r.scene.pending) {
        r.keep(f, r.output, map, ppu->frame_count());
    }
    width = r.scene.width;
    height = r.scene.height;
    if (!r.output) r.output = r.take();  // still to be drawn: between(1) does that
    return r.show(r.output);
}

// Test aid: how many in-between pictures the display really gets.
void count() {
    static unsigned many = 0;
    static std::uint64_t since = 0;
    const auto frame = gbarecomp::active_ppu()->frame_count();
    if (!many++) since = frame;
    if (many < 600) return;
    std::fprintf(stderr, "[mother3:hd2d] 600 pictures between %llu frames\n", (unsigned long long)(frame - since));
    many = 0;
}

const std::uint8_t* remaster_between(float t, unsigned& width, unsigned& height) {
    if (!renderer || !(renderer->field_shown || renderer->fight_shown)) return nullptr;
    auto& r = *renderer;
    if (r.fight_shown) {
        width = r.battle.width;
        height = r.battle.height;
        if (t >= 1) {
            if (std::exchange(r.battle.pending, false)) r.battle.paint(r.input, r.battle.out, 1);
            return r.show(r.battle.out);
        }
        if (!m3smooth::wanted() || !r.battle.between(r.input, r.fight_middle, t)) return nullptr;
        r.between_shown = true;
        if (r.trace) count();
        return r.show(r.fight_middle);
    }
    const auto keep = [&r](const Renderer::Picture& shown) {
        if (!r.scene.window.empty()) return;
        r.keep(r.input, shown, r.scene.stage.id, gbarecomp::active_ppu()->frame_count());
    };
    width = r.scene.width;
    height = r.scene.height;
    if (t >= 1) {  // the frame itself, if it is still to be drawn
        if (r.scene.pending) {
            r.scene.lively = life_on;
            r.choose(r.input);
            r.scene.draw(r.input);
            r.output = nullptr;
            r.latest = r.output = r.take();
            keep(r.output);
        }
        if (!r.output) return nullptr;  // the size has just changed
        return r.show(r.output);
    }
    if (!m3smooth::wanted() || !r.scene.between(r.input, t)) return nullptr;
    r.between_shown = true;
    if (r.trace) count();
    r.middle = nullptr;
    r.latest = r.middle = r.take();
    keep(r.middle);
    return r.show(r.middle);
}

// The original over the picture just drawn, while it is chosen or on its way.
bool laid = false;
const std::uint8_t* original(const std::uint8_t* picture, unsigned width, unsigned height) {
    if (!picture) return nullptr;  // whatever was handed out last still stands
    laid = false;
    const auto* over = m3switch::lay(renderer->input.screen.pixel.data(), picture, !renderer->argb, width, height);
    if (!over) return picture;
    laid = true;
    return reinterpret_cast<const std::uint8_t*>(over);
}
// What is shown goes through photo mode while that is open.
bool developed = false;
const std::uint8_t* photo(const std::uint8_t* picture, unsigned width, unsigned height) {
    developed = false;
    auto& v = m3photo::view();
    if (!picture || !v.on) return picture;
    static std::vector<std::uint32_t> copy;
    copy.resize(std::size_t(width) * height);
    const bool whole = laid || renderer->argb;
    const auto* argb = reinterpret_cast<const std::uint32_t*>(picture);
    parallel::rows(int(height), [&](int from, int to) {
        for (std::size_t i = std::size_t(from) * width; i < std::size_t(to) * width; ++i)
            copy[i] = whole ? argb[i] : 0xff000000u | picture[3 * i] << 16 | picture[3 * i + 1] << 8 | picture[3 * i + 2];
    });
    const bool field = renderer->field_shown && renderer->scene.solid;
    if (field) v.x = renderer->scene.shot.x, v.y = renderer->scene.shot.y;
    m3photo::develop(copy, int(width), int(height), field);
    developed = true;
    return reinterpret_cast<const std::uint8_t*>(copy.data());
}
// The cinema: its hall is painted once, and the game's picture goes on the screen in it.
Image hall;
bool seated() {
    auto& b = m3page::backdrop();
    if (!renderer || !b.map || !b.cinema || !m3page::shown()) return hall = {}, false;
    if (hall.w == 960 * detail) return true;
    auto& r = *renderer;
    if (r.making.ground(r.plate, b, r.cart, detail, 0, [&r](Scene& scene, float t) { return r.gpu.draw(scene, t); })) hall = r.making.out;
    return true;
}
const std::uint8_t* cinema(const std::uint8_t* picture, bool rgb, unsigned& width, unsigned& height) {
    auto& m = renderer->making;
    developed = true;
    if (hall.pixel.empty()) return width = unsigned(m.out.w), height = unsigned(m.out.h), reinterpret_cast<const std::uint8_t*>(m.out.pixel.data());
    static std::vector<Color> whole_one;
    const auto* from = reinterpret_cast<const Color*>(picture);
    if (rgb) {
        whole_one.resize(std::size_t(width) * height);
        for (std::size_t i = 0; i < whole_one.size(); ++i) whole_one[i] = Color(picture[3 * i] << 16 | picture[3 * i + 1] << 8 | picture[3 * i + 2]);
        from = whole_one.data();
    }
    const Image* shown = &hall;
    if (m3page::backdrop().screening) m.screen(hall, from, int(width), int(height)), shown = &m.out;
    width = unsigned(hall.w);
    height = unsigned(hall.h);
    return reinterpret_cast<const std::uint8_t*>(shown->pixel.data());
}
// Last of all, as the player wants to see it.
bool eased = false;
bool whole() { return developed || laid || (renderer && renderer->argb); }
const std::uint8_t* ease(const std::uint8_t* picture, unsigned width, unsigned height) {
    eased = false;
    if (!picture) return nullptr;
    const auto* seen = m3ease::see(picture, !whole(), width, height, gbarecomp::active_ppu()->frame_count());
    eased = seen != picture;
    return seen;
}
}  // namespace

const std::uint8_t* render(const std::uint8_t* rgb, unsigned& width, unsigned& height) {
    keep_up();
    const Timed timed;
    laid = eased = developed = false;
    const bool hall_open = seated();
    const auto* picture = remaster(rgb, width, height);
    if (m3page::backdrop().map && !hall_open && picture && m3page::shown()) return ease(picture, width, height);
    // Test aid: a sudden jump in how much of the map does not look as prepared is a glitch.
    if (renderer && renderer->trace && renderer->field_shown) {
        static int was = 0;
        const auto& s = renderer->scene;
        const int now = int(s.patch.size() - std::count(s.patch.begin(), s.patch.end(), 0u));
        if (std::abs(now - was) > 1500) {
            const auto& f = renderer->input;
            const auto* l = gbarecomp::active_ppu()->latched_motion_lines();
            std::fprintf(stderr, "[mother3:hd2d] frame=%llu changed %d after %d at %d,%d scroll", (unsigned long long)gbarecomp::active_ppu()->frame_count(), now, was, s.left, s.top);
            for (int i = 1; i < 4; ++i) std::fprintf(stderr, " %d,%d(%d..%d)", f.hofs[i], f.vofs[i], l ? l[0].vofs[i] : -1, l ? l[159].vofs[i] : -1);
            // Where the picture really lies.
            int best = 1 << 30, bx = 0, by = 0;
            for (int dy = -4; dy <= 4; ++dy) for (int dx = -4; dx <= 4; ++dx) {
                int miss = 0;
                for (int y = 8; y < 152; y += 3) for (int x = 8; x < 232; x += 3) miss += f.screen.pixel[y * 240 + x] != s.stage.original.get(s.left + x + dx, s.top + y + dy);
                if (miss < best) best = miss, bx = dx, by = dy;
            }
            const auto* ppu = gbarecomp::active_ppu();
            std::fprintf(stderr, " fits %+d,%+d miss=%d view %u,%u native %d,%d\n", bx, by, best, ppu->view_extra_left(), ppu->view_extra_top(), ppu->latched_native_left(), ppu->latched_native_top());
        }
        was = now;
    }
    // Still to be drawn: between(1) does that, and lays the original over it then.
    if (picture && ((renderer->field_shown && renderer->scene.pending) || (renderer->fight_shown && renderer->battle.pending))) return picture;
    if (hall_open) {
        // What has no picture of its own yet is shown as the original has it.
        const auto* shown = original(picture, width, height);
        const bool plain = !shown || !whole();
        const auto* seen = cinema(shown ? shown : rgb, plain, width, height);
        return ease(seen, width, height);
    }
    return ease(photo(original(picture, width, height), width, height), width, height);
}
const std::uint8_t* between(float t, unsigned& width, unsigned& height) {
    const Timed timed{t >= 1};
    // The original alone has nothing between two of its frames.
    if (t < 1 && laid && m3switch::share() >= 1) return nullptr;
    // Nothing moves in photo mode that needs more than the frame itself.
    if (t < 1 && m3photo::view().on) return nullptr;
    const auto* drawn = remaster_between(t, width, height);
    // Nothing new: the last picture stands, and so does how it is stored.
    if (!drawn) return nullptr;
    developed = false;
    const auto* picture = original(drawn, width, height);
    if (seated()) return ease(cinema(picture, !whole(), width, height), width, height);
    return ease(photo(picture, width, height), width, height);
}

void begin(float t) {
    if (renderer && renderer->field_shown && t < 1 && m3smooth::wanted() && !m3photo::view().on && !(laid && m3switch::share() >= 1))
        renderer->scene.begin(t);
}
bool follow(float t) {
    if (!renderer || !renderer->field_shown || renderer->scene.begun < 0) return false;
    renderer->scene.next = t;
    return true;
}

bool argb() { return eased || whole(); }

// A finished picture as RGB24, for the test pictures.
const std::uint8_t* rgb24(const std::uint8_t* picture, unsigned w, unsigned h, std::vector<std::uint8_t>& out) {
    if (!argb()) return picture;
    const auto* from = reinterpret_cast<const std::uint32_t*>(picture);
    out.resize(std::size_t(3) * w * h);
    for (std::size_t i = 0; i < std::size_t(w) * h; ++i)
        for (int c = 0; c < 3; ++c) out[3 * i + c] = std::uint8_t(from[i] >> (16 - 8 * c));
    return out.data();
}

// Test aid: M3_HD2D_WATCH=<folder>,<step> draws every frame of a run without a
// window, as play does, saves each step-th picture and reports the draw time.
void watch() {
    static const char* arg = std::getenv("M3_HD2D_WATCH");
    if (!arg) return;
    static const std::string folder(arg, std::strcspn(arg, ","));
    static const unsigned step = arg[folder.size()] ? std::max(1, std::atoi(arg + folder.size() + 1)) : 60;
    auto* ppu = gbarecomp::active_ppu();
    if (!ppu || !ppu->has_latched_framebuffer()) return;
    unsigned w = ppu->render_width(), h = ppu->render_height();
    const auto* native = ppu->latched_framebuffer();
    const auto start = std::chrono::steady_clock::now();
    const auto* hd = render(native, w, h);
    if (hd)
        if (const auto* whole = between(1, w, h)) hd = whole;
    const float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
    // M3_HD2D_BETWEEN=<t> also draws that moment before every frame, and saves it as <frame>m.
    static const char* middle = std::getenv("M3_HD2D_BETWEEN");
    static float extra = 0;
    static unsigned drawn = 0;
    static std::vector<std::uint8_t> midway;
    unsigned mw = 0, mh = 0;
    const std::uint8_t* mid = nullptr;
    if (middle) {
        const auto from = std::chrono::steady_clock::now();
        begin(float(std::atof(middle)));
        mid = between(float(std::atof(middle)), mw, mh);
        if (mid) mid = rgb24(mid, mw, mh, midway);
        if (mid) ++drawn, extra += std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - from).count();
    }
    static float sum = 0, worst = 0;
    static std::vector<std::uint8_t> whole;
    static unsigned count = 0;
    sum += ms;
    worst = std::max(worst, ms);
    if (++count % step) return;
    if (hd) hd = rgb24(hd, w, h, whole);
    const auto frame = (unsigned long long)ppu->frame_count();
    const auto& patch = renderer->scene.patch;  // how much of the map does not look as prepared: a jump there is a glitch
    std::fprintf(stderr, "[mother3:hd2d] watch frame=%llu %s average=%.2fms worst=%.2fms changed=%d\n", frame, hd ? "HD" : "native", sum / step, worst,
                 hd ? int(patch.size() - std::count(patch.begin(), patch.end(), 0u)) : 0);
    if (middle) std::fprintf(stderr, "[mother3:hd2d] watch between: %u of %u, average=%.2fms\n", drawn, step, drawn ? extra / drawn : 0.f);
    sum = worst = extra = 0;
    drawn = 0;
    if (mid)
        if (FILE* out = std::fopen((folder + "/" + std::to_string(frame) + "m.ppm").c_str(), "wb")) {
            std::fprintf(out, "P6 %u %u 255\n", mw, mh);
            std::fwrite(mid, 3, std::size_t(mw) * mh, out);
            std::fclose(out);
        }
    // The game's own picture, registers and layer tags next to it.
    if (std::getenv("M3_HD2D_DUMP") && renderer && renderer->input.tags.size())
        if (FILE* out = std::fopen((folder + "/" + std::to_string(frame) + ".gba").c_str(), "wb")) {
            const auto& f = renderer->input;
            std::fwrite(f.io.p, 1, 0x60, out);
            std::fwrite(f.screen.pixel.data(), 4, 240 * 160, out);
            std::fwrite(f.tags.data(), sizeof f.tags[0], 240 * 160, out);
            std::fwrite(f.ram.p, 1, f.ram.n, out);
            std::fclose(out);
        }
    if (FILE* out = std::fopen((folder + "/" + std::to_string(frame) + ".ppm").c_str(), "wb")) {
        std::fprintf(out, "P6 %u %u 255\n", w, h);
        std::fwrite(hd ? hd : native, 3, std::size_t(w) * h, out);
        std::fclose(out);
    }
}
}
