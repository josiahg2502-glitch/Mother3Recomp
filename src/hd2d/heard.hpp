#pragma once
// What can be heard on a map, and from where. Every place here was told by eye on the map itself:
// colors know neither a river from the sea nor a cave from a wooden floor.
#include "stage.hpp"
#include "../m3_ambience.h"
#include <algorithm>
#include <cmath>
#include <span>
#include <vector>

namespace heard {
using m3ambience::kFall;
using m3ambience::kFire;
using m3ambience::kRiver;

// All the water of these maps runs.
inline constexpr int kRivers[]={3,18,20,22,23,32,44,53,70,182,218,220,400,411,412};
struct Place{int id,kind;float x0,y0,x1,y1,loud;};
inline constexpr Place kPlaces[]={
    {4,kRiver,170,0,206,240,.8f},{33,kRiver,170,0,206,240,.8f},              // into the sea
    {835,kRiver,319,77,357,150,.7f},{98,kRiver,466,410,545,475,.6f},{470,kRiver,248,90,264,150,.5f},
    {53,kFall,224,495,284,655,1},{70,kFall,224,495,284,655,1},{411,kFall,270,40,334,125,1},
    {661,kFall,174,340,274,465,.9f},{661,kFall,174,514,274,768,.9f},{662,kFall,174,340,274,465,.9f},{662,kFall,174,514,274,768,.9f},
    {101,kFire,184,111,184,111,.8f},{110,kFire,255,122,255,122,.9f},           // hearths
    {103,kFire,239,105,239,105,.35f},{141,kFire,232,106,232,106,.35f},         // behind the door of a stove
    {99,kFire,336,144,336,144,.5f},{99,kFire,464,96,464,96,.5f},{99,kFire,576,96,576,96,.5f},{99,kFire,704,144,704,144,.5f},
    {119,kFire,216,164,216,164,.45f},{341,kFire,206,127,206,127,.35f},
};
// How rooms answer: rock and soil, stone halls, the church, tunnels.
struct Room{int from,to;float echo,size;};
inline constexpr Room kRooms[]={
    {38,38,.42f,.5f},{40,40,.42f,.5f},{43,43,.42f,.5f},{45,45,.42f,.5f},{54,54,.34f,.2f},{93,94,.36f,.3f},{96,96,.42f,.5f},{99,99,.46f,.8f},
    {130,130,.50f,.9f},{170,170,.50f,.9f},                                     // the church
    {177,178,.40f,.5f},{185,186,.40f,.6f},{323,323,.36f,.4f},{372,378,.36f,.4f},{380,380,.40f,.5f},{381,386,.42f,.6f},{387,395,.24f,.1f},
    {396,399,.42f,.6f},{400,401,.42f,.5f},{402,402,.42f,.6f},{404,405,.42f,.6f},{409,414,.40f,.5f},{416,416,.40f,.5f},{418,420,.40f,.5f},{427,427,.42f,.6f},
    {450,451,.42f,.6f},{462,464,.24f,.2f},{466,466,.36f,.3f},{468,468,.24f,.1f},{470,470,.36f,.3f},{500,502,.40f,.6f},{504,508,.40f,.6f},{553,555,.40f,.5f},
    {620,665,.44f,.7f},                                                       // Osohe Castle
    {706,708,.44f,.9f},{802,802,.44f,.9f},{804,807,.40f,.7f},{809,810,.44f,.9f},{895,899,.42f,.9f},
};

struct Sounds {
    int id=-1;
    std::vector<Place> places;
    const Room* room=nullptr;

    void enter(const Stage& s){
        id=s.id;places.clear();room=nullptr;
        for(const auto& p:kPlaces)if(p.id==id)places.push_back(p);
        for(const auto& r:kRooms)if(id>=r.from&&id<=r.to)room=&r;
        if(std::find(std::begin(kRivers),std::end(kRivers),id)==std::end(kRivers))return;
        const Image& a=s.original;
        constexpr int B=32;
        for(int y=0;y+B<=a.h;y+=B)for(int x=0;x+B<=a.w;x+=B){
            int wet=0;
            for(int v=2;v<B;v+=4)for(int u=2;u<B;u+=4){
                const size_t i=size_t(y+v)*a.w+x+u;
                wet+=s.room?s.look.water.size()>i&&s.look.water[i]:hd2d::isWaterColor(a.pixel[i]);
            }
            if(wet>20)places.push_back({id,kRiver,float(x),float(y),float(x+B),float(y+B),1});
        }
    }
    // `cx`,`cy` is the middle of the view; the fires are those that move about, as x,y pairs.
    m3ambience::Heard at(const Stage& s,float cx,float cy,std::span<const std::array<float,2>> fires){
        if(id!=s.id)enter(s);
        m3ambience::Heard h;
        struct Sum{float loud=0,weight=0,side=0;} sum[m3ambience::kKinds];
        auto add=[&](int kind,float x0,float y0,float x1,float y1,float loud){
            const float dx=std::clamp(cx,x0,x1)-cx,dy=std::clamp(cy,y0,y1)-cy,d=std::sqrt(dx*dx+dy*dy);
            const float reach=kind==kFire?190.f:kind==kRiver?230.f:420.f,near_=std::max(0.f,1-std::max(0.f,d-16)/reach);
            const float l=loud*near_*near_;
            auto& t=sum[kind];
            t.loud=std::max(t.loud,l);t.weight+=l*l;t.side+=l*l*std::clamp(((x0+x1)*.5f-cx)/150.f,-1.f,1.f);
        };
        for(const auto& p:places)add(p.kind,p.x0,p.y0,p.x1,p.y1,p.loud);
        for(const auto& f:fires)add(kFire,f[0],f[1],f[0],f[1],.8f);
        for(int k=0;k<m3ambience::kKinds;k++)if(sum[k].weight>0){
            // Never quite silent on the far side: these are places outdoors, not headphones.
            const float side=sum[k].side/sum[k].weight*.8f;
            h.loud[k]={sum[k].loud*std::sqrt(.5f*(1-side))*1.4142f,sum[k].loud*std::sqrt(.5f*(1+side))*1.4142f};
            for(float& l:h.loud[k])l=std::min(l,1.f);
        }
        if(room)h.echo=room->echo,h.size=room->size;
        return h;
    }
};

// Where flames are drawn as sprites. Elsewhere lamps, signs and doors look just as hot.
inline bool burning(int id){return id==15||(id>=81&&id<=83)||id==92||id==340;}
// Hot all over, and without an outline.
inline bool fiery(const Image& art){
    int all=0,hot=0,rim=0,dark=0;
    auto solid=[&](int x,int y){return unsigned(x)<unsigned(art.w)&&unsigned(y)<unsigned(art.h)&&art.pixel[size_t(y)*art.w+x];};
    for(int y=0;y<art.h;y++)for(int x=0;x<art.w;x++){
        const Color c=art.pixel[size_t(y)*art.w+x];
        if(!c)continue;
        const int r=c>>16&255,g=c>>8&255,b=c&255;
        ++all;hot+=r>170&&r>=g&&r-b>70;
        if(solid(x-1,y)&&solid(x+1,y)&&solid(x,y-1)&&solid(x,y+1))continue;
        ++rim;dark+=r<72&&g<72&&b<72;
    }
    return all>=40&&dark*4<rim&&hot*10>all*8;
}
}  // namespace heard
