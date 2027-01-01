#pragma once
#include "hd2d.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// The game's rain is one sheet of streaks. This adds what gives it depth: finer rain
// behind it, a few big drops close by, and splashes where it meets the ground.
namespace rain {


// The maps whose layer 0 is the rain. Story scripts decide when it shows.
inline bool falls(int id){
    for(int m:{1,2,3,4,5,6,8,9,11,17,71,85,86,88,89,90,205,249})if(m==id)return true;
    return false;
}
struct Lens {float cx,cy,zoom;};       // the texel in the middle of the picture, output pixels per texel
enum Surface{none,land_,water,roof,wall};

inline std::uint32_t seed(int a,int b,int c){
    std::uint32_t h=std::uint32_t(a)*0x9e3779b1u^std::uint32_t(b)*0x85ebca77u^std::uint32_t(c)*0xc2b2ae3du;
    h^=h>>15;h*=0x2c1b3c6du;h^=h>>12;h*=0x297a2d39u;return h^h>>15;
}
inline float part(std::uint32_t h,int shift){return float(h>>shift&255)/256.f;}

inline void block(Image& f,int x,int y,int w,int h,Color c,int alpha){
    const int x0=std::max(0,x),x1=std::min(f.w,x+w),y0=std::max(0,y),y1=std::min(f.h,y+h);
    for(int j=y0;j<y1;j++)for(int i=x0;i<x1;i++){auto& p=f.pixel[size_t(j)*f.w+i];p=hd2d::mixRgb(p,c,alpha);}
}
// Streaks at another distance: pace is how fast they pass as the camera moves.
struct Sheet {float pace,gap,speed,length,width;int alpha;};
inline constexpr Sheet behind{.92f,9,190,9,.34f,120},before{1.35f,44,430,30,.8f,128};

inline void streaks(Image& f,const Sheet& s,const Lens& at,double time,Color tone,float amount){
    const float halfW=f.w*.5f/at.zoom,halfH=f.h*.5f/at.zoom,left=at.cx*s.pace-halfW,top=at.cy*s.pace-halfH;
    const float every=2*s.length+70;                     // from one drop to the next in a column
    const int wide=std::max(1,int(std::lround(s.width*at.zoom))),piece=std::max(1,int(std::lround(s.length*at.zoom/3)));
    for(int k=int(std::floor(left/s.gap));k<=int(std::floor((left+2*halfW)/s.gap));k++){
        const auto h=seed(k,int(s.gap),7);
        const double run=time*s.speed*(.9+.2*part(h,16))+part(h,8)*every;
        const float x=(k+part(h,0))*s.gap;
        const float first=float(run-std::floor((run-top)/every)*every)-every;
        for(float y=first;y<top+2*halfH+s.length;y+=every){
            const int px=int(std::floor((x-left)*at.zoom)),py=int(std::floor((y-top)*at.zoom));
            for(int i=0;i<3;i++)block(f,px,py-(i+1)*piece,wide,piece,tone,int(s.alpha*amount*(3-i)/3));
        }
    }
}
// Rain that falls in the scene itself: every drop has a place of its own on the map, comes down to it
// from above the picture and splashes there, behind whatever stands in front of it. A bar lies at a
// place of the world and is measured in texels of the picture.
struct Bar {float x,up,z,taper,dx,dy,w,h,r,g,b,a;};
struct Land {float up,z;Surface kind;Color under;};    // where a drop that is seen at a texel of the map arrives
// land(x,y) tells. how much: 0 to 1, as the rain comes and goes.
template<class Ask> void fall(std::vector<Bar>& out,const Lens& at,float wide,float high,double time,Color tone,float amount,float much,Ask land){
    out.clear();
    constexpr float cell=11,splash=.33f;
    const float from=std::max(270.f,high+40);           // never begins within the picture
    const auto bar=[&](float x,const Land& l,float up,float taper,float dx,float dy,float w,float h,Color c,float a){
        if(a>.01f)out.push_back({x,l.up+up,l.z,taper,dx,dy,w,h,(c>>16&255)/255.f,(c>>8&255)/255.f,(c&255)/255.f,std::min(1.f,a)});
    };
    const int i0=int(std::floor((at.cx-wide*.5f-12)/cell)),i1=int(std::floor((at.cx+wide*.5f+12)/cell));
    const int j0=int(std::floor((at.cy-high*.5f-12)/cell)),j1=int(std::floor((at.cy+high*.5f+from+20)/cell));
    for(int j=j0;j<=j1;j++)for(int i=i0;i<=i1;i++){
        const auto own=seed(i,j,11);
        const float there=std::clamp((much*1.15f-part(own,24))*7,0.f,1.f)*amount;
        if(there<=0)continue;
        const bool big=part(own,0)<.4f;
        const float speed=(big?400.f:310.f)*(.92f+.16f*part(own,8)),down=from/speed;
        const double turn=time/(down+splash+.06f)+part(own,16);
        const auto h=seed(i,j,20+int(std::fmod(std::floor(turn),1e6)));
        const float age=float(turn-std::floor(turn))*(down+splash+.06f);
        // Half a texel is as fine as the marks get.
        const float x=(i+std::floor(part(h,0)*cell*2)/(cell*2))*cell,y=(j+std::floor(part(h,8)*cell*2)/(cell*2))*cell;
        const float high_=from-age*speed,length=big?17.f:11.f;
        if(high_>-length){
            const float foot=std::max(0.f,high_);
            if(y-foot-length-12>at.cy+high*.5f||y-foot+12<at.cy-high*.5f)continue;
            const Land l=land(x,y);
            if(l.kind==wall)continue;                   // nothing falls onto an upright front
            const float w=big?.8f:.5f;
            bar(x,l,foot,1,-w*.5f,-(high_+length-foot),w,high_+length-foot,tone,(big?.7f:.5f)*there);
        }
        const float since=age-down;
        if(since<0||since>=splash||y-20>at.cy+high*.5f||y<at.cy-high*.5f-20)continue;
        const Land l=land(x,y);
        const int step=std::min(2,int(since/splash*3));
        const auto dot=[&](int dx,int dy,int w,int alpha,Color c){bar(x,l,0,0,dx*.5f,dy*.5f,w*.5f,.5f,c,alpha/255.f*there);};
        if(l.kind==water){
            static constexpr int reach[3][2]={{2,1},{4,2},{7,3}};
            const auto [rx,ry]=reach[step];const int alpha=200-50*step;
            // Light rings on dark water, dark ones on bright water.
            const Color u=l.under,ink=(u>>16&255)+2*(u>>8&255)+(u&255)>600?hd2d::mixRgb(u,0xff1c4a78u,150):tone;
            dot(-rx/2,-ry,rx,alpha,ink);dot(-rx/2,ry,rx,alpha,ink);
            for(int k=1-ry;k<ry;k++)dot(-rx,k,1,alpha,ink),dot(rx-1,k,1,alpha,ink);
        }else if(l.kind==land_||l.kind==roof){
            const int k=l.kind==roof||!big?170:255;      // alpha of 255
            if(step==0)dot(-1,-1,2,k,tone),dot(-1,0,2,k,tone);
            else if(step==1){
                dot(-3,-2,1,k*15/16,tone);dot(2,-2,1,k*15/16,tone);
                if(big)dot(0,-4,1,k*3/4,tone);
                dot(-2,-1,1,k*15/16,tone);dot(1,-1,1,k*15/16,tone);dot(-1,0,2,k*3/4,tone);
            }else{
                dot(-4,-1,1,k*3/4,tone);dot(3,-1,1,k*3/4,tone);
                if(l.kind==land_)dot(-3,0,2,k/2,tone),dot(1,0,2,k/2,tone),dot(-2,1,4,k/3,tone);
            }
        }
    }
}
// surface(x,y) says what lies at a texel of the map. Marks are half a texel fine.
template<class Ask> void splashes(Image& f,const Lens& at,double time,Color tone,float amount,Ask surface){
    constexpr int cw=17,ch=13;constexpr double beat=.52;
    const float halfW=f.w*.5f/at.zoom,halfH=f.h*.5f/at.zoom;
    const int u=std::max(1,int(std::lround(at.zoom/2)));
    for(int j=int(std::floor((at.cy-halfH)/ch));j<=int(std::floor((at.cy+halfH)/ch));j++)
    for(int i=int(std::floor((at.cx-halfW)/cw));i<=int(std::floor((at.cx+halfW)/cw));i++){
        const double turn=time/beat+part(seed(i,j,1),0);
        const auto h=seed(i,j,2+int(std::fmod(std::floor(turn),65536)));
        const float age=float(turn-std::floor(turn));
        const int X=i*cw+int(part(h,0)*cw),Y=j*ch+int(part(h,8)*ch);
        if(age>=.66f)continue;
        const int what=surface(X,Y),step=int(age/.22f);
        if(!what)continue;
        const int px=int(std::floor((X-at.cx+halfW)*at.zoom)),py=int(std::floor((Y-at.cy+halfH)*at.zoom));
        Color ink=tone;
        auto dot=[&](int dx,int dy,int w,int alpha){block(f,px+dx*u,py+dy*u,w*u,u,ink,int(alpha*amount));};
        if(what==water){
            static constexpr int reach[3][2]={{2,1},{4,2},{7,3}};
            const auto [rx,ry]=reach[step];const int alpha=200-50*step;
            // Light rings on dark water, dark ones on bright water.
            const Color under=f.get(px,py);
            if((under>>16&255)+2*(under>>8&255)+(under&255)>600)ink=hd2d::mixRgb(under,0xff1c4a78u,150);
            dot(-rx/2,-ry,rx,alpha);dot(-rx/2,ry,rx,alpha);
            for(int y=1-ry;y<ry;y++)dot(-rx,y,1,alpha),dot(rx-1,y,1,alpha);
        }else if(step==0)dot(-1,-1,2,250),dot(-1,0,2,250);
        else if(step==1)dot(-3,-2,1,240),dot(2,-2,1,240),dot(0,-4,1,190),dot(-2,-1,1,240),dot(1,-1,1,240),dot(-1,0,2,200);
        else dot(-4,-1,1,190),dot(3,-1,1,190),dot(-3,0,2,130),dot(1,0,2,130),dot(-2,1,4,90);
    }
}
}
