// The camera and frame transfer need no cartridge or OpenGL context.
#include "plate.hpp"
#include "swirl.hpp"
#include <atomic>
#include <cstdio>

int main() {
    Scene scene;
    for (int detail : {1, 2, 4}) for (int zoom : {0, 1, 2}) {
        scene.res = detail;
        scene.width = (960 + zoom * 240) * detail;
        scene.height = scene.width * 9 / 16;
        for (int map : {14, 21}) {
            scene.stage.id = map;
            scene.stage.ground.w = 768;
            scene.stage.ground.h = map == 14 ? 768 : 1024;
            scene.zoom = (map == 14 ? 2.5f : 2.f) * detail;
            scene.cx = 120.f;
            scene.cy = scene.stage.ground.h - 80.f;
            scene.frameHighland();
            if (scene.cy + .5f * scene.height / scene.zoom > scene.stage.ground.h + .01f) return 6;
            const float edge = scene.cx - .5f * scene.width / scene.zoom;
            if (edge < 0 || edge > 3) return 7;
            scene.cx = 648.f;
            scene.frameHighland();
            if (scene.cx + .5f * scene.width / scene.zoom > scene.stage.ground.w) return 8;
            if (map == 14) {
                scene.cx = 120.f;
                scene.cy = 336.f;
                scene.frameHighland();
                if (scene.cy - .5f * scene.height / scene.zoom > 200.f) return 9;
            }
        }
        for (int room : {103, 141}) for (bool speaking : {false, true}) {
            scene.stage.id = room;
            scene.now += 1;
            if (speaking) {
                // The view must not jump as a conversation opens, and be there soon after.
                scene.zoom = 3.f * detail;
                scene.frameCabinRoom();
                const float was = scene.zoom;
                scene.dialog = true;
                scene.zoom = 3.f * detail;
                scene.frameCabinRoom();
                if (scene.zoom != was) return 10;
                scene.now += .4f;
            }
            scene.dialog = speaking;
            scene.zoom = 3.f * detail;
            scene.frameCabinRoom();
            const float back = room == 141 ? 40.f : 32.f;
            const float front = room == 141 ? 202.f : 234.f;
            const float first = scene.height / 2.f + (back - scene.cy) * scene.zoom;
            const float last = first + (front - back) * scene.zoom;
            if (first < 2 * detail || last > scene.height - (speaking ? 124 : 2) * detail ||
                scene.cx != 264 || scene.zoom != int(scene.zoom)) return 1;
        }
    }

    // A low camera can look below the valley texture at the plateau edge.
    // The last row must be uniform open water, tagged for animated waves.
    const auto& lake = horizon::baked(14)->art;
    const auto water = lake.get(0, lake.h - 1);
    if (water >> 24 != 0xfe) return 4;
    for (int x = 1; x < lake.w; ++x)
        if (lake.get(x, lake.h - 1) != water) return 5;

    // An opaque black wall behind a dialogue bar hides a lower-priority sprite.
    // Its transparent neighbor and a sprite tied with the wall must stay visible.
    {
        FieldFrame f;
        f.hofs[2] = 2;
        f.vofs[2] = 4;
        gba_scene::Snapshot snap;
        std::vector<uint8_t> video(0x1000);
        snap.vram = {video.data(), video.size()};
        snap.bg[2].enabled = true;
        snap.bg[2].screenBase = 1;
        snap.bg[2].priority = 2;
        snap.bgPal[1] = 0xff000000;
        video[4 * 4 + 1] = 1;
        gba_scene::Sprite part;
        part.priority = 3;
        if (!f.behindWall(snap, part, 0, 0) || f.behindWall(snap, part, 1, 0)) return 19;
        part.priority = 2;
        if (f.behindWall(snap, part, 0, 0)) return 20;
    }

    Swirl transition;
    FieldFrame native;
    for (int w : {960, 960, 1200, 1440, 960}) {
        auto next = std::make_shared<Image>(w, w * 9 / 16);
        next->pixel.back() = 0xffccbbaa;
        transition.keep(native, scene, next);
        if (transition.field != next || transition.field->pixel.back() != 0xffccbbaa) return 2;
    }

    // Halfway through the sweep into a fight the field has half its color left.
    std::vector<uint8_t> io(0x60);
    io[1] = 0x1d; io[0x50] = 0x41; io[0x51] = 0x1e; io[0x52] = 0x0c; io[0x53] = 0x07;
    native.io = {io.data(), io.size()};
    native.screen = Image(240, 160);
    native.tags.assign(240 * 160, 130);
    const Color land[4] = {0xffeeac62, 0xff8be69c, 0xff83735a, 0xff41cdff};
    for (int i = 0; i < 240 * 160; ++i) native.screen.pixel[i] = land[(i / 240 / 8 + i % 240 / 8) % 4];
    std::vector<uint8_t> colors(0x400);
    const auto paint = [&](int i, Color c) {
        const unsigned v = (c >> 19 & 31) | (c >> 11 & 31) << 5 | (c >> 3 & 31) << 10;
        colors[2 * i] = uint8_t(v); colors[2 * i + 1] = uint8_t(v >> 8);
    };
    for (int i = 0; i < 4; ++i) paint(17 + i, land[i]), scene.stage.usage[17 + i] = 1000;
    native.pal = {colors.data(), colors.size()};
    auto field = std::make_shared<Image>(native.screen);
    // The pixel comparison below assumes a one-to-one camera, independent of the cabin tests.
    scene.left = scene.top = 0;
    scene.zoom = 1;
    scene.cx = 120;
    scene.cy = 80;
    transition.keep(native, scene, field);
    Swirl offset;
    scene.cx += 64;
    offset.keep(native, scene, field);
    for (int i = 0; i < 4; ++i) {
        Color half = 0xff;
        for (int k = 0; k < 3; ++k) half = half << 8 | Color((float(land[i] >> (16 - 8 * k) & 255) + Swirl::gray(land[i])) / 2);
        paint(17 + i, half);
    }
    for (int i = 0; i < 240 * 160; ++i) {
        const Color c = field->pixel[i];
        const bool pane = i % 240 > 100 && i % 240 < 140;
        const float gray = Swirl::gray(c), blue[3] = {40, 40, 250};
        Color out = 0xff;
        for (int k = 0; k < 3; ++k) {
            const float half = (float(c >> (16 - 8 * k) & 255) + gray) / 2;
            out = out << 8 | Color(pane ? std::min(255.f, (blue[k] * 12 + half * 7) / 16) : half);
        }
        native.screen.pixel[i] = out;
        if (pane) native.tags[i] = 128;
    }
    if (!transition.begins(native) || transition.begins(native)) return 11;
    if (!transition.draw(native)) return 12;
    for (int i = 0; i < 240 * 160; ++i) for (int k = 0; k < 3; ++k)
        if (std::abs(int(transition.out[3 * i + k]) - int(native.screen.pixel[i] >> (16 - 8 * k) & 255)) > 8) return 13;

    // The ground repeats every 32 pixels. Panning by 64 should swap which of
    // these identical patches is covered by the blue pane.
    if (!offset.draw(native)) return 17;
    for (int x : {56, 120}) {
        const int other = x == 56 ? 120 : 56;
        for (int k = 0; k < 3; ++k)
            if (offset.out[3 * (80 * 240 + x) + k] != transition.out[3 * (80 * 240 + other) + k]) return 18;
    }

    // The name of a place, white on black, on the text layer.
    native.screen.pixel.assign(240 * 160, 0xff000000);
    native.tags.assign(240 * 160, 131);
    if (Plate::isCard(native)) return 14;
    for (int y = 72; y < 80; ++y) for (int x = 87; x < 155; x += 3) native.screen.pixel[y * 240 + x] = 0xffffffff, native.tags[y * 240 + x] = 128;
    if (!Plate::isCard(native)) return 15;
    native.screen.pixel[130 * 240 + 20] = 0xffffffff;  // a line of a conversation
    if (Plate::isCard(native)) return 16;

    // A nested pass must run locally, including on the calling thread.
    std::atomic<int> count = 0;
    parallel::rows(113, [&](int begin, int end) {
        parallel::rows(81, [&](int a, int b) { count += (end - begin) * (b - a); });
    });
    if (count != 113 * 81) return 3;
    std::puts("Cabin framing, retained field, nested row work passed");
}
