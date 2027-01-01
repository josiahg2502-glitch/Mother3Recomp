#pragma once
#include "rain.hpp"
#include "stage.hpp"
#include <array>

// Small life the cartridge had no room for: butterflies between the flowers, leaves
// from the trees, smoke from the chimneys, prints in snow.
// Everything is hard pixels half a texel wide and keeps clear of the game's own sprites.
namespace life {

using rain::Lens;using rain::block;using rain::seed;using rain::part;

struct Spot {float x,y;Color color;};
struct Print {float x,y,at;bool side,snow,across;};
struct Ring {float x,y,at,strong,half;};
inline constexpr float ringTime=1.3f;

struct World {
    int id=-1;std::uint64_t key=0;
    std::vector<std::array<Spot,2>> flights; // a butterfly's two flowers
    std::vector<std::array<Spot,2>> crowns;  // where a tree's leaves start, and its foot
    std::vector<Spot> chimneys;
    std::vector<Print> prints;
    std::vector<Ring> rings;                 // on the water, around those who stand in it
    bool ablaze=false;                       // nothing flutters about in burning woods
    float seen=0;

    static int luma(Color c){return int((c>>16&255)*30+(c>>8&255)*59+(c&255)*11)/100;}
    // The houses with a chimney, by outline, and where on their picture it opens.
    void findChimney(const Surface& s){
        struct Known {std::uint64_t house;float x,y;};
        static constexpr Known known[]={{0x0d14f4a74a3aab4eull,24.5f,23},{0x2be023fb0f943c52ull,26.5f,5},{0x24fa1c8c4b199fa8ull,56,6},
                                        {0xc437745161dfb1e6ull,30,6},{0x32444d71ff28eda0ull,30.5f,4},{0x4d13ac8732b4034dull,22,1}};
        if(s.art.w<100||s.art.h<80)return;
        const auto house=plants::outline(s.art);
        for(const auto& k:known)if(k.house==house)chimneys.push_back({s.left+k.x,s.top+k.y,0xffd8d8dcu});
    }
    void settle(const Stage& st){
        id=st.id;key=st.key;flights.clear();crowns.clear();chimneys.clear();prints.clear();rings.clear();
        size_t ember=0,spots=0;
        for(size_t i=0;i<st.surfaces.size();i+=67)ember+=st.surfaces[i]==ground::Ember,spots++;
        ablaze=ember*10>spots;
        if(st.room)return;
        for(const auto& s:st.scenery)findChimney(s);
        if(st.relief.w||ablaze)return;
        std::vector<Spot> blooms;
        for(const auto& p:st.garden.all)if(p.kind==plants::Flower)blooms.push_back({p.x+p.w*p.size*.5f,float(p.foot)-p.h*p.size*.8f,0});
        // One to a stretch of meadow, and never one alone with a single flower.
        std::vector<int> taken;
        for(size_t i=0;i<blooms.size();i++){
            const int cell=int(blooms[i].x)/88*4096+int(blooms[i].y)/72;
            if(std::find(taken.begin(),taken.end(),cell)!=taken.end())continue;
            const Spot* far=nullptr;float most=14*14;
            for(const auto& b:blooms){const float d=(b.x-blooms[i].x)*(b.x-blooms[i].x)+(b.y-blooms[i].y)*(b.y-blooms[i].y);if(d>most&&d<70*70)most=d,far=&b;}
            if(!far)continue;
            taken.push_back(cell);
            static constexpr Color wings[]={0xfffff6e0u,0xffffd848u,0xff9cc8ffu,0xffffa050u};
            Spot from=blooms[i];from.color=wings[seed(int(from.x),int(from.y),3)%4];flights.push_back({from,*far});
        }
        for(const auto& s:st.scenery){
            if(s.kind!=1||s.art.w<28||s.art.h<34)continue;
            // Firs, pointed at the top, lose no leaves.
            int high=0,wide=0;
            for(int y=0;y<s.art.h;y++){int n=0;for(int x=0;x<s.art.w;x++)n+=s.art.get(x,y)!=0;wide=std::max(wide,n);if(y==s.art.h/7)high=n;}
            if(high*2<wide)continue;
            const Color leaf=s.art.get(s.art.w/2,s.art.h/3);
            if((leaf>>8&255)<=(leaf&255)&&(leaf>>16&255)<=(leaf&255))continue;
            crowns.push_back({Spot{float(s.left),float(s.top+s.art.h/4),leaf},Spot{float(s.left+s.art.w),float(s.foot),0}});
        }
    }
};
struct Mood {float dark=0,wet=0;};      // butterflies stay away at night and in the rain

template<class Tint,class Clear> void draw(Image& f,World& w,const Lens& at,float time,Mood mood,Tint tone,Clear clear){
    const float halfW=f.w*.5f/at.zoom,halfH=f.h*.5f/at.zoom;
    const int u=std::max(1,int(std::lround(at.zoom/2)));
    auto near=[&](float x,float y,float m){return std::abs(x-at.cx)<halfW+m&&std::abs(y-at.cy)<halfH+m;};
    // Marks lie on the half-texel grid of the ground, whatever the camera does.
    auto dot=[&](float x,float y,int dx,int dy,int wide,int high,Color c,int alpha){
        const float X=std::floor(x*2)*.5f,Y=std::floor(y*2)*.5f;
        block(f,int(std::floor((X-at.cx+halfW)*at.zoom))+dx*u,int(std::floor((Y-at.cy+halfH)*at.zoom))+dy*u,wide*u,high*u,c,alpha);
    };
    // Little pictures: o the color itself, e its shade, # the body.
    auto stamp=[&](float x,float y,int dx,int dy,const auto& rows,Color c,Color shade,Color body,int alpha){
        for(int j=0;j<int(rows.size());j++)for(int i=0;rows[j][i];i++)
            if(const char k=rows[j][i];k!=' ')dot(x,y,dx+i,dy+j,1,1,k=='o'?c:k=='e'?shade:body,alpha);
    };
    static constexpr std::array<const char*,6> open{" oo   oo ","oooo oooo","ooeo#oeoo"," eoo#ooe ","  ee#ee  ","  e   e  "},
                                               shut{"  oo"," ooo","ooeo"," oo#","  e#","   #"};
    const int fair=w.ablaze?0:int(256*std::clamp(1-std::max(mood.dark*2,mood.wet*2),0.f,1.f));

    for(const auto& p:w.prints){
        const float age=time-p.at;if(age<0||age>7||!near(p.x,p.y,4)||!clear(int(p.x),int(p.y)))continue;
        // A hollow: its near rim catches the light, its far one lies in shade.
        const float left=std::min(1.f,(7-age)/3);const int wide=p.across?5:3,high=p.across?2:3;
        dot(p.x,p.y,-wide/2,-1,wide,high,tone(p.snow?0xff5c80c8u:0xff7a3a10u),int((p.snow?120:105)*left));
        dot(p.x,p.y,-wide/2,-1,wide,1,tone(p.snow?0xff3c5ca8u:0xff5a2808u),int(110*left));
        dot(p.x,p.y,-wide/2,high-1,wide,1,tone(p.snow?0xffffffffu:0xffffe0a0u),int(150*left));
    }
    for(size_t i=0;i<w.crowns.size();i++){
        const auto& [a,b]=w.crowns[i];if(!near((a.x+b.x)*.5f,b.y,60))continue;
        constexpr float turn=6.5f,fall=3.4f;
        const float run=time/turn+part(seed(int(a.x),int(b.y),5),0);const int n=int(std::floor(run));const float t=(run-n)*turn;
        const auto h=seed(int(a.x)+n*31,int(b.y),6);
        if(h%5>1||t>fall+1.6f)continue;
        const float k=std::min(1.f,t/fall),x=a.x+(.2f+.6f*part(h,8))*(b.x-a.x)+k*14+std::sin(t*3.1f)*4*(1-k*.6f),y=a.y+k*(b.y+3-a.y+6*part(h,16));
        if(!near(x,y,2)||(k>=1&&!clear(int(x),int(y))))continue;
        const int pose=k<1?int(t*5)&3:0;
        const Color leaf=tone(hd2d::mixRgb(a.color,h&1?0xffe8d050u:0xffd8f070u,90));
        const int alpha=k<1?256:int(256*std::clamp(1-(t-fall)/1.6f,0.f,1.f));
        dot(x,y,0,0,pose&1?1:3,pose&1?3:1,leaf,alpha);if(pose&1)dot(x,y,pose>1?1:-1,1,1,1,leaf,alpha);else dot(x,y,1,pose?1:-1,1,1,leaf,alpha);
    }
    if(fair)for(size_t i=0;i<w.flights.size();i++){
        const auto& [a,b]=w.flights[i];if(!near(a.x,a.y,90))continue;
        const auto h=seed(int(a.x),int(a.y),8);
        // Sit, cross over, sit, come back.
        constexpr float leg=7.5f,sit=3.2f;
        const float run=time/leg+part(h,0)*2;const int n=int(std::floor(run));const float t=(run-n)*leg;
        const bool back=n&1;const Spot &p=back?b:a,&q=back?a:b;
        float x=p.x,y=p.y;int wing=int(time*1.7f+i)&1;
        if(t>sit){
            const float k=(t-sit)/(leg-sit),s=k*k*(3-2*k),lift=std::sin(k*3.14159f);
            x+=(q.x-p.x)*s+std::sin(k*17+n)*7*lift;y+=(q.y-p.y)*s-lift*13+std::sin(k*31)*2.5f*lift;wing=int(time*11+i)&1;
            if(near(x,y,0)&&clear(int(x),int(y+12*lift)))dot(x,y+13*lift+2,-1,0,2,1,0xff101c30u,fair*60/256);
        }
        const Color c=tone(a.color),edge=hd2d::mixRgb(c,0xff301808u,90),body=tone(0xff38241cu);
        if(wing)stamp(x,y,-4,-5,open,c,edge,body,fair);else stamp(x,y,-2,-5,shut,c,edge,body,fair);
    }
    for(size_t i=0;i<w.chimneys.size();i++){
        const auto& c=w.chimneys[i];if(!near(c.x,c.y,50))continue;
        constexpr int puffs=7;constexpr float rise=5.4f;
        const float run=time/rise+part(seed(int(c.x),int(c.y),9),0);
        for(int k=0;k<puffs;k++){
            const float full=run+k/float(puffs),t=full-std::floor(full);const auto h=seed(int(std::floor(full)),k,int(i));
            const float x=c.x+t*t*18+std::sin(t*7+k)*1.6f+(part(h,0)-.5f)*3,y=c.y-t*32;
            const int r=3+int(t*6.5f),alpha=int(225*std::min(1.f,t*9)*(1-t));
            const Color c1=tone(hd2d::mixRgb(c.color,0xff8890a4u,40+int(part(h,8)*90)));
            // A round puff without corners, lit from the upper left.
            for(int j=-r;j<=r;j++){const int half=int(std::sqrt(float(r*r+r-j*j)));dot(x,y,-half,j,2*half,1,c1,alpha);}
            for(int j=-r;j<0;j++){const int half=int(std::sqrt(float(r*r+r-j*j)));dot(x,y,-half,j,std::max(1,half),1,tone(0xffffffffu),alpha/3);}
        }
    }
}
// Rings on the water: a clear one for every few steps through it, faint ones around whoever keeps still.
inline void wade(World& w,const Stage& st,float x,float y,float half,bool moves,float time){
    const int X=int(x),Y=int(y);
    if(X<0||Y<0||X>=st.original.w||Y>=st.original.h)return;
    const size_t i=size_t(Y)*st.original.w+X;
    if(!st.owner.empty()&&st.owner[i]>=0)return;
    if(!hd2d::isWaterColor(st.original.pixel[i])&&!hd2d::isSpringColor(st.original.pixel[i]))return;
    for(const auto& r:w.rings)if(time-r.at<(moves?.28f:1.05f)&&std::abs(r.x-x)<(moves?6.f:10.f)&&std::abs(r.y-y)<8)return;
    if(w.rings.size()<24)w.rings.push_back({x,y,time,moves?.95f:.45f,half});
}
// A step in snow, once the walker has moved on far enough.
inline void step(World& w,const Stage& st,float x,float y,float dx,float dy,float time){
    const int X=int(x),Y=int(y);
    if(X<0||Y<0||X>=st.original.w||Y>=st.original.h||(dx==0&&dy==0))return;
    const size_t i=size_t(Y)*st.original.w+X;
    if(4*i>=st.surfaces.size())return;
    const auto mat=st.surfaces[4*i];
    if(mat!=ground::Snow)return;     // on sand they read as dashes, not as steps
    bool side=false;
    for(auto p=w.prints.rbegin();p!=w.prints.rend();++p)if(time-p->at<1.2f&&std::abs(p->x-x)<14&&std::abs(p->y-y)<14){
        if(std::abs(p->x-x)+std::abs(p->y-y)<8)return;
        side=!p->side;break;
    }
    const float n=std::max(.1f,std::sqrt(dx*dx+dy*dy)),off=side?2.f:-2.f;
    w.prints.push_back({x-dy/n*off,y+dx/n*off*.6f,time,side,mat==ground::Snow,std::abs(dx)>std::abs(dy)});
    if(w.prints.size()>120)w.prints.erase(w.prints.begin());
}
}
