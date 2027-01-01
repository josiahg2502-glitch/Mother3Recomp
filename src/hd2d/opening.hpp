#pragma once
// The pages before the game begins, drawn anew at the size of the display: the warning, the
// translators' page, the makers' logos and the title. Each is told by its original picture, whose
// colors it takes from every frame, so that it fades as the original does.
#include "rom.hpp"
#include "parallel.hpp"
#include "sprite32.hpp"
#include "opening_data.hpp"
#include <future>
#include <memory>
#include <span>

namespace opening {

struct Tone{float r,g,b;};
inline Tone tone(Color c){return {float(c>>16&255),float(c>>8&255),float(c&255)};}
inline Color pack(float r,float g,float b){
    const auto part=[](float v){return Color(std::clamp(v+.5f,0.f,255.f));};
    return 0xff000000u|part(r)<<16|part(g)<<8|part(b);
}
inline int apart(Color a,Color b){
    int most=0;
    for(int s:{0,8,16})most=std::max(most,std::abs(int(a>>s&255)-int(b>>s&255)));
    return most;
}

// One outline as the share of every pixel it covers.
struct Shape {
    int ink=0,x=0,y=0,w=0,h=0;
    std::vector<float> cover;
};
// Signed areas under each edge, summed up along the rows.
inline Shape draw(const Placed& p,float scale,float ox,float oy){
    struct Point{float x,y;};
    std::vector<std::vector<Point>> rings;
    const auto at=[&](const std::int16_t* v){return Point{(p.x+ox+(v[0]-p.slant*v[1])*p.wide)*scale,(p.y+oy+v[1]*p.high)*scale};};
    for(const std::int16_t* v=strokes+starts[p.mark],*end=strokes+starts[p.mark+1];v<end;){
        const int op=*v++;
        if(op==0)rings.emplace_back();
        auto& ring=rings.back();
        if(op<2){ring.push_back(at(v));v+=2;continue;}
        const Point a=ring.back(),b=at(v),c=at(v+2),d=op==3?at(v+4):c;
        const int steps=std::clamp(int(std::sqrt(std::abs(d.x-a.x)+std::abs(d.y-a.y))*2),4,40);
        for(int i=1;i<=steps;i++){
            const float t=i/float(steps),u=1-t;
            if(op==2)ring.push_back({u*u*a.x+2*u*t*b.x+t*t*c.x,u*u*a.y+2*u*t*b.y+t*t*c.y});
            else ring.push_back({u*u*u*a.x+3*u*u*t*b.x+3*u*t*t*c.x+t*t*t*d.x,u*u*u*a.y+3*u*u*t*b.y+3*u*t*t*c.y+t*t*t*d.y});
        }
        v+=op==2?4:6;
    }
    float l=1e9f,t=1e9f,r=-1e9f,b=-1e9f;
    for(const auto& ring:rings)for(const auto& q:ring)l=std::min(l,q.x),t=std::min(t,q.y),r=std::max(r,q.x),b=std::max(b,q.y);
    Shape out;
    out.ink=p.ink;
    if(rings.empty())return out;
    out.x=int(std::floor(l));out.y=int(std::floor(t));out.w=int(std::floor(r))-out.x+2;out.h=int(std::floor(b))-out.y+1;
    std::vector<float> sum(size_t(out.w+1)*out.h,0.f);
    for(const auto& ring:rings)for(size_t i=0;i<ring.size();i++){
        Point a=ring[i],c=ring[(i+1)%ring.size()];
        if(a.y==c.y)continue;
        const float way=a.y<c.y?1.f:-1.f;
        if(way<0)std::swap(a,c);
        const float slope=(c.x-a.x)/(c.y-a.y);
        for(int y=int(std::floor(a.y))-out.y;y<out.h;y++){
            const float y0=std::max(a.y,float(y+out.y)),y1=std::min(c.y,float(y+out.y+1));
            if(y1<=y0){if(y+out.y>c.y)break;continue;}
            float x0=a.x+(y0-a.y)*slope-out.x,x1=a.x+(y1-a.y)*slope-out.x;
            const float high=(y1-y0)*way;
            if(x0>x1)std::swap(x0,x1);
            float* row=&sum[size_t(out.w+1)*y];
            // Each column takes its share of the height, and of that what lies right of the edge.
            for(int x=std::max(0,int(x0)),last=std::min(out.w-1,int(x1));x<=last;x++){
                const float from=std::max(x0,float(x)),to=std::min(x1,float(x+1)),part=x1-x0>1e-6f?(to-from)/(x1-x0):1.f;
                const float right=(x+1)-(from+to)*.5f;
                row[x]+=high*part*right;row[x+1]+=high*part*(1-right);
            }
        }
    }
    out.cover.resize(size_t(out.w)*out.h);
    for(int y=0;y<out.h;y++){
        float v=0;
        for(int x=0;x<out.w;x++)v+=sum[size_t(out.w+1)*y+x],out.cover[size_t(out.w)*y+x]=std::min(1.f,std::abs(v));
    }
    return out;
}
inline std::vector<Shape> draw(std::span<const Placed> page,float scale,float ox,float oy){
    std::vector<Shape> out(page.size());
    parallel::rows(int(page.size()),[&](int a,int b){for(int i=a;i<b;i++)out[i]=draw(page[i],scale,ox,oy);});
    return out;
}

// Pictures in floats, one plane a channel.
struct Planes {
    int w=0,h=0;
    std::array<std::vector<float>,3> at;
    Planes(int w=0,int h=0):w(w),h(h){for(auto& p:at)p.assign(size_t(w)*h,0.f);}
};
inline float cubic(float t){
    t=std::abs(t);
    return t<1?(1.5f*t-2.5f)*t*t+1:t<2?((-.5f*t+2.5f)*t-4)*t+2:0;
}
inline std::vector<float> enlarge(const std::vector<float>& a,int w,int h,int k){
    std::vector<float> mid(size_t(w)*k*h),out(size_t(w)*k*h*k);
    std::vector<std::array<float,4>> weight(k);
    std::vector<int> first(k);
    for(int i=0;i<k;i++){
        const float x=(i+.5f)/k-.5f;
        first[i]=int(std::floor(x))-1;
        for(int n=0;n<4;n++)weight[i][n]=cubic(x-(first[i]+n));
    }
    parallel::rows(h,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<w*k;x++){
        float v=0;
        for(int n=0;n<4;n++)v+=weight[x%k][n]*a[size_t(y)*w+std::clamp(x/k+first[x%k]+n,0,w-1)];
        mid[size_t(y)*w*k+x]=v;
    }});
    parallel::rows(h*k,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<w*k;x++){
        float v=0;
        for(int n=0;n<4;n++)v+=weight[y%k][n]*mid[size_t(std::clamp(y/k+first[y%k]+n,0,h-1))*w*k+x];
        out[size_t(y)*w*k+x]=v;
    }});
    return out;
}
inline std::vector<float> soften(const std::vector<float>& a,int w,int h,float s){
    const int r=int(3*s+1);
    std::vector<float> g(2*r+1),mid(a.size()),out(a.size());
    float all=0;
    for(int i=-r;i<=r;i++)all+=g[i+r]=std::exp(-.5f*i*i/(s*s));
    for(float& v:g)v/=all;
    parallel::rows(h,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<w;x++){
        float v=0;
        for(int i=-r;i<=r;i++)v+=g[i+r]*a[size_t(y)*w+std::clamp(x+i,0,w-1)];
        mid[size_t(y)*w+x]=v;
    }});
    parallel::rows(h,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<w;x++){
        float v=0;
        for(int i=-r;i<=r;i++)v+=g[i+r]*mid[size_t(std::clamp(y+i,0,h-1))*w+x];
        out[size_t(y)*w+x]=v;
    }});
    return out;
}
// Pulls every soft edge together from both its sides, without new colors.
inline Planes tighten(const Planes& p,float amount,float s1,float s2,float k){
    std::vector<float> g(p.at[0].size());
    for(size_t i=0;i<g.size();i++)g[i]=.3f*p.at[0][i]+.59f*p.at[1][i]+.11f*p.at[2][i];
    g=soften(g,p.w,p.h,s1);
    const int w=p.w,h=p.h;
    const auto slope=[&](const std::vector<float>& a,int x,int y){
        const auto v=[&](int i,int j){return a[size_t(std::clamp(j,0,h-1))*w+std::clamp(i,0,w-1)];};
        return std::pair{(v(x+1,y)-v(x-1,y))*.5f,(v(x,y+1)-v(x,y-1))*.5f};
    };
    std::vector<float> edge(g.size());
    parallel::rows(h,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<w;x++){
        const auto [a,b]=slope(g,x,y);
        const float m=std::sqrt(a*a+b*b);
        edge[size_t(y)*w+x]=m/(m+54/k);
    }});
    edge=soften(edge,w,h,s2);
    Planes out(w,h);
    parallel::rows(h,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<w;x++){
        const auto [a,b]=slope(edge,x,y);
        const float X=std::clamp(x-a*amount*k,0.f,w-1.01f),Y=std::clamp(y-b*amount*k,0.f,h-1.01f),u=X-int(X),v=Y-int(Y);
        const size_t i=size_t(int(Y))*w+int(X);
        for(int c=0;c<3;c++){
            const auto& q=p.at[c];
            out.at[c][size_t(y)*w+x]=(q[i]*(1-u)+q[i+1]*u)*(1-v)+(q[i+w]*(1-u)+q[i+w+1]*u)*v;
        }
    }});
    return out;
}

// The game's logo. Its outline is drawn, what is inside comes from the cartridge.
struct Logo {
    static constexpr int left=6,top=20,W=226,H=60;
    static constexpr int lift=6;       // it stands this much higher than it did, for the line below it
    int scale=0;
    float most=255;                    // the brightest channel of the original
    Planes art;                        // on black
    std::vector<float> cover;          // where it stands
    static Image original(const Cartridge& cart){
        const auto& rom=cart.data();
        constexpr size_t tiles=0x1c4e940,cells=0x1c5e9c0,colors=0x1c5f140;
        Image out(240,160);
        if(rom.size()<colors+512)return out;
        const auto half=[&](size_t p){return unsigned(rom[p]|rom[p+1]<<8);};
        for(int y=0;y<84;y++)for(int x=0;x<240;x++){
            const unsigned c=half(cells+2*(y/8*32+x/8));
            const int i=c&1024?7-x%8:x%8,j=c&2048?7-y%8:y%8;
            const size_t t=tiles+64*(c&1023)+8*j+i;
            const unsigned v=t<colors?half(colors+2*rom[t]):0;
            const auto part=[](unsigned n){return Color((n&31)*255/31);};
            out.pixel[y*240+x]=0xff000000u|part(v)<<16|part(v>>5)<<8|part(v>>10);
        }
        return out;
    }
    Logo()=default;
    Logo(const Image& s,int k):scale(k){
        const int w=W*k,h=H*k;
        cover.assign(size_t(w)*h,0.f);
        std::vector<float> sign(cover);
        const auto shapes=draw(logo,float(k),-left,-top);
        for(const Shape& q:shapes)for(int y=0;y<q.h;y++)for(int x=0;x<q.w;x++){
            const int X=q.x+x,Y=q.y+y;
            if(unsigned(X)>=unsigned(w)||unsigned(Y)>=unsigned(h))continue;
            float& v=(q.ink==2?sign:cover)[size_t(Y)*w+X];
            v=std::max(v,q.cover[size_t(y)*q.w+x]);
        }
        // What each original pixel would be if the logo filled it.
        Planes full(W,H);
        std::vector<float> share(W*H,0.f);
        for(int y=0;y<h;y++)for(int x=0;x<w;x++)share[y/k*W+x/k]+=cover[size_t(y)*w+x]/(k*k);
        std::vector<uint8_t> known(W*H);
        most=1;
        for(int i=0;i<W*H;i++){
            const Color c=s.pixel[(i/W+top)*240+i%W+left];
            most=std::max({most,float(c>>16&255),float(c>>8&255),float(c&255)});
            if(i%W>=178&&i%W<188&&i/W<19&&share[i]<.5f)continue;
            known[i]=share[i]>.55f;
            for(int n=0;n<3;n++)full.at[n][i]=std::min(255.f,float(c>>(16-8*n)&255)/std::max(share[i],.35f));
        }
        const auto light=[&](int i){return full.at[0][i]+full.at[1][i]+full.at[2][i];};
        // Rims darker than what they belong to took in some of the black beside them.
        const auto around=[&](int i,auto good){
            std::array<float,4> v{};
            for(int b=-1;b<=1;b++)for(int a=-1;a<=1;a++){
                const int x=i%W+a,y=i/W+b;
                if((!a&&!b)||unsigned(x)>=unsigned(W)||unsigned(y)>=unsigned(H)||!good(y*W+x))continue;
                const float f=1.f/(a*a+b*b);
                for(int n=0;n<3;n++)v[n]+=f*full.at[n][y*W+x];
                v[3]+=f;
            }
            return v;
        };
        const auto before=known;
        std::vector<uint8_t> rim(W*H);
        for(int i=0;i<W*H;i++)rim[i]=share[i]<.97f||around(i,[&](int j){return share[j]<.5f;})[3]>0;
        for(int i=0;i<W*H;i++)if(before[i]&&rim[i]){
            const auto v=around(i,[&](int j){return before[j]&&!rim[j];});
            // The bark has a dark side of its own; the metal has none.
            const bool metal=v[0]-v[2]<40*v[3];
            if(v[3]>0&&(metal||share[i]<.97f)&&light(i)*v[3]<(metal?.93f:.86f)*(v[0]+v[1]+v[2]))known[i]=0;
        }
        for(int turn=0;turn<6;turn++){
            const auto now=known;
            for(int i=0;i<W*H;i++)if(!now[i]){
                const auto v=around(i,[&](int j){return now[j];});
                if(v[3]<=0)continue;
                for(int n=0;n<3;n++)full.at[n][i]=v[n]/v[3];
                known[i]=1;
            }
        }
        // The few colors of the original leave a grain in the metal: even out what is nearly the same.
        const Planes grained=full;
        for(int i=0;i<W*H;i++){
            float sum[4]={};
            for(int b=-1;b<=1;b++)for(int a=-1;a<=1;a++){
                const int x=i%W+a,y=i/W+b;
                if(unsigned(x)>=unsigned(W)||unsigned(y)>=unsigned(H))continue;
                const int j=y*W+x;
                float d=0;
                for(int n=0;n<3;n++)d+=(grained.at[n][j]-grained.at[n][i])*(grained.at[n][j]-grained.at[n][i]);
                const float f=std::exp(-d/(2*26*26))/(1+.5f*(a*a+b*b));
                for(int n=0;n<3;n++)sum[n]+=f*grained.at[n][j];
                sum[3]+=f;
            }
            for(int n=0;n<3;n++)full.at[n][i]=sum[n]/sum[3];
        }
        art=Planes(w,h);
        for(int n=0;n<3;n++)art.at[n]=enlarge(full.at[n],W,H,k);
        const Planes round=art;
        art=tighten(tighten(art,2.6f,.3f*k,.45f*k,float(k)),1.6f,.25f*k,.35f*k,float(k));
        for(int n=0;n<3;n++){
            const auto wide=soften(art.at[n],w,h,.8f*k),ball=soften(round.at[n],w,h,1.1f*k);
            for(int y=0;y<h;y++)for(int x=0;x<w;x++){
                const size_t i=size_t(y)*w+x;
                const float dx=(x+.5f)/k+left-65.3f,dy=(y+.5f)/k+top-50.2f;
                float& v=art.at[n][i];
                v=dx*dx+dy*dy<22.2f*22.2f?ball[i]:v+.6f*(v-wide[i]);
                v=std::clamp(v,0.f,255.f)*cover[i]*(1-sign[i])+206*sign[i];
            }
        }
        for(size_t i=0;i<cover.size();i++)cover[i]=std::max(cover[i],sign[i]);
    }
};

struct Pages {
    // The other versions' warnings and translators' pages come last; fan12 is told from fan by its number.
    enum Page{none,health,fan,player,maker,studio,writer,brownie,healthJa,healthEs,healthPt,healthDe,healthFr,fanEs,fanPt,fanDe,fanFr,fanIt,fan12,pages};
    static constexpr int kLooks=fan12-1;
    static bool warns(Page p){return p==health||(p>=healthJa&&p<=healthFr);}
    // From this row on stands what it says last, that a button goes on.
    static int asking(Page p){return p==healthJa?142:p==healthEs?139:p==healthFr?140:133;}
    static constexpr int ox=40,oy=10,W=320,H=180;
    int scale=0;
    std::array<std::vector<Shape>,pages> shapes;
    Page last=none;
    bool begun=false;                    // something of this has been shown
    Image drawn;                         // the original frame in out
    std::shared_ptr<const Logo> logo;
    std::future<std::shared_ptr<const Logo>> making;
    int asked=0;

    // Which cells of 4x4 pixels hold ink, whatever the stage of the fade.
    static Page find(const Image& s){
        using Rows=std::array<std::uint64_t,40>;
        static constexpr Rows looks[kLooks]={
            {{0,0xd7edcf4f276bf4ull,0x1dfff8fff7f5fbcull,0x1ffffcfff7f3fa8ull,0x1f7edcfbb5775a8ull,0,0,0x6b90499688c00ull,0x6fbb7bffbfe00ull,0x668c58d08d800ull,0,0x395cfa7e7ca00ull,0x7ddafbff7da00ull,0x2950110249800ull,0,0xf3ffeffef000ull,0xf3bfeffef000ull,0,0x8000ull,0x3f9fb6ef7d800ull,0x3f9fbeff7d800ull,0,0,0,0,0x32b5e73df7e6edcull,0x3fbeffbdffe6fdcull,0,0x4000000ull,0x1f7ffaf7ff7fc0ull,0x1f2138a0784b00ull,0,0,0,0x700811c1487080ull,0x7fefdffdffffc0ull,0x57efdffdffff80ull,0x140c000480080ull,0,0}},
            {{0,0,0xd000000000e000ull,0xf000000001fc00ull,0x9bbe5dc600fe00ull,0x1deda514300fe00ull,0x1fc5bddc600fe00ull,0x1fe5a51c301fe00ull,0x1fb9a5d4e03ff00ull,0x80a0001003ff00ull,0x1aebff7ff03ff00ull,0x1febfffff03ff00ull,0x3ff00ull,0xfffffffff80000ull,0,0xf6bf7ffdfffff8ull,0xf6ff7ffdfffbf8ull,0,0x1ff9cff97fffbf0ull,0xff9cef83fff3f8ull,0,0x1ff7fefbfbbfff8ull,0x7f75cfbfb8fff0ull,0,0xff87fff8fff8f8ull,0xcf87fff87ff878ull,0,0xffbfffff7ffff0ull,0xcfbfffcf7ffff8ull,0xfffffffffffff8ull,0,0x8a000e35c2cb10ull,0x1ff002fbffffbf8ull,0x30000000000000ull,0xd800001ffffef0ull,0xf000000e0e78c0ull,0,0,0,0}},
            {{0,0,0,0,0,0,0,0,0,0,0,0,0,0,0xf73779e76c00ull,0x1f737fbefec00ull,0x30f77e37df800ull,0x36f7ffbf8f800ull,0x7fffff3f8f000ull,0x3ffdff3fdb000ull,0x3f9dbf3efb000ull,0xd181f3822000ull,0x3c6061e3c7800ull,0x3c60f0c387800ull,0x3078f0c3c7800ull,0x38c00180000ull,0,0,0,0,0,0,0,0,0,0,0,0,0,0}},
            {{0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0x7fffffffe000ull,0xfffffffff000ull,0x1d28000087800ull,0x1bbc38018f800ull,0x1bffff7bbf800ull,0x1bffffffed800ull,0x1bfffffff9800ull,0x1d28534393800ull,0xfffffffff000ull,0x7fffffffe000ull,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}},
            {{0,0,0,0,0,0,0,0,0,0,0x7fffffe0000ull,0x60060060000ull,0x603fe060000ull,0x63fffc60000ull,0x67fffe60000ull,0x6fffff60000ull,0x6fffff60000ull,0x7fffffe0000ull,0x7fffffe0000ull,0x7fffffe0000ull,0x7fffff60000ull,0x6fffff60000ull,0x67fffe60000ull,0x63fffc60000ull,0x60ffe060000ull,0x60000060000ull,0x6f7ff760000ull,0x6fffffe0000ull,0x60000060000ull,0x60000060000ull,0x3fffffc0000ull,0,0,0,0,0,0,0,0,0}},
            {{0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0x3ffbebc0000ull,0x3fffebc0000ull,0x200000000ull,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}},
            {{0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0x43000f0c0000ull,0xd9f73b67d000ull,0xfdfe1bf3f000ull,0xbdfe3bf3f000ull,0xbf7e3bedd000ull,0x400131000000ull,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}},
            {{0x1000000ull,0x1d3d8fc00000ull,0x19b1b0c000800ull,0x1df5fefded000ull,0x3df1b8cadb000ull,0x1db0021820800ull,0,0,0x1edf53f0a00ull,0x12020391800ull,0x16beffff5f7e00ull,0x3df67fff1b3e00ull,0x8008024000ull,0,0x263c6f06d4bc00ull,0x25694e17fe4ec0ull,0x12400000ull,0x3d7e00bc0ull,0x3e04000c0ull,0x15ddeffffeffc0ull,0x35fffffbfefbc0ull,0,0xfc00000000000ull,0x27800c68000000ull,0x3fffe2e8000000ull,0x1bc5426a000000ull,0,0,0,0x2b3eaabee2fb80ull,0x2f2a8c2babaa80ull,0,0x79ff89dfe000ull,0x7a9389158000ull,0,0,0x4c4090a1631600ull,0x27e76593f05a80ull,0x4876fc21d91aa0ull,0}},   // healthJa
            {{0,0x37fffcff7bb7ffeull,0x77ef7ffe7fb6ffeull,0x7fef7efe7fb6ffeull,0x777ffeff7f87ffeull,0,0,0x20800800080400ull,0x1fbbffa776bf7fcull,0x3f7bffb7f6bfffcull,0,0x8000000010080ull,0xaedf7aef8fafe0ull,0xaedb5bef5f9fa0ull,0,0x20014901000ull,0xeff3ef176bff78ull,0xfff3e737fbff78ull,0,0x400000000000ull,0x3ffefcf7d77f80ull,0x3bfebecfd3ff80ull,0,0,0,0x1f7fbcf7fdffff8ull,0x567b897f5dafc0ull,0,0x16787d6fee000ull,0x1d7cffffef000ull,0,0x8000ull,0x7fffaf7fffc00ull,0x1083892c44000ull,0,0,0x3427aa7a437300ull,0x2fbffbfbfbff00ull,0,0}},   // healthEs
            {{0,0x337ce7bc9fbef0ull,0x77ffeffdbeffb8ull,0x7fffe7fd9fffb8ull,0x79bce6fc9feae0ull,0,0,0x6b100c100200ull,0x3fb3fafffee00ull,0x1ab3d2c47ae00ull,0,0x13475e7efb600ull,0x3f4ffddeff700ull,0xb04a6082a400ull,0x400000000ull,0x7fff3fdf9000ull,0x7ffebbff7000ull,0x1000010000ull,0x442004004000ull,0xf6fef5f5bfd00ull,0xeefefbf4bfd80ull,0,0,0,0,0x3e6bfbb1f5e00ull,0x3eebfbfbf5e00ull,0,0,0x1feffdf6fbbf80ull,0x1f833540a1a080ull,0,0,0,0x72508e8090e100ull,0x7ffeffffffffc0ull,0x7f76ffffffff80ull,0x1a1002a4900100ull,0,0}},   // healthPt
            {{0,0,0x37ffc7fff7efffeull,0x3fffdffff7eeffcull,0x7fffc7fff3efffcull,0x380000000000000ull,0xe688b42a222e60ull,0xdeeff7ffab7ee0ull,0xdcecb5fb02a060ull,0,0xd35c112944d00ull,0x1ffdcf96ffff00ull,0xdb447b2d17d00ull,0,0x54465e54a1b00ull,0x1ffeffefebff80ull,0x1ffcb1c77b7f00ull,0,0x2138513385000ull,0xfff8ffffbfc00ull,0x6fb2f3b33d800ull,0,0x100011000000ull,0xeefffb9ddff7f0ull,0x4e04090880d280ull,0x4c6cc35c4f36c0ull,0x7ffcdb7dff7fc0ull,0x40000000000000ull,0x4000000ull,0x1f7ffaf7ff7fc0ull,0x1f2138a0784b00ull,0,0,0,0x1e8d4ed6a5000ull,0x1adf77f58f000ull,0x3276466ef6400ull,0x6fbf1a62eec00ull,0,0}},   // healthDe
            {{0,0x12904108249200ull,0x37fff3fcafff00ull,0x3ffff5fee7ff80ull,0x7a9cf1fee7fb80ull,0,0,0xffcfcdb7e800ull,0x1ffcfcfb7e800ull,0x9000000ull,0,0x19d1c896ab1a00ull,0x1bdffbf6bfff80ull,0x185a78f6b64700ull,0,0,0xff7efff5f53fc0ull,0xef7d7bf3f57fc0ull,0x2000ull,0,0,0x123d214d3dde80ull,0x1ffffbdf7fff80ull,0,0,0x7fffafffc000ull,0x76bf024fc000ull,0,0x5bd141e6ad800ull,0x7fdfddeeff800ull,0,0,0x21e58ecf4f000ull,0x7fffef7ffec00ull,0,0,0x100030808800200ull,0x1fffffdffffbff0ull,0,0}},
            {{0xc2062480080c1c2ull,0x42b000c0000c9c2ull,0x58f9c5c33e4cdd8ull,0x41fffff87e5e1c1ull,0x17fffffeffbfbd6ull,0xfffffffffffff8ull,0x1fffffffffffff0ull,0x1fffffffffffff4ull,0x5fffffffffffff0ull,0x5fffffffffffff8ull,0x1fffffffffffffeull,0xfffffffffffff8ull,0x87ffffffffffff1ull,0x87ffffffffffff0ull,0x17ffffffffffff0ull,0x7fffffffffffe1ull,0xffffffffffffd8ull,0xffffffffffffc1ull,0x8ffffffffffffe1ull,0x1fffffffffffff1ull,0x7fffffffffffff0ull,0x1fffffffffffff4ull,0xfffffffffffff0ull,0x5fffffffffffff8ull,0xfffffffffffff0ull,0xffffffffffffc0ull,0xcffffffffffffc0ull,0x1ffffffffffffd0ull,0x1ffffffffffffc0ull,0x1ffffffffffffe3ull,0xfffffffffffffcull,0x4fffffffffffff4ull,0x1fffffffffffffdull,0xc3dfcff7fffffc0ull,0x838727e1fffff82ull,0x1bb2060c3830f1aull,0x438300003000d43ull,0x618101001246060ull,0x604000384000860ull,0x264ac3a0001102ull}},   // fanEs
            {{0,0,0xe000ull,0x1fc00ull,0x9bbe5dc600fe00ull,0x1dedb534300fe00ull,0x1fc5bdfc600fe00ull,0x1fe5b53c301fe00ull,0x1fbdb5f4f03ff00ull,0xa0020a0a03ff00ull,0x1ffffdf7e03ff00ull,0xffffdf5e03ff00ull,0x18000003ff00ull,0xfffffffff00000ull,0x2000208000000ull,0x1ffffffbefedff0ull,0xfefbffbeffdff8ull,0x800000ull,0x1f9fffcfbce7fc8ull,0x79fffcf3ce7fd0ull,0x1000001000ull,0x1fffc731e3f11f8ull,0xfffe711e7f11f8ull,0,0xffffffffdffff0ull,0xfffbffffffbff8ull,0x800000000000ull,0xffffe7fff7fff0ull,0xffeff6feffbff0ull,0xfffffffffffff8ull,0,0x804f280e636670ull,0x1ffff682ffffff0ull,0x6000000400080ull,0x1fffffdfffffdf8ull,0x1ffeff57ffffff8ull,0,0,0,0}},   // fanPt
            {{0,0,0,0x73a5dee57be00ull,0xfffffffffff80ull,0xfffffffffffc0ull,0xfffffffffc1c0ull,0xfffffffffffc0ull,0xfffffffffff80ull,0xfffffffffff80ull,0xfdfffffffff80ull,0x1fffffffffff80ull,0x1fffffffffff80ull,0x1fffffffffff80ull,0x1ffffffffdfc00ull,0x1ffffffffdfc00ull,0x1ffffffffdfc00ull,0x1ffffffffdfc00ull,0x1ffffffff9fc00ull,0x1f9fffff81fc00ull,0x1f9fffff81fc00ull,0x1f9fffff81fc00ull,0xf8fffdf00f800ull,0x3fffffffffffffcull,0,0x3fbfffdeffffffcull,0x3fbfffdeffffffcull,0x3fffffffffff7fcull,0x7fffffffffffffcull,0,0x3fffffffffffffcull,0x840000ull,0x3fc000000fffffcull,0x3fc00000077ffdcull,0x3fd3d8ull,0xc00000003ff66cull,0,0,0,0}},   // fanDe
            {{0,0,0xe000ull,0x1fc00ull,0x9bbe5dc600fe00ull,0x1dedb534300fe00ull,0x1fc5bdfc600fe00ull,0x1fe5b53c301fe00ull,0x1fbdb5f4f03ff00ull,0x3ff00ull,0x1ffffffff03ff00ull,0xffffffff03ff00ull,0x4003ff00ull,0xfffffffffd0000ull,0,0x1fe7fff9ffe79f8ull,0x1ec7fff9fbe31f8ull,0x9100002008ull,0x1fff6f7ff7ffff8ull,0x1eff6b7ff73fff8ull,0,0x1f7fffbff5ffff0ull,0x177bfbbff5ffff8ull,0x100000ull,0x1fe73ffce3f3ff8ull,0x1fe71efc73f3df8ull,0,0x1e7ff9f3ffcffd0ull,0x1e7ff8f2ffc67f8ull,0xfffffffffffff8ull,0,0x1810001675de9e0ull,0x1ff80017fdffff8ull,0x2c00001d441490ull,0x1d400003fffbff8ull,0x1fc00003fdfbd58ull,0,0,0,0}},
            {{0,0,0,0,0,0,0,0x3fd7fd7ffdfff00ull,0xc16c1214109b00ull,0,0xab0c9918dc0000ull,0x2efbfffbdfe0000ull,0,0,0x3fb7fdfff7fec00ull,0x8930c91642c000ull,0,0x2d4a0f65ff6fb40ull,0x2fffdfeddffffc0ull,0,0,0,0,0,0,0,0,0xc10ull,0xff0ull,0x1fb0ull,0x18eff0ull,0xf9efc0ull,0x1ef00ull,0x1ee00ull,0,0,0,0,0,0}},   // fanIt
        };
        const Color bare=s.pixel[0];
        int most=0;
        for(Color c:s.pixel)most=std::max(most,apart(c,bare));
        if(most<10)return none;
        Rows now{};
        for(int j=0;j<40;j++)for(int i=0;i<60;i++){
            int n=0;
            for(int y=0;y<4;y++)for(int x=0;x<4;x++)n+=apart(s.pixel[(4*j+y)*240+4*i+x],bare)*255>70*most;
            if(n>=4)now[j]|=1ull<<(59-i);
        }
        Page best=none;
        int least=60;
        for(int p=0;p<kLooks;p++){
            int wrong=0,all=0;
            // The warning stands alone for a while before it asks for a button.
            const int last=warns(Page(p+1))?asking(Page(p+1))/4:40;
            bool asks=false;
            for(int j=last;j<40;j++)asks|=now[j]!=0;
            for(int j=0;j<(asks?40:last);j++)wrong+=__builtin_popcountll(now[j]^looks[p][j]),all+=__builtin_popcountll(looks[p][j]);
            if(wrong<std::min(least,all/3))best=Page(p+1),least=wrong;
        }
        // The foot of a 2 begins further left than that of a 3.
        if(best==fan&&2*apart(s.pixel[141*240+27],bare)>apart(s.pixel[141*240+29],bare))return fan12;
        return best;
    }
    static bool blank(const Image& s){
        for(Color c:s.pixel)if(apart(c,s.pixel[0])>10)return false;
        return true;
    }

    // The straw around the dog and the earth behind the translators' text have no outlines to
    // draw. Their edges are made hard between the colors on either side.
    static void harden(const Image& s,int k,int l,int t,int r,int b,auto put){
        const int w=r-l,h=b-t;
        std::array<std::vector<float>,3> mid,low,high;
        for(int n=0;n<3;n++)mid[n].resize(w*h),low[n].resize(w*h),high[n].resize(w*h);
        const auto light=[](Color c){return int(c>>16&255)*3+int(c>>8&255)*6+int(c&255);};
        for(int y=0;y<h;y++)for(int x=0;x<w;x++){
            const Color c=s.get(x+l,y+t);
            Color lo=c,hi=c;
            for(int j=-2;j<=2;j++)for(int i=-2;i<=2;i++)if(i*i+j*j<=5)if(const Color q=s.get(x+l+i,y+t+j)){
                if(light(q)<light(lo))lo=q;
                if(light(q)>light(hi))hi=q;
            }
            for(int n=0;n<3;n++){
                const int f=16-8*n;
                mid[n][y*w+x]=float(c>>f&255);low[n][y*w+x]=float(lo>>f&255);high[n][y*w+x]=float(hi>>f&255);
            }
        }
        for(auto* p:{&mid,&low,&high})for(auto& v:*p)v=enlarge(v,w,h,k);
        parallel::rows(h*k,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<w*k;x++){
            const size_t i=size_t(y)*w*k+x;
            float along=0,size=1e-3f,v[3];
            for(int n=0;n<3;n++){const float d=high[n][i]-low[n][i];along+=(mid[n][i]-low[n][i])*d;size+=d*d;}
            const float e=std::clamp((along/size-.5f)*k/1.3f+.5f,0.f,1.f),strong=std::clamp((std::sqrt(size)-20)/30,0.f,1.f);
            for(int n=0;n<3;n++)v[n]=mid[n][i]*(1-strong)+(low[n][i]+(high[n][i]-low[n][i])*e)*strong;
            put(x+l*k,y+t*k,v[0],v[1],v[2]);
        }});
    }
    static void stamp(std::vector<uint8_t>& out,int width,int height,const std::vector<Shape>& shapes,auto ink){
        for(const Shape& q:shapes){
            const Tone c=tone(ink(q.ink));
            for(int y=std::max(0,-q.y);y<q.h&&y+q.y<height;y++)for(int x=std::max(0,-q.x);x<q.w&&x+q.x<width;x++)if(const float a=q.cover[size_t(y)*q.w+x];a>0){
                uint8_t* d=&out[size_t(3)*(size_t(y+q.y)*width+x+q.x)];
                d[0]=uint8_t(d[0]+(c.r-d[0])*a+.5f);d[1]=uint8_t(d[1]+(c.g-d[1])*a+.5f);d[2]=uint8_t(d[2]+(c.b-d[2])*a+.5f);
            }
        }
    }

    // False if this is none of the pages.
    bool draw(const Image& s,int k,std::vector<uint8_t>& out){
        const Page page=find(s);
        // Between two of them the last traces of the lettering are left out.
        const bool empty=!page&&(last||!begun)&&blank(s);
        if(!page&&!empty){last=none;return false;}
        begun=true;
        if(scale!=k){
            scale=k;drawn=Image();
            const std::span<const Placed> all[pages-1]={opening::health,opening::fan,opening::player,opening::maker,opening::studio,opening::writer,opening::brownie,
                opening::healthJa,opening::healthEs,opening::healthPt,opening::healthDe,opening::healthFr,opening::fanEs,opening::fanPt,opening::fanDe,opening::fanFr,opening::fanIt,opening::fan12};
            for(int p=0;p<pages-1;p++)shapes[p+1]=opening::draw(all[p],float(k),ox,oy);
        }
        const bool same=page==last&&drawn.pixel==s.pixel&&out.size()==size_t(3)*W*k*H*k;
        last=page?page:last;
        if(same)return true;
        drawn=s;
        const int width=W*k,height=H*k;
        out.resize(size_t(3)*width*height);
        const auto fill=[&](int x,int y,float r,float g,float b){
            uint8_t* d=&out[size_t(3)*(size_t(y+oy*k)*width+x+ox*k)];
            d[0]=uint8_t(std::clamp(r+.5f,0.f,255.f));d[1]=uint8_t(std::clamp(g+.5f,0.f,255.f));d[2]=uint8_t(std::clamp(b+.5f,0.f,255.f));
        };
        const Color bare=s.pixel[0];
        for(size_t i=0;i<out.size();i+=3)out[i]=uint8_t(bare>>16),out[i+1]=uint8_t(bare>>8),out[i+2]=uint8_t(bare);
        const auto spot=[&](int x,int y){return s.pixel[y*240+x];};
        if(warns(page)){
            auto shown=shapes[page];
            bool asks=false;
            for(int y=asking(page);y<158;y++)for(int x=0;x<240;x++)asks|=apart(spot(x,y),bare)>10;
            if(!asks)std::erase_if(shown,[&](const Shape& q){return q.y>(asking(page)-3+oy)*k;});
            // Black, the link's blue, the sign's yellow and the gray of small kana.
            Color inks[4]={bare,bare,bare,bare};
            const auto blue=[](Color c){return int(c&255)-int(c>>16&255);};
            for(int y=0;y<160;y++)for(int x=0;x<240;x++){
                const Color c=spot(x,y);
                if(apart(c,bare)>apart(inks[0],bare)&&std::abs(blue(c))<9)inks[0]=c;
                if(blue(c)>blue(inks[1]))inks[1]=c;
                if(blue(c)<blue(inks[2]))inks[2]=c;
                if(page==healthJa&&y>1&&y<8&&apart(c,bare)>apart(inks[3],bare))inks[3]=c;
            }
            stamp(out,width,height,shown,[&](int i){return inks[i];});
        }
        if(page==player||page==maker)stamp(out,width,height,shapes[page],[&](int){return page==player?spot(54,58):spot(59,63);});
        if(page==writer)stamp(out,width,height,shapes[page],[&](int){return spot(81,80);});
        if(page==brownie){
            harden(s,k,117,63,138,94,fill);
            Color ink=bare;  // the darkest of the lettering
            for(int y=68;y<92;y++)for(int x=46;x<116;x++)if(apart(spot(x,y),bare)>apart(ink,bare))ink=spot(x,y);
            stamp(out,width,height,shapes[page],[&](int){return ink;});
        }
        if(page==studio){
            harden(s,k,74,44,166,102,fill);
            // The dog lies over what the straw still shows of the small one.
            const Color white=spot(1,1),straw=spot(110,85);
            const auto around=[&](Color c,bool back){
                for(const Shape& q:shapes[studio])if(q.ink==2){
                    for(int y=0;y<q.h;y+=std::max(1,k/6))for(int x=0;x<q.w;x+=std::max(1,k/6))if(q.cover[size_t(y)*q.w+x]>.5f)
                        for(int j=-int(2.6f*k);j<=int(2.6f*k);j++){
                            const int Y=q.y+y+j,r=int((Y>(64+oy)*k?2.6f:1.7f)*k),half=int(std::sqrt(float(std::max(0,r*r-j*j))));
                            if((Y<(53+oy)*k)!=back||std::abs(j)>r)continue;
                            for(int X=q.x+x-half;X<=q.x+x+half;X++){uint8_t* d=&out[size_t(3)*(size_t(Y)*width+X)];d[0]=uint8_t(c>>16);d[1]=uint8_t(c>>8);d[2]=uint8_t(c);}
                        }
                }
            };
            for(int y=(72+oy)*k;y<(76+oy)*k;y++)for(int x=(109+ox)*k;x<(128+ox)*k;x++){
                uint8_t* d=&out[size_t(3)*(size_t(y)*width+x)];
                d[0]=uint8_t(straw>>16);d[1]=uint8_t(straw>>8);d[2]=uint8_t(straw);
            }
            around(straw,false);around(white,true);
            const Color inks[4]={spot(76,40),spot(128,65),spot(112,51),white};
            stamp(out,width,height,shapes[page],[&](int i){return inks[i];});
            lines(out,width,k,inks[1]);
        }
        if(page==fan||page==fan12||(page>=fanEs&&page<=fanIt)){
            struct Box{int l,t,r,b;bool has(int x,int y)const{return x>=l&&x<r&&y>=t&&y<b;}};
            // Where somebody or something stands that keeps its pixels.
            const Box stands=page==fanEs?Box{154,28,196,52}:page==fanDe?Box{24,13,216,92}:page==fanIt?Box{172,108,228,138}:Box{166,7,210,53};
            const Box words=page==fanEs?Box{30,21,207,129}:Box{0,0,240,160};
            const auto part=[](Color c,int f){return int(c>>f&255);};
            const Color red=page==fanEs?spot(150,20):bare;
            // Lettering and people are lighter in green or blue than the red page.
            const auto isPage=[&](Color c){return part(c,8)<=part(red,8)+4&&part(c,0)<=part(red,0)+4&&part(c,16)>part(red,16)*3/5;};
            if(page!=fanIt){
                // The earth, without the text that hides parts of it.
                Image earth(240,160);
                std::vector<uint8_t> known(240*160);
                for(int i=0;i<240*160;i++)known[i]=isPage(s.pixel[i]),earth.pixel[i]=s.pixel[i];
                const auto clear=known;
                for(int i=0;i<240*160;i++)for(int j=-1;j<=1;j++)for(int n=-1;n<=1;n++){
                    const int x=i%240+n,y=i/240+j;
                    if(unsigned(x)<240u&&unsigned(y)<160u&&!clear[y*240+x])known[i]=0;
                }
                for(int turn=0;turn<30;turn++){
                    const auto now=known;
                    for(int i=0;i<240*160;i++)if(!now[i]){
                        int n=0,v[3]={};
                        for(int d:{-1,1,-240,240})if(const int q=i+d;unsigned(q)<240u*160u&&now[q]){++n;for(int c=0;c<3;c++)v[c]+=part(earth.pixel[q],8*c);}
                        if(n)earth.pixel[i]=0xff000000u|Color(v[2]/n)<<16|Color(v[1]/n)<<8|Color(v[0]/n),known[i]=1;
                    }
                }
                harden(earth,k,50,4,190,156,fill);
            }
            if(page==fanEs)
                // The flowers around it go on to the edges of the display.
                for(int y=0;y<height;y++)for(int x=0;x<width;x++){
                    int X=x/k-ox,Y=y/k-oy;
                    X=X<0?-1-X:X>239?479-X:X;Y=Y<0?-1-Y:Y>159?319-Y:Y;
                    const Color c=spot(X,Y);
                    const bool in=x/k-ox==X&&y/k-oy==Y;
                    uint8_t* d=&out[size_t(3)*(size_t(y)*width+x)];
                    if(!words.has(X,Y)&&!isPage(c))d[0]=uint8_t(c>>16),d[1]=uint8_t(c>>8),d[2]=uint8_t(c);
                    else if(!in||X<50||X>=190||Y<4||Y>=156)d[0]=uint8_t(red>>16),d[1]=uint8_t(red>>8),d[2]=uint8_t(red);
                }
            // The family stands before it in the hard pixels of everyone in the game.
            const int w=stands.r-stands.l,h=stands.b-stands.t;
            Image people(w,h);
            for(int y=0;y<h;y++)for(int x=0;x<w;x++)if(const Color c=spot(stands.l+x,stands.t+y);page==fanIt?apart(c,bare)>4:!isPage(c))people.pixel[y*w+x]=c;
            if(page!=fanDe)people=sprite32::shade(people);
            for(int y=0;y<h*k;y++)for(int x=0;x<w*k;x++)if(const Color c=people.pixel[y/k*w+x/k])fill(stands.l*k+x,stands.t*k+y,float(c>>16&255),float(c>>8&255),float(c&255));
            // The lettering is the lightest there is beside them, on white the darkest.
            Color word=red;
            for(int y=words.t;y<words.b;y++)for(int x=words.l;x<words.r;x++)if(!stands.has(x,y)&&apart(spot(x,y),red)>apart(word,red))word=spot(x,y);
            Color name=red,line=page==fanDe?spot(100,95):page==fanEs?spot(100,52):spot(100,54);
            if(page==fan||page==fan12||page==fanPt||page==fanFr)for(int y=124;y<134;y++)for(int x=15;x<47;x++)if(apart(spot(x,y),red)>apart(name,red))name=spot(x,y);
            stamp(out,width,height,shapes[page],[&](int i){return i==0?word:i==1?name:line;});
        }
        return true;
    }
    // The strokes that draw the dog: lines of one width with round ends.
    static void lines(std::vector<uint8_t>& out,int width,int k,Color ink){
        struct Point{float x,y;};
        std::vector<std::array<Point,2>> all;
        for(size_t m=0;m<std::size(opening::dog);m++){
            Point last{};
            for(const std::int16_t* v=strokes+starts[opening::dog[m].mark],*end=strokes+starts[opening::dog[m].mark+1];v<end;){
                const int op=*v++;
                const auto at=[&](int i){return Point{v[2*i]*.01f+ox,v[2*i+1]*.01f+oy};};
                if(op==0)last=at(0),v+=2;
                else if(op==1)all.push_back({last,at(0)}),last=at(0),v+=2;
                else{
                    const Point a=last,b=at(0),c=at(1),d=at(2);
                    for(int i=1;i<=12;i++){
                        const float t=i/12.f,u=1-t;
                        const Point q{u*u*u*a.x+3*u*u*t*b.x+3*u*t*t*c.x+t*t*t*d.x,u*u*u*a.y+3*u*u*t*b.y+3*u*t*t*c.y+t*t*t*d.y};
                        all.push_back({last,q});last=q;
                    }
                    v+=6;
                }
            }
        }
        const Tone c=tone(ink);
        parallel::rows(44*k,[&](int from,int to){for(int y=from+(46+oy)*k;y<to+(46+oy)*k;y++)for(int x=(86+ox)*k;x<(154+ox)*k;x++){
            const float X=(x+.5f)/k,Y=(y+.5f)/k;
            float gap=9;
            for(const auto& [a,b]:all){
                if(std::min(a.y,b.y)>Y+1.5f||std::max(a.y,b.y)<Y-1.5f)continue;
                const float dx=b.x-a.x,dy=b.y-a.y,t=std::clamp(((X-a.x)*dx+(Y-a.y)*dy)/(dx*dx+dy*dy+1e-9f),0.f,1.f);
                gap=std::min(gap,std::hypot(X-a.x-t*dx,Y-a.y-t*dy));
            }
            const float cover=std::clamp((.72f-gap)*k+.5f,0.f,1.f);
            if(cover<=0)continue;
            uint8_t* d=&out[size_t(3)*(size_t(y)*width+x)];
            d[0]=uint8_t(d[0]+(c.r-d[0])*cover+.5f);d[1]=uint8_t(d[1]+(c.g-d[1])*cover+.5f);d[2]=uint8_t(d[2]+(c.b-d[2])*cover+.5f);
        }});
    }

    // Make the logo ahead of time. The cartridge holds it as a plain picture.
    void prepare(const Cartridge& cart,int k,bool (*isLogo)(const Image&)){
        if(making.valid()&&making.wait_for(std::chrono::seconds(0))==std::future_status::ready)logo=making.get();
        if(asked==k||making.valid())return;
        asked=k;
        making=std::async(std::launch::async,[&cart,k,isLogo]()->std::shared_ptr<const Logo>{
            const Image s=Logo::original(cart);
            return isLogo(s)?std::make_shared<const Logo>(s,k):nullptr;
        });
    }
    // The lines under the logo, each with its color. What is not one of the known ones stays in face.
    struct Line{std::vector<Shape> shapes;int k=0,x=0,y=0;float base=0;bool raised=false;};
    std::array<Line,25> lineCache;
    Line maker26,name26;                 // who made this version, and its name below the logo
    const std::vector<Shape>& remastered(int k){
        if(name26.k!=k)name26.k=k,name26.shapes=opening::draw(opening::remastered,float(k),ox,oy);
        return name26.shapes;
    }
    // The choices stand a little closer than in the original, for one more below them.
    Line bonus26;
    int tongue=0;                        // as the game has its own
    bool extra=false,extraLit=false;     // whether it is there, and chosen
    int choices=0,choice=-1;             // the game's own ones, and the one it has lit
    std::vector<std::pair<const std::vector<Shape>*,Color>> menu(Image& face,int k){
        struct Known{std::uint64_t key;std::span<const Placed> words;bool floats,last=false;};
        static const Known known[25]={{0x13903b2c1487fb09ull,newGame,true},{0xf177bb2f2b3d3469ull,load,true},{0x6750505358465f34ull,soundPlayer,true},
            {0x39d4eb480e00067dull,copyright,false},{0x4da6dd750fa7d196ull,scenario,false},{0xa8b1e793a93ddde0ull,sound,false,true},
            {0x5c6d3df3fe251d02ull,newGameEs,true},{0x8ba79c801986713aull,loadEs,true},{0x291503730c03ae4cull,soundPlayerEs,true},
            {0xc421820b3ca6b69dull,scenarioEs,false},{0xfbb4edbe476c119aull,soundEs,false,true},
            {0x58cb6b9ab47684abull,newGamePt,true},{0xe17d630bc3ba5736ull,loadPt,true},{0x07cf7e6701305f4cull,soundPlayerPt,true},
            {0xade5e7e2c6928267ull,newGameDe,true},{0x4e5870d3df5000ffull,loadDe,true},{0xaa779772954ebbdcull,soundPlayerDe,true},
            {0xfad612b5ade0db0full,newGameIt,true},{0xbc29dbc25676c12cull,loadIt,true},{0xffc2c2f21ae2a491ull,soundPlayer,true},
            {0x1df31d9c8d1703dcull,newGameFr,true},{0x57022a2d9ba5826eull,loadFr,true},{0x87d7f1c440243330ull,soundPlayerFr,true},
            {0x0c5932f596d52138ull,scenarioFr,false},{0xcda4b2b5a9abaa61ull,soundFr,false,true}};
        std::vector<std::pair<const std::vector<Shape>*,Color>> out;
        std::vector<size_t> rows;
        const std::span<const Placed> tongues[]={opening::bonus,opening::bonusEs,opening::bonusPt,opening::bonusDe,opening::bonusIt,opening::bonusFr};
        int mine=0;
        float last=0;
        const auto lit=[&](int x,int y){const Color c=face.pixel[y*240+x];return int(std::max({c>>16&255,c>>8&255,c&255}));};
        const auto peak=[&](int row){int m=0;for(int x=0;x<240;x++)m=std::max(m,lit(x,row));return m;};
        for(int y=79;y<160;){
            if(peak(y)<=8){y++;continue;}
            int end=y,most=0,l=240,r=0;
            for(;end<160&&peak(end)>8;end++)most=std::max(most,peak(end));
            for(int j=y;j<end;j++)for(int x=0;x<240;x++)if(lit(x,j)*255>40*most)l=std::min(l,x),r=std::max(r,x+1);
            std::uint64_t h=14695981039346656037ull;
            std::vector<std::pair<Color,int>> inks;
            for(int j=y;j<end;j++)for(int x=l;x<r;x++){
                const bool on=lit(x,j)*255>40*most;
                h=(h^std::uint64_t(on))*1099511628211ull;
                if(!on)continue;
                const Color c=face.pixel[j*240+x];
                auto i=std::find_if(inks.begin(),inks.end(),[&](const auto& q){return q.first==c;});
                if(i==inks.end())inks.push_back({c,1});else ++i->second;
            }
            // Almost black, its shape no longer shows, but its place does.
            const auto dim=[&](const Line& line){return most<110&&line.k==k&&line.y==end&&std::abs(line.x-(l+r))<4;};
            int which=-1;
            for(int n=0;n<int(std::size(known));n++)if(known[n].key==h)which=n;
            for(int n=0;n<int(std::size(known))&&which<0;n++)if(dim(lineCache[n]))which=n;
            for(int n=0;n<int(std::size(known));n++)if(n==which){
                Line& line=lineCache[n];
                if(known[n].key==h&&(line.k!=k||line.x!=l+r||line.y!=end||line.raised!=extra)){
                    line.k=k;line.x=l+r;line.y=end;line.raised=extra;
                    line.base=known[n].floats?end-.1f-(extra?2+2.1f*rows.size():0):0;
                    line.shapes=opening::draw(known[n].words,float(k),ox+(known[n].floats?(l+r)*.5f:0),oy+line.base);
                }
                if(known[n].floats){
                    rows.push_back(out.size()),last=line.base;
                    // The Italian one leaves a choice in English, so the first tells.
                    if(rows.size()==1)mine=n<11?n/6:n<14?2:n<17?3:n<20?4:5;
                }
                // The commonest color; where it might be that of the outline, the warmest of the bright ones.
                const auto blue=[&](const auto& q){return int(std::max({q.first>>16&255,q.first>>8&255,q.first&255}))*2>most?int(q.first&255):256;};
                out.push_back({&line.shapes,(known[n].floats?std::min_element(inks.begin(),inks.end(),[&](const auto& a,const auto& b){return blue(a)<blue(b);})
                    :std::max_element(inks.begin(),inks.end(),[](const auto& a,const auto& b){return a.second<b.second;}))->first});
                // Below the last of the credits stands one more, in its color.
                if(known[n].last){
                    if(maker26.k!=k)maker26.k=k,maker26.shapes=opening::draw(opening::remaster,float(k),ox,oy);
                    out.push_back({&maker26.shapes,out.back().second});
                }
                for(int j=y;j<end;j++)std::fill_n(&face.pixel[j*240],240,0);
            }
            y=end;
        }
        choices=int(rows.size());
        const auto white=[&](size_t i){const Color c=out[i].second;return std::min({c>>16&255,c>>8&255,c&255});};
        const auto top=std::max_element(rows.begin(),rows.end(),[&](size_t a,size_t b){return white(a)<white(b);});
        choice=top==rows.end()||white(*top)<200?-1:int(top-rows.begin());
        if(extra&&!rows.empty()){
            if(bonus26.k!=k||bonus26.base!=last+11.9f||tongue!=mine)bonus26.k=k,bonus26.base=last+11.9f,tongue=mine,bonus26.shapes=opening::draw(tongues[mine],float(k),ox+120,oy+bonus26.base);
            const Color bright=out[*top].second,dim=out[*top==rows.front()?rows.back():rows.front()].second;
            if(extraLit)out[*top].second=dim;
            out.push_back({&bonus26.shapes,extraLit?bright:dim});
        }
        return out;
    }
};

}  // namespace opening
