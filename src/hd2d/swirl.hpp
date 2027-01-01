#pragma once
// The sweep into a fight. The game freezes the field, drains its color and
// slides a tinted layer over it. The HD field stays up and takes the same
// change, measured each frame from the native picture before and after it.
#include "scene.hpp"
#include "parallel.hpp"
#include <memory>
#include <utility>

struct Swirl {
    std::vector<Color> before;     // native pixels of the last HD field frame
    std::shared_ptr<const Image> field;  // that frame; alpha 2 marks characters, which keep their color
    std::vector<uint8_t> out;
    bool on=false;
    Scene::Spread spread;
    float left=0,top=0,cx=0,cy=0,zoom=1; // where the original screen lay in that frame
    std::array<Color,256> palette{};     // the game's colors then, and how much of the map has each
    std::array<unsigned,256> usage{};
    std::array<Color,256> cast{};        // the colors of the characters then
    // How a fade has moved each of the 256 levels of red, green and blue since, told by the characters' colors.
    std::array<std::array<float,256>,3> dimmed(const FieldFrame& f)const{
        const auto live=colors(f,0x200);
        std::array<std::array<float,256>,3> out{};
        for(int c=0;c<3;c++){
            std::array<std::vector<int>,32> seen;
            for(int i=0;i<256;i++)if(i%16&&cast[i]&0xffffff)seen[cast[i]>>(16-8*c)>>3&31].push_back(int(live[i]>>(16-8*c)&255));
            int last=-1;
            float level=0;
            for(int n=0;n<32;n++){
                if(seen[n].empty())continue;
                auto mid=seen[n].begin()+seen[n].size()/2;
                std::nth_element(seen[n].begin(),mid,seen[n].end());
                const int at=n<<3|n>>2;
                const float from=last<0?float(*mid):level;
                for(int v=std::max(0,last+1);v<=at;v++)out[c][v]=last<0?from:from+(*mid-from)*(v-last)/(at-last);
                last=at;level=float(*mid);
            }
            for(int v=last+1;v<256;v++)out[c][v]=last<0?float(v):level;
        }
        return out;
    }
    static std::array<Color,256> colors(const FieldFrame& f,int from=0){
        std::array<Color,256> all{};
        for(int i=0;i<256;i++)all[i]=gba_scene::expandBgr555(std::uint16_t(f.pal.u16(from+2*i)));
        return all;
    }

    static float gray(Color c){return .299f*(c>>16&255)+.587f*(c>>8&255)+.114f*(c&255);}

    // Menus and the battle sweep go on from the picture on screen.
    void keep(const FieldFrame& f,const Scene& s,std::shared_ptr<const Image> hd){
        before=f.screen.pixel;
        field=std::move(hd);
        palette=colors(f);cast=colors(f,0x200);usage=s.stage.usage;
        spread=s.spread;left=float(s.left);top=float(s.top);cx=s.cx;cy=s.cy;zoom=s.zoom;
        if(!s.sweep.on||!s.clean)return;
        // The first panes are no part of the field.
        field=s.clean;
        for(size_t i=0;i<before.size();i++)if(s.sweep.over[i])before[i]=0;
    }

    static bool layout(const FieldFrame& f){
        const unsigned blend=f.io.u16(0x50);
        return (f.io.u16(0)&0xfd87)==0x1d00&&   // some maps show a third layer of their own
            (blend&0xc1)==0x41&&f.tags.size()==240*160;
    }
    // Its very first frame is torn: the game is still writing it as the screen is drawn.
    bool begun=false;
    bool begins(const FieldFrame& f){
        const bool now=layout(f)&&f.io.u16(0x50)>>8==0x1e&&(f.io.u16(0x52)&0x1f1f)==0x070c&&
            std::any_of(f.tags.begin(),f.tags.end(),[](unsigned t){return t<0xfffe&&(t&255)==128;});
        return !std::exchange(begun,now)&&now;
    }
    // What a color is made of: 1, its brightness, and how far red and blue are from that.
    static std::array<float,4> parts(Color c){
        const float g=gray(c);
        return {1,g,float(c>>16&255)-g,float(c&255)-g};
    }

    bool draw(const FieldFrame& f){
        const auto covers=[](unsigned t){return t<0xfffe&&(t&255)==128;};
        if(before.empty()||!field||!layout(f)||std::none_of(f.tags.begin(),f.tags.end(),covers))return on=false;
        // The field: now = fit * parts(before), from the game's own colors then and now. The
        // picture may still scroll by a pixel, so it does not tell. The color drains bit by bit.
        float fit[3][4]={};
        {
            const auto live=colors(f);
            double m[4][7]={},total=0;
            for(int i=1;i<256;i++){
                const double w=usage[i];
                if(!w||i%16==0)continue;
                const auto p=parts(palette[i]);
                total+=w;
                for(int r=0;r<4;r++){
                    for(int c=0;c<4;c++)m[r][c]+=w*p[r]*p[c];
                    for(int c=0;c<3;c++)m[r][4+c]+=w*p[r]*float(live[i]>>(16-8*c)&255);
                }
            }
            if(!total)return on=false;
            // A map of few colors goes by brightness.
            m[1][1]+=.01*total;m[2][2]+=2.*total;m[3][3]+=2.*total;
            for(int k=0;k<4;k++)for(int r=0;r<4;r++)if(r!=k){
                const double q=m[r][k]/m[k][k];
                for(int c=k;c<7;c++)m[r][c]-=q*m[k][c];
            }
            for(int c=0;c<3;c++)for(int k=0;k<4;k++)fit[c][k]=float(m[k][4+c]/m[k][k]);
        }
        const auto apply=[&](int c,const std::array<float,4>& p){return fit[c][0]+fit[c][1]*p[1]+fit[c][2]*p[2]+fit[c][3]*p[3];};
        // Under a pane: its color plus the share of the field the game blends in.
        const float share=std::min(16u,unsigned(f.io.u16(0x52)>>8&31))/16.f;
        float pane[3]={},error=0,trace=0;
        {
            std::array<std::vector<float>,3> rest;
            double n=0,x=0,y=0,xx=0,xy=0;
            for(int i=0;i<240*160;i+=3){
                if(!before[i]||!covers(f.tags[i]))continue;
                const auto p=parts(before[i]);
                const Color c=f.screen.pixel[i];
                for(int k=0;k<3;k++)rest[k].push_back(float(c>>(16-8*k)&255)-share*apply(k,p));
                const double g=p[1],v=gray(c);
                n++;x+=g;y+=v;xx+=g*g;xy+=g*v;
            }
            if(n){
                for(int k=0;k<3;k++){
                    auto mid=rest[k].begin()+rest[k].size()/2;
                    std::nth_element(rest[k].begin(),mid,rest[k].end());
                    pane[k]=*mid;
                }
                if(n*xx-x*x>1e-6*n*xx)trace=float((n*xy-x*y)/(n*xx-x*x));
            }
        }
        for(int i=0;i<240*160;i+=3){
            const unsigned t=f.tags[i];
            if(!before[i]||(t&255)<128)continue;
            const auto p=parts(before[i]);
            for(int c=0;c<3;c++){
                const float v=apply(c,p);
                error+=std::abs((covers(t)?pane[c]+share*v:v)-int(f.screen.pixel[i]>>(16-8*c)&255));
            }
        }
        // A window on this layer is opaque: what lies behind it leaves no trace.
        // Once a sweep has begun it goes on, down to black.
        on=on||(error/(240*160)<16&&trace>.15f);
        if(!on)return false;
        const int width=field->w,height=field->h;
        spread.look(f.tags);
        spread.px=.5f+(left+spread.x-cx)*zoom/width;spread.py=.5f+(top+spread.y-cy)*zoom/height;
        const auto way=spread.way(width,height);
        out.resize(3*field->pixel.size());
        const auto own=dimmed(f);
        parallel::rows(height,[&](int from,int to){
            for(int y=from;y<to;y++){
                const Color* s=&field->pixel[size_t(y)*width];
                uint8_t* d=&out[size_t(3)*y*width];
                for(int x=0;x<width;x++,d+=3){
                    const bool over=covers(f.tags[way(x,y)]),actor=s[x]>>24==2;
                    const auto p=parts(s[x]);
                    for(int c=0;c<3;c++){
                        const float v=float(s[x]>>(16-8*c)&255);
                        const float bare=actor?own[c][size_t(v)]:std::clamp(apply(c,p),0.f,255.f);
                        d[c]=uint8_t(std::clamp((over?pane[c]+share*bare:bare)+.5f,0.f,255.f));
                    }
                }
            }
        });
        return true;
    }
};
