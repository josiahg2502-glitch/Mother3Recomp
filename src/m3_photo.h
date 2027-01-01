#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

struct Image;

// Photo mode: the game waits while the camera moves over the view, comes nearer, and takes a
// picture with a look and a frame. Pictures go to the folder "photos".
namespace m3photo {
struct View {
    bool on = false;
    float x = 0, y = 0;  // how far the camera is from where it was; the view keeps it inside
    float near_by = 1;   // 1 is the view as played
    bool words = false;  // windows and speech are in the picture
    int look = 0, blur = 0, frame = 0;
    std::string place;
};
View& view();
void start(std::filesystem::path folder);  // where pictures go
void open();
inline std::atomic<bool> asked{false};  // from another thread: open it at the next frame
void tick();  // once per VBlank
void finish();
void soften(::Image& picture);  // the background, before the words are put on
// The picture as it is about to be shown: takes it as 0x??RRGGBB, changes it, and keeps it if one is due.
void develop(std::vector<std::uint32_t>& pixel, int w, int h, bool field);
}  // namespace m3photo
