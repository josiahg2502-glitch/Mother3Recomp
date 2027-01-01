#include "m3_music.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "m3_chapter.h"
#include "m3_looks.h"
#include "m3_page.h"
#include "m3_words.h"
#include "runtime_arm.h"

namespace m3music {
namespace {
using namespace m3page;

constexpr std::uint32_t kStopAll = 0x0808FB50, kStart = 0x080038A4;
constexpr std::uint32_t kList = 0x080ECD4C;    // the Sound Player's songs: twelve bytes each, number, song, length in frames
constexpr std::uint32_t kTexts = 0x08086CF4;  // where the list of the titles is: they follow its head, one after the other
constexpr std::uint32_t kSongs = 0x08120E94, kPlayers = 0x08120E1C;
constexpr std::uint32_t kRhythm = 0x080EC578;  // songs with a combo, and how near a hit has to be
constexpr std::uint32_t kAsleep = 0x081135A8;  // battle songs and the same with a heartbeat
constexpr int kCount = 250, kRhythms = 119, kPairs = 57;

struct Song {
    std::string title;
    int id = 0, frames = 0, heartbeat = 0;  // the song that has the heartbeat, 0 without one
    int window = 0;                         // frames before and after the beat that count; 0 without a combo
    int chapter = 0;
};
constexpr const char* kChapters[] = {"Prologue", "Chapter 1", "Chapter 2", "Chapter 3", "Chapter 4",
                                     "Chapter 5", "Chapter 6", "Chapter 7", "Chapter 8"};
constexpr int kParts = int(std::size(kChapters));

struct Room final : Page {
    std::vector<Song> songs;
    std::array<int, kParts + 1> first{};
    int reached = 0;
    bool all = false;  // titles from later in the story too
    int at = 0, playing = -1, frames = 0, silent = 0;
    bool again = false, asleep = false;
    int clock = -1, beats = 0, since = 100, beat = 24;  // of the battle song: frames since its last beat and between two

    void read() {
        songs.clear();
        int part = 0;
        std::uint32_t title = bus_read_u32(kTexts);
        bool named = title >> 25 == 4 && bus_read_u16(title) == 0x7862;  // else the songs go by their numbers
        title += 0x212;
        for (int i = 0; i < kCount; i++) {
            Song s;
            s.id = bus_read_u16(kList + 12u * unsigned(i) + 2);
            s.frames = bus_read_u16(kList + 12u * unsigned(i) + 8);
            for (int c; named && (c = int(bus_read_u16(title))) != 0xFFFF; title += 2) {
                if (s.title.size() > 120) { named = false; break; }
                s.title += m3words::letter(unsigned(c));
            }
            title += 2;
            if (!named) s.title = "Song " + std::to_string(i + 1);
            // Each chapter begins with a tune of its own.
            constexpr int kOpens[] = {112, 113, 171, 431, 433, 419, 418, 411};
            if (part < kParts - 1 && s.id == kOpens[part]) first[size_t(++part)] = i;
            s.chapter = part;
            for (unsigned k = 1; k < unsigned(kRhythms); k++)
                if (bus_read_u16(kRhythm + 8 * k + 2) == unsigned(s.id)) s.window = bus_read_u8(kRhythm + 8 * k + 5);
            for (unsigned k = 1; k < unsigned(kPairs); k++)
                if (bus_read_u16(kAsleep + 4 * k) == unsigned(s.id)) s.heartbeat = bus_read_u16(kAsleep + 4 * k + 2);
            songs.push_back(std::move(s));
        }
        for (int c = part + 1; c <= kParts; c++) first[size_t(c)] = kCount;
    }
    void open() override {
        if (songs.empty()) read();
        reached = m3chapter::at([](std::uint32_t o) { return bus_read_u8(0x02000000 + o); }).chapter;
        playing = -1;
        frames = 0;
        call(kStopAll);
        // The stage of Club Titiboo, the sign of the band above it.
        backdrop().map = 304;
        backdrop().left = 60;
        backdrop().top = 72;
        band();
    }
    // The band plays along, four poses to a beat; without a song it waits. Not before the story has been there.
    void band() {
        auto& folk = backdrop().folk;
        folk.clear();
        if (reached < 5 && !all) return;
        const bool plays = playing >= 0 && clock >= 0 && silent < 60;
        const int t = beats * 4 + std::min(3, since * 4 / std::max(beat, 1));
        const auto there = [&](int id, int first_pose, int poses, int waits, int x, int foot) {
            folk.push_back({false, id, plays ? first_pose + t % poses : waits, x, foot});
        };
        there(113, 48, 8, 48, 250, 152);   // drums
        there(16, 56, 12, 76, 204, 176);   // bass
        there(114, 40, 11, 40, 232, 190);  // guitar
        there(111, 48, 9, 48, 268, 190);   // saxophone
        there(112, 40, 10, 40, 312, 192);  // theremin
    }
    void start(int i) {
        playing = i;
        frames = silent = beats = 0;
        clock = -1;
        since = 100;
        const Song& s = songs[size_t(i)];
        call(kStopAll);
        call(kStart, std::uint32_t(asleep && s.heartbeat ? s.heartbeat : s.id));
    }
    void frame(std::uint16_t pressed) override {
        play_on(pressed);
        if (backdrop().map) band();
    }
    void play_on(std::uint16_t pressed) {
        const int chapter = songs[size_t(at)].chapter;
        if (pressed & B) return close();
        if (pressed & Up) at = (at + kCount - 1) % kCount;
        if (pressed & Down) at = (at + 1) % kCount;
        if (pressed & Right) at = first[size_t((chapter + 1) % kParts)];
        if (pressed & Left) at = first[size_t((chapter + kParts - 1) % kParts)];
        if (pressed & R) all = !all;
        if (pressed & L) again = !again;
        if (pressed & Select) {
            asleep = !asleep;
            if (playing >= 0 && songs[size_t(playing)].heartbeat) start(playing);
        }
        if (pressed & (A | Start)) {
            if (playing == at) {
                playing = -1;
                call(kStopAll);
            } else start(at);
        }
        if (playing < 0) return;

        const Song& s = songs[size_t(playing)];
        const std::uint32_t row = kPlayers + 12u * bus_read_u16(kSongs + 8u * unsigned(s.id) + 4), player = bus_read_u32(row);
        const bool sounds = !(bus_read_u32(player + 4) >> 31) && bus_read_u16(player + 4);
        frames++;
        silent = sounds ? 0 : silent + 1;
        since++;
        // The game counts 24 steps to a beat, and so does the player of the song.
        const int now = int(bus_read_u32(player + 12)) + 1;
        if (sounds && now != clock) {
            if (clock >= 0 && now / 24 != clock / 24) {
                if (since < 90) beat = since;
                since = 0;
                beats = now > clock ? beats + 1 : 0;
            }
            clock = now;
        }
        const int length = std::max(s.frames, 120);
        if (!again && frames == length - 120 && length > 900)
            // As the game's own way to fade out, but without giving up the sound's turn for it.
            for (const auto [field, value] : {std::pair{0x24u, 6}, std::pair{0x26u, 6}, std::pair{0x28u, 0x101}})
                bus_write_u16(player + field, std::uint16_t(value));
        if (again ? silent > 90 : frames >= length) {
            const bool follows = at == playing;
            const int next = again ? playing : (playing + 1) % kCount;
            start(next);
            if (follows) at = next;
        }
    }
    std::string name(int i) const {
        const Song& s = songs[size_t(i)];
        return all || s.chapter <= reached ? s.title : "Song " + std::to_string(i + 1);
    }
    void draw(const Pen& p) const override {
        using gbarecomp::OverlayAlign;
        const auto& [kPaper, kRim, kInk, kDim, kHot, kShade] = m3looks::kClub;
        constexpr gbarecomp::OverlayColor kBlue{84, 214, 255, 255};
        p.unveil();
        m3looks::club(p, 8, 7, 160, 166);
        p.fit(16, 12, 12, 140 - p.width("A Play, stop    B Leave", 6.5f), kHot, "Music Room");
        p.text(160, 16, 6.5f, kDim, "A Play, stop    B Leave", OverlayAlign::Right);
        const int chapter = songs[size_t(at)].chapter;
        p.box(16, 28, 144, 12, kShade, 3);
        p.text(88, 29.5f, 8.5f, kInk, kChapters[chapter], OverlayAlign::Center);
        for (int c = 0; c < kParts; c++) {
            // One light for each chapter, and the one of this.
            const float x = c < 4 ? 30 + 7 * float(c) : 118 + 7 * float(c - 4);
            p.dot(x, 34, c == chapter ? 2.3f : 1.5f, c == chapter ? kHot : c <= reached ? kBlue : kDim);
        }
        p.text(18, 29.5f, 8, kBlue, "<");
        p.text(158, 29.5f, 8, kBlue, ">", OverlayAlign::Right);
        constexpr int kRows = 11;
        const int begin = first[size_t(chapter)], end = first[size_t(chapter + 1)];
        const int top = std::clamp(at - kRows / 2, begin, std::max(begin, end - kRows));
        for (int i = top; i < std::min(end, top + kRows); i++) {
            const float y = 43 + 10.3f * float(i - top);
            char number[8];
            std::snprintf(number, sizeof number, "%03d", i + 1);
            if (i == at) p.box(14, y - .6f, 143, 10.2f, kShade, 2.5f), p.box(14, y - .6f, 1.4f, 10.2f, kHot, .7f);
            p.text(18, y + .6f, 7, kDim, number);
            p.fit(34, y, 8, 114, i == playing ? kHot : kInk, name(i).c_str());
            if (songs[size_t(i)].window) p.dot(152, y + 4.5f, 1.5f, i == playing ? kHot : kBlue);
        }
        if (end - begin > kRows) {
            const float all_rows = float(end - begin), tall = 10.3f * kRows;
            p.box(160, 43, 1.6f, tall, kShade, .8f);
            p.box(160, 43 + tall * float(top - begin) / all_rows, 1.6f, tall * kRows / all_rows, kBlue, .8f);
        }
        std::string help = std::string("L ") + (again ? "Repeat: on" : "Repeat: off");
        const int shown = playing >= 0 ? playing : at;
        if (chapter > reached || all) help += all ? "    R Hide later titles" : "    R Show later titles";
        else if (!songs[size_t(shown)].heartbeat) help += "    Blue dot: a beat for combos";
        if (songs[size_t(shown)].heartbeat) help += asleep ? "    SELECT Heartbeat: on" : "    SELECT Heartbeat: off";
        p.fit(16, 161, 6.5f, 144, kDim, help.c_str());

        // The record player: what plays.
        m3looks::club(p, 178, 129, 134, 44);
        const float cx = 200, cy = 151, turn = playing < 0 ? .1f : float(frames) / 108;  // 33 turns a minute
        p.dot(cx, cy, 18.5f, {10, 8, 16, 255});
        for (float r : {16.5f, 14.2f, 11.9f, 9.6f}) p.ring(cx, cy, r, .35f, {70, 62, 92, 255});
        // Light lies on the grooves, and stays where it is.
        p.arc(cx, cy, 13.2f, 8, .84f, .90f, {255, 255, 255, 34});
        p.arc(cx, cy, 13.2f, 8, .34f, .40f, {255, 255, 255, 22});
        p.dot(cx, cy, 6.8f, kHot);
        for (int i = 0; i < 2; i++) p.arc(cx, cy, 4.8f, 1.2f, turn - std::floor(turn) + .5f * float(i), turn - std::floor(turn) + .5f * float(i) + .2f, {120, 30, 84, 255});
        p.dot(cx, cy, 1.1f, kPaper);
        // The arm swings over when something plays.
        const float done = playing < 0 ? 0 : std::min(1.f, float(frames) / float(std::max(songs[size_t(playing)].frames, 1)));
        const float way = playing < 0 ? 1.52f : 1.84f + .30f * done, ax = 217, ay = 135.5f;
        const float ex = ax + 21 * std::cos(way), ey = ay + 21 * std::sin(way);
        p.line(ax, ay, ex, ey, 1.3f, {206, 204, 222, 255});
        p.dot(ax, ay, 2.6f, {150, 146, 172, 255});
        p.dot(ex, ey, 1.6f, {240, 238, 250, 255});
        if (playing < 0) {
            p.text(266, 142, 8, kInk, "Pick a song", OverlayAlign::Center);
            p.text(266, 153, 6.5f, kDim, "and the stage is yours.", OverlayAlign::Center);
            return;
        }
        const Song& s = songs[size_t(playing)];
        p.fit(224, 133, 8, 84, kInk, name(playing).c_str());
        char time[32];
        std::snprintf(time, sizeof time, "%d:%02d / %d:%02d", frames / 3600, frames / 60 % 60, s.frames / 3600, s.frames / 60 % 60);
        p.text(224, 143, 6.5f, kDim, time);
        if (s.window) {
            // A combo has up to sixteen hits: one light for each beat.
            const int lit = beats % 16;
            const bool on = since <= s.window || (beat > 12 && since >= beat - s.window);
            for (int i = 0; i < 16; i++) {
                const float x = 226.5f + 5.3f * float(i);
                p.dot(x, 155, 1.9f, i <= lit && clock >= 0 ? kHot : kShade);
                if (i == lit && since < 10) p.dot(x, 155, 1.9f + 1.8f * (1 - float(since) / 10), m3looks::faint(kHot, 110));
            }
            // How near a hit has to be: the light stands in the middle at the beat.
            constexpr float kLane = 84, kMiddle = 266;
            const float whole = float(std::max(beat, 12)), t = float(since < beat / 2 ? since : since - beat);
            p.box(kMiddle - kLane / 2, 163.5f, kLane, 3, kShade, 1.5f);
            const float near = kLane * float(s.window) / whole;
            p.box(kMiddle - near, 162, 2 * near, 6, on ? kHot : kDim, 1.5f);
            if (since <= beat) p.dot(kMiddle + kLane * t / whole, 165, 2.1f, kInk);
        } else {
            p.box(224, 158, 84, 3, kShade, 1.5f);
            p.box(224, 158, 84 * done, 3, kHot, 1.5f);
        }
    }
} g_room;
}  // namespace

void open() { show(&g_room); }
}  // namespace m3music
