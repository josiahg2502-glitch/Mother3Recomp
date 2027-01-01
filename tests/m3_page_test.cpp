// A page before the game: what the processor is sent to do while the game is kept aside, and when it goes back.
#include "m3_page.h"
#include "m3_bonus.h"
#include "gba_ppu.h"
#include "gba_save.h"
#include "runtime_bus_bridge.h"
#include "m3_gallery.h"
#ifdef _WIN32
#include "m3_hd2d.h"
#include "m3_making.h"
#include "m3_photo.h"
#endif
#include "m3_theater.h"
#include "runtime_arm.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>

ArmCpuState g_cpu{};
namespace gbarecomp { gba::GbaBus* active_bus() { return nullptr; } }
namespace m3mouse { void at_title() {} void skip_logos_again() {} }
namespace m3log { void open() {} }
namespace m3recap { void open() {} }
namespace m3music { void open() {} }
namespace m3rush { void open() {} }
namespace gba {
std::vector<uint8_t> GbaSave::flash_bytes() const { return {}; }
void (*g_ws_scanline_view)(uint16_t*, uint8_t*) = nullptr;
}
#ifdef _WIN32
namespace m3hd2d {
static int detail = 2;
void set_detail(int level) { detail = level; }
int detail_now() { return detail; }
}
#endif
namespace {
std::map<uint32_t, uint32_t> memory;
void check(bool ok, const char* label) {
    if (!ok) {
        std::fprintf(stderr, "Failed page check: %s\n", label);
        std::exit(1);
    }
}
constexpr uint32_t kWait = 0x08086C76, kSound = 0x080037BC, kSoundOn = 0x0809008C;
struct : m3page::Page {
    int opened = 0, left = 0;
    uint16_t last = 0;
    void open() override { opened++; m3page::call(0x08001234, 5, 6); }
    void leave() override { ++left; }
    void frame(uint16_t pressed) override {
        last = pressed;
        if (pressed & m3page::B) m3page::close();
    }
    void draw(const m3page::Pen&) const override {}
} page;
}  // namespace
uint8_t bus_read_u8(uint32_t a) { return uint8_t(memory[a]); }
uint16_t bus_read_u16(uint32_t a) { return uint16_t(memory[a]); }
uint32_t bus_read_u32(uint32_t a) { return memory[a]; }
void bus_write_u8(uint32_t a, uint8_t v) { memory[a] = v; }
void bus_write_u16(uint32_t a, uint16_t v) { memory[a] = v; }
void bus_write_u32(uint32_t a, uint32_t v) { memory[a] = v; }

int main() {
    using namespace m3page;
    memory[0x03007FF0] = 0x03001B20;
    g_cpu.cpsr = 0x3F;
    g_cpu.R[13] = 0x03007D00;
    g_cpu.R[15] = 0x08001000;
    check(request() == 0 && !shown(), "nothing asked for");
    show(&page);
    check(shown() && !aside() && request() == 0, "waits until the game has its sound");
    memory[0x03001B20] = 0x68736D53 + 10;
    g_cpu.cpsr = 0x92;
    check(request() == 0, "never inside an interrupt");
    g_cpu.cpsr = 0x1F;
    check(request() == 1 && aside() && g_cpu.R[15] == 0x08001000, "the game is kept as it is");
    check(request() == 3 && page.opened == 1 && g_cpu.R[15] == kWait && (g_cpu.cpsr & CPSR_T_BIT), "then it waits");
    const auto next = [&](uint32_t function, uint32_t r0, uint32_t r1) {
        g_cpu.R[15] = kWait;
        g_cpu.R[14] = g_cpu.R[0] = 77;
        g_cpu.R[13] -= 8;
        check(request() == 3 && g_cpu.R[15] == function && g_cpu.R[14] == (kWait | 1) && g_cpu.R[13] == 0x03007D00,
              "a function that ends in the wait");
        check(g_cpu.R[0] == r0 && g_cpu.R[1] == r1, "what it is given");
    };
    next(kSoundOn, 0, 0);
    next(0x08001234, 5, 6);
    next(kSound, 0, 0);
    check(request() == 0 && g_cpu.R[15] == kSound, "a function is left to finish");
    tick(uint16_t(~A));
    check(page.last == 0, "a key held since before is no press");
    tick(0x3FF);
    tick(uint16_t(~Down));
    check(page.last == Down, "a press");
    int again = 0;
    for (int i = 0; i < 40; i++) tick(uint16_t(~Down)), again += page.last == Down;
    check(again == 5, "a held direction repeats");
    tick(uint16_t(~B));
    g_cpu.R[15] = kWait;
    check(aside() && request() == 3, "the press that closes it is not for the game");
    tick(0x3FF);
    check(request() == 2, "back");
    state_loaded();
    check(!shown() && request() == 0, "done");
    check(page.left == 1, "close releases the page once");
    // The game itself runs, from a place of the page's choice, and functions in between.
    bool hidden = false, prepared = false;
    static bool *hides = &hidden, *prepares = &prepared;
    stand_in_keys = [](int keys) { *hides = keys == 0x3FF; };
    show(&page);
    check(request() == 1 && request() == 3 && hidden, "no keys for the game");
    play(0x08002000, [] { *prepares = true; });
    next(kSoundOn, 0, 0);
    next(0x08001234, 5, 6);
    g_cpu.R[15] = kWait;
    check(!playing() && request() == 3 && prepared && playing() && g_cpu.R[15] == 0x08002000, "it runs");
    g_cpu.R[13] = 0x03006000;
    g_cpu.R[15] = 0x08002100;
    call(0x08003000, 1, 2, 3);
    check(request() == 0, "it is not disturbed at work");
    g_cpu.R[15] = 0x348;
    g_cpu.R[4] = 99;
    check(request() == 3 && g_cpu.R[15] == 0x08003000 && g_cpu.R[2] == 3 && g_cpu.R[13] < 0x03006000, "a function while it rests");
    check(request() == 0, "that is left to finish too");
    g_cpu.R[4] = 0;
    g_cpu.R[15] = kWait;
    check(request() == 3 && g_cpu.R[15] == 0x348 && g_cpu.R[4] == 99 && g_cpu.R[13] == 0x03006000, "and the game goes on");
    play(0x08002000, nullptr);
    check(!playing() && request() == 3 && g_cpu.R[15] == 0x08000838, "a new start ends the last one first");
    g_cpu.R[15] = kWait;
    check(request() == 3 && g_cpu.R[15] == 0x08002000, "and then begins");
    state_loaded();
    check(!hidden && !playing(), "all as before");
    check(page.left == 2, "loading a save releases the active page");
    show(&page);
    close();
    check(!shown() && page.left == 2, "closed before it was open");

    // A restore may be rendered immediately, before another VBlank or a press of B.
    memory[0x080C6B66] = 0xFFFF;  // one foe in Battle Memory
    m3gallery::open();
    check(request() == 1 && request() == 3 && gba::g_ws_scanline_view, "gallery owns the stage filter");
    state_loaded();
    check(!gba::g_ws_scanline_view, "restore releases the stage filter");
#ifdef _WIN32
    m3making::open();
    check(request() == 1 && request() == 3 && m3making::view().on, "enter making of");
    state_loaded();
    check(!m3making::view().on, "restore closes the making-of view");
    m3photo::open();
    check(request() == 1 && request() == 3 && m3photo::view().on, "enter photo mode");
    tick(0x3FF);
    tick(uint16_t(~A));
    check(m3hd2d::detail_now() == 4, "photo mode requested a high resolution capture");
    state_loaded();
    check(!m3photo::view().on && m3hd2d::detail_now() == 2, "restore cancels the capture before drawing the loaded game");
#endif

    // Watch an earlier scene while a second one is being recorded.
    namespace fs = std::filesystem;
    const auto folder = fs::temp_directory_path() /
        ("m3-theater-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(fs::create_directory(folder), "private scene folder");
    memory[0x08D1EE78] = 33;  // every place is called A
    m3theater::start(folder);
    constexpr uint32_t script = 0x0200F080, map = 0x0200C3AC, camera = 0x02001004;
    const auto begin = [&](uint8_t id) {
        memory[map] = id;
        memory[script] = 2;
        m3theater::tick();
        check(m3theater::request() == 5, "record scene");
        m3theater::moment = {id};
        memory[camera] += 40;
        for (int i = 0; i < 500; ++i) m3theater::tick();
    };
    const auto finish = [&] {
        memory[script] = 0;
        for (int i = 0; i < 50; ++i) m3theater::tick();
        m3theater::finish();
    };
    m3theater::tick();
    begin(11);
    finish();
    begin(14);
    m3theater::open();
    check(request() == 1 && request() == 3, "enter theater");
    tick(0x3FF);
    check(request() == 4 && m3theater::moment == std::vector<uint8_t>{11}, "preview the first scene");
    state_loaded();
    m3theater::state_loaded(true);
    close();
    check(request() == 2, "leave theater");
    state_loaded();
    m3theater::state_loaded(true);
    check(m3theater::moment == std::vector<uint8_t>{14}, "resume recording the second scene");
    finish();
    begin(21);
    m3theater::state_loaded(false);
    finish();
    check(!fs::exists(folder / "0-021-0000.scene"), "loading a save discards an unfinished recording");
    m3theater::open();
    check(request() == 1 && request() == 3, "reopen theater");
    tick(0x3FF);
    tick(uint16_t(~A));
    check(request() == 4, "watch a scene in full");
    request();  // The engine rejected the snapshot and never called state_loaded.
    tick(0x3FF);
    tick(uint16_t(~B));
    tick(0x3FF);
    check(request() == 2, "B leaves the theater after a rejected snapshot");
    state_loaded();
    m3theater::state_loaded(true);
    m3theater::open();
    check(request() == 1 && request() == 3, "enter theater with a readable scene");
    tick(0x3FF);
    check(request() == 4, "start preview");
    state_loaded();
    m3theater::state_loaded(true);
    fs::resize_file(folder / "0-011-0000.scene", 0);
    fs::resize_file(folder / "0-014-0000.scene", 0);
    tick(uint16_t(~A));
    tick(0x3FF);
    tick(uint16_t(~B));
    tick(0x3FF);
    check(request() == 2, "B leaves when a scene became unreadable after preview");
    state_loaded();
    m3theater::state_loaded(true);
    check(fs::remove(folder / "0-011-0000.scene") && fs::remove(folder / "0-014-0000.scene"),
          "both scenes were recorded");
    fs::remove(folder);

    // A field page must never activate an invisible title menu on return.
    show(&page);
    check(request() == 1 && request() == 3, "open a field page");
    m3bonus::tick(0x3FF);
    tick(0x3FF);
    tick(uint16_t(~Start));
    close();
    check(request() != 2, "hold Start until it is released");
    tick(0x3FF);
    check(request() == 2, "release Start to return");
    state_loaded();
    m3bonus::state_loaded(true);
    m3bonus::tick(0x3FF & ~Down);
    check(!hidden && !m3bonus::chosen(), "Down reaches the field after leaving Extras");
    m3bonus::tick(0x3FF);
    m3bonus::tick(0x3FF & ~A);
    check(!shown(), "A stays in the field");

    m3bonus::title(3, 2);
    m3bonus::tick(0x3FF & ~Down);
    check(m3bonus::chosen() && hidden, "Down selects Bonus Features on the title");
    m3bonus::tick(0x3FF);
    m3bonus::tick(0x3FF & ~A);
    check(shown(), "open title bonus page");
    m3bonus::tick(0x3FF);
    state_loaded();
    m3bonus::state_loaded(true);
    m3bonus::tick(0x3FF);
    check(m3bonus::chosen(), "keep the title selection on page return");
    state_loaded();
    m3bonus::state_loaded(false);
    m3bonus::tick(0x3FF & ~A);
    check(!hidden && !shown() && !m3bonus::chosen(), "a loaded game owns the controls");
    return 0;
}
