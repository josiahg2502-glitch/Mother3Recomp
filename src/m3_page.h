#pragma once

#include <cstddef>
#include <cstdint>

#include "host_overlay.h"
#include "m3_backdrop.h"

// Pages of this port that stand before the game: the music room and the galleries. While one is
// open the whole machine is kept aside in memory. The game itself waits, but its sound and its
// functions can be used, and closing the page brings back the very moment it was opened at.
namespace m3page {
enum Key : std::uint16_t { A = 1, B = 2, Select = 4, Start = 8, Right = 16, Left = 32, Up = 64, Down = 128, R = 256, L = 512 };

// Draws on a sheet of 320 by 180 in the middle of the display.
struct Pen {
    gbarecomp::HostOverlay* to;
    float u, left, top;
    explicit Pen(gbarecomp::HostOverlay* overlay);
    void box(float x, float y, float w, float h, gbarecomp::OverlayColor c, float round = 0) const;
    void dot(float x, float y, float radius, gbarecomp::OverlayColor c) const;
    void text(float x, float y, float size, gbarecomp::OverlayColor c, const char* words,
              gbarecomp::OverlayAlign align = gbarecomp::OverlayAlign::Left) const;
    float width(const char* words, float size) const;
    void frame(float x, float y, float w, float h, float round, float thick, gbarecomp::OverlayColor c) const;
    void line(float x0, float y0, float x1, float y1, float thick, gbarecomp::OverlayColor c) const;
    void ring(float x, float y, float radius, float thick, gbarecomp::OverlayColor c) const;
    void arc(float x, float y, float radius, float thick, float from, float to, gbarecomp::OverlayColor c) const;  // in turns, from the top
    // Smaller where there is no room for it.
    void fit(float x, float y, float size, float room, gbarecomp::OverlayColor c, const char* words,
             gbarecomp::OverlayAlign align = gbarecomp::OverlayAlign::Left) const;
    float seconds() const;             // of a clock that only runs on
    void dim(std::uint8_t how) const;  // the picture behind
    void unveil() const;               // the backdrop comes out of the dark
};

struct Page {
    virtual ~Page() = default;
    virtual void open() = 0;                       // the game waits now
    virtual void leave() {}                       // also called when loading a save bypasses B
    virtual void frame(std::uint16_t pressed) = 0; // once a frame; held directions repeat
    virtual void draw(const Pen& pen) const = 0;
};

// The pages call the game's own routines where English v1.3 has them: no page opens with any other version.
extern bool available;
void show(Page* page);
void close();   // goes back once A and B are let go
bool shown();   // from the wish to open it until the game is back
bool aside();   // the game is kept aside

// Runs a function of the game while it waits, one a frame, in the order asked. While the game
// runs, it goes on afterwards where it was.
void call(std::uint32_t function, std::uint32_t r0 = 0, std::uint32_t r1 = 0, std::uint32_t r2 = 0);

// Lets the game really run, from this function on and with a fresh stack; `prepare` sets it up
// just before. Until then it waits, or goes on with what it ran last.
void play(std::uint32_t function, void (*prepare)());
bool playing();
void halt();  // it stands still again, silent

// Goes to the machine in RunOptions::aside_state and lets the game run on from there.
void go_to_moment();
bool at_moment();
bool moment_failed();
// What the game sees of the keys while a page is open, active low; nothing at first.
void game_sees(std::uint16_t keys);
std::uint16_t host_keys();
extern void (*stand_in_keys)(int);  // hands that to the game, or -1 for the real keys
extern void (*before_open)();       // the game is kept aside, and the page about to open
int request();        // RunOptions::aside_request
void tick(std::uint16_t keys);  // once per VBlank, with the active-low keys
void state_loaded();  // back, or somewhere else altogether
void render_overlay(gbarecomp::HostOverlay* overlay);
void trace(int (*action)(const char*));  // test aid, see m3_page_trace.cpp
}  // namespace m3page
