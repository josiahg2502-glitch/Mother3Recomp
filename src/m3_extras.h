#pragma once
#include <array>
#include <atomic>

// What the remaster adds to the game and a player can turn off: each is a line in the F11 menu and
// a value in config.ini. A new one needs its name and its row here, nothing else.
namespace m3extras {
enum Extra { kLook, kFigures, kLetters, kStage, kBattleLight, kWater, kRumble, kPlaces, kEcho, kScenes, kTimes, kWeather, kWind, kCards, kTheater, kLog, kRecap, kTextSize, kTextSpeed, kCalm, kColorHelp, kOneHand, kRun, kSort, kCount };
struct Item {
    const char *key, *ui, *section, *label, *help;  // the names in config.ini and in the menu
    int standard, most;                             // 0 to most; 1 is a switch
    const char* const* names;                       // of the values, null for a switch
};
inline constexpr const char* kLooks[] = {"Original", "Faithful", "Vivid"};
inline constexpr const char* kSprites[] = {"As the art style", "Original sprites", "Shaded"};
inline constexpr const char* kLines[] = {"As the art style", "Pixels", "Smooth lines"};
inline constexpr const char* kStrengths[] = {"Off", "Soft", "Full"};
inline constexpr const char* kRecaps[] = {"Off", "After 3 days", "Every time"};
inline constexpr const char* kSizes[] = {"Normal", "Large", "Largest"};
inline constexpr const char* kPaces[] = {"As in the save", "Slow", "Medium", "Fast", "Very fast"};
inline constexpr const char* kWeak[] = {"Off", "Red", "Green", "Blue"};
inline constexpr const char* kHands[] = {"Off", "Left hand", "Right hand"};
inline constexpr const char* kRuns[] = {"As in the original", "At a press", "While held"};
inline constexpr const char* kCardLooks[] = {"Original", "Clean letters", "With pictures"};
inline constexpr std::array<Item, kCount> kItems{{
    {"m3_look", "m3.look", "Graphics", "Art style",
     "Original: only wider. Faithful: the game's colors with soft light. Vivid: bold, as in version 2.0.", 1, 2, kLooks},
    {"m3_figures", "m3.figures", "Graphics", "Characters", "People, animals and foes as the game drew them, or with light and shade of their own.", 0, 2, kSprites},
    {"m3_letters", "m3.letters", "Graphics", "Lettering", "Dialogue, menus and battles in the game's own pixels or in smooth lines.", 0, 2, kLines},
    {"m3_stage", "m3.stage", "Graphics", "Battle backgrounds", "The patterns behind a fight in the game's own pixels or in smooth lines.", 0, 2, kLines},
    {"m3_battle_light", "m3.battle_light", "Graphics", "Battle lights",
     "PSI, fire and lightning light up the stage and the foes.", 1, 1, nullptr},
    {"m3_water", "m3.water", "Graphics", "Water reflections",
     "Water shows who and what stands by it, and rings around feet.", 1, 1, nullptr},
    {"m3_rumble", "m3.rumble", "Controller", "Rumble", "Hits, quakes and combo beats can be felt.", 2, 2, kStrengths},
    {"m3_places", "m3.places", "Audio", "Water and fire nearby", "Rivers, waterfalls and fires are heard from where they are.", 1, 1, nullptr},
    {"m3_echo", "m3.echo", "Audio", "Room echo", "A light echo in caves, halls and churches.", 1, 1, nullptr},
    {"m3_scenes", "m3.scenes", "Graphics", "Scene lighting", "Key scenes have light and shade set by hand.", 1, 1, nullptr},
    {"m3_times", "m3.times", "Graphics", "Changing Tazmily", "The village's light follows the story's chapters.", 1, 1, nullptr},
    {"m3_weather", "m3.weather", "Graphics", "Weather and air", "Puddles after rain, drifting fog and dust in the sunlight.", 1, 1, nullptr},
    {"m3_wind", "m3.wind", "Graphics", "Wind and breath", "Grass gives way to feet, cloth stirs, and breath shows in the snow.", 1, 1, nullptr},
    {"m3_cards", "m3.cards", "Graphics", "Chapter titles and credits",
     "Clean lettering before views of the game, like the title.", 2, 2, kCardLooks},
    {"m3_theater", "m3.keep_scenes", "Extras", "Keep scenes for the theater",
     "Every longer scene you see is kept. Each takes about 100 KB.", 1, 1, nullptr},
    {"m3_log", "m3.keep_log", "Extras", "Keep past dialogue",
     "What is said is kept as you hear it, to read again.", 1, 1, nullptr},
    {"m3_recap", "m3.recap_when", "Extras", "Recap after a break",
     "Where was I? comes up by itself when you continue.", 1, 2, kRecaps},
    {"m3_text_size", "m3.text_size", "Graphics", "Text size", "How large the window is in which people speak.", 0, 2, kSizes},
    {"m3_text_speed", "m3.text_speed", "Speed", "Text speed", "How fast the words come when people speak.", 0, 4, kPaces},
    {"m3_calm", "m3.calm", "Accessibility", "Less flashing", "Bright flashes are held back. Everything else stays as it is.", 0, 1, nullptr},
    {"m3_color_help", "m3.color_help", "Accessibility", "Color help", "Moves colors apart for eyes that see red, green or blue weakly.", 0, 3, kWeak},
    {"m3_one_hand", "m3.one_hand", "Accessibility", "One hand",
     "Left: LB, LT, stick press, Back or WASD, E, Q, Space, R. Right: right stick, RB, RT, Y or arrows, Ctrl, Shift, /.", 0, 2, kHands},
    {"m3_run", "m3.run", "Speed", "Run with B", "Without charging first: a press of B starts it, or it lasts as long as B is held.", 0, 2, kRuns},
    {"m3_sort", "m3.sort", "Speed", "Sort goods with SELECT", "In the Goods menu: food and cures first, then what helps in fights and what can be worn.", 1, 1, nullptr},
}};
// The HD view and the sounds around the player are built for Windows only, and these change nothing else.
constexpr bool works(Extra e) {
#if defined(_WIN32)
    return (void)e, true;
#else
    switch (e) {
    case kLook: case kFigures: case kLetters: case kStage: case kBattleLight: case kWater: case kPlaces: case kEcho:
    case kScenes: case kTimes: case kWeather: case kWind: case kCards: case kTextSize: case kCalm: case kColorHelp: return false;
    default: return true;
    }
#endif
}
inline std::array<std::atomic<int>, kCount>& values() {
    static std::array<std::atomic<int>, kCount> v{};
    static const bool ready = [] {
        for (int i = 0; i < kCount; ++i) v[i] = kItems[i].standard;
        return true;
    }();
    (void)ready;
    return v;
}
// The choices that decide most of the picture stand before the others of their section.
inline constexpr int kFirst = 4;
inline int get(Extra e) { return values()[e].load(std::memory_order_relaxed); }
inline void set(int e, int value) { values()[e] = value < 0 ? 0 : value > kItems[e].most ? kItems[e].most : value; }
}  // namespace m3extras
