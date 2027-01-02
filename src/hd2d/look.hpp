#pragma once
// How far the HD view goes from the cartridge's own picture. The player chooses (m3_look).
#include <atomic>
#include <cstdlib>

namespace look {
// original: the game's pixels and colors as they are, only wider. faithful: the same colors, with
// soft light, shade and shadows, every mark on the game's own pixel grid. vivid: deeper colors,
// strong light and fine texture, as in version 2.0.
enum Style{original,faithful,vivid,styles};
inline std::atomic<int> chosen{faithful};
inline int style(){
    static const char* fixed=std::getenv("M3_HD2D_LOOK");      // to compare them
    return fixed?std::atoi(fixed):chosen.load(std::memory_order_relaxed);
}
inline bool own(){return style()!=vivid;}                      // the game's own colors stay
inline float ease(){return style()==original?0.f:style()==faithful?.5f:1.f;}   // how strong light and shade are

// The lettering, and the patterns behind a fight: as the look has them, in the game's own pixels, or drawn anew with smooth outlines.
enum Lines{match,pixels,smooth,lines};
inline std::atomic<int> letters{match},stage{match},figures{match};
inline bool drawn(const std::atomic<int>& which,const char* fixed){
    const int is=fixed?std::atoi(fixed):which.load(std::memory_order_relaxed);
    return is==smooth||(is!=pixels&&style()==vivid);
}
inline bool clean(){static const char* fixed=std::getenv("M3_HD2D_LETTERS");return drawn(letters,fixed);}
// Whether people, animals and foes get light and shade of their own; otherwise they are the cartridge's sprites.
inline bool modeled(){static const char* fixed=std::getenv("M3_HD2D_FIGURES");return drawn(figures,fixed);}
inline bool flowing(){static const char* fixed=std::getenv("M3_HD2D_STAGE");return drawn(stage,fixed);}
}
