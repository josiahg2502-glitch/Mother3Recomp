#pragma once
// Stands everything up that stands in a landscape: houses, trees, fences, rocks.
// props_data.hpp knows each outline and every place it occurs; the art is the
// map's own. What one copy hides behind another is taken from a copy that shows it.
#include "props_data.hpp"
#include "rom.hpp"
#include "parallel.hpp"
#include <algorithm>
#include <map>
#include <unordered_map>
#include <vector>

namespace props {
inline const MapSpots* find(int id){
    for(const auto& m:kMaps)if(m.id==id)return &m;
    return nullptr;
}
inline std::vector<uint8_t> mask(const Shape& s){
    std::vector<uint8_t> m(size_t(s.w)*s.h);
    const unsigned char* p=kMasks+s.at;
    for(int y=0;y<s.h;y++)for(int n=*p++;n--;p+=4)std::fill(&m[size_t(y)*s.w+(p[0]|p[1]<<8)],&m[size_t(y)*s.w]+(p[2]|p[3]<<8),uint8_t(1));
    return m;
}
inline bool ink(Color c){return (c>>16&255)<72&&(c>>8&255)<72&&(c&255)<72;}

template<class StageType,class FieldType>
void raise(StageType& stage,const FieldType& field,const MapSpots& map){
    const Image& art=stage.original;
    const int W=art.w,H=art.h;
    std::unordered_map<int,std::vector<uint8_t>> masks;
    std::unordered_map<int,std::vector<int>> copies;
    std::vector<int> spots,owner(size_t(W)*H,-1);
    auto each=[&](const Spot& at,auto use){
        const Shape& s=kShapes[at.shape];const auto& m=masks[at.shape];
        for(int y=0,rows=at.rows?at.rows:s.h;y<rows;y++)for(int x=0;x<s.w;x++)if(m[size_t(y)*s.w+x])use(x,y,at.x+x,at.y+y);
    };
    // What the story took out of a longer piece, like an opened gate out of its fence.
    auto out_of=[&](int u,int v){
        return !field.moved.empty()&&unsigned(u)<unsigned(W)&&unsigned(v)<unsigned(H)&&field.moved[size_t(v/16)*field.columns+u/16]&&!field.front.pixel[size_t(v)*W+u];
    };
    // But an open door is still a part of its house: there is wall above it.
    auto gone=[&](const Spot& at,int x,int y){
        if(!out_of(at.x+x,at.y+y))return false;
        const Shape& s=kShapes[at.shape];
        if(s.kind!=2&&s.kind!=4)return true;
        const auto& m=masks[at.shape];
        int wall=0;
        for(int v=0;v<y&&wall<16;v++)wall+=m[size_t(v)*s.w+x]&&!out_of(at.x+x,at.y+v);
        return wall<16;
    };
    for(unsigned i=map.from;i<map.from+map.count;i++){
        const Spot& at=kSpots[i];
        if(!masks.count(at.shape))masks[at.shape]=mask(kShapes[at.shape]);
        // A story event may have rebuilt this part of the map.
        if(!field.moved.empty()){
            int all=0,moved=0;
            each(at,[&](int,int,int u,int v){if(unsigned(u)<unsigned(W)&&unsigned(v)<unsigned(H))++all,moved+=field.moved[size_t(v/16)*field.columns+u/16];});
            if(moved*4>all)continue;
        }
        const int n=int(spots.size());
        spots.push_back(int(i));copies[at.shape].push_back(n);
        each(at,[&](int x,int y,int u,int v){if(unsigned(u)<unsigned(W)&&unsigned(v)<unsigned(H)&&!gone(at,x,y))owner[size_t(v)*W+u]=n;});
    }
    // The complete picture of each. Two copies share one only if they agree where
    // both can be seen: a red and a purple house may have the same outline.
    struct Picture{Image art;std::vector<uint8_t> known;int seen;};
    std::vector<Picture> pictures;
    std::vector<int> picture(spots.size(),-1);
    std::map<std::pair<int,int>,std::vector<int>> trees;   // by size: a tree cut off by a cliff learns from the whole ones
    std::vector<int> shapesHere;
    for(auto& [k,list]:copies)shapesHere.push_back(k);
    std::sort(shapesHere.begin(),shapesHere.end(),[&](int a,int b){
        const auto n=[&](int k){return std::count(masks[k].begin(),masks[k].end(),uint8_t(1));};
        const auto x=n(a),y=n(b);return x!=y?x>y:a<b;});
    for(int k:shapesHere){
        auto& list=copies[k];
        const Shape& s=kShapes[k];const auto& m=masks[k];
        const int total=int(std::count(m.begin(),m.end(),uint8_t(1)));
        std::vector<Picture> own;
        for(int i:list){
            Picture q{Image(s.w,s.h),std::vector<uint8_t>(m.size()),0};
            each(kSpots[spots[i]],[&](int x,int y,int u,int v){
                if(unsigned(u)>=unsigned(W)||unsigned(v)>=unsigned(H)||owner[size_t(v)*W+u]!=i)return;
                q.art.put(x,y,art.pixel[size_t(v)*W+u]);q.known[size_t(y)*s.w+x]=1;++q.seen;
            });
            own.push_back(std::move(q));
        }
        std::vector<int> order(list.size()),group;
        for(size_t i=0;i<order.size();i++)order[i]=int(i);
        std::stable_sort(order.begin(),order.end(),[&](int a,int b){return own[a].seen>own[b].seen;});
        for(int o:order){
            const auto& q=own[o];
            if(q.seen<12&&group.empty())continue;
            int to=-1;
            for(int g:group){
                int both=0,same=0;
                for(size_t t=0;t<q.known.size();t++)if(q.known[t]&&pictures[g].known[t])++both,same+=q.art.pixel[t]==pictures[g].art.pixel[t];
                if(same*20>=both*19){to=g;break;}
            }
            if(to<0){
                if(q.seen<total/4&&!group.empty())to=group[0];      // a sliver with something over it
                else{to=int(pictures.size());group.push_back(to);pictures.push_back(q);}
            }else{
                auto& g=pictures[to];
                for(size_t t=0;t<q.known.size();t++)if(q.known[t]&&!g.known[t])g.known[t]=1,g.art.pixel[t]=q.art.pixel[t],++g.seen;
            }
            picture[list[o]]=to;
        }
        // Something flat may lie over one of them. What most of them show is the thing itself.
        for(int g:group){
            std::vector<const Picture*> all;
            for(size_t i=0;i<list.size();i++)if(picture[list[i]]==g)all.push_back(&own[i]);
            if(all.size()<3)continue;
            auto& full=pictures[g];
            for(size_t t=0;t<m.size();t++){
                if(!full.known[t])continue;
                int most=0;Color best=full.art.pixel[t];
                for(const auto* a:all){
                    if(!a->known[t])continue;
                    int same=0;
                    for(const auto* b:all)same+=b->known[t]&&b->art.pixel[t]==a->art.pixel[t];
                    if(same>most)most=same,best=a->art.pixel[t];
                    if(2*most>=int(all.size()))break;
                }
                full.art.pixel[t]=best;
            }
        }
        // Nobody ever sees the rest: a tree is about the same on its other side,
        // elsewhere the nearest color in the row goes on.
        for(int g:group){
            auto& full=pictures[g].art;
            if(pictures[g].seen*12<total){pictures[g].seen=0;continue;}
            if(s.kind==1){
                auto& known=pictures[g].known;
                for(int o:trees[{s.w,s.h}]){
                    int both=0,same=0;
                    for(size_t t=0;t<known.size();t++)if(known[t]&&pictures[o].known[t])++both,same+=full.pixel[t]==pictures[o].art.pixel[t];
                    if(both<60||same*20<both*19)continue;
                    for(size_t t=0;t<known.size();t++)if(m[t]&&!known[t]&&pictures[o].known[t])known[t]=1,full.pixel[t]=pictures[o].art.pixel[t];
                }
                trees[{s.w,s.h}].push_back(g);
                for(int y=0;y<s.h;y++)for(int x=0;x<s.w;x++){
                    const size_t to=size_t(y)*s.w+x,from=size_t(y)*s.w+s.w-1-x;
                    if(m[to]&&!known[to]&&known[from])full.pixel[to]=full.pixel[from];
                }
            }
            for(int y=0;y<s.h;y++)for(int x=0;x<s.w;x++)if(m[size_t(y)*s.w+x]&&!full.get(x,y)){
                Color c=0;
                for(int d=1;d<s.w&&!c;d++)if(!(c=full.get(x-d,y)))c=full.get(x+d,y);
                for(int d=1;d<s.h&&!c;d++)if(!(c=full.get(x,y-d)))c=full.get(x,y+d);
                full.put(x,y,c);
            }
        }
        // One that looks different here and there keeps its own look.
        for(size_t i=0;i<list.size();i++){
            const int g=picture[list[i]];
            if(g<0||!pictures[g].seen)continue;
            int other=0;
            for(size_t t=0;t<m.size();t++)other+=own[i].known[t]&&own[i].art.pixel[t]!=pictures[g].art.pixel[t];
            if(other<6)continue;
            Picture mine=pictures[g];
            for(size_t t=0;t<m.size();t++)if(own[i].known[t])mine.art.pixel[t]=own[i].art.pixel[t];
            picture[list[i]]=int(pictures.size());pictures.push_back(std::move(mine));
        }
    }
    // A fence that runs into the picture stands in slices. Each reaches three pixels
    // into the next, or their different distances leave a crack.
    for(size_t n=0;n<spots.size();n++){
        const Spot& at=kSpots[spots[n]];const Shape& s=kShapes[at.shape];
        if(s.w>8||s.kind||picture[n]<0||pictures[picture[n]].art.w>s.w)continue;
        const Image& was=pictures[picture[n]].art;
        Image wide(s.w+3,s.h);bool any=false;
        for(int y=0;y<s.h;y++){
            for(int x=0;x<s.w;x++)wide.put(x,y,was.get(x,y));
            for(int e=0;e<3&&wide.get(s.w-1+e,y);e++){
                const int u=at.x+s.w+e,v=at.y+y;
                if(unsigned(u)>=unsigned(W)||unsigned(v)>=unsigned(H))break;
                const int o=owner[size_t(v)*W+u];
                if(o<0||o==int(n))break;
                const Spot& next=kSpots[spots[o]];
                // Only on into the same fence: not into a row of pickets that starts beside it.
                if(kShapes[next.shape].w>8||next.x<at.x+s.w||std::abs(next.y+kShapes[next.shape].h-at.y-s.h)>40)break;
                wide.put(s.w+e,y,art.pixel[size_t(v)*W+u]);any=true;
            }
        }
        if(!any)continue;
        // Copies share a picture; what lies beside this one is its own.
        if(std::count(picture.begin(),picture.end(),picture[n])>1){
            Picture own=pictures[picture[n]];
            picture[n]=int(pictures.size());pictures.push_back(std::move(own));
        }
        pictures[picture[n]].art=std::move(wide);
    }
    // What is hardly to be seen on the map was never there.
    for(auto& o:owner)if(o>=0&&(picture[o]<0||!pictures[picture[o]].seen))o=-1;
    // The ground they stood on: what the map keeps beneath its upper layer, or
    // the nearest open ground.
    std::unordered_map<Color,int> plain;
    int open=1;Color most=0;
    for(size_t i=0;i<owner.size();i++)if(owner[i]<0&&!ink(art.pixel[i]))++plain[art.pixel[i]],++open;
    for(auto it=plain.begin();it!=plain.end();)
        if(it->second<open*.004f||!it->first)it=plain.erase(it);
        else{if(!most||it->second>plain[most])most=it->first;++it;}
    // The shade painted at their feet lies nowhere else, and does not spread.
    std::unordered_map<Color,int> beside;
    for(int y=0;y<H;y++)for(int x=0;x<W;x++){
        if(owner[size_t(y)*W+x]>=0||!plain.count(art.pixel[size_t(y)*W+x]))continue;
        for(auto [dx,dy]:{std::pair{-6,0},{6,0},{0,-6},{0,6},{0,-3}}){
            const int u=x+dx,v=y+dy;
            if(unsigned(u)<unsigned(W)&&unsigned(v)<unsigned(H)&&owner[size_t(v)*W+u]>=0){++beside[art.pixel[size_t(y)*W+x]];break;}
        }
    }
    auto shade=[&](Color c){
        for(const auto& [p,n]:plain){
            const int r=int(p>>16&255)-int(c>>16&255),g=int(p>>8&255)-int(c>>8&255),b=int(p&255)-int(c&255);
            if(n>plain[c]&&std::min({r,g,b})>=0&&std::max({r,g,b})>12&&std::max({r,g,b})<=64)return true;
        }
        return false;
    };
    std::vector<Color> dim;
    for(auto [c,n]:beside)if(c!=most&&n*5>plain[c]*3&&shade(c))dim.push_back(c);
    for(Color c:dim)plain.erase(c);
    auto& ground=stage.ground;
    // A lower layer counts only if it goes on around the thing: under a statue on
    // a cliff the map keeps plain sky.
    std::vector<std::unordered_map<Color,int>> around(spots.size());
    std::unordered_map<Color,int> feet;int atFeet=1;       // what things in the open stand on: never the sky
    for(int y=0;y<H;y++)for(int x=0;x<W;x++){
        const int o=owner[size_t(y)*W+x];
        if(o<0)continue;
        for(auto [dx,dy]:{std::pair{-2,0},{2,0},{0,-2},{0,2}}){
            const int u=x+dx,v=y+dy;
            if(unsigned(u)>=unsigned(W)||unsigned(v)>=unsigned(H)||owner[size_t(v)*W+u]>=0)continue;
            const Color c=art.pixel[size_t(v)*W+u];
            if(!plain.count(c))continue;
            ++around[o][c];
            const Spot& at=kSpots[spots[o]];
            if((y-at.y)*5>kShapes[at.shape].h*4)++feet[c],++atFeet;
        }
    }
    std::vector<int> front;
    std::vector<uint8_t> done(owner.size());
    for(size_t i=0;i<owner.size();i++){
        const Color under=field.front.pixel[i]?field.base.pixel[i]:0;
        if(owner[i]<0){if(!plain.count(art.pixel[i]))continue;}
        else{
            const auto& a=around[owner[i]];
            if(!plain.count(under)||(!a.empty()&&!a.count(under)))continue;
            if(plain[under]*20>open&&feet[under]*33<atFeet)continue;     // the sky behind a hill
            ground.pixel[i]=under;
        }
        done[i]=1;front.push_back(int(i));
    }
    for(size_t n=0;n<front.size();n++){
        const int i=front[n],x=i%W;
        auto grow=[&](int j){if(owner[j]>=0&&!done[j])done[j]=1,ground.pixel[j]=ground.pixel[i],front.push_back(j);};
        if(x)grow(i-1);
        if(x<W-1)grow(i+1);
        if(i>=W)grow(i-W);
        if(i+W<W*H)grow(i+W);
    }
    for(size_t i=0;i<owner.size();i++)if(owner[i]>=0&&!done[i])ground.pixel[i]=most;

    // Loose ink beside something that was lifted belonged to it: a twig, a wire.
    std::vector<int> bit;
    std::fill(done.begin(),done.end(),uint8_t(0));
    for(int i=0;i<W*H;i++){
        if(owner[i]>=0||done[i]||!ink(art.pixel[i]))continue;
        bit.assign(1,i);done[i]=1;
        bool beside=false;int near=-1;
        for(size_t n=0;n<bit.size();n++){
            const int x=bit[n]%W,y=bit[n]/W;
            for(int v=std::max(0,y-1);v<=std::min(H-1,y+1);v++)for(int u=std::max(0,x-1);u<=std::min(W-1,x+1);u++){
                const int j=v*W+u;
                beside|=owner[j]>=0;
                if(owner[j]<0&&!ink(art.pixel[j])&&plain.count(ground.pixel[j]))near=j;
                if(owner[j]<0&&!done[j]&&ink(art.pixel[j]))done[j]=1,bit.push_back(j);
            }
        }
        if(beside&&bit.size()<30&&near>=0)for(int j:bit)ground.pixel[j]=ground.pixel[near];
    }

    // The last rows of a tree that hangs in from beyond the map would be drawn on and on outside it.
    // Only what has no color but those of the trees here is one.
    std::unordered_map<Color,int> leaf;
    for(int i=0;i<W*H;i++)if(!ink(art.pixel[i]))leaf[art.pixel[i]]+=owner[i]<0?-20:kShapes[kSpots[spots[owner[i]]].shape].kind==1;
    std::fill(done.begin(),done.end(),uint8_t(0));
    for(int i=0;i<W*H;i++){
        if(i>=W&&i<W*(H-1)&&i%W&&i%W<W-1)continue;
        if(owner[i]>=0||done[i]||plain.count(ground.pixel[i]))continue;
        bit.assign(1,i);done[i]=1;
        int near=-1,deep=0,leaves=0;bool other=false;
        for(size_t n=0;n<bit.size();n++){
            const int x=bit[n]%W,y=bit[n]/W;
            deep=std::max(deep,std::min({x,y,W-1-x,H-1-y}));
            if(const Color c=ground.pixel[bit[n]];!ink(c)){if(leaf[c]>0)++leaves;else other=true;}
            for(int v=std::max(0,y-1);v<=std::min(H-1,y+1);v++)for(int u=std::max(0,x-1);u<=std::min(W-1,x+1);u++){
                const int j=v*W+u;
                if(plain.count(ground.pixel[j]))near=j;
                else if(owner[j]<0&&!done[j])done[j]=1,bit.push_back(j);
            }
        }
        if(!other&&leaves&&deep<5&&bit.size()<70&&near>=0)for(int j:bit)ground.pixel[j]=ground.pixel[near];
    }

    std::vector<int> place(spots.size(),-1);
    for(size_t n=0;n<spots.size();n++){
        if(picture[n]<0||!pictures[picture[n]].seen)continue;
        const Spot& at=kSpots[spots[n]];const Shape& s=kShapes[at.shape];
        typename std::decay_t<decltype(stage.scenery)>::value_type out{at.x,at.y,at.y+s.h,at.y+s.eave,s.pitch,pictures[picture[n]].art};
        if(at.rows)std::fill(out.art.pixel.begin()+size_t(at.rows)*out.art.w,out.art.pixel.end(),0u);
        out.round=s.kind==4;out.kind=out.round?2:s.kind;out.stamp=picture[n]*512+at.rows;out.noShadow=s.kind==3;
        bool cut=false;
        each(at,[&](int x,int y,int u,int v){if(out.art.get(x,y)&&gone(at,x,y))out.art.put(x,y,0),cut=true;});
        if(cut)out.stamp=int(pictures.size()+n)*512+at.rows;     // no longer the picture it shares with others
        place[n]=int(stage.scenery.size());
        stage.scenery.push_back(std::move(out));
    }
    for(auto& o:owner)if(o>=0)o=place[o];
    stage.owner=std::move(owner);
}

// The shade things leave where they touch the ground, crowns leave beneath them
// and cliffs leave at their foot. 255 = open sky.
template<class StageType>
std::vector<uint8_t> contact(const StageType& stage){
    const int W=stage.original.w,H=stage.original.h;
    std::vector<float> dark(size_t(W)*H);
    auto add=[&](int x,int y,float v){if(unsigned(x)<unsigned(W)&&unsigned(y)<unsigned(H)){float& d=dark[size_t(y)*W+x];d+=v*(1-d);}};
    for(const auto& s:stage.scenery){
        if(s.noShadow||s.art.w<3)continue;
        for(int x=0;x<s.art.w;x++){
            int y=s.art.h-1;
            while(y>=0&&!s.art.get(x,y))--y;
            if(y<s.art.h-7||y<0)continue;
            for(int d=-7;d<=5;d++)add(s.left+x,s.top+y+d,.42f*(1-std::abs(d)/(d<0?8.f:6.f)));
        }
        if(s.kind==1){
            const float rx=s.art.w*.52f,rz=s.art.w*.30f,cx=s.left+s.art.w*.5f,cz=float(s.foot)-3;
            for(int y=int(cz-rz);y<=cz+rz;y++)for(int x=int(cx-rx);x<=cx+rx;x++){
                const float d=(x-cx)*(x-cx)/(rx*rx)+(y-cz)*(y-cz)/(rz*rz);
                if(d<1)add(x,y,.30f*(1-d));
            }
        }
    }
    const auto& solid=stage.heights.solid;
    if(solid.size()==dark.size())for(int x=0;x<W;x++)for(int y=1,run=0;y<H;y++){
        if(solid[size_t(y-1)*W+x]==1)++run;
        else run=0;
        if(run>=14&&solid[size_t(y)*W+x]==0)
            for(int d=0;d<12&&y+d<H&&solid[size_t(y+d)*W+x]==0;d++)add(x,y+d,std::min(.42f,run*.007f)*(1-d/12.f));
    }
    // Two small box blurs take the pixel steps out.
    std::vector<float> was(dark.size());
    for(int pass=0;pass<4;pass++){
        was.swap(dark);
        const int dx=pass&1?0:1,dy=1-dx;
        parallel::rows(H,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<W;x++){
            float sum=0;
            for(int d=-2;d<=2;d++)sum+=was[size_t(std::clamp(y+d*dy,0,H-1))*W+std::clamp(x+d*dx,0,W-1)];
            dark[size_t(y)*W+x]=sum*.2f;
        }});
    }
    std::vector<uint8_t> out(dark.size());
    for(size_t i=0;i<out.size();i++)out[i]=uint8_t(255*(1-std::min(.8f,dark[i])));
    return out;
}
}
