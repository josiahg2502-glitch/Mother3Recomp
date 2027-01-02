#pragma once
// What lies beyond a map: sky, drifting clouds, snowy mountains, wooded hills, a
// lake. The cartridge fills these places with one flat color. Its color picks the
// palette here; the layers are drawn once in small crisp pixels (two per pixel of
// the 540-line picture) and the graphics card slides them against each other.
#include "look.hpp"
#include "ridge.hpp"
#include "parallel.hpp"
#include <array>
#include <cstring>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace horizon {
// open: high above the clouds. field: a plain with hills. alps: forest, lake and
// mountains below a plateau. sea: clouds over the map's own water. snow: mountains
// only. shore: like sea, but the water is far away and drawn here.
enum Kind{none,open,field,alps,sea,snow,shore};
struct View{
    Kind kind=none;
    int y=0;                    // map row where the far ground meets the sky
    Color top=0,low=0;          // sky overhead and at the horizon
    std::array<Color,9> flat{}; // cartridge colors that stand for distance
    Color dusk=0;               // light on the far land, if not daylight
};
inline View known(int id){
    constexpr Color blue=0xff1d72d2,pale=0xffa9e4f4;
    switch(id){
    case 14: return {alps,132,blue,pale,{}};
    case 21: return {alps,324,blue,pale,{}};
    case 16: return {alps,40,blue,pale,{0xff41cdff,0xff5ad5ff,0xff6adeff,0xff83e6ff,0xff31b4bd,0xff299ca4,0xff10838b,0xff006a5a,0xff004a41}};
    case 77: return {alps,288,blue,pale,{0xff41cdff,0xff5ad5ff,0xff6adeff,0xff83e6ff,0xff31b4bd,0xff299ca4,0xff10838b,0xff006a5a,0xff004a41}};
    case 406:return {alps,288,0xff7a4aa8,0xffffb487,{0xffe683de,0xffee94bd,0xffffac83,0xffffcd7b,0xff8b6294,0xff624a83,0xff524162},0xff8a5a86};
    case 407:return {alps,288,0xff3a1a30,0xfff2606a,{0xff73394a,0xff944a62,0xffac526a,0xffe65262,0xffee5262,0xfff65a73,0xff624a83,0xff524162,0xffff7383},0xff6e3a58};
    case 68: return {field,412,0xff0a78e8,0xff9adcf8,{0xff0094ff}};
    case 69: return {field,142,0xff0a78e8,0xff9adcf8,{0xff0094ff}};
    case 193:case 194:return {shore,295,0xff3f9fe0,0xffc4f4f2,{0xffa4ffff}};
    case 29: return {snow,300,0xff2f86dc,0xffbfe6f6,{0xff83d5ff}};
    case 175:return {snow,372,0xff5c9fe0,0xffdcf0fb,{0xffb4deff}};
    case 208:return {sea,343,0xff3c94cf,0xffc2eef2,{0xff8bdeee}};
    case 91: return {sea,428,0xff3a9ae0,0xffcdf6f8,{0xffb4ffff}};
    case 97: return {sea,172,0xff3a9ae0,0xffcdf6f8,{0xffb4ffff}};
    case 191:return {sea,72,0xff3a9ae0,0xffcdf6f8,{0xffb4ffff}};
    case 227:case 229:return {sea,240,0xff3a9ae0,0xffcdf6f8,{0xffb4ffff}};
    case 180:return {sea,72,0xffd86ac0,0xffffd6ee,{0xffffb4ee}};
    case 25:case 49:case 67:case 214:case 342:case 429:case 441:
        return {open,0,0xff2f9ae4,0xff9beaf6,{0xff8bffff}};
    case 95: return {open,0,0xff3a9ae0,0xffa8eef4,{0xffb4ffff}};
    case 181:return {open,0,0xffe0826e,0xffffd8b4,{0xffffcdb4}};
    case 187:case 188:case 189:return {open,0,0xff2a7fcb,0xff8fd4f0,{0xff5ac5ee}};
    case 866:case 867:case 868:case 869:case 870:case 871:case 872:case 873:
        return {open,0,0xff1f86d6,0xff86dcf6,{0xff41d5ff}};
    case 879:return {open,0,0xff2b8fdc,0xff97e6f8,{0xff6adeff}};
    }
    return {};
}

// Here the lowest layer is nothing but sky, and its clouds drift past what stands before it.
// Three snowy slopes have a mountain there, which glides by more slowly and stands only once.
inline bool ridges(int id){return id>=187&&id<=189;}
// And in the canyon the rock in front slides down, while the ledge behind it, where Claus lies, stays.
inline bool ledge(int id){return id==342;}
inline bool adrift(int id){return id==49||ridges(id)||ledge(id)||id==429||id==441;}

// In the original look a map keeps the sky and the hills that are painted on it. Two maps have nothing there.
inline View find(int id){
    const View v=known(id);
    return look::style()==look::original&&v.flat[0]&&!adrift(id)?View{}:v;
}

// Opens the map where it only shows distance. Small patches of the same colors
// belong to real things (cloud rims, windows) and stay.
inline void cut(Image& ground,const Image& original,int id){
    const View v=find(id);
    if(!v.flat[0])return;
    const int w=ground.w,h=ground.h;
    auto away=[&](Color c){return c&&std::find(v.flat.begin(),v.flat.end(),c)!=v.flat.end();};
    if(id==68||id==69){         // a piece of the game's scrolling sky is stored in the corner
        const int wide=id==68?256:264;
        for(int x=0;x<wide;x++)for(int y=0;y<h;y++){
            const Color c=original.get(x,y);const int r=c>>16&255,g=c>>8&255,b=c&255;
            if(c&&(b<g-30||b<100||(r>120&&b<150)))break;
            ground.put(x,y,0);
        }
        return;
    }
    std::vector<int> blob;std::vector<uint8_t> seen(original.pixel.size());
    for(int i=0;i<w*h;i++)if(!seen[i]&&away(original.pixel[i])){
        blob.assign(1,i);seen[i]=1;
        for(size_t n=0;n<blob.size();n++){
            const int x=blob[n]%w,y=blob[n]/w;
            for(auto [a,b]:{std::pair{x-1,y},{x+1,y},{x,y-1},{x,y+1}})
                if(unsigned(a)<unsigned(w)&&unsigned(b)<unsigned(h)&&!seen[b*w+a]&&away(original.pixel[b*w+a])){seen[b*w+a]=1;blob.push_back(b*w+a);}
        }
        if(blob.size()>=24)for(int j:blob)ground.pixel[j]=0;
    }
    if(v.kind!=alps)return;
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        const int i=y*w+x;const Color c=original.pixel[i];
        auto open=[&](int a,int b){return unsigned(a)<unsigned(w)&&unsigned(b)<unsigned(h)&&away(original.get(a,b));};
        const bool ink=(c>>16&255)<0x50&&(c&255)<0x60,flat=c==0xff8b6294&&y>=v.y;
        if(flat||(ink&&((open(x,y-3)&&open(x,y+3))||(open(x-3,y)&&open(x+3,y)))))ground.pixel[i]=0;
    }
    // Loose ink strokes of the old forest and its mountains float in the gap.
    std::fill(seen.begin(),seen.end(),0);
    for(int i=0;i<w*h;i++)if(!seen[i]&&ground.pixel[i]){
        blob.assign(1,i);seen[i]=1;bool ink=true;
        for(size_t n=0;n<blob.size();n++){
            const Color c=original.pixel[blob[n]];ink&=(c>>16&255)<0x50&&(c&255)<0x60;
            const int x=blob[n]%w,y=blob[n]/w;
            for(int b=y-1;b<=y+1;b++)for(int a=x-1;a<=x+1;a++)
                if(unsigned(a)<unsigned(w)&&unsigned(b)<unsigned(h)&&!seen[b*w+a]&&ground.pixel[b*w+a]){seen[b*w+a]=1;blob.push_back(b*w+a);}
        }
        if(ink&&blob.size()<1500)for(int j:blob)ground.pixel[j]=0;
    }
}

constexpr int W=1024;           // the layers repeat after this many pixels
struct Row{int y,h;};           // where each layer lies in the atlas
constexpr Row wisps{0,90},bank{90,90},tower{180,210},range{390,190},hills{580,150},valley{730,460};
// The near shore can enter the frame at either side of a plateau.
// Continue the lake past the tree line. The cloud deck keeps its own period.
constexpr Row basin{valley.y,valley.h+180};
constexpr int H=basin.y+basin.h;

inline float rnd(int x,int y){return ridge::value(x,y);}
// Noise that repeats after `cells` steps across.
inline float wave(float x,float y,int cells){
    const int i=int(std::floor(x)),j=int(std::floor(y));float u=x-i,v=y-j;
    u=u*u*(3-2*u);v=v*v*(3-2*v);
    auto at=[&](int a,int b){return rnd(((a%cells)+cells)%cells+cells*7,b);};
    return (at(i,j)*(1-u)+at(i+1,j)*u)*(1-v)+(at(i,j+1)*(1-u)+at(i+1,j+1)*u)*v;
}
inline float cloudy(float x,float y,int cells){return .55f*wave(x,y,cells)+.29f*wave(2*x,2*y+9,2*cells)+.16f*wave(4*x,4*y+31,4*cells);}
inline float bayer(int x,int y){
    constexpr int m[16]={0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};
    return (m[(y&3)*4+(x&3)]+.5f)/16-.5f;
}
// One of a few tones, neighbours meeting in a small checker.
template<size_t N> Color tone(const std::array<Color,N>& t,float v,int x,int y,float mesh=.45f){
    return t[std::clamp(int(v*N+bayer(x,y)*mesh),0,int(N)-1)];
}

struct Bake{
    Image art{W,H};
    View v;
    explicit Bake(const View& view):v(view){
        sky();
        if(v.kind==alps||v.kind==snow)mountains();
        if(v.kind==alps||v.kind==field)woods();
        if(v.kind==open)deck();
    }
    void put(int x,int y,Row r,Color c){if(y>=0&&y<r.h)art.pixel[size_t(r.y+y)*W+((x%W)+W)%W]=c;}
    Color mix(Color a,Color b,float t)const{return ridge::blend(a,b,t);}

    // A cumulus: many lit puffs, the far ones first, on a flat torn base.
    // `turn` rows further on lies the one it repeats, grain and all.
    void cumulus(Row r,int cx,int base,int wide,int high,int seed,const std::array<Color,7>& t,int turn=0){
        struct Puff{float x,y,r;};std::vector<Puff> puffs;
        const int n=26+wide/3;
        for(int i=0;i<n;i++){
            const float a=2*(i+rnd(i,seed)*.8f)/n-1,side=1-std::pow(std::abs(a),2.4f);
            // A few round heads of different height side by side, the tallest off center.
            float head=.24f;
            for(int k=0;k<5;k++){
                const float at=-.80f+.40f*k+(rnd(k,seed+40)-.5f)*.3f,half=.20f+.22f*rnd(k,seed+41),d=(a-at)/half;
                if(d*d<1)head=std::max(head,(.42f+.62f*rnd(k,seed+42))*std::sqrt(1-d*d));
            }
            const float crown=high*side*head*(.86f+.2f*wave(a*4+seed*3.1f,seed*1.7f,64));
            const int stack=2+int(crown/11);
            for(int k=0;k<stack;k++){
                const float q=(k+rnd(i*31+k,seed+5)*.7f)/stack;
                puffs.push_back({cx+a*wide*.5f+(rnd(i*17+k,seed+9)-.5f)*9,base-crown*q*.92f-2,(3.f+high*.13f*side)*(.55f+.75f*rnd(i*13+k,seed+2))*(1.12f-.45f*q)+1.5f});
            }
        }
        std::sort(puffs.begin(),puffs.end(),[](auto& a,auto& b){return a.y-a.r*.4f<b.y-b.r*.4f;});
        for(auto& p:puffs){
            const int R=int(p.r+3);
            for(int y=int(p.y)-R;y<=int(p.y)+R;y++)for(int x=int(p.x)-R;x<=int(p.x)+R;x++){
                const float dx=(x-p.x)/p.r,dy=(y-p.y)/p.r,d=dx*dx+dy*dy;
                if(d>.80f+.34f*wave(x*.34f+900,(y+turn)*.34f+50,350)||y>base+int(3*wave(x*.09f,seed,92)))continue;
                const float up=std::clamp((base-y)/float(high),0.f,1.f);
                const float lit=.40f-.34f*dx-.50f*dy+.46f*(up-.40f)+.26f*(wave(x*.25f+500,(y+turn)*.25f,256)-.5f);
                put(x,y,r,tone(t,lit,x,y));
            }
        }
        // Torn wisps trail along the base.
        for(int y=base-3;y<base+6;y++)for(int x=cx-wide*3/5;x<cx+wide*3/5;x++)
            if(cloudy((x+4096)*.035f,(y+turn)*.33f+seed,180)>.60f+.02f*std::abs(y-base)+.3f*std::pow(std::abs(x-cx)/(wide*.6f),3.f))put(x,y,r,t[2+((x+y)&1&(y>base))]);
    }
    void sky(){
        const Color white=mix(0xffffffff,v.low,v.dusk?.35f:.04f),shade=v.dusk?mix(v.top,v.low,.35f):mix(mix(v.top,v.low,.55f),0xff9a9ed0,.22f);
        auto tones=[&](float veil){
            std::array<Color,7> t{};constexpr float k[7]={0.f,.20f,.40f,.60f,.78f,.91f,1.f};
            for(int i=0;i<7;i++)t[i]=mix(mix(shade,white,k[i]),v.low,veil);
            return t;
        };
        const auto front=tones(0),back=tones(.42f);
        for(int y=0;y<wisps.h;y++)for(int x=0;x<W;x++){
            const float n=cloudy((x+.6f*y)*.0156f,y*.13f+3,16),band=1-std::abs(y-45)/45.f;
            const float a=n+.16f*band-.68f;
            if(a>0)put(x,y,wisps,(mix(v.low,white,a>.06f?.8f:.45f)&0xffffff)|(a>.09f?0xc0000000u:a>.04f?0x80000000u:0x48000000u));
        }
        if(v.kind==open)for(int i=0;i<8;i++)cumulus(bank,64+i*128,78,78+int(rnd(i,73)*38),20+int(rnd(i,74)*30),200+i,back); // one to a cell
        else for(int i=0;i<17;i++)cumulus(bank,int(i*W/17.f+rnd(i,71)*40),68+int(rnd(i,72)*12),50+int(rnd(i,73)*90),14+int(rnd(i,74)*30),200+i,back);
        constexpr int big[6][4]={{70,196,230,150},{250,200,150,62},{410,198,200,112},{600,202,130,50},{760,197,250,168},{940,201,150,74}};
        if(v.kind==open)for(int i=0;i<4;i++)cumulus(tower,128+i*256,190,170+i*22,56+i*26,340+i,front);
        else for(int i=0;i<6;i++)cumulus(tower,big[i][0],big[i][1],big[i][2],big[i][3],300+i,front);
    }
    // A sea of cloud far below: low banks in loose drifts, lanes of blue between.
    // It repeats both ways, so the camera can travel over it for ever.
    void deck(){
        const Color white=mix(0xffffffff,v.low,.10f),blue=mix(mix(v.top,v.low,.70f),0xffa8b4e0,.12f);
        std::array<Color,7> t{};constexpr float k[7]={.12f,.28f,.44f,.60f,.76f,.89f,1.f};
        for(int i=0;i<7;i++)t[i]=mix(blue,white,k[i]);
        // Rows past either end are the first and last ones again: no seam.
        for(int line=-10;line<valley.h+70;line+=10)for(int i=0;i<10;i++){
            const int y=(line+valley.h)%valley.h,x=int((i+rnd(i,y+77))*W/10);
            const float drift=wave(x*7.f/W+(y/92.f),float((y/46)%10)*.9f,7);
            if(drift<.47f)continue;
            const float full=std::min(1.f,(drift-.40f)*3.2f);
            cumulus(valley,x,line,int((70+150*rnd(i,y+3))*full),int((13+25*rnd(i,y+5))*full),500+y*10+i,t,y-line);
        }
    }
    void mountains(){
        const bool pale=v.kind==snow;
        for(int pass=0;pass<2;pass++){
            const float veil=pass?.10f:.38f;
            auto far=[&](Color c){return mix(v.dusk?mix(c,v.dusk,.72f):c,v.low,veil+(pale?.22f:0));};
            const std::array<Color,5> rock{far(0xff33497c),far(0xff48628f),far(0xff6480a4),far(0xff86a0b8),far(0xffaebfc6)};
            const std::array<Color,5> ice{far(0xff7f9fd0),far(0xffa4c0e4),far(0xffcfe0f2),far(0xfff1f6fa),far(0xfffffdf2)};
            std::vector<float> crest(W);
            const int cells=pass?9:7;
            for(int x=0;x<W;x++){
                const float u=float(x)*cells/W;
                auto edge=[&](float f,float s){return 1-std::abs(2*wave(u*f,s+pass*20,int(cells*f))-1);};
                const float a=edge(1,1),b=edge(3,5),c=edge(8,8),d=edge(24,12);
                crest[x]=(pass?112.f:96.f)-(pass?66:88)*(.55f*a*a+.27f*b*(.4f+.6f*a)+.12f*c+.05f*d);
            }
            for(int x=0;x<W;x++)for(int y=std::max(0,int(crest[x]));y<range.h;y++){
                const float d=y-crest[x],u=float(x)*cells/W;
                // Spurs run down from the crest, leaning away from it, lit from the left.
                const float lean=u+d*.0042f*(wave(u*2,3,cells*2)>.5f?1:-1);
                auto spur=[&](float s){return 1-std::abs(2*wave(s*5,d*.016f+pass*9,cells*5)-1)+.45f*(1-std::abs(2*wave(s*15,d*.045f+4,cells*15)-1));};
                const float slope=(spur(lean+.012f)-spur(lean-.012f))*2.3f+(crest[(x+3)%W]-crest[(x+W-3)%W])*-.045f/(1+d*.03f);
                const float light=std::clamp(.47f+slope*.62f+.16f*(wave(u*60,y*.35f,cells*60)-.5f),0.f,1.f);
                const float line=(pass?62:60)+26*(wave(u*14,y*.07f,cells*14)-.5f)+(light-.5f)*22+(pale?80:0);
                Color c=y<line||(y<line+16&&light>.72f)?tone(ice,light,x,y):tone(rock,light*.92f,x,y);
                c=mix(c,v.low,std::clamp((d-26)*.0065f,0.f,.55f));
                put(x,y,range,c);
            }
        }
    }
    struct Leaf{std::array<Color,5> t;};
    // A small crown: dark rim below, light on the upper left, leaves as loose pixels.
    void crown(Row r,int cx,int base,int size,const std::array<Color,5>& t,bool needle){
        const float R=size*.5f;
        const int high=needle?size*2:int(size*.95f);
        for(int j=0;j<high;j++){
            const float q=float(j)/high;
            const float half=needle?R*(.10f+.78f*q)*(.72f+.42f*(q*5-std::floor(q*5))):R*std::sqrt(std::max(0.f,1-(2*q-.92f)*(2*q-.92f)*.92f));
            for(int i=-int(half);i<=int(half);i++){
                const int x=cx+i,y=base-high+j;const float n=rnd(x*3+7,y*5+1);
                if(std::abs(i)+1>half&&n>.55f)continue;
                float lit=.70f-.36f*i/(R+.5f)-.50f*q+.42f*(wave(x*.5f+99,y*.5f,512)-.5f)+.16f*(n-.5f);
                if(needle)lit+=(q*5-std::floor(q*5))<.35f?-.20f:.06f;
                if(q>.86f)lit-=.18f;
                put(x,y,r,t[std::clamp(int(lit*5),0,4)]);
            }
        }
    }
    void woods(){
        const bool plain=v.kind==field;
        auto leaves=[&](float veil,float warm){
            std::array<Color,5> t{0xff123f3f,0xff1f5f4a,0xff357f50,0xff5fa055,0xff9fc45c};
            for(auto& c:t){c=mix(c,0xffc8b84e,warm);if(v.dusk)c=mix(c,v.dusk,.66f);c=mix(c,v.low,veil);if(veil>.2f&&!v.dusk)c=mix(c,0xff6fa8cc,veil*.5f);}
            if(v.dusk)for(auto& c:t)c=mix(c,0xff2a1c3c,.30f);
            return t;
        };
        // Hills one behind the other, each a carpet of trees with a few clearings.
        for(int b=0;b<4;b++){
            const float veil=(plain?.62f:.50f)-(plain?.17f:.14f)*b;
            const auto near0=leaves(veil,0),near1=leaves(veil,.22f);
            const Color grass=mix(v.dusk?mix(0xff8cc45e,v.dusk,.7f):0xff93c95a,v.low,veil*.85f),mown=mix(v.dusk?v.dusk:0xffd9c766,v.low,veil*.9f);
            std::vector<int> top(W);
            for(int x=0;x<W;x++)top[x]=int((plain?14:26)+b*(plain?30:26)+(plain?44-6*b:26)*(1-cloudy(x*(3+b)/float(W),b*7+2,3+b)*1.35f));
            for(int y=0;y<hills.h;y++)for(int x=0;x<W;x++)if(y>=top[x]){
                const float n=cloudy(x*24.f/W,(y-top[x])*.05f+b*11,24);
                const Color c=n>.60f?mown:grass;
                put(x,y,hills,((x*7+y*13)%11==0||rnd(x,y)>.86f)?mix(c,near0[2],.5f):c);
            }
            const int size=5+b*2;
            for(int row=0;row<hills.h;row+=std::max(2,size*2/5))for(int x=0;x<W;x+=size*2/3+1){
                const int X=(x+int(rnd(x,row+b*99)*size))%W,y=top[X]+row+int(rnd(row,x)*3);
                if(y>=hills.h+size||cloudy(X*20.f/W,row*.055f+b*5,20)<(plain?.47f:.33f))continue;
                crown(hills,X,y+size/2,size+int(rnd(X,y)*size*.6f),rnd(X,y+3)>.7f?near1:near0,rnd(X/9,y/9)>(plain?.86f:.62f));
            }
        }
        for(int x=0;x<W;x++){
            const int foot=hills.h-15+int(9*cloudy(x*70.f/W,3,70))+int(4*std::abs(std::sin(x*.42f)));
            for(int y=foot;y<hills.h;y++)art.pixel[size_t(hills.y+y)*W+x]=0;
            for(int y=foot-2;y<foot;y++)put(x,y,hills,leaves(.12f,0)[0]);
        }
        // The valley floor from the horizon to right below the cliff, with its lake.
        const Color deep=v.dusk?mix(0xff1c3a78,v.dusk,.45f):0xff1a62a8,shore=v.dusk?mix(0xffb08a78,v.dusk,.5f):0xffc9b478;
        auto lake=[&](int x,int y){
            const float q=y/float(valley.h),a=x*6.2831853f/W;
            const float mid=.60f+.09f*std::sin(q*5+.6f),half=(.24f+.16f*q)*std::min(1.f,.55f+q*3)+.035f*std::sin(a*3+q*9)+.05f*(cloudy(x*10.f/W,y*.02f,10)-.5f);
            const float widening=std::clamp((y-valley.h)/140.f,0.f,1.f);
            return half+.55f*widening*widening-std::abs(x/float(W)-mid);
        };
        for(int y=0;y<basin.h;y++)for(int x=0;x<W;x++){
            const float d=lake(x,y),q=std::min(1.f,y/float(valley.h));
            Color c;
            if(d>0){
                c=mix(mix(deep,0xff4fc0d0,v.dusk?.1f:.55f*std::clamp(1-d/.022f,0.f,1.f)),v.low,.30f*(1-q)*(1-q));
                const float mirror=std::clamp((34-y+9*rnd(x/3,1))/22.f,0.f,1.f);
                c=mix(c,leaves(.14f,0)[1],.62f*mirror);   // the far trees stand in it
                c=(c&0xffffff)|0xfe000000u; // marks water: the shader moves its waves
            }else c=d>-.0045f?mix(shore,v.low,.2f*(1-q)):mix(leaves(0,0)[1],v.low,.34f*(1-q));
            put(x,y,basin,c);
        }
        for(float y=0;y<basin.h+30;){
            const float q=std::min(1.f,y/valley.h);const int size=int(11+21*q);
            const auto a=leaves(.34f*(1-q)*(1-q),0),b=leaves(.30f*(1-q)*(1-q),.20f),dim=[&]{auto t=a;for(auto& c:t)c=mix(c,v.dusk?0xff20143a:0xff0d3a48,.30f);return t;}();
            for(int x=0;x<W;x+=size*3/5+1){
                const int X=(x+int(rnd(x,int(y))*size))%W,Y=int(y+rnd(int(y),x)*size*.4f);
                if(lake(X,std::min(Y,basin.h-1))>-.006f)continue;
                const float stand=wave(X*16.f/W,y*.03f,16);
                crown(basin,X,Y+size/3,size+int(rnd(X,Y)*size*.7f)-size/5,stand>.62f?b:rnd(X,Y+3)>.5f?a:dim,rnd(X/40,Y/30)>.55f&&rnd(X,Y+7)>.35f);
            }
            y+=std::max(2.f,size*.34f);
        }
    }
};

inline const char* const kSky=R"(#version 330 core
in vec2 vUV; out vec4 o;
uniform sampler2D uArt; uniform vec2 uSize; uniform float uPix,uHorizon,uTime; uniform vec2 uCam; uniform vec3 uTop,uLow; uniform int uKind; uniform sampler3D uTone; uniform float uToned;
vec2 at;                                                  // screen pixel, top first
// Whole picture pixels, but moved by single screen pixels: crisp and still smooth.
vec4 L(ivec2 row,vec2 off){ ivec2 p=ivec2(floor((at-floor(off*uPix+.5))/uPix)); if(p.y<0||p.y>=row.y) return vec4(0); return texelFetch(uArt,ivec2(p.x&1023,row.x+p.y),0); }
float hash(vec2 p){ return fract(sin(dot(p,vec2(12.9898,78.233)))*43758.5453); }
float ripples(vec2 p){ vec2 i=floor(p),f=fract(p); return mix(mix(hash(i),hash(i+vec2(1,0)),f.x),mix(hash(i+vec2(0,1)),hash(i+1.),f.x),f.y); }
void main(){
    at=floor(vec2(vUV.x,1.-vUV.y)*uSize); vec2 g=floor(at/uPix); float tall=uSize.y/uPix, pan=uCam.x;
    float bay=(mod(g.x,2.)*2.+mod(g.y+g.x,2.))/4.-.375;
    #define OVER(l) { vec4 k=l; c=mix(c,k.rgb,k.a); }
    vec3 c; float h=uHorizon;
    if(uKind==1){                                         // above the clouds: banks below banks
        float q=clamp(g.y/tall,0.,1.); q=floor(q*22.+bay)/22.; c=mix(uTop,uLow,q);
        vec2 far=floor(vec2(g.x-uTime*.8+pan*.04,g.y+uCam.y*.04)); int fy=(int(far.y)+460*64)%460;
        vec4 deck=texelFetch(uArt,ivec2(int(far.x)&1023,730+fy),0); c=mix(c,mix(deck.rgb,mix(uTop,uLow,q),.42),deck.a);
        // Loose clouds at three depths above it. Lower ones are smaller, paler and slower.
        for(int d=0;d<3;d++){
            vec2 size=d<1?vec2(190,96):d<2?vec2(270,150):vec2(520,300), move=vec2(uTime*(1.+.9*float(d))-pan*(.05+.07*float(d)),-uCam.y*(.05+.07*float(d)));
            move=floor(move*uPix+.5)/uPix; vec2 p=(at-floor(move*uPix+.5))/uPix; vec2 home=floor(p/size);
            for(int j=-1;j<2;j++)for(int i=-1;i<2;i++){
                vec2 id=home+vec2(i,j); float a=hash(id+float(d)*17.3),b=hash(id.yx*1.7+float(d)*5.1),e=hash(id+31.7);
                if(a<.30+.3*step(.5,ripples(id*.37+float(d)*9.))) continue;
                vec2 f=floor(p-(id+vec2(b,e)*.62)*size); if(e>.5) f.x=(d<2?127.:255.)-f.x;
                float s=floor(fract(a*13.7)*(d<2?8.:4.)); vec2 box=d<2?vec2(128,90):vec2(256,210);
                if(f.x<0.||f.y<0.||f.x>=box.x||f.y>=box.y) continue;
                vec4 k=texelFetch(uArt,ivec2(s*box.x+f.x,(d<2?90.:180.)+f.y),0);
                c=mix(c,mix(k.rgb,mix(uTop,uLow,.35+.65*clamp(g.y/tall,0.,1.)),d<1?.50:d<2?.26:.03),k.a);
            }
        }
    }else{
        float q=clamp(g.y/max(h,1.),0.,1.); q=pow(q,1.35); q=floor(q*26.+bay)/26.; c=mix(uTop,uLow,q);
        OVER(L(ivec2(0,90),vec2(uTime*1.2-pan*.04,h-250.)))
        float low=uKind==2?26.:uKind==4||uKind==6?6.:64.;
        if(uKind!=3) OVER(L(ivec2(180,210),vec2(uTime*2.2-pan*.07,h-202.-low)))
        else OVER(L(ivec2(90,90),vec2(uTime*2.6-pan*.06+300.,h-196.)))
        OVER(L(ivec2(90,90),vec2(uTime*1.4-pan*.09,h-74.-low)))
        if(uKind==6&&g.y>=floor(h)){                      // the open sea, up to the horizon
            vec2 p=vec2(g.x+floor(pan*.12),g.y-floor(h)); float near=clamp(p.y/110.,0.,1.);
            c=mix(vec3(.56,.85,.96),vec3(.13,.47,.78),floor(sqrt(near)*9.+bay)/9.);
            vec2 cell=vec2(mix(8.,30.,near),mix(2.,6.,near)), s=vec2(p.x+hash(vec2(floor(p.y/cell.y),7.))*cell.x+floor(sin(uTime*.5+p.y*.7)*2.+.5),p.y); vec2 id=floor(s/cell), f=floor(s-id*cell);
            float r=hash(id), on=step(.5,r)*step(f.y,.5)*step(f.x,cell.x*(.25+.5*hash(id+9.)))*step(.25,sin(uTime*(.7+r)+r*40.)+.7);
            c+=on*vec3(.12,.12,.08)*(r>.88?1.8:1.);
        }
        if(uKind==3||uKind==5) OVER(L(ivec2(390,190),vec2(-pan*.14,h-(uKind==5?96.:132.))))
        if(uKind==2||uKind==3){
            vec2 off=vec2(-pan*.42+(uKind==3?330.:60.),h+(uKind==2?38.:76.));
            // The final row is all deep water. Below it only the waves
            // continue, in world coordinates at their normal spacing.
            vec2 p=floor((at-floor(off*uPix+.5))/uPix);
            int bottom=textureSize(uArt,0).y-1;
            vec4 k=p.y<0.?vec4(0):texelFetch(uArt,ivec2(int(p.x)&1023,min(730+int(p.y),bottom)),0);
            if(k.a>0.){
                c=k.rgb;
                if(k.a<.999){                             // water: short strokes, longer when nearer
                    float near=clamp(p.y/300.,0.,1.);
                    vec2 cell=vec2(mix(9.,26.,near),mix(3.,6.,near)), s=vec2(p.x+floor(sin(uTime*.5+p.y*.7)*2.+.5)+hash(vec2(floor(p.y/cell.y),7.))*cell.x,p.y); vec2 id=floor(s/cell), f=floor(s-id*cell);
                    float r=hash(id), on=step(.45,r)*step(f.y,.5)*step(f.x,cell.x*(.25+.5*hash(id+9.)))*step(.25,sin(uTime*(.7+r)+r*40.)+.7);
                    c+=on*vec3(.10,.17,.17)*(r>.86?1.9:1.); c-=step(.5,hash(id+4.))*step(abs(f.y-1.),.5)*step(f.x,cell.x*.4)*vec3(.03,.05,.04);
                }
            }
            OVER(L(ivec2(580,150),vec2(-pan*.22,h-(uKind==2?92.:52.))))
        }
    }
    if(uToned>.5) c=texture(uTone,clamp(c,0.,1.)*(31./32.)+.5/32.).rgb; o=vec4(c*c,1);
}
)";
// Drawn with the map, off the game's thread, and kept for the maps that share it.
inline std::shared_ptr<const Bake> baked(int id){
    static std::mutex lock;static std::unordered_map<unsigned,std::shared_ptr<const Bake>> kept;
    const View v=find(id);
    if(!v.kind)return {};
    std::lock_guard hold(lock);
    auto& b=kept[v.top^unsigned(v.kind)<<24];
    if(!b)b=std::make_shared<const Bake>(v);
    return b;
}
}
