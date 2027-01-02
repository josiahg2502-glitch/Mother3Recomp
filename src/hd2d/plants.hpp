#pragma once
// The small life on the ground. Flowers, tufts and loose stones are cut out of
// the map's own art and stand up; plain grass gets low blades of the same kind.
#include "look.hpp"
#include "rom.hpp"
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace plants {
enum Kind : uint8_t { Grass, Flower, Still, Blade };
struct Mark {
    int x,y;             // of the picture on the map
    Image art;
    Color under;         // the plain ground around it
};
struct Plant {
    float x;             // left edge on the map
    int foot;            // the row it grows from
    int u,v,w,h;         // its picture in the atlas
    float size;          // map texels for one of the picture
    Kind kind;
    bool flip;
};
struct Garden {
    Image atlas;
    std::vector<Plant> all;
};
// Everything on the cartridge's outdoor maps that grows or stands and was not
// already raised as a prop, by outline alone: a night palette or another
// chapter changes nothing. Leaves, twigs, cracks and tracks are not in here.
struct Known{std::uint64_t shape;Kind kind;};
inline constexpr Known kKnown[]={
    {0x243179a9161dd174ull,Grass},{0x2bc5e39d4e24a738ull,Grass},{0xb3bcb29be28244fcull,Grass},
    {0xdbcc8125011c604bull,Grass},{0x1fbb3c5e6467ffc3ull,Grass},{0x8e22ba4a013200e8ull,Grass},
    {0xac0fb8ed19fd0fbaull,Grass},{0x77157a7dd698e25aull,Grass},{0xda5e535a16f7e1e6ull,Grass},
    {0x2defb7fb19973bbcull,Grass},{0x8b7440697c89adfeull,Grass},{0xaec51a41acc88390ull,Grass},
    {0xa5a9be2c54f8fd4ull,Grass},{0x59c8c0aec6a8ea4dull,Grass},{0xbbfca75e234686cull,Grass},
    {0x6cee251769d479bbull,Grass},
    {0x4897fab9939c497eull,Flower},{0x3a7660a8298d99e6ull,Flower},{0xe8b6f133bf587f55ull,Flower},
    {0xb4057da7411b5550ull,Flower},{0x5ec38ab9b0cecfaull,Flower},{0x2dc86acc95ff490dull,Flower},
    {0x7bc5f94163de9c26ull,Flower},{0x12c8cec0fcc1832eull,Flower},{0xe205af9857b74da2ull,Flower},
    {0x5727452d2c3f57ffull,Flower},
    {0xdb339836b416c980ull,Still},{0x2c4287ad820477adull,Still},{0xe04b6431ad89ac66ull,Still},
    {0x10b9a240172b615cull,Still},{0xd45f24252116ab0full,Still},{0xa602c7cc18fa87d4ull,Still},
    {0xe9f099b4f76be997ull,Still},{0xa6829c90edfc2ad1ull,Still},{0xff93417e606ee8e2ull,Still},
    {0x468f1fd95a7a9326ull,Still},{0x8d1f6a5c27033aa2ull,Still},{0xd590047e202bd6eull,Still},
    {0xc0445f61ff620776ull,Still},{0x93617f36d2d8a74eull,Still},{0xdf886baaa4eaab01ull,Still},
    {0x2df41d8226f4e6f6ull,Still},{0x6c41661f178a9f5dull,Still},{0xd39a9c9cc9edd1b0ull,Still},
    {0xfe260c9725591201ull,Still},{0x864b81bcc059e69aull,Still},{0xa52ff1c0be9e1475ull,Still},
    {0xc019689441a9f95bull,Still},{0x6f86d7bbdef8c79ull,Still},{0xbaaa879e0c037dcull,Still},
    {0x431ad97c7cfb5b3eull,Still},{0xf73c85297984d18dull,Still},{0xd67931fdd234ca01ull,Still},
    {0x65cc113656ebc1b1ull,Still},{0x2158e72df7a20f99ull,Still},{0x4be71163ebf6aef1ull,Still},
    {0x5560fbe3f9e31955ull,Still},{0x9d2bbf35b5026f4eull,Still},{0xc9097b65788d275full,Still},
};
inline std::uint64_t outline(const Image& a){
    std::uint64_t h=(14695981039346656037ull^unsigned(a.w))*1099511628211ull;
    for(Color c:a.pixel)h=(h^(c!=0))*1099511628211ull;
    return h;
}
inline unsigned seed(int x,int y){
    unsigned h=unsigned(x)*374761393u+unsigned(y)*668265263u;
    h=(h^(h>>13))*1274126177u;
    return h^(h>>16);
}
inline Color blend(Color a,Color b,float t){
    Color out=0xff000000u;
    for(int s:{0,8,16})out|=Color(std::clamp(int((a>>s&255)*(1-t)+(b>>s&255)*t+.5f),0,255))<<s;
    return out;
}
// Where the ground is one plain color, in pieces too big to be a drawing.
inline std::vector<uint8_t> plains(const Image& art){
    const int W=art.w,N=W*art.h;
    std::vector<uint8_t> plain(N),done(N);
    std::vector<int> area;
    for(int i=0;i<N;i++){
        if(done[i])continue;
        area.assign(1,i);done[i]=1;
        for(size_t n=0;n<area.size();n++){
            const int j=area[n],x=j%W;
            auto go=[&](int k){if(!done[k]&&art.pixel[k]==art.pixel[i])done[k]=1,area.push_back(k);};
            if(x)go(j-1);
            if(x<W-1)go(j+1);
            if(j>=W)go(j-W);
            if(j+W<N)go(j+W);
        }
        if(area.size()>=300&&art.pixel[i])for(int j:area)plain[j]=1;
    }
    return plain;
}
// Everything small that lies alone on one plain color.
template<class Hidden>
std::vector<Mark> marks(const Image& art,const std::vector<uint8_t>& plain,Hidden hidden){
    const int W=art.w,H=art.h,N=W*H;
    std::vector<uint8_t> done(N);
    std::vector<int> area;
    std::vector<Mark> out;
    for(int i=0;i<N;i++){
        if(plain[i]||done[i]||hidden(i))continue;
        area.assign(1,i);done[i]=1;
        Color under=0;bool mixed=false;
        int x0=W,x1=0,y0=H,y1=0;
        for(size_t n=0;n<area.size();n++){
            const int j=area[n],x=j%W,y=j/W;
            x0=std::min(x0,x);x1=std::max(x1,x);y0=std::min(y0,y);y1=std::max(y1,y);
            mixed|=!x||!y||x==W-1||y==H-1;
            // The blades of a tuft stand apart from each other.
            for(int v=std::max(0,y-2);v<=std::min(H-1,y+2);v++)for(int u=std::max(0,x-2);u<=std::min(W-1,x+2);u++){
                const int k=v*W+u;
                if(std::max(std::abs(u-x),std::abs(v-y))>1){if(!plain[k]&&!hidden(k)&&!done[k])done[k]=1,area.push_back(k);}
                else if(hidden(k))mixed=true;
                else if(plain[k])mixed|=under&&under!=art.pixel[k],under=under?under:art.pixel[k];
                else if(!done[k])done[k]=1,area.push_back(k);
            }
        }
        if(mixed||!under||x1-x0>23||y1-y0>23||area.size()<4)continue;
        Mark m{x0,y0,Image(x1-x0+1,y1-y0+1),under};
        for(int j:area)if(art.pixel[j]!=under)m.art.put(j%W-x0,j/W-y0,art.pixel[j]);
        out.push_back(std::move(m));
    }
    return out;
}
// Ground that shows inside an outline belongs to the thing: the lit side of a
// rock has the color of the sand.
inline void close(Image& a,Color under){
    std::vector<uint8_t> open(a.pixel.size());
    std::vector<int> q;
    auto add=[&](int x,int y){
        if(unsigned(x)>=unsigned(a.w)||unsigned(y)>=unsigned(a.h))return;
        const int i=y*a.w+x;
        if(!open[i]&&!a.pixel[i])open[i]=1,q.push_back(i);
    };
    for(int x=0;x<a.w;x++)add(x,0),add(x,a.h-1);
    for(int y=0;y<a.h;y++)add(0,y),add(a.w-1,y);
    while(!q.empty()){const int i=q.back();q.pop_back();add(i%a.w-1,i/a.w);add(i%a.w+1,i/a.w);add(i%a.w,i/a.w-1);add(i%a.w,i/a.w+1);}
    for(size_t i=0;i<open.size();i++)if(!open[i]&&!a.pixel[i])a.pixel[i]=under;
}

// Shades of one tuft, from the color the game gives it: the body, the root, and
// the tips that catch the sun.
struct Shades{Color leaf,body,deep,tip;};
inline Shades shades(Color leaf,Color under){
    auto lit=[&](float r,float g,float b){
        Color c=0xff000000u;
        for(auto [s,k]:{std::pair{16,r},{8,g},{0,b}})c|=Color(std::min(255,int((under>>s&255)*k)))<<s;
        return c;
    };
    // Half from the ground itself: the game's own shade is too cold beside sunlit grass.
    leaf=blend(leaf,lit(.66f,.76f,.58f),.6f);
    return {leaf,blend(leaf,0xff000000u,.13f),blend(leaf,0xff000000u,.36f),lit(1.45f,1.2f,1)};
}
// The tuft in the shape the game gives it, at half a texel, with a root.
inline Image leaves(const Image& a,Color under){
    Image out(a.w*2,a.h*2);
    auto in=[&](int x,int y){return x>=0&&y>=0&&a.get(x>>1,y>>1);};
    int from=out.w,to=0;
    for(int y=0;y<out.h;y++)for(int x=0;x<out.w;x++)if(Color c=a.get(x>>1,y>>1)){
        // A stair of the coarse drawing becomes two small ones.
        const bool l=in(x-1,y),r=in(x+1,y),t=in(x,y-1),b=in(x,y+1);
        if(!t&&l!=r&&b&&in(l?x-1:x+1,y+1)&&!in(l?x+1:x-1,y+1))continue;
        const Shades s=shades(c,under);
        out.put(x,y,!b||y>=out.h-3?s.deep:t?s.body:s.leaf);
        if(y==out.h-1)from=std::min(from,x),to=std::max(to,x);
    }
    for(int x=from;x<=to;x++)for(int y:{out.h-1,out.h-2+(x&1)})if(!out.get(x,y))out.put(x,y,shades(a.pixel[0]?a.pixel[0]:*std::find_if(a.pixel.begin(),a.pixel.end(),[](Color c){return c!=0;}),under).deep);
    return out;
}

template<class StageType,class Grade>
Garden raise(StageType& stage,Grade grade){
    Garden g;
    const bool drawn=look::own();                  // the tufts as the artist drew them, and no others
    Image& ground=stage.ground;
    const int W=ground.w,H=ground.h;
    const auto& owner=stage.owner;
    auto hidden=[&](int i){return !owner.empty()&&owner[i]>=0;};
    const auto plain=plains(ground);

    // The atlas grows in shelves; every picture keeps two clear texels around it.
    std::vector<Image> pictures;std::vector<std::array<int,2>> spot;
    int penX=2,penY=2,shelf=0;
    auto keep=[&](const Image& a){
        for(size_t i=0;i<pictures.size();i++)if(pictures[i].w==a.w&&pictures[i].pixel==a.pixel)return int(i);
        if(penX+a.w+2>256)penX=2,penY+=shelf+2,shelf=0;
        spot.push_back({penX,penY});pictures.push_back(a);penX+=a.w+2;shelf=std::max(shelf,a.h);
        return int(pictures.size())-1;
    };
    auto plant=[&](float x,int foot,int p,float size,Kind kind,bool flip){
        g.all.push_back({x,foot,spot[p][0],spot[p][1],pictures[p].w,pictures[p].h,size,kind,flip});
    };

    struct Stamp{Image art;Color under;Kind kind;int picture;};
    std::vector<Stamp> stamps;
    std::vector<uint8_t> used(size_t(W)*H);
    std::unordered_map<Color,int> grown;           // tufts on each ground color
    auto lift=[&](const Stamp& s,int x,int y){
        for(int v=0;v<s.art.h;v++)for(int u=0;u<s.art.w;u++){
            const int X=x+u,Y=y+v;
            if(!s.art.get(u,v)||unsigned(X)>=unsigned(W)||unsigned(Y)>=unsigned(H)||hidden(Y*W+X))continue;
            used[size_t(Y)*W+X]=1;ground.pixel[size_t(Y)*W+X]=s.under;
        }
        if(s.kind==Grass)++grown[s.under];
        plant(float(x),y+s.art.h,s.picture,s.kind==Grass&&!drawn?.5f:1.f,s.kind,false);
    };
    const Image art=ground;
    for(auto& m:marks(art,plain,hidden)){
        const auto shape=outline(m.art);
        const auto* k=std::find_if(std::begin(kKnown),std::end(kKnown),[&](const Known& a){return a.shape==shape;});
        if(k==std::end(kKnown))continue;
        auto it=std::find_if(stamps.begin(),stamps.end(),[&](const Stamp& s){return s.under==m.under&&s.art.w==m.art.w&&s.art.pixel==m.art.pixel;});
        if(it==stamps.end()){
            Image whole=m.art;close(whole,m.under);
            stamps.push_back({m.art,m.under,k->kind,keep(drawn?m.art:k->kind==Grass?leaves(whole,m.under):whole)});it=stamps.end()-1;
        }
        lift(*it,m.x,m.y);
    }
    // The same pictures where they crowd together, lie on a border or are partly
    // hidden: enough of one must be there, and all that is there must agree.
    std::stable_sort(stamps.begin(),stamps.end(),[](const Stamp& a,const Stamp& b){return a.art.w*a.art.h>b.art.w*b.art.h;});
    for(size_t k=0,n=stamps.size();k<n;k++)if(stamps[k].kind==Flower){
        // Half hidden, a flower may wear petals no whole one has: its leaves tell.
        const Stamp s=stamps[k];const int root=(s.art.h-3)*s.art.w;
        for(int i=0;i<W*H;i++){
            if(plain[i]||used[i]||hidden(i)||art.pixel[i]!=s.art.pixel[root])continue;
            const int x=i%W,y=i/W-root/s.art.w;
            std::unordered_map<Color,Color> wears;int seen=0,leaf=0;bool fits=true,covered=false;
            for(int v=0;v<s.art.h&&fits;v++)for(int u=0;u<s.art.w;u++){
                const Color c=s.art.get(u,v);
                const int X=x+u,Y=y+v;
                if(unsigned(X)>=unsigned(W)||unsigned(Y)>=unsigned(H)||hidden(Y*W+X)){covered|=c!=0;continue;}
                const Color is=art.pixel[size_t(Y)*W+X];
                if(!c){if(is!=s.under){fits=false;break;}continue;}
                if(used[size_t(Y)*W+X]||is==s.under||(v>=s.art.h-3&&is!=c)||wears.try_emplace(c,is).first->second!=is){fits=false;break;}
                ++seen;leaf+=v>=s.art.h-3;
            }
            if(!fits||leaf<4||seen-leaf<4)continue;
            Stamp dyed=s;
            for(Color& c:dyed.art.pixel)if(auto it=wears.find(c);c&&it!=wears.end())c=it->second;
            dyed.picture=keep(dyed.art);
            if(covered||dyed.picture!=s.picture)lift(dyed,x,y);
        }
    }
    for(const auto& s:stamps){
        std::vector<std::array<int,2>> dots;
        for(int v=0;v<s.art.h;v++)for(int u=0;u<s.art.w;u++)if(s.art.get(u,v))dots.push_back({u,v});
        const int n=int(dots.size());
        for(int k=0;k<5;k++){
            const auto [ax,ay]=dots[size_t(k)*(n-1)/4];const Color c=s.art.get(ax,ay);
            for(int i=0;i<W*H;i++){
                if(art.pixel[i]!=c||plain[i]||used[i]||hidden(i))continue;
                const int x=i%W-ax,y=i/W-ay;int seen=0;bool fits=true;
                for(auto [u,v]:dots){
                    const int X=x+u,Y=y+v;
                    if(unsigned(X)>=unsigned(W)||unsigned(Y)>=unsigned(H)||hidden(Y*W+X))continue;
                    if(used[size_t(Y)*W+X]||art.pixel[size_t(Y)*W+X]!=s.art.get(u,v)){fits=false;break;}
                    ++seen;
                }
                if(fits&&seen>=std::max(9,n*2/5))lift(s,x,y);
            }
        }
    }

    // How far each texel is from anything that is not this plain ground.
    std::vector<uint8_t> room(size_t(W)*H,0);
    auto lawn=[&](Color c){
        auto it=grown.find(c);
        return it!=grown.end()&&it->second>=3;
    };
    for(size_t i=0;i<room.size();i++)room[i]=plain[i]&&!hidden(int(i))&&lawn(ground.pixel[i])?255:used[i]&&lawn(ground.pixel[i])?1:0;
    std::vector<uint8_t> free(room.size());
    for(size_t i=0;i<free.size();i++)free[i]=room[i]!=0;
    for(int y=0;y<H;y++)for(int x=0;x<W;x++){
        auto& r=room[size_t(y)*W+x];
        if(!free[size_t(y)*W+x]){r=0;continue;}
        r=255;
        const int a=x?room[size_t(y)*W+x-1]:255,b=y?room[size_t(y-1)*W+x]:255;
        r=uint8_t(std::min(254,std::min(a,b))+1);
    }
    for(int y=H-1;y>=0;y--)for(int x=W-1;x>=0;x--){
        auto& r=room[size_t(y)*W+x];
        const int a=x<W-1?room[size_t(y)*W+x+1]:255,b=y<H-1?room[size_t(y+1)*W+x]:255;
        r=uint8_t(std::min(int(r),std::min(254,std::min(a,b))+1));
    }
    // Low clumps in the colors of the map's own tuft, at half a texel. Dark at the
    // root, and some leaves catch the light. Small ones first.
    struct Lawn{Color c;std::vector<int> low;};
    std::vector<Lawn> lawns;
    for(const auto& s:stamps){
        if(s.kind!=Grass||!lawn(s.under))continue;
        if(std::any_of(lawns.begin(),lawns.end(),[&](const Lawn& l){return l.c==s.under;}))continue;
        std::unordered_map<Color,int> count;Color most=0;
        for(Color c:s.art.pixel)if(c&&++count[c]>(most?count[most]:0))most=c;
        const auto [mid,leaf,deep,tip]=shades(most,s.under);
        Lawn l{s.under,{}};
        for(const char* p:{
            "...b...|.b.a..b|.a.a.a.|..ada..|..ddd..",
            "b....b.|.a.b.a.|.a.a.a.|..dad..|..ddd..",
            "....b....|.b..a..b.|.aa.a.aa.|..a.a.a..|..adada..|...ddd...",
            "...b...b...|b...a.a...b|.a..a.a..a.|.aa.a.a.aa.|..a.aaa.a..|..dadadad..|...ddddd...",
            ".....b.......|.....a..b....|.b...a..a..b.|..a..a.a..a..|..aa.a.a.aa..|b..a.aaa.a..b|.aaaadadaaaa.|...ddadadd...|....ddddd....",
            "...b......b....|...a..b...a....|b...a.a..a...b.|.a..a.a..a..a..|.aa.aa.a.a.aa..|...a.a.aaa.a..b|b.aadaadadaaaa.|.aa.dadadadd...|....ddddddd...."}){
            int w=0,h=1;for(const char* q=p;*q;q++)if(*q=='|')++h;else if(h==1)++w;
            Image a(w,h);int x=0,y=0;
            for(const char* q=p;*q;q++){if(*q=='|'){x=0;++y;continue;}a.put(x,y,*q=='a'?(x+y)%3?leaf:mid:*q=='b'?tip:*q=='d'?deep:0);++x;}
            l.low.push_back(keep(a));
        }
        lawns.push_back(std::move(l));
    }
    constexpr int C=7;
    if(!lawns.empty()&&!drawn)for(int r=0;r<H/C;r++)for(int c=0;c<W/C;c++){
        const unsigned n=seed(c,r);
        const int x=c*C+int(n%C),y=r*C+int(n/C%C);
        const int d=room[size_t(y)*W+x];
        if(!d)continue;
        const auto l=std::find_if(lawns.begin(),lawns.end(),[&](const Lawn& l){return l.c==ground.pixel[size_t(y)*W+x];});
        if(l==lawns.end())continue;
        // It grows in drifts, and thick only where nobody treads: along walls,
        // fences, ledges and shores.
        const float drift=.5f+.5f*std::sin(x*.047f+std::sin(y*.039f)*1.7f)*std::sin(y*.071f+std::sin(x*.033f)*1.3f);
        const float dense=d<10?.50f:d<18?.24f:.02f+.18f*drift*drift;
        if((n>>8&255)>dense*255)continue;
        const int size=int(n>>20&3)+(d<10?2:drift>.6f?1:0);
        const int p=l->low[size_t(std::min(size,5))];
        const int half=(pictures[p].w+3)/4,top=(pictures[p].h+1)/2;
        // It may grow up in front of a wall, but never over anything painted.
        bool clear=x>half&&x+half<W&&y>top&&y<H-1;
        for(int v=y-top;clear&&v<=y+1;v++)for(int u=x-half;u<=x+half;u++){
            const int i=v*W+u;
            if(room[i]?ground.pixel[i]!=l->c:v>=y-1||!hidden(i)){clear=false;break;}
        }
        if(clear)plant(x-pictures[p].w*.25f,y,p,.5f,Blade,n>>25&1);
    }

    g.atlas=Image(256,std::max(1,penY+shelf+2));
    for(size_t i=0;i<pictures.size();i++)for(int v=0;v<pictures[i].h;v++)for(int u=0;u<pictures[i].w;u++)
        if(Color c=pictures[i].get(u,v))g.atlas.put(spot[i][0]+u,spot[i][1]+v,grade(c));
    // Those behind first, so that a part of them can be drawn.
    std::stable_sort(g.all.begin(),g.all.end(),[](const Plant& a,const Plant& b){return a.foot<b.foot;});
    return g;
}
// The shade under each of them.
inline void settle(const Garden& g,std::vector<uint8_t>& contact,int W,int H){
    for(const auto& p:g.all){
        const float half=p.w*p.size*.5f,rx=half*(p.kind==Still?1.05f:.75f)+.6f,ry=p.kind==Still?2.6f:p.kind==Blade?1.1f:1.7f;
        const float dark=p.kind==Still?.42f:p.kind==Flower?.30f:.16f,cx=p.x+half,cy=p.foot-(p.kind==Still?1.f:.2f);
        for(int y=int(cy-ry);y<=int(cy+ry)+1;y++)for(int x=int(cx-rx);x<=int(cx+rx)+1;x++){
            if(unsigned(x)>=unsigned(W)||unsigned(y)>=unsigned(H))continue;
            const float d=(x+.5f-cx)*(x+.5f-cx)/(rx*rx)+(y+.5f-cy)*(y+.5f-cy)/(ry*ry);
            if(d<1){auto& c=contact[size_t(y)*W+x];c=uint8_t(c*(1-dark*(1-d*d)));}
        }
    }
}
// Three texels for each: where, its picture, how it moves.
inline std::vector<float> instances(const Garden& g,const Image& map,bool mirror,const auto& stand,std::vector<float>& depth){
    struct One{float v[12];};std::vector<One> all;
    for(const auto& p:g.all){
        const float w=p.w*p.size,up=stand(int(p.x+w*.5f),p.foot-1);
        const float sway=p.kind==Still?0.f:p.kind==Flower?1.f:.8f;
        const float turf=p.kind==Grass||p.kind==Blade?1.f:0.f;
        // Grass is a shade of the ground it grows on, and changes with it in the evening.
        float soil=0;
        if(turf>0)if(const Color c=map.get(std::clamp(int(p.x+w*.5f),0,map.w-1),std::clamp(p.foot-1,0,map.h-1)))
            soil=2.f*float(1+((c>>19&31)<<10|(c>>11&31)<<5|(c>>3&31)));
        auto put=[&](float x,float z){all.push_back({{x,up,z,p.size,float(p.u),float(p.v),float(p.w),float(p.h),float(p.foot)-.5f,sway,turf,(p.flip?1.f:0.f)+soil}});};
        const float z=p.foot+up;
        put(p.x,z);
        // The ground goes on mirrored past the edge of the map.
        if(!mirror)continue;
        const float reach=420,h=p.h*p.size;
        const bool l=p.x<reach,r=p.x+w>map.w-reach,t=p.foot<reach,b=p.foot>map.h-reach;
        const float xl=-p.x-w,xr=2*map.w-p.x-w,zt=h*.5f-p.foot+up,zb=2*map.h-p.foot+h*.25f+up;
        if(l)put(xl,z);
        if(r)put(xr,z);
        if(t)put(p.x,zt);
        if(b)put(p.x,zb);
        if(l&&t)put(xl,zt);
        if(r&&t)put(xr,zt);
        if(l&&b)put(xl,zb);
        if(r&&b)put(xr,zb);
    }
    std::stable_sort(all.begin(),all.end(),[](const One& a,const One& b){return a.v[2]<b.v[2];});
    std::vector<float> out;depth.clear();
    for(const auto& a:all)out.insert(out.end(),a.v,a.v+12),depth.push_back(a.v[2]);
    return out;
}
// Vertices of one plant, foot fixed. It stands still: a whole meadow in the wind looked like hot air over the picture.
inline const char* const kVertex=R"(
uniform sampler2D uPlants; uniform int uFirst; uniform float uCasts; uniform float uBend; uniform int uFeetCount; uniform vec4 uFeet[48]; flat out float vTurf; flat out vec4 vSoil;
void grow(ivec2 c,int n,float time,out vec3 w,out vec2 uv){
    #define P(k) texelFetch(uPlants,ivec2((n%256)*3+k,n/256),0)
    vec4 a=P(0),b=P(1),m=P(2); vec2 q=vec2(c)*b.zw; float up=b.w-q.y;
    int s5=int(m.w+.5)/2-1; vSoil=s5<0?vec4(0,0,0,-1):vec4(vec3(s5>>10&31,s5>>5&31,s5&31)/31.,1);
    if(uCasts>.5&&m.y>0.){ w=vec3(-9999); uv=vec2(0); vTurf=0.; return; }   // a flower's shadow would be a mere dash
    vTurf=m.z*m.x; uv=b.xy+vec2(mod(m.w,2.)>.5?b.z-q.x:q.x,q.y);
    w=a.xyz+vec3(q.x,up,0)*a.w;
    // It gives way to feet, all the more the closer they are.
    if(uBend>0.&&m.y>0.) for(int i=0;i<uFeetCount;i++){
        vec2 d=vec2(a.x+b.z*a.w*.5-uFeet[i].x,(a.z-uFeet[i].y-1.)*1.5); float near=1.-length(d)/(uFeet[i].z+7.); if(near<=0.) continue;
        near=min(1.,near*1.6)*uBend; w.x+=(d.x<0.?-1.:1.)*up*a.w*near*.75; w.y-=up*a.w*near*.40;
    }
}
)";
}
