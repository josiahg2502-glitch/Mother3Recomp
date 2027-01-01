#pragma once
// Finds the cliff faces the art draws and turns them into real steps: how high
// every texel lies, where a face begins and ends, and where the sun is cut off.
#include "rom.hpp"
#include "parallel.hpp"
#include "terrain3d.hpp"
#include <map>
#include <unordered_set>

namespace cliffs {

// The colors the cartridge paints rock faces with, over all outdoor palettes.
inline bool rock(Color c){
    static const std::unordered_set<Color> all={
        0xbd735a,0xd58b73,0xa46241,0x835231,0x623918, 0xdeb47b,0xcdac6a,0xb48b52,0xb49c5a,0xe6bd83,
        0x834120,0xa48383,0x836262,0x62414a,0x521000,0x6a2908,0xb46241,0x9c5231,0x733120,0x7b4a31,0xb49494,0x4a1800,0x623118,
        0x8b8b94,0x6a6a73,0x736a73, 0x83735a,0xac9473,0x9c8362,0x625241,0xa49473,0x948362,0x625a41,
        0xd59c7b,0xe6bd73,0x835a52,0xa48352,0xac7b62,0x9c6a4a,0xc5a462,0x5a4139,0x7b6241,0x5a5239,0x835a41,0xc58b6a,
        0x9c624a,0x624131, 0x624a18,0x523908,0x412900,0x8b4a31, 0xc58352,0xa46a41,
        0x7b3129,0x521010,0x6a1800,0xa43929,0x734a4a,0x9c3129, 0x9c416a,0x7b205a,0x5a084a,0x410029,
        0x837383,0x6a5a6a,0x524152,0x392939, 0x6a8bbd,0x41628b,0x527b9c,0x527ba4,0x7b9ccd,0x5a7bac,0x4a6a9c,0x315a7b,0x315a83,
        0xacc5b4,0x839c8b,0x9cb4a4,0x52736a, 0xbdac9c,0xe6e6d5,0xbdbdac,0x8b8373,0x9c9483,0xd5d5c5,0x83948b,0x62736a,0xcdc5ac,
        0x9ca4bd,0xded5e6,0xb4acbd,0x73738b,0x83839c,0xcdc5d5,0x94838b,0xacaccd,0x736262,
        0x4a316a,0x5a417b,0x312062,0x10105a, 0x941029,0x731020,0x621818,0x520818,0x390818,0x7b0839, 0xac0000,0x940000,0x730000,
        0x4a296a,0x411852,0x62418b,0x52317b,0x31204a,0x4a185a,0x290831,0x6a4a94,0x4a3973,0x181841,0x313162,0x100820,0x18085a,0x4a4a83,0x292962,
        0x6a414a, 0x8b8bac,0xa4a4c5,0x737b94,0x526a83,0x31526a,
        0x4a2039,0x5a2041,0x7b3994,0x7b3183,0x8341a4,0x622052,0x392029,0x732973,0x312029,0x6a2062,0x7b397b,0x9452bd,0x9452ac};
    return all.count(c&0xffffff)!=0;
}
// Open air around high plateaus: nothing casts a shadow there.
inline bool air(Color c){
    switch(c&0xffffff){case 0x8bffff:case 0xb4ffff:case 0x5ac5ee:case 0xdef6ff:case 0xffcdb4:case 0xe6ffff:case 0xcdeeff:case 0x00b4e6:case 0x41cdff:return true;}
    return false;
}

struct Cliffs {
    // Four bytes a texel. R: 0 nothing, 32 ground at a foot, 64 plateau rim,
    // 128.. face (more = plainer art). G, B: quarter texels to rim and foot.
    // A: how high above this spot the sun starts, in quarter texels.
    std::vector<uint8_t> map;
    // How high a stretch of ground stands above another as far as painted faces prove it:
    // 1 and up in steps of four texels, 0 where nothing is known.
    std::vector<uint8_t> tier;
    // The land goes on mirrored past the left and right edge of the map, but the sun stays where it is:
    // how high it starts there, laid out like the map. Only the outer "beyond" columns are filled.
    std::vector<uint8_t> past;
    static constexpr int beyond=200;
    float misfit=0;
    bool any()const{return !map.empty();}
};

inline Cliffs build(const Image& art,const std::vector<uint8_t>& lifted,const std::vector<unsigned>& attr,terrain3d::Heights& heights,bool measured){
    constexpr int C=8;
    Cliffs out;
    const int w=art.w,h=art.h,cw=w/C,ch=h/C;
    const size_t size=size_t(w)*h;
    auto trodden=[&](int x,int y){unsigned a=attr[size_t(y/16)*(w/16)+x/16];return !((a|a>>16)&1);};
    auto lum=[](Color c)->int{return int ((c>>16&255)*77+(c>>8&255)*150+(c&255)*29)>>8;};
    // 0 flat, 1 face, 2 ink, 3 air
    std::vector<uint8_t> kind(size);
    std::vector<int> tones(256);
    for(Color c:art.pixel)tones[lum(c)]++;
    int middle=0;for(size_t n=0;middle<255&&(n+=tones[middle])<size/2;)middle++;
    const int ink=std::min(62,middle*45/100);
    size_t faces=0;
    for(size_t i=0;i<size;i++){
        const Color c=art.pixel[i];const int x=int(i%w),y=int(i/w);
        if(!c||heights.solid[i]==2||air(c))kind[i]=3;
        else if(lifted[i])kind[i]=0;
        else if(rock(c)||((c&0xffffff)==0xc58341&&!trodden(x,y)))kind[i]=1,faces++;
        else if(lum(c)<=ink)kind[i]=2;
    }
    if(faces<150)return out;
    // A pale joint in the paving is no open air, however much it has its color: that is broad somewhere.
    {
        std::vector<uint8_t> done(size),wide(size);std::vector<int> blob;
        for(int y=0;y+6<=h;y++)for(int x=0,run=0;x<w;x++){
            bool all=true;for(int d=0;d<6&&all;d++)all=kind[size_t(y+d)*w+x]==3;
            run=all?run+1:0;
            if(run>=6)wide[size_t(y)*w+x]=1;
        }
        for(size_t s=0;s<size;s++){
            if(kind[s]!=3||done[s]||!art.pixel[s]||heights.solid[s]==2)continue;
            bool open=false;blob.assign(1,int(s));done[s]=1;
            for(size_t n=0;n<blob.size();n++){
                const int x=blob[n]%w,y=blob[n]/w;open|=wide[blob[n]]||!art.pixel[blob[n]]||heights.solid[blob[n]]==2;
                for(int dy=-1;dy<2;dy++)for(int dx=-1;dx<2;dx++){
                    if(unsigned(x+dx)>=unsigned(w)||unsigned(y+dy)>=unsigned(h))continue;
                    const size_t j=size_t(y+dy)*w+x+dx;
                    if(kind[j]==3&&!done[j])done[j]=1,blob.push_back(int(j));
                }
            }
            if(!open)for(int i:blob)kind[i]=0;
        }
    }
    // Pebbles, roots and cracks share those colors but not their size.
    {
        std::vector<uint8_t> done(size);std::vector<int> blob;
        for(size_t s=0;s<size;s++){
            if(kind[s]!=1||done[s])continue;
            blob.assign(1,int(s));done[s]=1;int y0=h,y1=0;
            for(size_t n=0;n<blob.size();n++){
                const int x=blob[n]%w,y=blob[n]/w;y0=std::min(y0,y);y1=std::max(y1,y);
                for(int dy=-1;dy<2;dy++)for(int dx=-1;dx<2;dx++){
                    if(unsigned(x+dx)>=unsigned(w)||unsigned(y+dy)>=unsigned(h))continue;
                    const size_t j=size_t(y+dy)*w+x+dx;
                    if(kind[j]==1&&!done[j]){done[j]=1;blob.push_back(int(j));}
                }
            }
            if(blob.size()<24||y1-y0<4)for(int i:blob)kind[i]=0;
        }
    }
    // Face runs of every column, from the outline above to the one below.
    struct Run{int x,top,foot;};
    std::vector<Run> runs;
    auto is=[&](int x,int y,int k){return unsigned(y)<unsigned(h)&&kind[size_t(y)*w+x]==k;};
    for(int x=0;x<w;x++)for(int y=0;y<h;y++){
        if(!is(x,y,1))continue;
        int e=y+1,last=y+1;
        while(e<h&&e-last<5){if(kind[size_t(e)*w+x]==1)last=e+1;e++;}
        int t=y;
        while(is(x,t-1,2)&&y-t<2)t--;
        while(is(x,last,2)&&last-y>0&&e-last>0){last++;if(last>=e)break;}
        if(last-t>4)runs.push_back({x,t,last});
        y=std::max(y,last-1);
    }
    out.map.assign(size*4,0);
    auto& map=out.map;
    std::vector<uint8_t> inRun(size);
    std::vector<int> whose(size,-1);
    for(size_t n=0;n<runs.size();n++)for(int y=runs[n].top;y<runs[n].foot;y++)inRun[size_t(y)*w+runs[n].x]=1,whose[size_t(y)*w+runs[n].x]=int(n);
    struct End{int top,foot;bool rimHid,footHid,rimNear,footNear;};
    std::vector<End> ends;
    for(const auto& r:runs){
        // Behind a tree the face goes on: its rim and its foot are where the whole of it ends.
        int top=r.top,foot=r.foot;
        for(int y=foot;y<h&&lifted[size_t(y)*w+r.x];foot=y){
            while(y<h&&lifted[size_t(y)*w+r.x])y++;
            if(y<h&&whose[size_t(y)*w+r.x]>=0)y=runs[whose[size_t(y)*w+r.x]].foot;
        }
        for(int y=top;y>0&&lifted[size_t(y-1)*w+r.x];top=y){
            while(y>0&&lifted[size_t(y-1)*w+r.x])y--;
            if(y>0&&whose[size_t(y-1)*w+r.x]>=0)y=runs[whose[size_t(y-1)*w+r.x]].top;
        }
        // The outline of a tree is not always a part of it.
        bool above=false,below=false;
        for(int d=0;d<5;d++)above|=top-d>=0&&lifted[size_t(top-d)*w+r.x],below|=foot-1+d<h&&lifted[size_t(foot-1+d)*w+r.x];
        ends.push_back({top,foot,bool(lifted[size_t(top)*w+r.x]),bool(lifted[size_t(foot-1)*w+r.x]),above,below});
    }
    // An end behind a tree lies where the face ends beside the tree, or its shade would come in streaks.
    const auto seen=ends;
    for(size_t n=0;n<runs.size();n++){
        const int middle=(runs[n].top+runs[n].foot)/2;
        const auto beside=[&](bool rim){
            float sum=0,all=0;
            for(int way:{-1,1})for(int d=1;d<64;d++){
                const int x=runs[n].x+way*d;
                if(unsigned(x)>=unsigned(w))break;
                const int o=whose[size_t(middle)*w+x];
                if(o<0||(rim?seen[o].rimNear:seen[o].footNear))continue;
                sum+=(rim?seen[o].top:seen[o].foot)/float(d);all+=1.f/d;
                break;
            }
            return all>0?int(std::lround(sum/all)):-1;
        };
        if(seen[n].rimNear)if(const int v=beside(true);v>=0)ends[n].top=std::min(v,runs[n].top);
        if(seen[n].footNear)if(const int v=beside(false);v>=0)ends[n].foot=std::max(v,runs[n].foot);
    }
    // The same behind a tree that is a part of the ground's picture: the face goes further on both
    // sides, equally far, and what interrupts it here is not the plain ground.
    std::map<Color,size_t> common;
    for(size_t i=0;i<size;i++)if(kind[i]==0&&!lifted[i])common[art.pixel[i]]++;
    for(size_t n=0;n<runs.size();n++)for(const bool rim:{false,true}){
        const Run& r=runs[n];
        const int own=rim?r.top:r.foot,row=rim?own+1:own-2;
        int side[2]={-1,-1};
        for(int s=0;s<2;s++){std::map<int,int> ways;int most=0;for(int d=1;d<40;d++){      // where most of its columns end
            const int x=r.x+(s?d:-d);
            if(unsigned(x)>=unsigned(w))break;
            const int o=whose[size_t(row)*w+x];
            if(o<0)continue;
            const int end=rim?runs[o].top:runs[o].foot;
            if((rim?own-end:end-own)>=5&&++ways[end]>most)most=ways[end],side[s]=end;
        }}
        if(side[0]<0||side[1]<0||std::abs(side[0]-side[1])>6)continue;
        const int end=(side[0]+side[1])/2;
        int open=0;
        for(int d=1;d<9;d++)open+=common[art.pixel[size_t(std::clamp(rim?own-d:own+d,0,h-1))*w+r.x]]>size/25;
        if(open>4)continue;
        if(rim)ends[n].top=std::min(ends[n].top,end),ends[n].rimHid=true;
        else ends[n].foot=std::max(ends[n].foot,end),ends[n].footHid=true;
    }
    for(size_t n=0;n<runs.size();n++){
        const Run& r=runs[n];
        const int top=ends[n].top,foot=ends[n].foot;
        for(int y=r.top;y<r.foot;y++){
            const size_t i=size_t(y)*w+r.x;
            if(kind[i]!=1)continue;
            int same=0;
            for(int dy=-3;dy<4;dy++)for(int dx=-3;dx<4;dx++)same+=art.pixel[size_t(std::clamp(y+dy,0,h-1))*w+std::clamp(r.x+dx,0,w-1)]==art.pixel[i];
            map[4*i]=uint8_t(128+std::clamp((same-22)*127/20,0,127));
            map[4*i+1]=top>0?uint8_t(std::min(255,(y-top)*4+2)):255;      // rock that runs off the map has no rim there
            map[4*i+2]=foot<h?uint8_t(std::min(255,(foot-1-y)*4+2)):255;
        }
        if(foot-top<6)continue;
        // An end that hides behind the tree marks no ground beyond the tree.
        const bool rimHid=ends[n].rimHid,footHid=ends[n].footHid;
        if(!rimHid)for(int d=1;d<5;d++)if(is(r.x,top-d,0)&&!inRun[size_t(top-d)*w+r.x]){const size_t i=size_t(top-d)*w+r.x;map[4*i]=64;map[4*i+1]=uint8_t(d*4);}
        if(!footHid)for(int d=0;d<12;d++)if(is(r.x,foot+d,0)&&!inRun[size_t(foot+d)*w+r.x]){
            const size_t i=size_t(foot+d)*w+r.x;
            map[4*i]=32;map[4*i+1]=uint8_t(std::min(255,(foot-top)*4));map[4*i+2]=uint8_t(d*4+2);
        }else break;
    }

    // Every face says how far the ground at its rim stands above the ground at its foot. Such steps add up.
    {
        std::vector<int> part(size,-1),todo;int parts=0;
        auto bare=[&](size_t i){return part[i]<0&&kind[i]==0&&!inRun[i]&&!lifted[i];};
        for(size_t s=0;s<size;s++){
            if(!bare(s))continue;
            todo.assign(1,int(s));part[s]=parts;
            for(size_t n=0;n<todo.size();n++){
                const int x=todo[n]%w,y=todo[n]/w;
                for(auto [dx,dy]:{std::pair{-1,0},{1,0},{0,-1},{0,1}}){
                    const size_t j=size_t(y+dy)*w+x+dx;
                    if(unsigned(x+dx)<unsigned(w)&&unsigned(y+dy)<unsigned(h)&&bare(j))part[j]=parts,todo.push_back(int(j));
                }
            }
            parts++;
        }
        std::map<std::pair<int,int>,std::vector<int>> drops;
        for(const auto& r:runs){
            int high=-1,low=-1;
            for(int d=1;d<5&&high<0&&r.top>=d;d++)high=part[size_t(r.top-d)*w+r.x];
            for(int d=0;d<4&&low<0&&r.foot+d<h;d++)low=part[size_t(r.foot+d)*w+r.x];
            if(high>=0&&low>=0&&high!=low)drops[{high,low}].push_back(r.foot-r.top);
        }
        std::vector<int> above(parts,-1);
        for(auto& [pair,d]:drops){
            if(d.size()<8)continue;
            std::nth_element(d.begin(),d.begin()+d.size()/2,d.end());
            above[pair.first]=above[pair.second]=0;
        }
        bool moved=true;
        for(int pass=0;moved&&pass<40;pass++){
            moved=false;
            for(const auto& [pair,d]:drops)if(d.size()>=8){
                const int v=above[pair.second]+d[d.size()/2];
                if(above[pair.first]<v)above[pair.first]=v,moved=true;
            }
        }
        if(!moved){     // ground that lies above itself proves nothing
            out.tier.assign(size,0);todo.clear();
            for(size_t i=0;i<size;i++)if(part[i]>=0&&above[part[i]]>=0)out.tier[i]=uint8_t(std::min(255,1+above[part[i]]/4)),todo.push_back(int(i));
            // Below trees, stones and outlines goes on what lies beside them.
            for(size_t n=0;n<todo.size();n++){
                const int x=todo[n]%w,y=todo[n]/w;
                for(auto [dx,dy]:{std::pair{-1,0},{1,0},{0,-1},{0,1}}){
                    const size_t j=size_t(y+dy)*w+x+dx;
                    if(unsigned(x+dx)>=unsigned(w)||unsigned(y+dy)>=unsigned(h)||out.tier[j]||part[j]>=0||inRun[j]||kind[j]==3)continue;
                    out.tier[j]=out.tier[todo[n]];todo.push_back(int(j));
                }
            }
        }
    }

    // Levels: flat ground keeps its height, an outline may hide a drop, and
    // every face is as high as it is drawn. The best fit of all of that.
    const int cells=cw*ch;
    auto flat=[&](int x,int y){const size_t i=size_t(y)*w+x;return kind[i]==0&&!inRun[i];};
    auto deck=[&](int x,int y){return trodden(x,y)&&lifted[size_t(y)*w+x];};
    std::vector<int> seed(cells,-1);
    for(int c=0;c<cells;c++){
        int best=99,n=0;const int x0=c%cw*C,y0=c/cw*C;
        for(int y=y0;y<y0+C;y++)for(int x=x0;x<x0+C;x++)if(flat(x,y)){
            n++;const int d=std::abs(x-x0-4)+std::abs(y-y0-4);
            if(d<best){best=d;seed[c]=y*w+x;}
        }
        if(n<14)seed[c]=-1;
    }
    std::vector<std::array<float,2>> link(cells);      // to the right, to below
    auto joined=[&](int a,int b){
        if(a<0||b<0)return 0.f;
        int x=a%w,y=a/w;const int ex=b%w,ey=b/w;
        float k=1;
        const bool over=deck(x,y),into=deck(ex,ey);
        if(over!=into&&!(over?trodden(ex,ey):trodden(x,y)))k=.02f;
        while(x!=ex||y!=ey){
            if(std::abs(ex-x)>std::abs(ey-y))x+=ex>x?1:-1;else y+=ey>y?1:-1;
            const size_t i=size_t(y)*w+x;
            if(inRun[i]||kind[i]==3)return 0.f;
            if(kind[i]==2)k=.02f;
        }
        return k;
    };
    for(int c=0;c<cells;c++)link[c]={c%cw<cw-1?joined(seed[c],seed[c+1]):0.f,c+cw<cells?joined(seed[c],seed[c+cw]):0.f};
    struct Step{int low,high;float rise;};
    std::vector<Step> steps;
    for(const auto& r:runs){
        if(r.x&1||r.foot+3>=h||r.top<4)continue;
        const int a=(r.foot+3)/C*cw+r.x/C,b=(r.top-4)/C*cw+r.x/C;
        if(!flat(r.x,r.foot+3)||!flat(r.x,r.top-4)||seed[a]<0||seed[b]<0||a==b)continue;
        steps.push_back({a,b,float(r.foot-r.top)});
    }
    // A speck of ground tied to nothing has no height of its own. It takes that of what lies around it.
    {
        std::vector<int> to(cells),count(cells);
        for(int c=0;c<cells;c++)to[c]=c;
        auto root=[&](int c){while(to[c]!=c)c=to[c]=to[to[c]];return c;};
        for(int c=0;c<cells;c++){if(link[c][0]>0)to[root(c)]=root(c+1);if(link[c][1]>0)to[root(c)]=root(c+cw);}
        for(const auto& s:steps)to[root(s.low)]=root(s.high);
        for(int c=0;c<cells;c++)if(seed[c]>=0)count[root(c)]++;
        for(int c=0;c<cells;c++)if(seed[c]>=0&&count[root(c)]<8)seed[c]=-1;
    }
    std::vector<float> level(cells);
    {
        const float pull=.5f;
        auto apply=[&](const std::vector<float>& v,std::vector<float>& o){
            for(int c=0;c<cells;c++)o[c]=v[c]*1e-4f;
            for(int c=0;c<cells;c++){
                if(link[c][0]>0){const float d=(v[c]-v[c+1])*link[c][0];o[c]+=d;o[c+1]-=d;}
                if(link[c][1]>0){const float d=(v[c]-v[c+cw])*link[c][1];o[c]+=d;o[c+cw]-=d;}
            }
            for(const auto& s:steps){const float d=(v[s.high]-v[s.low])*pull;o[s.high]+=d;o[s.low]-=d;}
        };
        std::vector<float> diag(cells,1e-4f),r(cells),p(cells),z(cells),q(cells);
        for(int c=0;c<cells;c++){
            diag[c]+=link[c][0]+link[c][1];
            if(link[c][0]>0)diag[c+1]+=link[c][0];
            if(link[c][1]>0)diag[c+cw]+=link[c][1];
        }
        for(const auto& s:steps){r[s.high]+=s.rise*pull;r[s.low]-=s.rise*pull;diag[s.high]+=pull;diag[s.low]+=pull;}
        double rz=0,first=0;
        for(int c=0;c<cells;c++){z[c]=r[c]/diag[c];p[c]=z[c];rz+=double(r[c])*z[c];}
        first=rz;
        for(int pass=0;pass<500&&rz>first*1e-7;pass++){
            apply(p,q);
            double pq=0;for(int c=0;c<cells;c++)pq+=double(p[c])*q[c];
            const float a=float(rz/std::max(pq,1e-12));double next=0;
            for(int c=0;c<cells;c++){level[c]+=a*p[c];r[c]-=a*q[c];z[c]=r[c]/diag[c];next+=double(r[c])*z[c];}
            const float b=float(next/rz);rz=next;
            for(int c=0;c<cells;c++)p[c]=z[c]+b*p[c];
        }
        float off=0,sum=1;
        for(const auto& s:steps){off+=std::abs(level[s.high]-level[s.low]-s.rise);sum+=s.rise;}
        out.misfit=off/sum;
    }
    // From cells to texels: smooth where cells join, cut off at every outline.
    constexpr float none=1e9f;
    std::vector<float> up(size,none);
    std::vector<int> spread;
    for(int c=0;c<cells;c++){
        if(seed[c]<0)continue;
        const int cx=c%cw,cy=c/cw,x0=cx*C,y0=cy*C;
        std::array<int,C*C> todo;int n=1;todo[0]=seed[c];
        std::array<bool,C*C> had{};had[(seed[c]/w-y0)*C+seed[c]%w-x0]=true;
        for(int k=0;k<n;k++){
            const int x=todo[k]%w,y=todo[k]/w;
            const float fx=(x-x0+.5f)/C-.5f,fy=(y-y0+.5f)/C-.5f;
            const int sx=fx<0?-1:1,sy=fy<0?-1:1;
            auto side=[&](int from,int dx,int dy){
                if(unsigned(from%cw+dx)>=unsigned(cw)||unsigned(from/cw+dy)>=unsigned(ch))return -1;
                const int to=from+dy*cw+dx,a=std::min(from,to);
                return link[a][dy?1:0]>.5f?to:-1;
            };
            const int a=side(c,sx,0),b=side(c,0,sy),d=a>=0?side(a,0,sy):-1;
            const float u=std::abs(fx),v=std::abs(fy),l=level[c];
            const float la=a>=0?level[a]:l,lb=b>=0?level[b]:l,ld=d>=0&&b>=0?level[d]:la+lb-l;
            up[todo[k]]=(l*(1-u)+la*u)*(1-v)+(lb*(1-u)+ld*u)*v;
            spread.push_back(todo[k]);
            for(auto [dx,dy]:{std::pair{-1,0},{1,0},{0,-1},{0,1}}){
                const int X=x+dx,Y=y+dy;
                if(X<x0||Y<y0||X>=x0+C||Y>=y0+C||had[(Y-y0)*C+X-x0]||!flat(X,Y))continue;
                had[(Y-y0)*C+X-x0]=true;todo[n++]=Y*w+X;
            }
        }
    }
    for(int phase=0;phase<2;phase++){
        if(phase){spread.clear();for(size_t i=0;i<size;i++)if(up[i]<none)spread.push_back(int(i));}
        for(size_t n=0;n<spread.size();n++){
            const int i=spread[n],x=i%w,y=i/w;
            for(auto [dx,dy]:{std::pair{-1,0},{1,0},{0,-1},{0,1}}){
                if(unsigned(x+dx)>=unsigned(w)||unsigned(y+dy)>=unsigned(h))continue;
                const int j=(y+dy)*w+x+dx;
                if(up[j]<none||(phase?inRun[j]!=0:!flat(x+dx,y+dy)))continue;
                up[j]=up[i];spread.push_back(j);
            }
        }
    }
    std::vector<const Run*> loose;
    for(const auto& r:runs){
        const float n=float(r.foot-r.top);
        float low=r.foot<h?up[size_t(r.foot)*w+r.x]:none,high=r.top>0?up[size_t(r.top-1)*w+r.x]:none;
        if(low>=none&&high>=none){loose.push_back(&r);continue;}
        if(low>=none)low=high-n;
        if(high>=none)high=low+n;
        for(int y=r.top;y<r.foot;y++)up[size_t(y)*w+r.x]=low+(high-low)*(r.foot-y-.5f)/n;
    }
    // A strip of rock between two outlines goes on as the column beside it.
    for(int pass=0;pass<2;pass++){
        if(pass)std::reverse(loose.begin(),loose.end());
        for(const Run* r:loose)for(int y=r->top;y<r->foot;y++){
            float& v=up[size_t(y)*w+r->x];
            for(int d:{-1,1})if(v>=none&&unsigned(r->x+d)<unsigned(w))v=up[size_t(y)*w+r->x+d];
        }
    }
    for(auto& v:up)if(v>=none)v=0;

    // The sun of the 3D view, swept over the ground as seen from straight above.
    // The farther a shadow reaches the faster it ends: a high wall shades its foot, not the whole valley.
    {
        constexpr float ahead=.51f,fall=1.175f,tire=.09f;
        float least=1e9f,most=-1e9f;
        for(int y=0;y<h;y++)for(int x=0;x<w;x++){const float z=y+up[size_t(y)*w+x];least=std::min(least,z);most=std::max(most,z);}
        const int depth=std::min(int(most-least)+6,h*4),out_=std::min(Cliffs::beyond,w/2);
        out.past.assign(size,0);
        std::vector<float> top(depth),ray(depth,-1e9f),was(depth,-1e9f),age(depth),old(depth),cast(h);
        // In one go from the mirrored land on the left over the map into that on the right.
        for(int X=-out_;X<w+out_;X++){
            const int x=X<0?-1-X:X>=w?2*w-1-X:X;
            // What lies higher in the picture lies farther back. Where the fit made a wall taller than it
            // is drawn, its rim would stand out over the land before it and shade that instead of its foot.
            for(int y=h-1,ahead=h;y>=0;y--){
                cast[y]=up[size_t(y)*w+x];
                if(kind[size_t(y)*w+x]==3){ahead=h;continue;}
                if(ahead<h)cast[y]=std::min(cast[y],cast[ahead]+ahead-y);
                ahead=y;
            }
            std::fill(top.begin(),top.end(),-1e9f);
            for(int y=0;y<h;y++){
                if(kind[size_t(y)*w+x]==3)continue;
                const float u=cast[y],next=y+1<h&&kind[size_t(y+1)*w+x]!=3?cast[y+1]:u;
                const float z=y+u-least,e=y+1+next-least;
                for(int k=std::max(0,int(z));k<=std::min(depth-1,int(std::max(z,e)));k++){
                    const float f=e>z?std::clamp((k-z)/(e-z),0.f,1.f):0.f;
                    top[k]=std::max(top[k],u+(next-u)*f);
                }
                // Beyond the upper edge of the map the land goes on as high as it is there.
                if(!y)for(int k=std::min(depth,int(z));k-->0;)top[k]=std::max(top[k],u);
            }
            was.swap(ray);old.swap(age);
            for(int k=0;k<depth;k++){
                // Where this ray was one texel nearer to what throws the shadow.
                const float drop=fall+tire*old[k],from=k+drop-ahead;const int k0=std::min(int(from),depth-1);
                const float a=was[k0],b=was[std::min(k0+1,depth-1)],part=from-int(from);
                ray[k]=(a<-1e8f||b<-1e8f?std::min(a,b):a+(b-a)*part)-drop;
                age[k]=old[k0]+1;
            }
            for(int y=0;y<h;y++){
                const size_t i=size_t(y)*w+x;
                if(kind[i]==3)continue;
                const float z=y+up[i]-least+(inRun[i]?3.f:0.f);
                // A face stands on its foot, whatever the fit made of it.
                const int k=std::clamp(int(z+.5f),0,depth-1);
                const float s=ray[k]-up[i]-2.5f;
                (X==x?map[4*i+3]:out.past[i])=uint8_t(std::clamp(s*4,0.f,255.f));
            }
            for(int k=0;k<depth;k++)if(top[k]>=ray[k])ray[k]=top[k],age[k]=0;
        }
        // A true shadow begins at a rock face or at the black edge of the land above. Any other comes from a
        // slope the fit put where nobody sees how the land lies, as under a house.
        for(int side=0;side<2;side++){
        std::vector<uint8_t> done(size);
        auto sun=[&](size_t i)->uint8_t&{return side?out.past[i]:map[4*i+3];};
        auto across=[&](size_t i){return side?map[4*i+3]:out.past[i];};
        for(size_t s=0;s<size;s++){
            auto shaded=[&](size_t i){return !done[i]&&kind[i]==0&&!inRun[i]&&!lifted[i]&&sun(i)>=3;};
            if(!shaded(s))continue;
            bool rooted=false;int held=0;
            spread.assign(1,int(s));done[s]=1;
            for(size_t n=0;n<spread.size();n++){
                const int x=spread[n]%w,y=spread[n]/w;bool here=(!x||x==w-1)&&across(spread[n])>=3;
                for(int dy=-2;dy<=2;dy++)for(int dx=-2;dx<=2;dx++){
                    if(unsigned(x+dx)>=unsigned(w)||unsigned(y+dy)>=unsigned(h))continue;
                    const size_t j=size_t(y+dy)*w+x+dx;
                    here|=inRun[j]||kind[j]==2;
                    if(std::abs(dx)<2&&std::abs(dy)<2&&shaded(j))done[j]=1,spread.push_back(int(j));
                }
                rooted|=here;held+=here;
            }
            // A notch in the rim throws a thin stripe that hangs on by its end. It reads as a scratch.
            if(rooted&&held*2<int(spread.size())){
                const int thick=held*5<int(spread.size())?7:5;
                bool broad=false;
                for(size_t n=0;n<spread.size()&&!broad;n++){
                    const int x=spread[n]%w,y=spread[n]/w;
                    if(x+thick>w||y+thick>h)continue;
                    broad=true;
                    for(int d=0;d<thick*thick&&broad;d++){const size_t j=size_t(y+d/thick)*w+x+d%thick;broad=sun(j)>=3||inRun[j]||lifted[j];}
                }
                if(!broad)rooted=false;
            }
            if(!rooted)for(int i:spread)sun(i)=0;
        }
        }
    }

    if(measured||steps.empty())return out;
    // Seen through the lens the full height would pull the picture apart, so
    // the ground rises less than the light believes, but as crisply.
    std::vector<float> order;
    for(int c=0;c<cells;c++)if(seed[c]>=0&&trodden(seed[c]%w,seed[c]/w))order.push_back(level[c]);
    if(order.empty())return out;
    std::nth_element(order.begin(),order.begin()+order.size()/2,order.end());
    const float mid=order[order.size()/2],most=30;
    for(size_t i=0;i<size;i++)heights.up[i]=kind[i]==3?0.f:most*std::tanh((up[i]-mid)*.6f/most);
    auto& v=heights.up;std::vector<float> was(size);
    for(int pass=0;pass<4;pass++){
        was.swap(v);
        const int dx=pass&1?0:1,dy=1-dx,r=dx?5:2;
        parallel::rows(h,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<w;x++){
            float sum=0;
            for(int d=-r;d<=r;d++)sum+=was[size_t(std::clamp(y+d*dy,0,h-1))*w+std::clamp(x+d*dx,0,w-1)];
            v[size_t(y)*w+x]=sum/(2*r+1);
        }});
    }
    return out;
}
}
