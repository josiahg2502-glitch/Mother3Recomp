#pragma once
// Gives an outdoor map gentle relief: collision shows which floors are cut off
// from each other, and so which lies higher. Depth = y + height keeps every
// texel where the original draws it.
#include "rom.hpp"
#include "parallel.hpp"
#include "hd2d.hpp"
#include <queue>
#include <unordered_map>

namespace terrain3d {

struct Heights {
    int w=0,h=0;
    std::vector<float> up;       // height in texels
    std::vector<uint8_t> solid;  // 0 floor, 1 solid, 2 nothing
    float at(int x,int y)const{
        if(!w)return 0;
        return up[size_t(std::clamp(y,0,h-1))*w+std::clamp(x,0,w-1)];
    }
};

// One soft surface: no step may fold or tear what is painted across it.
inline void soften(Heights& out){
    const int w=out.w,h=out.h;
    auto& up=out.up;
    std::vector<float> was(up.size());
    for(int pass=0;pass<6;pass++){
        was.swap(up);
        const int dx=pass&1?0:1,dy=pass&1?1:0;
        parallel::rows(h,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<w;x++){
            float sum=0;
            for(int d=-12;d<=12;d++)sum+=was[size_t(std::clamp(y+d*dy,0,h-1))*w+std::clamp(x+d*dx,0,w-1)];
            up[size_t(y)*w+x]=sum/25;
        }});
    }
}

// Rooms are drawn with the same darks that fill the space outside them.
// Only a sizable block of the map's main dark is empty space; the rest is ink
// or a dark wall.
inline std::vector<uint8_t> voids(const Image& art){
    const int w=art.w,h=art.h;
    std::vector<uint8_t> hollow(size_t(w)*h);
    constexpr int B=12;
    std::vector<int> sum(size_t(w+1)*(h+1));
    std::unordered_map<Color,int> count;
    Color main=0;int most=0;
    for(Color p:art.pixel)if(p&&autostage::isRoomVoidColor(p)&&++count[p]>most){most=count[p];main=p;}
    // Two all but equal darks can fill the space; only blocks may mix them.
    auto near=[&](Color p){for(int s:{0,8,16})if(std::abs(int(p>>s&255)-int(main>>s&255))>4)return false;return true;};
    auto dark=[&](int x,int y){Color p=art.pixel[size_t(y)*w+x];return !p||near(p);};
    for(int y=0;y<h;y++)for(int x=0;x<w;x++)sum[size_t(y+1)*(w+1)+x+1]=dark(x,y)+sum[size_t(y)*(w+1)+x+1]+sum[size_t(y+1)*(w+1)+x]-sum[size_t(y)*(w+1)+x];
    for(int y=0;y+B<=h;y++)for(int x=0;x+B<=w;x++){
        if(sum[size_t(y+B)*(w+1)+x+B]-sum[size_t(y)*(w+1)+x+B]-sum[size_t(y+B)*(w+1)+x]+sum[size_t(y)*(w+1)+x]<B*B)continue;
        for(int j=0;j<B;j++)std::fill_n(&hollow[size_t(y+j)*w+x],B,1);
    }
    // Its corners and narrow ends belong to it as well.
    for(int step=0;step<10;step++){
        const auto was=hollow;
        for(int y=1;y<h-1;y++)for(int x=1;x<w-1;x++){
            const size_t i=size_t(y)*w+x;
            if(!was[i]&&(was[i-1]||was[i+1]||was[i-w]||was[i+w])&&dark(x,y))hollow[i]=1;
        }
    }
    return hollow;
}

inline Heights build(const Image& art,const Image& ground,const std::vector<unsigned>& attr,
                     const std::vector<uint8_t>& lifted,bool room){
    constexpr int C=16;
    Heights out;
    const int w=out.w=art.w,h=out.h=art.h,cw=w/C,ch=h/C;
    out.up.assign(size_t(w)*h,0.f);
    out.solid.assign(size_t(w)*h,0);
    auto& up=out.up;auto& kind=out.solid;
    const auto hollow=room?voids(art):std::vector<uint8_t>{};
    auto nothing=[&](size_t i){return room?hollow[i]!=0:!art.pixel[i]||!ground.pixel[i];};
    auto blocked=[&](int c,int r){unsigned a=attr[size_t(r)*cw+c];return ((a|a>>16)&1)!=0;};
    std::vector<uint8_t> cell(size_t(cw)*ch);
    for(int r=0;r<ch;r++)for(int c=0;c<cw;c++){
        int covered=0,empty=0,wet=0;
        for(int y=r*C;y<r*C+C;y+=2)for(int x=c*C;x<c*C+C;x+=2){
            covered+=lifted[size_t(y)*w+x];
            Color p=art.pixel[size_t(y)*w+x];
            wet+=hd2d::isWaterColor(p);
            empty+=nothing(size_t(y)*w+x);
        }
        // A lifted prop leaves plain ground behind.
        cell[size_t(r)*cw+c]=empty>56?2:wet>36?3:blocked(c,r)&&covered<24?1:0;
    }
    // 0 land, 1 solid, 2 nothing, 3 water: a floor nobody walks on.
    auto level0=[](int k){return k==0||k==3;};
    auto at=[&](int c,int r)->int{return unsigned(c)<unsigned(cw)&&unsigned(r)<unsigned(ch)?cell[size_t(r)*cw+c]:2;};

    // Color statistics away from the seams decide the pixels next to them.
    std::unordered_map<Color,std::array<float,2>> seen;
    float total[2]={1,1};
    for(int r=0;r<ch;r++)for(int c=0;c<cw;c++){
        int k=at(c,r);
        if(k==1||k==0){}else continue;
        if(at(c-1,r)!=k||at(c+1,r)!=k||at(c,r-1)!=k||at(c,r+1)!=k)continue;
        for(int y=r*C;y<r*C+C;y++)for(int x=c*C;x<c*C+C;x++)seen[art.pixel[size_t(y)*w+x]][k]+=1;
        total[k]+=C*C;
    }
    for(auto& [color,n]:seen){n[0]/=total[0];n[1]/=total[1];}
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        const size_t i=size_t(y)*w+x;
        const int c=x/C,r=y/C,k=at(c,r);
        Color p=art.pixel[i];
        int v=k;
        if(nothing(i))v=2;
        else if(lifted[i])v=0;
        else{
            if(k==3)v=1;
            if(k==2)v=at(c,r-1)==0||at(c,r+1)==0||at(c-1,r)==0||at(c+1,r)==0?0:1;
            bool seam=false;
            for(auto [a,b]:{std::pair{-1,0},{1,0},{0,-1},{0,1}})seam|=at(c+a,r+b)!=k;
            auto it=seen.find(p);
            if(it!=seen.end()&&total[0]>300){
                float f=it->second[0],s=it->second[1];
                // Outdoors a common ground color is ground wherever it shows.
                if(v==1&&f>.004f&&(f>(seam?1.2f:2.5f)*s||(!room&&f>.02f)))v=3;
                else if(seam&&v==0&&s>.004f&&s>4*f&&f<.02f)v=1;
            }
        }
        if(v==1&&hd2d::isWaterColor(p))v=0;
        kind[i]=uint8_t(v);
    }
    // Floor colors inside a solid cell are floor only where they reach a floor.
    std::vector<int> flood;
    for(int i=0;i<w*h;i++)if(kind[i]==0)flood.push_back(i);
    for(size_t n=0;n<flood.size();n++){
        int i=flood[n],x=i%w;
        auto add=[&](int j){if(kind[j]==3){kind[j]=0;flood.push_back(j);}};
        if(x)add(i-1);
        if(x<w-1)add(i+1);
        if(i>=w)add(i-w);
        if(i+w<w*h)add(i+w);
    }
    for(auto& k:kind)if(k==3)k=1;
    // Drop slivers that are only outlines or stray texels.
    for(int x=0;x<w;x++)for(int y=0;y<h;){
        int e=y;
        while(e<h&&kind[size_t(e)*w+x]==kind[size_t(y)*w+x])e++;
        if(e-y<(kind[size_t(y)*w+x]?4:7)&&y>0&&e<h&&kind[size_t(y)*w+x]<2){
            int a=kind[size_t(y-1)*w+x],b=kind[size_t(e)*w+x];
            if(a==b&&a<2)for(int j=y;j<e;j++)kind[size_t(j)*w+x]=uint8_t(a);
        }
        y=e;
    }

    if(room)return out;      // a room is one flat surface, so nothing in it can fold
    // Flowers, pebbles and grass tufts lie on the ground however solid their
    // cell is: only something of real size gets a height.
    {
        std::vector<uint8_t> done(kind.size());
        std::vector<int> blob;
        for(int start=0;start<w*h;start++){
            if(kind[start]!=1||done[start])continue;
            blob.assign(1,start);done[start]=1;
            int x0=w,x1=0,y0=h,y1=0;bool edge=false;
            for(size_t n=0;n<blob.size();n++){
                int i=blob[n],x=i%w,y=i/w;
                x0=std::min(x0,x);x1=std::max(x1,x);y0=std::min(y0,y);y1=std::max(y1,y);
                for(auto [dx,dy]:{std::pair{-1,0},{1,0},{0,-1},{0,1}}){
                    if(unsigned(x+dx)>=unsigned(w)||unsigned(y+dy)>=unsigned(h))continue;
                    int j=(y+dy)*w+x+dx;
                    edge|=kind[j]==2;
                    if(kind[j]==1&&!done[j]){done[j]=1;blob.push_back(j);}
                }
            }
            if(!edge&&x1-x0<14&&y1-y0<14&&blob.size()<110)for(int i:blob)kind[i]=0;
        }
    }

    // A wall you can only pass by a long way round (or not at all) is a cliff:
    // the floor above it lies higher. Relax every floor cell under those steps,
    // so stairs and paths turn into the slopes that join the levels.
    struct Step{int low,high;float rise;};
    std::vector<Step> steps;
    std::vector<int> dist(cell.size());
    for(int c=0;c<cw;c++)for(int r=ch-1;r>0;r--){
        if(!level0(at(c,r))||at(c,r-1)!=1)continue;
        int t=r-1;
        while(t>=0&&at(c,t)==1)t--;
        if(t<0||!level0(at(c,t)))continue;
        const int from=r*cw+c,to=t*cw+c,limit=4*(r-t)+14;
        std::fill(dist.begin(),dist.end(),-1);
        std::queue<int> q;q.push(from);dist[from]=0;
        while(!q.empty()&&dist[to]<0){
            int i=q.front();q.pop();
            if(dist[i]>=limit)break;
            int a=i%cw,b=i/cw;
            for(auto [dx,dy]:{std::pair{-1,0},{1,0},{0,-1},{0,1}})
                if(at(a+dx,b+dy)==at(a,b)&&dist[(b+dy)*cw+a+dx]<0){dist[(b+dy)*cw+a+dx]=dist[i]+1;q.push((b+dy)*cw+a+dx);}
        }
        if(dist[to]>=0)continue;
        // One row of posts or bushes divides a field without changing its level.
        if(r-t==2&&at(c,r)==0&&at(c,t)==0){steps.push_back({from,to,0});continue;}
        int foot=r*C,head=t*C+C;
        const int x=c*C+C/2;
        while(foot<h-1&&kind[size_t(foot)*w+x]==1)foot++;
        while(foot>0&&kind[size_t(foot-1)*w+x]==0)foot--;
        while(head>0&&kind[size_t(head)*w+x]==1&&kind[size_t(head-1)*w+x]==1)head--;
        while(head<h-1&&kind[size_t(head)*w+x]==0)head++;
        if(foot>head)steps.push_back({from,to,float(foot-head)});
    }
    std::vector<float> level(cell.size(),0.f);
    if(!steps.empty()){
        std::vector<std::vector<std::pair<int,float>>> pull(cell.size());
        for(auto& s:steps){pull[s.low].push_back({s.high,-s.rise});pull[s.high].push_back({s.low,s.rise});}
        for(int pass=0;pass<1600;pass++){
            float change=0;
            for(size_t n=0;n<cell.size();n++){
                size_t i=pass&1?cell.size()-1-n:n;
                if(!level0(cell[i]))continue;
                int c=int(i%cw),r=int(i/cw);
                float sum=0,weight=0;
                for(auto [dx,dy]:{std::pair{-1,0},{1,0},{0,-1},{0,1}})
                    if(at(c+dx,r+dy)==cell[i]){sum+=level[(r+dy)*cw+c+dx];weight+=1;}
                for(auto [j,d]:pull[i]){sum+=2*(level[j]+d);weight+=2;}
                if(!weight)continue;
                float v=level[i]+1.7f*(sum/weight-level[i]);
                change=std::max(change,std::abs(v-level[i]));
                level[i]=v;
            }
            if(change<.02f)break;
        }
        std::vector<float> sorted;
        for(size_t i=0;i<cell.size();i++)if(!cell[i])sorted.push_back(level[i]);
        if(!sorted.empty()){
            auto mid=sorted.begin()+sorted.size()/2;
            std::nth_element(sorted.begin(),mid,sorted.end());
            // Plateaus only need to read as higher. Full heights would bend the
            // paths between them and pull the map out of its original shape.
            const float most=28;
            for(auto& v:level)v=most*std::tanh((v-*mid)*.6f/most);
        }
    }
    auto cellLevel=[&](int x,int y){
        float fx=(x+.5f)/C-.5f,fy=(y+.5f)/C-.5f,sum=0,weight=0;
        int c=int(std::floor(fx)),r=int(std::floor(fy));
        const int self=at(x/C,y/C);
        for(int j=0;j<2;j++)for(int i=0;i<2;i++)if(at(c+i,r+j)==self){
            float k=(i?fx-c:1-fx+c)*(j?fy-r:1-fy+r)+1e-3f;
            sum+=k*level[(r+j)*cw+c+i];weight+=k;
        }
        return weight>0?sum/weight:0.f;
    };
    // Heights spread over every floor texel from the cells that have one, so a
    // ledge nobody can stand on still joins its own plateau.
    std::vector<float> flat(size_t(w)*h,1e9f);
    std::vector<int> spread;
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        const size_t i=size_t(y)*w+x;const int k=at(x/C,y/C);
        // Water lies level with its banks, so bridges across it stay straight.
        if(kind[i]==0&&k==0&&!hd2d::isWaterColor(art.pixel[i])){flat[i]=cellLevel(x,y);spread.push_back(int(i));}
    }
    for(int phase=0;phase<2;phase++){
        if(phase){spread.clear();for(int i=0;i<w*h;i++)if(flat[i]<1e8f)spread.push_back(i);}
        for(size_t n=0;n<spread.size();n++){
            int i=spread[n],x=i%w;
            auto add=[&](int j){
                if(flat[j]>1e8f&&(phase||(kind[j]==0&&hd2d::isWaterColor(art.pixel[j])==hd2d::isWaterColor(art.pixel[i])))){flat[j]=flat[i];spread.push_back(j);}
            };
            if(x)add(i-1);
            if(x<w-1)add(i+1);
            if(i>=w)add(i-w);
            if(i+w<w*h)add(i+w);
        }
    }
    auto floorAt=[&](int x,int y){float v=flat[size_t(y)*w+x];return v>1e8f?0.f:v;};
    // Solid runs join the floor below them to the floor above. The art already
    // draws the cliff; the ground only has to rise under it.
    parallel::rows(w,[&](int from,int to){for(int x=from;x<to;x++)for(int y=h-1;y>=0;){
        if(kind[size_t(y)*w+x]!=1){up[size_t(y)*w+x]=kind[size_t(y)*w+x]?0.f:floorAt(x,y);y--;continue;}
        int t=y;
        while(t>=0&&kind[size_t(t)*w+x]==1)t--;
        const bool below=y+1<h&&kind[size_t(y+1)*w+x]==0,above=t>=0&&kind[size_t(t)*w+x]==0;
        const float near=floorAt(x,y),low=below?floorAt(x,y+1):above?floorAt(x,t):near,high=above?floorAt(x,t):low;
        for(int v=y;v>t;v--)up[size_t(v)*w+x]=low+(high-low)*float(y+1-v)/float(y-t+1);
        y=t;
    }});
    soften(out);
    return out;
}
}
