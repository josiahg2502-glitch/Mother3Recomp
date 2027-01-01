#pragma once
#include <cstdint>
#include <string>
#include <vector>

// The languages of the game. Every translation comes as a patch against the Japanese cartridge, in
// assets/languages; an UPS patch also leads back from its result, so any known version will do as
// the player's own copy. What this port says itself follows the language that is played.
namespace m3languages {
struct Language {
    const char* code;    // of the patch, the save file and the setting
    const char* name;    // in itself
    const char* sha1;    // of the whole game in it
    const char* by;      // who translated it
};
constexpr int kCount = 8;
extern const Language kAll[kCount];  // English first
constexpr int kOwn = -1;             // whatever the player's file holds

int of(const std::string& sha1);          // kOwn for a version not known
int named(const std::string& code);       // kOwn for none
int of_system();                          // what Windows itself speaks; English if the game does not
bool packed(const std::string& dir, int language);  // can be made from a known version

// The game in a language, from a known version of it. Empty where the patch is missing or broken.
std::vector<std::uint8_t> make(const std::string& dir, std::vector<std::uint8_t> rom, int from, int to);

// This port's own words, from the English ones; those it does not know stay as they are.
void speak(int language);
int spoken();
const char* say(const char* english);
inline std::string say(const std::string& english) { return say(english.c_str()); }

// "Chapter 2: Osohe Castle", and what stands between the names of a list.
std::string heading(int chapter, const std::string& place);
const char* next_of_list();
const char* last_of_list();
}  // namespace m3languages
