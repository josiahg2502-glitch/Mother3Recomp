#pragma once
// Lights an indoor map like a stage set. The artists already painted it in
// perspective, so the picture stays one flat plane and every line in it straight;
// the height of walls and furniture is only known to the light: shadows, dark
// corners, lamps and windows. The cut through walls and floor shows. Everything is read off the art and the collision.
#include "rom.hpp"
#include "parallel.hpp"
#include "terrain3d.hpp"
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace rooms3d {

inline float luma(Color c){return ((c>>16&255)*.30f+(c>>8&255)*.59f+(c&255)*.11f)/255.f;}
inline bool dark(Color c){return (c>>16&255)<76&&(c>>8&255)<76&&(c&255)<76;}
inline Color scaled(Color c,float k){
    auto s=[&](int at){return unsigned(std::clamp((c>>at&255)*k,0.f,255.f))<<at;};
    return 0xff000000u|s(16)|s(8)|s(0);
}
enum Matter:uint8_t{none,planks,posts,stone,smooth,cloth,bare,rock};

struct Box{int x0,y0,x1,y1,n;};

// Several rooms can share one map. Those the original screen can show together, from
// wherever one may stand, belong together; any other is none of the player's business yet.
struct Groups{
    int columns=0;
    std::vector<uint8_t> of;        // per 16x16 cell: the group shown there, from 1
    std::vector<Box> box;
    // The one that fills most of the original screen.
    int at(int left,int top)const{
        if(box.size()<2)return 0;
        std::vector<int> n(box.size()+1);
        const int rows=int(of.size())/columns;
        for(int r=std::max(0,top/16);r<=std::min(rows-1,(top+159)/16);r++)for(int c=std::max(0,left/16);c<=std::min(columns-1,(left+239)/16);c++)n[of[size_t(r)*columns+c]]++;
        n[0]=0;
        return int(std::max_element(n.begin(),n.end())-n.begin());
    }
};
template<class Walkable>
Groups groups(const std::vector<uint8_t>& kind,int w,int h,Walkable walkable){
    Groups g;g.columns=w/16;
    const int cw=w/16,ch=h/16;
    std::vector<int> part(kind.size(),-1),blob;std::vector<Box> box;
    for(int i=0;i<w*h;i++)if(kind[i]!=2&&part[i]<0){
        const int id=int(box.size());Box b{w,h,0,0,0};
        blob.assign(1,i);part[i]=id;
        for(size_t n=0;n<blob.size();n++){
            const int x=blob[n]%w,y=blob[n]/w;
            b={std::min(b.x0,x),std::min(b.y0,y),std::max(b.x1,x+1),std::max(b.y1,y+1),b.n+1};
            for(int v=std::max(0,y-1);v<=std::min(h-1,y+1);v++)for(int u=std::max(0,x-1);u<=std::min(w-1,x+1);u++)
                if(int j=v*w+u;kind[j]!=2&&part[j]<0){part[j]=id;blob.push_back(j);}
        }
        box.push_back(b);
    }
    const int many=int(box.size());
    if(many<2||many>400)return g;
    std::vector<std::vector<int>> cell(size_t(cw)*ch);
    for(int y=0;y<ch*16;y++)for(int x=0;x<cw*16;x++)if(int p=part[size_t(y)*w+x];p>=0){
        auto& c=cell[size_t(y/16)*cw+x/16];
        if(std::find(c.begin(),c.end(),p)==c.end())c.push_back(p);
    }
    std::vector<int> up(many);for(int i=0;i<many;i++)up[i]=i;
    auto root=[&](int i){while(up[i]!=i)i=up[i]=up[up[i]];return i;};
    std::vector<uint8_t> stood(many);
    for(int r=0;r<ch;r++)for(int c=0;c<cw;c++){
        const int p=part[size_t(r*16+8)*w+c*16+8];
        if(p<0||!walkable(c,r))continue;
        stood[p]=1;
        // The screen around someone who stands here; it stops at the map's edges.
        const int x=std::clamp(c*16+8-120,0,std::max(0,w-240)),y=std::clamp(r*16+8-80,0,std::max(0,h-160));
        for(int v=y/16;v<=std::min(ch-1,(y+159)/16);v++)for(int u=x/16;u<=std::min(cw-1,(x+239)/16);u++)
            for(int q:cell[size_t(v)*cw+u])up[root(q)]=root(p);
    }
    std::vector<int> name(many);
    for(int i=0;i<many;i++)if(stood[i]&&!name[root(i)]){g.box.push_back({w,h,0,0,0});name[root(i)]=int(g.box.size());}
    if(g.box.size()<2||g.box.size()>200){g.box.clear();return g;}
    g.of.assign(size_t(cw)*ch,0);
    for(int i=0;i<many;i++)if(int n=name[root(i)]){
        Box& b=g.box[n-1];const Box& a=box[i];
        b={std::min(b.x0,a.x0),std::min(b.y0,a.y0),std::max(b.x1,a.x1),std::max(b.y1,a.y1),b.n+a.n};
    }
    for(size_t i=0;i<cell.size();i++)for(int p:cell[i])if(int n=name[root(p)])g.of[i]=uint8_t(n);
    return g;
}

struct Look {
    bool standing=false;            // the walls could be told from the floor
    bool cave=false;                // nature indoors: rock, soil and water
    bool blank=false;               // nothing is drawn at all
    bool melt=false;                // its bright red is lava, not carpet
    int x0=0,y0=0,x1=0,y1=0;        // what is drawn, without the empty surroundings
    std::vector<float> foot;        // per column: where the wall meets the floor
    std::vector<int> object;        // per texel: standing piece or -1
    std::vector<uint8_t> matter;    // per texel: which grain it gets
    std::vector<uint8_t> water;
    std::vector<float> up;          // per texel: height on the wall, for the light
    std::vector<uint8_t> light;     // per texel: r,g,b, 128 = as painted, and the daylight from the windows
    Color hue=0xff202020u;          // the room's own middle color
    Groups groups;                  // rooms that share the map but not the screen
};

// Every sheet of water indoors, told by eye as well: map, then its colors. A blue floor, a pane, the glow
// of a doorway or a stripe in the rock are as blue as any of them.
struct Basin{int id;std::array<unsigned,5> color;};
inline constexpr Basin kBasins[]={
    {54,{0x4a8bc5,0x4a6ac5}},{178,{0x319ccd,0x107bac,0x39b4e6,0x1883bd,0x29a4d5}},{245,{0x299cf6,0x2083de,0x007bff}},{400,{0x6a8bde,0x7ba4ff}},
    {411,{0x4ad5ff,0x009cf6,0x0083e6}},{412,{0x4ad5ff,0x009cf6}},{416,{0x4ad5ff,0x009cf6}},{418,{0x4ad5ff,0x009cf6}},
    {442,{0x8bcdff}},{466,{0x94acee,0x738bc5}},{467,{0x31cdf6}},{468,{0x94acee,0x738bc5}},{470,{0x94acee,0x738bc5}},
    {657,{0x5262cd,0x396aa4,0x205ac5}},{658,{0x5262cd,0x396aa4,0x205ac5}},{661,{0x5262cd,0x396aa4,0x205ac5}},{662,{0x5262cd,0x6abdff,0x6294ff,0x396aa4}},
    {707,{0x5a5af6}},{800,{0x41acff,0x298bff}},{833,{0x6acdff,0x419cde}},{834,{0x5acdff,0x31a4f6}},{835,{0x5acdff,0x31a4f6}},{836,{0x5acdff,0x31a4f6}},
    {838,{0x5acdff,0x31a4f6}},{839,{0x5acdff,0x31a4f6}},{859,{0x319ccd,0x107bac}},{881,{0x8be6ff,0x39c5f6}},
};
inline bool basin(int id,Color c){
    for(const auto& b:kBasins)if(b.id==id)for(unsigned q:b.color)
        if(q&&std::abs(int(q>>16&255)-int(c>>16&255))<11&&std::abs(int(q>>8&255)-int(c>>8&255))<11&&std::abs(int(q&255)-int(c&255))<11)return true;
    return false;
}

// The homes in the shells look out through holes in the wall: what fills them is flat, and no cushion.
struct Outlook{int id;unsigned color;};
inline constexpr Outlook kOutlooks[]={{120,0x299cf6},{135,0x41a4c5},{136,0xffffff},{223,0xc54162},{224,0x299cf6},{225,0x299cf6},{252,0xffffff},{253,0x299cf6}};
inline std::vector<uint8_t> outlook(int id,const Image& art){
    std::vector<uint8_t> out;
    for(const auto& o:kOutlooks)if(o.id==id){
        out.resize(art.pixel.size());
        for(int y=50;y<std::min(130,art.h);y++)for(int x=168;x<std::min(328,art.w);x++)out[size_t(y)*art.w+x]=(art.pixel[size_t(y)*art.w+x]&0xffffff)==o.color;
    }
    return out;
}

// Every window daylight falls through, told by eye: map, then its glass. Colors cannot tell a window from
// a painting, a mirror, a cupboard or a cobweb. Shutters, drawn curtains and cell bars let no light in.
struct Window{int id,x0,y0,x1,y1;};
inline constexpr Window kWindows[]={
    {102,193,78,207,90},{102,305,78,319,90},{108,209,78,223,90},{108,321,78,335,90},{109,253,40,275,57},
    {109,301,40,323,57},{110,366,68,394,83},{117,156,45,180,59},{117,206,36,227,51},{117,206,58,227,77},
    {117,253,46,292,58},{127,178,78,191,90},{127,338,78,351,90},{129,145,54,159,66},{130,188,69,204,84},
    {130,292,69,308,84},{137,233,41,247,55},{138,217,41,231,55},{138,249,41,263,55},{139,233,41,247,55},
    {140,233,41,247,55},{144,166,52,186,77},{144,326,52,346,77},{147,190,70,210,92},{149,253,40,275,57},
    {149,301,40,323,57},{151,160,55,176,77},{151,320,55,336,77},{152,262,41,277,57},{152,284,41,299,57},
    {153,143,55,160,77},{153,256,55,272,77},{155,150,68,170,93},{155,326,68,346,93},{156,166,53,186,77},
    {156,342,53,362,77},{157,150,68,170,93},{157,326,68,346,93},{158,166,140,186,174},{158,310,140,330,174},
    {160,150,140,170,173},{160,374,140,394,173},{162,179,58,205,98},{162,291,58,317,98},{163,179,58,205,98},
    {163,291,58,317,98},{164,179,58,205,98},{164,291,58,317,98},{166,277,62,298,88},{166,341,62,362,88},
    {167,150,63,170,88},{167,342,63,362,88},{168,166,68,186,93},{168,310,68,330,93},{169,166,140,186,174},
    {169,310,140,330,174},{170,188,69,204,84},{170,292,69,308,84},{336,249,92,263,107},{351,226,101,238,113},
    {351,259,101,270,113},{352,273,92,287,107},{359,225,92,239,107},{359,249,92,263,107},{359,273,92,287,107},
};

template<class StageType,class FieldType>
void build(StageType& st,const FieldType& field){
    Look& k=st.look;k=Look{};
    const Image& art=st.original;
    const int w=art.w,h=art.h,cw=field.columns;
    auto& kind=st.heights.solid;auto& up=k.up;up.assign(kind.size(),0.f);
    auto at=[&](int x,int y){return size_t(y)*w+x;};
    auto blocked=[&](int x,int y){unsigned a=field.attr[size_t(y/16)*cw+x/16];return ((a|a>>16)&1)!=0;};

    // Told by hand: homes with ragged carpets, and gardens under a roof. (700 is a ring with a green mat.)
    bool shaggy=false;
    for(int id:{120,135,136,223,224,225,252,253,700})shaggy|=st.id==id;
    const bool garden=st.id>=833&&st.id<=839;

    // A dark hole inside the room (stairs, a mirror) is part of the picture.
    std::vector<uint8_t> done(kind.size());
    std::vector<int> blob;
    auto spread=[&](int start,auto inside,auto visit){
        blob.assign(1,start);done[start]=1;
        for(size_t n=0;n<blob.size();n++){
            const int i=blob[n],x=i%w,y=i/w;visit(x,y);
            auto go=[&](int j){if(!done[j]&&inside(j)){done[j]=1;blob.push_back(j);}};
            if(x)go(i-1);
            if(x<w-1)go(i+1);
            if(y)go(i-w);
            if(y<h-1)go(i+w);
        }
    };
    for(int i=0;i<w*h;i++)if(kind[i]==2&&!done[i]){
        bool edge=false;
        spread(i,[&](int j){return kind[j]==2;},[&](int x,int y){edge|=!x||!y||x==w-1||y==h-1;});
        if(!edge&&blob.size()<5000)for(int j:blob){kind[j]=1;if(!st.ground.pixel[j])st.ground.pixel[j]=st.empty;}
    }
    k.x0=w;k.y0=h;
    double sum[3]{};double seen=0;
    for(int y=0;y<h;y++)for(int x=0;x<w;x++)if(kind[at(x,y)]!=2){
        k.x0=std::min(k.x0,x);k.x1=std::max(k.x1,x+1);k.y0=std::min(k.y0,y);k.y1=std::max(k.y1,y+1);
        const Color c=art.pixel[at(x,y)];
        if(!dark(c)){for(int s=0;s<3;s++)sum[s]+=c>>(16-8*s)&255;seen+=1;}
    }
    k.blank=k.x1<=k.x0;
    k.groups=groups(kind,w,h,[&](int c,int r){return !blocked(c*16,r*16);});
    if(k.blank){k.x0=k.y0=0;k.x1=w;k.y1=h;}
    if(seen>0)k.hue=0xff000000u|unsigned(sum[0]/seen)<<16|unsigned(sum[1]/seen)<<8|unsigned(sum[2]/seen);
    k.object.assign(kind.size(),-1);
    k.foot.assign(w,k.y0);

    // Per column the first floor below the wall. The most distant level that
    // enough columns agree on is the back wall; furniture only hides it.
    std::vector<int> first(w,k.y1),last(w,k.y1);
    for(int x=k.x0;x<k.x1;x++){
        int y=k.y0;
        while(y<k.y1&&kind[at(x,y)]==2)y++;
        int e=k.y1;
        while(e>y&&kind[at(x,e-1)]==2)e--;
        last[x]=first[x]=e;
        for(int run=0;y<e;y++){
            run=kind[at(x,y)]==0?run+1:0;
            if(run==7){first[x]=y-6;break;}
        }
    }
    const int span=k.x1-k.x0;
    int back=-1;
    for(int y=k.y0+18;y<k.y1&&back<0;y++){
        int n=0;
        for(int x=k.x0;x<k.x1;x++)n+=std::abs(first[x]-y)<=1;
        if(n>=std::max(20,span/9))back=y;
    }
    if(back>0){
        // Side walls only ever come nearer: the line is the lower hull.
        std::vector<int> hull;
        for(int x=k.x0;x<k.x1;x++){
            first[x]=std::max(first[x],back);
            while(hull.size()>1){
                const int a=hull[hull.size()-2],b=hull.back();
                if(double(first[b]-first[a])*(x-a)>=double(first[x]-first[a])*(b-a))hull.pop_back();
                else break;
            }
            hull.push_back(x);
        }
        for(size_t n=0;n+1<hull.size();n++)for(int x=hull[n];x<=hull[n+1];x++)
            k.foot[x]=first[hull[n]]+float(first[hull[n+1]]-first[hull[n]])*(x-hull[n])/(hull[n+1]-hull[n]);
        // Where furniture hides a corner, the opposite one tells how far back it lies.
        const auto seen_=k.foot;
        for(int x=k.x0;x<k.x1;x++){const float m=seen_[k.x0+k.x1-1-x];if(first[x]>seen_[x]+2&&m<seen_[x])k.foot[x]=m;}
        long above=0,open=0;
        for(int x=k.x0;x<k.x1;x++)for(int y=k.y0;y<k.foot[x];y++)if(kind[at(x,y)]!=2)++above,open+=kind[at(x,y)]==0;
        k.standing=above>span*14L&&open*6<above;
    }
    if(!k.standing)std::fill(k.foot.begin(),k.foot.end(),float(k.y0));
    // Built rooms have straight or evenly curved rims, caves ragged ones.
    int turns=0;
    for(int side=0;side<2;side++)for(int x=k.x0,was=-1,way=0;x<k.x1;x++){
        int y=side?k.y1-1:k.y0;
        while(y>=k.y0&&y<k.y1&&kind[at(x,y)]==2)y+=side?-1:1;
        const int d=was<0?0:y>was?1:y<was?-1:0;
        if(std::abs(y-was)<9&&d&&d!=way){turns+=way!=0;way=d;}
        was=y;
    }
    k.cave=!k.standing||turns>12;

    // Beside an alcove or behind a pillar the wall comes further down than the line
    // between the corners: there it ends where its own colors do.
    if(k.standing){
        std::unordered_map<Color,int> paint;int all=0;
        for(int x=k.x0;x<k.x1;x++)for(int y=k.y0;y<k.foot[x];y++)if(kind[at(x,y)]==1&&!dark(art.pixel[at(x,y)]))++paint[art.pixel[at(x,y)]],++all;
        std::vector<int> end(w,-1);
        for(int x=k.x0;x<k.x1;x++){
            const int from=int(k.foot[x]),to=first[x];
            if(to<=from+3){end[x]=from;continue;}
            int wall=0;
            for(int y=from;y<to;y++)if(auto it=paint.find(art.pixel[at(x,y)]);it!=paint.end()&&it->second*30>all&&kind[at(x,y)]==1)++wall;
            if(wall*2>to-from)end[x]=to;
        }
        // Doors and furniture hide it: the wall beside them tells.
        for(int x=k.x0,n;x<k.x1;x=n){
            n=x+1;if(end[x]>=0)continue;
            while(n<k.x1&&end[n]<0)n++;
            const int l=x>k.x0?end[x-1]:-1,r=n<k.x1?end[n]:-1;
            const bool left=l>=0&&l>k.foot[x-1]+3,right=r>=0&&r>k.foot[n]+3;
            const int to=l>=0&&r>=0&&std::abs(l-r)<4?l:n-x>48?-1:left&&!right?l:right&&!left?r:-1;
            // Floor that shows in an even slope from one side to the other follows a slanted wall.
            bool slope=l>=0&&r>=0&&std::abs(l-r)>=4;
            for(int u=x,way=r>l?1:-1;slope&&u<=n;u++){const int d=((u<n?first[u]:r)-(u>x?first[u-1]:l))*way;slope=d>=0&&d<=(u>x&&u<n?8:16);}
            if(slope){for(int u=x;u<n;u++)end[u]=first[u];continue;}
            for(int u=x;u<n;u++)end[u]=left&&right&&n-x<=48?l+(r-l)*(u-x+1)/(n-x+1):to;
        }
        for(int x=k.x0;x<k.x1;x++)if(end[x]>k.foot[x]+3)k.foot[x]=float(end[x]);
        // The panels of a door and the front of a pillar are no gaps in the wall.
        constexpr int narrow=7;
        auto pass=[&](bool most){
            const auto was=k.foot;
            for(int x=k.x0;x<k.x1;x++)for(int u=std::max(k.x0,x-narrow);u<=std::min(k.x1-1,x+narrow);u++)
                k.foot[x]=most?std::max(k.foot[x],was[u]):std::min(k.foot[x],was[u]);
        };
        pass(true);pass(false);
    }

    // What the open floor and the open wall reach without crossing an outline
    // is floor and wall. What is left inside the outlines stands in the room.
    std::vector<uint8_t> plain(kind.size());
    if(k.standing)for(int wall=0;wall<2;wall++){
        std::unordered_map<Color,int> count;int all=0;
        auto mine=[&](int x,int y){return wall?y<k.foot[x]:y>=k.foot[x]-1;};
        // Columns where nothing hides the line show bare wall.
        auto bare=[&](int x,int y){return wall?std::abs(first[x]-k.foot[x])<=2:!blocked(x,y)&&!field.front.pixel[at(x,y)];};
        for(int y=k.y0;y<k.y1;y++)for(int x=k.x0;x<k.x1;x++)
            if(kind[at(x,y)]!=2&&mine(x,y)&&bare(x,y)){++count[art.pixel[at(x,y)]];++all;}
        auto common=[&](Color c){auto it=count.find(c);return it!=count.end()&&it->second*250>all&&!dark(c);};
        auto main=[&](Color c){auto it=count.find(c);return it!=count.end()&&it->second*28>all&&!dark(c);};
        std::vector<int> flood;
        for(int y=k.y0;y<k.y1;y++)for(int x=k.x0;x<k.x1;x++)
            if(kind[at(x,y)]!=2&&mine(x,y)&&bare(x,y)&&main(art.pixel[at(x,y)])&&!plain[at(x,y)]){plain[at(x,y)]=1;flood.push_back(int(at(x,y)));}
        for(size_t n=0;n<flood.size();n++){
            const int i=flood[n],x=i%w,y=i/w;
            for(auto [dx,dy]:{std::pair{-1,0},{1,0},{0,-1},{0,1}}){
                const int u=x+dx,v=y+dy;
                if(u<k.x0||u>=k.x1||v<k.y0||v>=k.y1||!mine(u,v))continue;
                const size_t j=at(u,v);
                if(!plain[j]&&kind[j]!=2&&common(art.pixel[j]))plain[j]=1,flood.push_back(int(j));
            }
        }
    }
    // Pieces: what was not reached, with the outline around it.
    std::vector<uint8_t> body(kind.size());
    if(k.standing){
        for(size_t i=0;i<body.size();i++)body[i]=kind[i]!=2&&!plain[i]&&!dark(art.pixel[i]);
        for(int step=0;step<2;step++){
            const auto was=body;
            for(int y=k.y0+1;y<k.y1-1;y++)for(int x=std::max(1,k.x0);x<std::min(w-1,k.x1);x++){
                const size_t i=at(x,y);
                if(was[i]||kind[i]==2||!dark(art.pixel[i]))continue;
                bool beside=false;
                for(int v=-1;v<2;v++)for(int u=-1;u<2;u++)beside|=was[i+v*w+u]!=0;
                body[i]=beside;
            }
        }
    }
    // Dark seams across a piece belong to it.
    for(int x=k.x0;x<k.x1;x++)for(int y=k.y0,end=-9;y<k.y1;y++)if(body[at(x,y)]){
        if(y-end>1&&y-end<5){
            bool inked=true;
            for(int v=end+1;v<y;v++)inked&=!plain[at(x,v)]&&kind[at(x,v)]!=2;
            if(inked)for(int v=end+1;v<y;v++)body[at(x,v)]=1;
        }
        end=y;
    }
    std::fill(done.begin(),done.end(),uint8_t(0));
    std::vector<Box> boxes;
    std::vector<std::vector<int>> pieces;
    if(k.standing)for(int i=0;i<w*h;i++)if(body[i]&&!done[i]){
        Box b{w,h,0,0,0};int fixed=0,low=0,deep=0;
        spread(i,[&](int j){return body[j]!=0;},[&](int x,int y){b.x0=std::min(b.x0,x);b.y0=std::min(b.y0,y);b.x1=std::max(b.x1,x+1);b.y1=std::max(b.y1,y+1);b.n++;});
        for(int j:blob)if(j/w>=b.y1-10){++low;fixed+=blocked(j%w,j/w);}
        for(int j:blob)deep=std::max(deep,j/w-int(k.foot[j%w]));
        // Its colors must end at an outline, or only a part of it was found.
        int open=0,rim=0;
        for(int j:blob){
            const int x=j%w,y=j/w;if(!x||!y||x==w-1||y==h-1)continue;
            bool out=false;for(int d:{-1,1,-w,w})out|=plain[j+d]!=0;
            if(out)++rim,open+=!dark(art.pixel[j]);
        }
        // It must stand on the floor, be in the way, and be a thing, not a wall.
        if(b.n<70||b.y1-b.y0<7||b.x1-b.x0<6||deep<2||fixed*2<low||open*4>rim||b.x1-b.x0>150||b.y1-b.y0>130)continue;
        // A strip along the side is the wall itself.
        if((b.x0<=k.x0+2||b.x1>=k.x1-2)&&b.y1-b.y0>48&&(b.y1-b.y0)*2>(b.x1-b.x0)*3)continue;
        boxes.push_back(b);pieces.push_back(blob);
    }
    for(size_t n=0;n<pieces.size();n++)for(int i:pieces[n])k.object[i]=int(n);
    // Little floors and wall patches shut in between legs and arms belong to the piece.
    // Behind each piece the wall and the floor go on with their own pattern.
    auto hidden=[&](int i){return k.object[i]>=0;};
    const auto& source=art.pixel;
    st.owner.assign(kind.size(),-1);
    for(size_t n=0;n<pieces.size();n++){
        const Box& b=boxes[n];
        typename std::decay_t<decltype(st.scenery)>::value_type s{b.x0,b.y0,b.y1,b.y0,1.f,Image(b.x1-b.x0,b.y1-b.y0)};
        s.stamp=int(n);
        for(int i:pieces[n]){
            const int x=i%w,y=i/w;
            s.art.put(x-b.x0,y-b.y0,source[i]);
            const bool wall=y<k.foot[x];
            Color c=0;
            auto look=[&](int u,int v){
                if(c||u<k.x0||u>=k.x1||v<k.y0||v>=k.y1)return;
                const size_t j=at(u,v);
                if(kind[j]!=2&&!hidden(int(j))&&(v<k.foot[u])==wall&&(plain[j]||(dark(source[j])&&u>1&&v>1&&u<w-2&&v<h-2&&((plain[j-w]&&(plain[j+w]||plain[j+2*w]))||(plain[j-1]&&(plain[j+1]||plain[j+2]))))))c=source[j];
            };
            for(int far_=0;far_<12&&!c;far_++)for(int d=0;d<=(wall?0:3)&&!c;d++){look(x-16*far_,y+16*d);look(x+16*far_,y+16*d);look(x-16*far_,y-16*d);look(x+16*far_,y-16*d);}
            for(int d=1;d<w&&!c;d++){look(x-d,y);look(x+d,y);}
            st.ground.pixel[i]=c?c:scaled(source[i],.6f);
        }
        // Several things grown together stand on different spots: a shadow thrown
        // from the lowest one would lie in the middle of the floor.
        int feet=0;
        for(int x=0;x<s.art.w;x++)for(int y=std::max(0,s.art.h-8);y<s.art.h;y++)if(s.art.get(x,y)){feet++;break;}
        s.noShadow=s.art.w*s.art.h>1800&&feet*4<s.art.w&&b.n*100<s.art.w*s.art.h*52;
        st.scenery.push_back(std::move(s));
        for(int i:pieces[n])st.owner[i]=int(st.scenery.size())-1;
    }

    // The set is cut open: wall tops and floor have a thickness.
    if(true){
        constexpr int rim=5,slab=9;
        std::vector<int> dist(kind.size(),99);
        std::vector<int> ring;
        for(int i=0;i<w*h;i++)if(kind[i]!=2)dist[i]=0;
        for(int d=1;d<=rim;d++){
            const auto was=dist;
            for(int y=1;y<h-1;y++)for(int x=1;x<w-1;x++)if(was[at(x,y)]==99){
                bool beside=was[at(x-1,y)]==d-1||was[at(x+1,y)]==d-1||was[at(x,y-1)]==d-1||was[at(x,y+1)]==d-1;
                if(d&1)for(int v=-1;v<2;v+=2)for(int u=-1;u<2;u+=2)beside|=was[at(x+u,y+v)]==d-1;
                if(beside)dist[at(x,y)]=d;
            }
        }
        const Color face=scaled(k.hue,.46f);
        std::vector<std::pair<int,int>> under;
        // Where a thing's outline runs into the dark, the floor still ends beside it, not up there:
        // a narrow slot, and on both sides of it the floor stops in the same row. Jagged rock does not.
        auto slot=[&](int x,int y,int& a,int& b){
            constexpr int wide=12;
            for(a=x;a>=0&&x-a<=wide&&kind[at(a,y)]==2;)a--;
            for(b=x;b<w&&b-x<=wide&&kind[at(b,y)]==2;)b++;
            return a>=0&&b<w&&b-a<=wide+1;
        };
        std::vector<std::pair<int,int>> edge;
        for(int x=0;x<w;x++)for(int y=1;y<h;y++)if(kind[at(x,y)]==2&&kind[at(x,y-1)]!=2){
            int e=y,l=x,r=x;
            for(int a,b;e<h&&e<y+60&&kind[at(x,e)]==2&&slot(x,e,a,b);e++)l=a,r=b;
            auto flat=[&](int from,int way){
                int n=0;
                for(int u=from,i=0;i<12&&u>=0&&u<w;i++,u+=way)n+=kind[at(u,e)]==2&&kind[at(u,e-1)]!=2;
                return n>=3;
            };
            if(e==h||kind[at(x,e)]!=2||kind[at(l,e)]!=2||kind[at(r,e)]!=2||(e>y&&!(flat(l,-1)&&flat(r,1))))e=y;
            if(e>=k.foot[x]-1)edge.push_back({x,e});
        }
        for(auto [x,y]:edge)
            for(int d=0;d<slab&&y+d<h&&kind[at(x,y+d)]==2;d++)under.push_back({int(at(x,y+d)),d+1});
        for(int i=0;i<w*h;i++)if(int d=dist[i];d>0&&d<=rim)
            st.ground.pixel[i]=d==1?scaled(face,.35f):d==rim?scaled(face,.55f):d==2?scaled(face,1.35f):face;
        for(auto [i,d]:under)st.ground.pixel[i]=d==1?scaled(face,.35f):d==2?scaled(face,1.15f):d==slab?scaled(face,.3f):scaled(face,d<6?.72f:.58f);
        // Above the walls the rim stands as high as they do; below the floor it hangs.
        if(k.standing){
            const float from=k.foot[k.x0],to=k.foot[k.x1-1];
            for(int x=0;x<k.x0;x++)k.foot[x]=from;
            for(int x=k.x1;x<w;x++)k.foot[x]=to;
        }
        for(int i=0;i<w*h;i++)if(dist[i]>0&&dist[i]<=rim)kind[i]=1;
        for(auto [i,d]:under)kind[i]=1;
    }
    if(k.standing)for(int x=0;x<w;x++)for(int y=0;y<k.foot[x];y++)up[at(x,y)]=k.foot[x]-y;

    // Grain. Long straight seams mean boards; without them brown is earth.
    const int cells=(w/16)*(h/16);
    std::vector<float> lying(cells),upright(cells);
    auto seam=[&](int x,int y,int dx,int dy){
        const Color c=art.get(x,y),a=art.get(x+dy,y+dx),b=art.get(x-dy,y-dx);
        return c&&a&&b&&luma(c)+.05f<luma(a)&&luma(c)+.05f<luma(b);
    };
    for(int y=k.y0;y<k.y1;y++)for(int x=k.x0,n=0;x<=k.x1;x++){
        if(x<k.x1&&seam(x,y,1,0)){n++;continue;}
        if(n>=14)for(int u=x-n;u<x;u++)lying[size_t(y/16)*cw+std::min(u,w-1)/16]+=1;
        n=0;
    }
    for(int x=k.x0;x<k.x1;x++)for(int y=k.y0,n=0;y<=k.y1;y++){
        if(y<k.y1&&seam(x,y,0,1)){n++;continue;}
        if(n>=14)for(int v=y-n;v<y;v++)upright[size_t(std::min(v,h-1)/16)*cw+x/16]+=1;
        n=0;
    }
    // A step or two in the earth is no boarded floor.
    float boards=0,brownish=0;
    for(int r=0;r<h/16;r++)for(int c=0;c<cw;c++){
        const Color q=art.pixel[at(c*16+8,r*16+8)];
        if(kind[at(c*16+8,r*16+8)]!=0||(q>>16&255)<=(q&255)+30)continue;
        brownish+=1;boards+=lying[size_t(r)*cw+c]+upright[size_t(r)*cw+c]>9;
    }
    const bool boarded=boards*5>=brownish&&boards>0;
    k.cave=garden||(k.cave&&!shaggy&&!boarded);
    k.matter.assign(kind.size(),none);
    for(int r=0;r<h/16;r++)for(int c=0;c<cw;c++){
        float l=0,u=0;
        for(int j=-2;j<3;j++)for(int i=-2;i<3;i++)if(unsigned(r+j)<unsigned(h/16)&&unsigned(c+i)<unsigned(cw))l+=lying[size_t(r+j)*cw+c+i],u+=upright[size_t(r+j)*cw+c+i];
        for(int y=r*16;y<r*16+16;y++)for(int x=c*16;x<c*16+16;x++){
            const size_t i=at(x,y);const Color q=art.pixel[i];
            if(kind[i]==2||!q||dark(q))continue;
            const int R=q>>16&255,G=q>>8&255,B=q&255,hi=std::max({R,G,B}),lo=std::min({R,G,B});
            const bool brown=R>G&&G>=B&&R-B>R/4&&R-G<R/2&&hi<250;
            if(brown&&((l+u>26&&(boarded||kind[i]==1))||k.object[i]>=0))k.matter[i]=u>l*1.3f?posts:planks;
            else if(hi-lo<hi/5)k.matter[i]=B>R+4?smooth:stone;
            else if(k.object[i]>=0)k.matter[i]=cloth;
            else k.matter[i]=B>R?smooth:stone;
        }
    }
    // One stretch of paint is one piece of work: its grain runs one way from end to end.
    std::fill(done.begin(),done.end(),uint8_t(0));
    for(int i=0;i<w*h;i++)if(k.matter[i]&&!done[i]){
        std::array<int,8> votes{};
        const Color paint=art.pixel[i];const int thing=k.object[i];
        spread(i,[&](int j){return k.matter[j]&&art.pixel[j]==paint&&k.object[j]==thing;},[&](int x,int y){++votes[k.matter[at(x,y)]];});
        const auto most=uint8_t(std::max_element(votes.begin(),votes.end())-votes.begin());
        if(votes[most]<int(blob.size()))for(int j:blob)k.matter[j]=most;
    }

    // A side wall is painted at a slant: marks laid flat on it would lean.
    if(k.standing)for(int x=1;x<w-1;x++)if(std::abs(k.foot[x+1]-k.foot[x-1])>.6f)
        for(int y=0;y<k.foot[x];y++)if(auto& m=k.matter[at(x,y)];m&&k.object[at(x,y)]<0)m=bare;
    // The water, see kBasins.
    k.water.assign(kind.size(),0);
    int red=0,walked=0;
    for(int y=k.y0;y<k.y1;y++)for(int x=k.x0;x<k.x1;x++)if(const Color q=art.pixel[at(x,y)];(q>>16&255)>215&&(q>>8&255)<88&&(q&255)<88)red++,walked+=!blocked(x,y);
    k.melt=red>1500&&walked*3<red;
    for(size_t i=0;i<kind.size();i++)k.water[i]=art.pixel[i]&&basin(st.id,art.pixel[i]);
    // A small patch of the same color is a cloth or a jug.
    std::fill(done.begin(),done.end(),uint8_t(0));
    for(int i=0;i<w*h;i++)if(k.water[i]&&!done[i]){
        spread(i,[&](int j){return k.water[j]!=0;},[](int,int){});
        if(blob.size()<120)for(int j:blob)k.water[j]=0;
    }
    // Caves have the rock and soil of the landscapes outside instead of grain.
    if(k.cave)for(size_t i=0;i<kind.size();i++)if(k.object[i]<0)k.matter[i]=kind[i]==1&&art.pixel[i]&&!dark(art.pixel[i])&&k.object[i]<0?rock:none;

    // The shade where wall and floor meet spares what is painted across that line.
    auto seam_=[&](size_t i){return plain[i]||dark(art.pixel[i]);};
    // Light. The room is brightest in the middle of its floor.
    std::vector<float> glow(kind.size()*3,1.f),sun(kind.size()),shade(kind.size());
    const float tone=std::clamp((int(k.hue>>16&255)-int(k.hue&255))/70.f,-1.f,1.f),warm=std::max(0.f,tone),cool=std::max(0.f,-tone);
    const float deep=std::clamp(1.25f-luma(k.hue),.55f,1.f);   // dark art gets the stronger mood
    for(size_t n=0;n<pieces.size();n++)for(int i:pieces[n])if(i/w>=k.foot[i%w]-1)shade[i]=1;
    for(int pass=0;pass<4;pass++){
        const auto was=shade;const int step=pass&1?w:1;
        parallel::rows(h,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<w;x++){
            const int i=y*w+x;float s=0;
            for(int d=-3;d<=3;d++)if(int j=i+d*step;j>=0&&j<w*h)s+=was[j];
            shade[i]=s/7;
        }});
    }
    parallel::rows(h,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<w;x++){
        const size_t i=at(x,y);
        if(kind[i]==2)continue;
        const float side=float(std::max(0,std::min(x-k.x0,k.x1-1-x)));
        float s=.24f*std::exp(-side/26.f)*deep;
        if(k.standing&&y<k.foot[x]){
            const float high=float(k.foot[x]-y),tall=std::max(20.f,k.foot[x]-k.y0);
            s+=.24f*deep*(high/tall)*(high/tall)+(seam_(i)?.20f*std::exp(-high/5.f):0.f);
        }else if(k.standing){
            // The nearest wall counts, straight above or beside.
            float far=y-k.foot[x];
            for(int u=std::max(k.x0,x-24);far>0&&u<=std::min(k.x1-1,x+24);u++){
                const float down=std::max(0.f,y-k.foot[u]),off=float(x-u);
                far=std::min(far,std::sqrt(down*down+off*off));
            }
            s+=(seam_(i)?.32f*std::exp(-far/7.f):0.f)+.18f*deep*std::exp(-(k.y1-y)/22.f);
        }
        s=1-(1-std::min(s,.6f))*(1-.42f*std::min(1.f,shade[i]*1.4f));
        const float mid=1.07f-s;
        // Shade leans to the complement of the light.
        glow[i*3]=mid*(1.f+.04f*warm-.05f*cool-.06f*s);
        glow[i*3+1]=mid*(1.f-.08f*s);
        glow[i*3+2]=mid*(1.02f-.09f*warm+.03f*cool+.12f*s);
    }});
    // Light has no edges of its own: where one column's wall ends lower than the next one's,
    // it changes over a few texels.
    if(k.standing)for(int pass=0;pass<2;pass++){
        const auto was=glow;
        parallel::rows(h,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<w;x++){
            const size_t i=at(x,y);if(kind[i]==2)continue;
            float sum[3]={},n=0;
            for(int u=std::max(0,x-4);u<=std::min(w-1,x+4);u++)if(const size_t j=at(u,y);kind[j]!=2){for(int o=0;o<3;o++)sum[o]+=was[j*3+o];n+=1;}
            for(int o=0;o<3;o++)glow[i*3+o]=sum[o]/n;
        }});
    }
    if(k.standing){
        for(const auto& b:kWindows){
            if(b.id!=st.id||b.x1>w||b.y1>h)continue;
            const int bw=b.x1-b.x0,bh=b.y1-b.y0;
            const int foot=int(k.foot[(b.x0+b.x1)/2]);
            // The panes lie on the floor, stretched away from the wall.
            for(int v=0;v<bh*5/4;v++)for(int u=0;u<bw;u++){
                const int x=b.x0+u+8+v*2/3,y=foot+9+v;
                if(x<0||x>=w||y>=h||kind[at(x,y)]==2||y<k.foot[x])continue;
                if(dark(art.get(b.x0+u,b.y0+v*4/5)))continue;
                sun[at(x,y)]+=.46f;
            }
            // The shaft of light on its way down.
            for(int y=b.y1;y<foot+9+bh*5/4&&y<h;y++)for(int u=0;u<bw;u++){
                const int x=b.x0+u+(y-b.y1)*(8+bh/3)/std::max(1,foot+9+bh/2-b.y1);
                if(x<0||x>=w||kind[at(x,y)]==2)continue;
                sun[at(x,y)]+=.09f;
            }
            for(int y=std::max(0,b.y0-22);y<std::min(h,b.y1+22);y++)for(int x=std::max(0,b.x0-22);x<std::min(w,b.x1+22);x++){
                const float dx=float(std::max({b.x0-x,x-b.x1+1,0})),dy=float(std::max({b.y0-y,y-b.y1+1,0}));
                sun[at(x,y)]+=.32f*std::max(0.f,1-std::sqrt(dx*dx+dy*dy)/22.f);
            }
        }
    }
    k.light.resize(sun.size()*4);
    for(size_t i=0;i<sun.size();i++){
        for(int o=0;o<3;o++)k.light[4*i+o]=uint8_t(std::clamp(glow[3*i+o]*128.f,0.f,255.f));
        k.light[4*i+3]=uint8_t(std::clamp(sun[i]*255.f,0.f,255.f));
    }
}

// How many output pixels one texel gets, in halves of the picture's scale: small
// rooms come nearer, as long as what the original screen shows stays in view.
inline float zoom(const Box& k,int width,int height,int res,float now){
    const float w=float(k.x1-k.x0+14),h=float(k.y1-k.y0+14);
    float best=now;
    for(int half=int(now*2/res)+1;half<=10;half++){
        const float z=half*.5f*res;
        if(std::min(w,250.f)*z>width||std::min(h,157.f)*z>height*1.02f)break;
        best=z;
    }
    return best;
}

// The same grain on walls, floors and furniture, set in half texels: boards get
// a faint fibre, stone a faint tone, and every raised edge catches light.
inline const char* const kLava=R"(
// Melt indoors: hot strokes and dark crust drift on it.
vec3 lava(vec3 c,vec2 uv,float t){
    if(c.r<.85||c.g>.34||c.b>.34) return c;
    vec2 g=floor(uv*2.); float slide=floor(hash(vec2(g.y,3.))*19.)+floor(t*1.5*(hash(vec2(g.y,8.))-.5)*4.);
    float swell=sin(g.y*.23+sin(g.x*.045+t*.3)*2.1-t*.5), n=hash(vec2(floor((g.x+slide)/10.),g.y));
    c=mix(c,vec3(.80,.10,.05),.45+.25*swell);
    if(n>.80&&swell>.25) return swell>.8?vec3(1.,.74,.26):vec3(1.,.46,.12);
    if(n<.13&&swell<.1) return c*.62;
    return c;
}
)";
inline const char* const kGrain=R"(#version 330 core
out vec4 o; uniform sampler2D uArt; uniform sampler2D uMatter; uniform ivec2 uFrom; uniform ivec2 uMap;
// Whole numbers only: fractions round differently from one graphics card to the next.
float H(vec2 p){ uvec2 q=uvec2(ivec2(p)+4096); uint h=(q.x*0x9E3779B1u)^(q.y*0x85EBCA77u); h^=h>>15; h*=0x2C1B3C6Du; h^=h>>12; h*=0x297A2D39u; h^=h>>15; return float(h>>8)/16777216.; }
vec2 D(vec2 a,vec2 n){ return floor((a+.5)/n); }
float D(float a,float n){ return floor((a+.5)/n); }
bool ink(ivec2 p){ vec4 t=texelFetch(uArt,clamp(p,ivec2(0),textureSize(uArt,0)-1),0); return t.a<.5||max(t.r,max(t.g,t.b))<.30; }
void main(){
    ivec2 p=ivec2(gl_FragCoord.xy)+uFrom; vec4 c=texelFetch(uArt,p,0); o=c; if(c.a<.5||ink(p)) return;
    ivec2 big=ivec2(gl_FragCoord.xy)+uMap; vec2 g=vec2(big*2/3);
    int m=int(texelFetch(uMatter,clamp(big/3,ivec2(0),textureSize(uMatter,0)-1),0).r*255.+.5); if(m==0) return;
    float k=1.;
    if(m<3){
        if(m==2) g=g.yx;
        float row=g.y, slide=floor(H(vec2(row,7.))*23.);
        float a=H(vec2(D(g.x+slide,11.),row)), b=H(vec2(D(g.x+slide*2.,4.),row+91.));
        k*=a>.80?.90:a<.13?1.07:1.; k*=b>.95?.84:1.;
    }else if(m==3){
        float a=H(D(g,vec2(7,4))), b=H(g+17.); k*=a>.86?.955:a<.10?1.035:1.;
    }else if(m==4){
        float a=H(vec2(D(g.x+g.y,9.),D(g.y,3.)));
        k*=a>.90?1.05:a<.07?.955:1.; if(H(D(g,vec2(6,1))+9.)>.985) k*=1.11;
    }else if(m==5) k*=g.x+g.y-2.*D(g.x+g.y,2.)<1.?.955:g.y-4.*D(g.y,4.)<1.?1.03:1.;
    else if(m==7){
        // Rock: lit ledges with a crack below them, and faces that differ a little.
        vec2 q=g+vec2(floor(H(vec2(D(g.y,5.),3.))*9.),0), id=D(q,vec2(13.,5.)), at=q-id*vec2(13.,5.); float r=H(id), end=5.+floor(H(id+4.)*7.);
        k*=.95+.10*floor(H(D(q,vec2(19.,11.)))*3.)/2.;
        if(r>.62&&at.x>=floor(r*5.)&&at.x<end) k*=at.y<1.?1.17:at.y<2.?1.:at.y<3.?.74:1.;
    }
    k=mix(1.,k,.38);                              // a hint of the material, no more
    // Bevels: light from above, shade before the next seam.
    if(ink(p-ivec2(0,2))) k*=1.10; else if(ink(p-ivec2(0,3))) k*=1.04;
    if(ink(p+ivec2(0,2))) k*=.86; else if(ink(p+ivec2(0,3))) k*=.93;
    if(ink(p-ivec2(2,0))) k*=1.07; if(ink(p+ivec2(2,0))) k*=.90;
    o=vec4(clamp(c.rgb*k+(k>1.?(k-1.)*.10:0.),0.,1.),c.a);
}
)";
}
