#include "m3_handy.h"

#include <algorithm>
#include <numeric>

#include "m3_extras.h"
#include "m3_page.h"
#include "runtime_arm.h"

namespace m3handy {
namespace {
constexpr std::uint16_t kWays = m3page::Up | m3page::Down | m3page::Left | m3page::Right;
constexpr std::uint32_t kGame = 0x02005C00, kStage = kGame + 0x829B, kCount = kGame + 0x829E;
}  // namespace

void Run::step(std::uint16_t held, const Now& now, int choice, int& hurry) {
    hurry = -1;
    const bool b = !(held & m3page::B), way = (held & kWays) != kWays;
    const auto go = [&](At to) { at = to, frames = 0; };
    ++frames;
    still = b && way && now.moving && !now.stage ? still + 1 : 0;
    if (!choice || !now.free) {
        go(b ? At::Denied : At::Rest);
        return;
    }
    switch (at) {
    case At::Rest:
        if (b) go(now.stage ? At::Denied : At::Start);  // a press while running ends that
        break;
    case At::Start:
        hurry = 5;  // the next frame crouches
        if (now.stage) go(At::Charge), hurry = 0x400;
        else if (frames > 8) go(At::Denied);  // on a ladder, say
        break;
    case At::Charge:
        hurry = 0x400;
        // Standing still, it waits there for the player to let go or to choose a way.
        if (now.stage == 2 && (way || !b)) go(At::Go);
        else if (!now.stage || (!b && frames > 8)) go(At::Denied);
        break;
    case At::Go:
        if (now.stage == 3) go(At::Running);
        else if (frames > 8) go(At::Denied);
        break;
    case At::Running:
        if (now.stage != 3) go(b ? At::Denied : At::Rest);
        else if (!b) go(choice == 2 ? At::Stop : At::Rest);
        break;
    case At::Stop:
        if (now.stage != 3 || frames > 8) go(At::Rest);
        break;
    case At::Denied:
        // Still held after a door or a wall: on again once there is room.
        if (!b) go(At::Rest);
        else if (choice == 2 && still > 20) go(At::Start);
        break;
    }
}

std::uint16_t Run::keys(std::uint16_t held) const {
    switch (at) {
    case At::Start:
    case At::Charge: return std::uint16_t((held | kWays) & ~m3page::B);
    case At::Go: return std::uint16_t(held | kWays | m3page::B);
    case At::Running: return std::uint16_t(held | m3page::B);
    case At::Stop: return std::uint16_t(held & ~m3page::B);
    default: return held;
    }
}

bool sort(Goods& g, Kind (*kind)(std::uint8_t)) {
    constexpr int kOrder[] = {4, 5, 6, 7, 0, 1, 3, 2, 8, 9};  // of the game's types 0 to 9
    std::array<int, 16> by;
    std::iota(by.begin(), by.end(), 0);
    const auto rank = [&](int i) {
        const Kind k = kind(g.item[i]);
        return g.item[i] ? std::array<int, 4>{kOrder[std::clamp(k.type, 0, 9)], !(g.worn >> i & 1), -k.strength, g.item[i]} : std::array<int, 4>{99, 0, 0, 0};
    };
    std::stable_sort(by.begin(), by.end(), [&](int a, int b) { return rank(a) < rank(b); });
    const Goods old = g;
    g.worn &= ~0xFFFFu;
    for (int i = 0; i < 16; ++i) {
        g.item[i] = old.item[by[i]];
        g.count[i] = old.count[by[i]];
        g.worn |= (old.worn >> by[i] & 1) << i;
    }
    return g.item != old.item || g.count != old.count || g.worn != old.worn;
}

namespace {
Run g_run;
std::uint16_t g_held = 0x3FF;

bool on_foot() {
    // The same marks for which the game itself lets nobody run, and a figure to walk with.
    const auto part = bus_read_u8(0x02004848);
    return part != 8 && part != 9 && part != 10 && bus_read_u8(kGame) == 0 && bus_read_u16(kGame + 0x67AC) && !(bus_read_u8(kGame + 0x9480) & 7) &&
           !(bus_read_u8(kGame + 0x82B8) & 0x60) && !(bus_read_u8(kGame + 0x82B9) & 1) && !bus_read_u16(kGame + 0x82A4) &&
           !(bus_read_u8(kGame + 0x82B7) & 8);
}

void run() {
    static std::uint32_t was = 0;
    static int moved = 0;
    const std::uint32_t place = bus_read_u32(0x02001004);
    const std::uint32_t figure = bus_read_u32(0x0200C3C8) ^ bus_read_u32(0x0200C408);
    if ((place ^ figure) != was) was = place ^ figure, moved = 4;
    else if (moved) --moved;
    int hurry;
    g_run.step(g_held, {bus_read_u8(kStage), on_foot(), moved != 0}, m3extras::get(m3extras::kRun), hurry);
    if (hurry >= 0) bus_write_u16(kCount, std::uint16_t(hurry));
}

// SELECT has no use among the goods. The game writes the page anew when one turns to it, so it is
// set to the one beside, and L or R brings it back. Returns that key alone, or what is held.
std::uint16_t goods() {
    constexpr std::uint32_t kWindow = 0x02016028, kTab = 0x02018E32, kPeople = 0x02018CD8, kItems = 0x080E5108;
    constexpr int kPress = 12;
    static bool held = true;
    static int turning = 0;
    static std::uint16_t key = 0, to = 0;
    const bool select = !(g_held & m3page::Select), pressed = select && !held;
    held = select;
    const std::uint16_t tab = bus_read_u16(kTab), party = bus_read_u16(kWindow + 0x2DFA);
    const bool open = bus_read_u8(kGame) == 10 && bus_read_u8(0x02004848) == 9 && bus_read_u8(kWindow + 0x4260) == 0;
    if (turning > kPress) {
        // The menu only takes a key when none was held before.
        if (--turning == kPress) bus_write_u16(kTab, std::uint16_t(to ? to - 1 : 1));
        return turning == kPress ? std::uint16_t(0x3FF & ~key) : 0x3FF;
    }
    if (turning) {
        if (open && tab != to && --turning) return std::uint16_t(0x3FF & ~key);
        if (open && tab != to) bus_write_u16(kTab, to);
        turning = 0;
        return g_held;
    }
    if (!pressed || !open || !m3extras::get(m3extras::kSort) || tab >= party || party > 4) return g_held;
    // Not while something is asked or told, or another key is held.
    if ((bus_read_u8(kWindow + 0x41DA) & 1) || (bus_read_u8(kWindow + 0x41C6) & 1) ||
        (g_held | m3page::Select) != 0x3FF)
        return g_held;
    const std::uint32_t who = bus_read_u32(kPeople + 4u * tab);
    if (who < 0x02000000 || who >= 0x02040000 - 0x6C) return g_held;
    Goods g;
    g.worn = bus_read_u32(who + 0x38);
    for (unsigned i = 0; i < 16; ++i) g.item[i] = bus_read_u8(who + 0x3C + i), g.count[i] = bus_read_u16(who + 0x4C + 2 * i);
    if (!sort(g, [](std::uint8_t id) {
            const std::uint32_t at = kItems + 0x6Cu * id;
            return Kind{int(bus_read_u32(at + 4)), bus_read_u16(at + 0x4E)};
        }))
        return g_held;
    bus_write_u32(who + 0x38, g.worn);
    for (unsigned i = 0; i < 16; ++i) bus_write_u8(who + 0x3C + i, g.item[i]), bus_write_u16(who + 0x4C + 2 * i, g.count[i]);
    to = tab;
    key = tab ? m3page::R : m3page::L;
    turning = kPress + 3;
    return 0x3FF;
}
}  // namespace

void frame(std::uint16_t held) {
    g_held = held;
    run();
    static bool other = false;  // the game sees other keys than the player's
    std::uint16_t seen = g_run.keys(held);
    if (seen == held) seen = goods();
    if ((seen != held || other) && m3page::stand_in_keys) m3page::stand_in_keys(seen != held ? seen : -1);
    other = seen != held;
}

void state_loaded() { g_run.forget(); }
}  // namespace m3handy
