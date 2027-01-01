#pragma once
// What the original shows and holds at one moment.
#include "rom.hpp"
#include "gba_scene.hpp"
#include <array>
#include <cstdint>
#include <vector>

struct FieldFrame {
    struct RegionView {
        const uint8_t* p{};
        size_t n{};
        unsigned get(size_t i)const{return i<n?p[i]:0;}
        unsigned u16(size_t i)const{return get(i)|(get(i+1)<<8);}
        unsigned u32(size_t i)const{return u16(i)|(u16(i+2)<<16);}
    };
    RegionView ram,video,pal,objects,io;
    // What the PPU drew in front at each of the 240x160 pixels, and the scroll
    // it used. Tag layout: gba_ppu.h, latched_tags(). Empty without a record.
    std::vector<uint16_t> tags;
    std::array<int,4> hofs{},vofs{};
    std::vector<std::array<int,4>> waves;    // per line: across and down of layer 2, then of layer 3
    std::vector<int> sway;                   // how far the land ripples aside, per line and over again; empty when it stands still
    std::vector<std::array<int,2>> talk;     // per line: across and down of layer 0, which has the windows and words
    Image screen{240,160};

    // A dialogue bar or smoke can hide the PPU tag, but the wall still covers the actor.
    bool behindWall(const gba_scene::Snapshot& snap,const gba_scene::Sprite& part,int x,int y)const{
        return part.priority>snap.bg[2].priority&&snap.sampleBgPixel(2,x+hofs[2],y+vofs[2]);
    }
};
