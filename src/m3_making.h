#pragma once
// The making-of gallery: places and people of the game, the original beside what became of it.
namespace m3making {
struct View {
    bool on = false, people = false;
    int map = 0, left = 0, top = 0;  // a place, and where the original's screen begins in it
    float split = .5f;               // how much of the display the original has
    bool clay = false;               // the place without its colors: only form, light and shade
    int who = 0, facing = 0, step = -1;
    bool ready = false;              // set by whoever draws it: the picture is there
    int before = 0, now = 0, counted = -1;  // and how many colors a figure has, and whose they are
};
View& view();
void open();
}  // namespace m3making
