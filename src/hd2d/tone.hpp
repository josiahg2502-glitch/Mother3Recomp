#pragma once
// What the game's live palette makes of every color. The cartridge has 32 steps
// per channel, so a table of 32x32x32 holds each of its colors exactly; those in
// between, which only the HD view has, follow their nearest neighbors.
#include "parallel.hpp"
#include "rom.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace tone {
constexpr int side=32,cells=side*side*side;
using Matrix=std::array<std::array<float,4>,3>;

// Per cell, the entries of the field's palette it goes by, and how far.
struct Near {
    static constexpr int most=3;
    std::vector<std::array<uint8_t,most>> entry;
    std::vector<std::array<float,most>> share;
    std::vector<uint8_t> apart;           // how far the nearest one is
    std::array<bool,256> asked{};         // false: unused, or another entry speaks for this color
    void build(const std::array<Color,256>& palette,const std::array<unsigned,256>& usage){
        std::vector<int> list;
        asked={};
        for(int i=1;i<256;i++){
            if(!usage[i]||!palette[i]||i%16==0)continue;     // the first of each bank is see-through
            bool best=true;
            for(int j=1;j<256&&best;j++)
                best=j==i||j%16==0||palette[j]!=palette[i]||usage[j]<usage[i]||(usage[j]==usage[i]&&j>i);
            if(best)list.push_back(i),asked[i]=true;
        }
        entry.assign(cells,{});share.assign(cells,{});apart.assign(cells,255);
        if(list.empty())return;
        parallel::rows(side,[&](int from,int to){for(int r=from;r<to;r++)for(int g=0;g<side;g++)for(int b=0;b<side;b++){
            const int at=(r*side+g)*side+b;
            std::array<int,most> far;far.fill(1<<30);
            auto& who=entry[at];
            for(int i:list){
                const Color c=palette[i];
                const int x=int(c>>19&31)-r,y=int(c>>11&31)-g,z=int(c>>3&31)-b,d=2*x*x+4*y*y+z*z;
                for(int k=0;k<most;k++)if(d<far[k]){
                    for(int m=most-1;m>k;m--)far[m]=far[m-1],who[m]=who[m-1];
                    far[k]=d;who[k]=uint8_t(i);break;
                }
            }
            apart[at]=uint8_t(std::min(far[0],255));
            float sum=0;
            for(int k=0;k<most;k++){const float w=far[k]==1<<30?0:1/(.02f+far[k]);share[at][k]=w*w;sum+=w*w;}
            // A color unlike any in the palette goes by the overall change alone.
            const float trust=std::exp(-far[0]/90.f)/sum;
            for(float& w:share[at])w*=trust;
        }});
    }
};

// The overall change m plus, near each entry, what m gets wrong about it.
inline void fill(std::vector<Color>& table,const Near& near,const Matrix& m,const std::array<Color,256>& palette,const std::array<Color,256>& live){
    table.resize(cells);
    std::array<std::array<float,3>,256> miss{};
    auto of=[&](int o,float r,float g,float b){return m[o][0]*r+m[o][1]*g+m[o][2]*b+m[o][3];};
    for(int i=0;i<256;i++)if(near.asked[i]&&live[i])for(int o=0;o<3;o++)
        miss[i][o]=float(live[i]>>(16-8*o)&255)-of(o,float(palette[i]>>16&255),float(palette[i]>>8&255),float(palette[i]&255));
    // A dark pane that lights up in the evening says nothing about the dark wood around it.
    std::array<bool,256> lamp{};
    auto light=[](float r,float g,float b){return .3f*r+.6f*g+.1f*b;};
    for(int i=0;i<256;i++)if(near.asked[i]&&live[i]){
        const float day=light(float(palette[i]>>16&255),float(palette[i]>>8&255),float(palette[i]&255));
        lamp[i]=day<125&&light(miss[i][0],miss[i][1],miss[i][2])>40;
    }
    auto wide=[](int v){return float(v<<3|v>>2);};
    parallel::rows(side,[&](int from,int to){for(int r=from;r<to;r++)for(int g=0;g<side;g++)for(int b=0;b<side;b++){
        const int at=(r*side+g)*side+b;
        Color c=0xff;
        std::array<float,Near::most> share=near.share[at];
        float all=0,kept=0;
        for(int k=0;k<Near::most;k++){
            all+=share[k];
            if(lamp[near.entry[at][k]]&&(k||near.apart[at]))share[k]=0;
            kept+=share[k];
        }
        if(kept>0&&kept<all)for(float& w:share)w*=all/kept;
        for(int o=0;o<3;o++){
            float v=of(o,wide(r),wide(g),wide(b));
            for(int k=0;k<Near::most;k++)v+=share[k]*miss[near.entry[at][k]][o];
            c=c<<8|Color(std::clamp(int(v+.5f),0,255));
        }
        table[at]=c;
    }});
}

inline Color look(const std::vector<Color>& table,Color c){
    // Exact on the cartridge's own colors, blended between them.
    int at[3],part[3];
    for(int o=0;o<3;o++){
        const int v=int(c>>(16-8*o)&255)*31;
        at[o]=std::min(v/255,30);part[o]=v-at[o]*255;
        if(part[o]<18)part[o]=0;else if(part[o]>237)part[o]=255;   // five bits widened to eight are a hair off
    }
    if(!((part[0]%255)|(part[1]%255)|(part[2]%255)))
        return table[((at[0]+part[0]/255)*side+at[1]+part[1]/255)*side+at[2]+part[2]/255];
    float sum[3]={};
    for(int n=0;n<8;n++){
        float w=1;int i=0;
        for(int o=0;o<3;o++){const int up=n>>o&1;w*=(up?part[o]:255-part[o])/255.f;i=i*side+at[o]+up;}
        if(w<=0)continue;
        const Color q=table[i];
        for(int o=0;o<3;o++)sum[o]+=w*float(q>>(16-8*o)&255);
    }
    return 0xff000000u|Color(sum[0]+.5f)<<16|Color(sum[1]+.5f)<<8|Color(sum[2]+.5f);
}
}
