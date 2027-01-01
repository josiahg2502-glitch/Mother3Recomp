#pragma once
// Soft shadows for everything that stands in a room. Walls and floors repeat
// 16x16 tiles, furniture is drawn over them: what differs from the plain tile
// is an object. All objects are treated alike, so a missed texel costs a little
// shadow and never the shape of a thing.
#include "rom.hpp"
#include "parallel.hpp"
#include <algorithm>
#include <map>
#include <unordered_map>

namespace roomshade {

using Tile=std::array<Color,256>;

inline std::vector<uint8_t> objects(const Image& art,const std::vector<unsigned>& attr,const std::vector<uint8_t>& solid){
    const int w=art.w,h=art.h,cw=w/16,ch=h/16;
    auto blocked=[&](int i){unsigned a=attr[i];return ((a|a>>16)&1)!=0;};
    std::map<Tile,int> known;
    std::vector<const Tile*> tiles;
    std::vector<int> id(size_t(cw)*ch,-1);
    for(int r=0;r<ch;r++)for(int c=0;c<cw;c++){
        Tile t;bool any=false;
        for(int y=0;y<16;y++)for(int x=0;x<16;x++){
            const size_t i=size_t(r*16+y)*w+c*16+x;
            t[y*16+x]=art.pixel[i];any|=solid[i]!=2;
        }
        if(!any)continue;
        auto [it,fresh]=known.emplace(t,int(tiles.size()));
        if(fresh)tiles.push_back(&it->first);
        id[size_t(r)*cw+c]=it->second;
    }
    std::vector<int> count(tiles.size()),walked(tiles.size());
    for(size_t i=0;i<id.size();i++)if(id[i]>=0){count[id[i]]++;walked[id[i]]+=!blocked(int(i));}
    std::vector<uint8_t> mask(size_t(w)*h);
    parallel::rows(ch,[&](int from,int to){for(int r=from;r<to;r++){
        std::vector<int> row(tiles.size());
        int across=0;
        for(int c=0;c<cw;c++)if(int t=id[size_t(r)*cw+c];t>=0){row[t]++;across++;}
        // What this row of cells shows most often at each texel.
        Tile usual{};std::array<bool,256> sure{};
        for(int k=0;k<256&&across>2;k++){
            std::unordered_map<Color,int> n;
            for(int c=0;c<cw;c++)if(int t=id[size_t(r)*cw+c];t>=0)n[(*tiles[t])[k]]++;
            auto top=std::max_element(n.begin(),n.end(),[](auto& a,auto& b){return a.second<b.second;});
            usual[k]=top->first;sure[k]=top->second*10>=across*3;
        }
        for(int c=0;c<cw;c++){
            const int self=id[size_t(r)*cw+c];
            if(self<0)continue;
            std::vector<int> column(tiles.size());
            for(int j=0;j<ch;j++)if(int t=id[size_t(j)*cw+c];t>=0)column[t]++;
            auto plain=[&](int t){return (count[t]>2&&walked[t]*2>count[t])||row[t]>2||column[t]>2;};
            if(plain(self))continue;
            const Tile& here=*tiles[self];
            const Tile* best=nullptr;int most=0;
            for(int t=0;t<int(tiles.size());t++)if(plain(t)){
                int same=0;
                for(int k=0;k<256;k++)same+=(*tiles[t])[k]==here[k];
                if(same>most){most=same;best=tiles[t];}
            }
            for(int k=0;k<256;k++)
                mask[size_t(r*16+k/16)*w+c*16+k%16]=!(best&&most>19&&(*best)[k]==here[k])&&!(sure[k]&&usual[k]==here[k]);
        }
    }});
    // Drop lines and specks: they are texture.
    const auto raw=mask;
    std::fill(mask.begin(),mask.end(),0);
    for(int y=0;y+3<=h;y++)for(int x=0;x+3<=w;x++){
        bool full=true;
        for(int j=0;j<3&&full;j++)for(int i=0;i<3;i++)full&=raw[size_t(y+j)*w+x+i]!=0;
        if(full)for(int j=0;j<3;j++)std::fill_n(&mask[size_t(y+j)*w+x],3,1);
    }
    // Rugs lie flat: they throw no shadow either.
    std::vector<uint8_t> done(mask.size());
    std::vector<int> blob;
    for(int start=0;start<w*h;start++){
        if(!mask[start]||done[start])continue;
        blob.assign(1,start);done[start]=1;
        int fixed=0;
        for(size_t n=0;n<blob.size();n++){
            const int x=blob[n]%w,y=blob[n]/w;
            fixed+=blocked(y/16*cw+x/16);
            for(int j=std::max(0,y-1);j<=std::min(h-1,y+1);j++)for(int i=std::max(0,x-1);i<=std::min(w-1,x+1);i++)
                if(int k=j*w+i;mask[k]&&!done[k]){done[k]=1;blob.push_back(k);}
        }
        if(blob.size()<90||fixed*3<int(blob.size()))for(int i:blob)mask[i]=0;
    }
    return mask;
}

// Light left on each texel, 255 for all of it.
inline std::vector<uint8_t> light(const Image& art,const std::vector<unsigned>& attr,const std::vector<uint8_t>& solid){
    const int w=art.w,h=art.h;
    const auto mask=objects(art,attr,solid);
    std::vector<float> dark(mask.size()),was(mask.size());
    // To the right and a little down, like the light the artists painted with.
    for(int y=1;y<h;y++)for(int x=0;x<w;x++)for(int d=1;d<6&&x>=d;d++)
        if(mask[size_t(y-1)*w+x-d]){dark[size_t(y)*w+x]=1;break;}
    for(int pass=0;pass<4;pass++){
        was.swap(dark);
        const int step=pass&1?w:1;
        parallel::rows(h,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<w;x++){
            const int i=y*w+x;float sum=0;
            for(int d=-2;d<=2;d++)if(int j=i+d*step;j>=0&&j<w*h)sum+=was[j];
            dark[i]=sum/5;
        }});
    }
    std::vector<uint8_t> out(mask.size(),255);
    for(size_t i=0;i<out.size();i++)if(!mask[i]&&solid[i]!=2)out[i]=uint8_t(255-96*dark[i]);
    return out;
}
}
