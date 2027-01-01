// shot <rom> <outdir, or - for times only> <3d:0|1> id[:x:y] ...
#define SDL_MAIN_HANDLED
#include "gpu3d.hpp"
#include <chrono>
#include <cstring>
#include <fstream>
#include <iterator>
static void bmp(const std::string& path,const Image& m){
    int row=(m.w*3+3)&~3,sz=row*m.h;std::vector<uint8_t> b(54+sz);
    auto p=[&](int o,uint32_t v,int n){std::memcpy(&b[o],&v,n);};
    b[0]='B';b[1]='M';p(2,54+sz,4);p(10,54,4);p(14,40,4);p(18,m.w,4);p(22,m.h,4);p(26,1,2);p(28,24,2);p(34,sz,4);
    for(int y=0;y<m.h;y++)for(int x=0;x<m.w;x++){Color c=m.pixel[y*m.w+x];std::memcpy(&b[54+(m.h-1-y)*row+x*3],&c,3);}
    std::ofstream(path,std::ios::binary).write((char*)b.data(),b.size());
}
int main(int c,char** v){
    SDL_SetMainReady();
    std::ifstream in(v[1],std::ios::binary);std::vector<uint8_t> rom((std::istreambuf_iterator<char>(in)),{});
    Cartridge cart(rom.data(),rom.size());
    gpu3d::Renderer gpu;
    Scene s;s.res=std::getenv("RES")?std::atoi(std::getenv("RES")):2;s.width=960*s.res;s.height=540*s.res;s.frame=Image(s.width,s.height);
    if(v[3][0]!='0')s.paint3d=[&](Scene& q,float t){return gpu.draw(q,t);};
    auto hero=cart.character(1,0,-1);
    for(int a=4;a<c;a++){
        int id=0,x=-1,y=-1;std::sscanf(v[a],"%d:%d:%d",&id,&x,&y);
        auto f=cart.field(id);
        auto t0=std::chrono::steady_clock::now();s.stage.build(id,f,s.light);
        double build=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t0).count();
        s.left=x<0?(f.base.w-240)/2:x-120;s.top=y<0?(f.base.h-160)/2:y-80;
        s.actors.clear();
        Surface p{s.left+120-32,s.top+80-34,s.top+80+14,0,1.f,hero,true};
        int x0=64,x1=0,y0=64,y1=0;
        for(int j=0;j<64;j++)for(int i=0;i<64;i++)if(p.art.get(i,j)){x0=std::min(x0,i);x1=std::max(x1,i+1);y0=std::min(y0,j);y1=std::max(y1,j+1);}
        if(x1>x0){Image cut(x1-x0,y1-y0);for(int j=y0;j<y1;j++)for(int i=x0;i<x1;i++)cut.put(i-x0,j-y0,p.art.get(i,j));p.left+=x0;p.top+=y0;p.foot=p.top+cut.h;p.art=cut;s.actors.push_back(p);}
        s.drawField(1.f);
        double best=1e9;
        for(int k=0;k<4;k++){auto t=std::chrono::steady_clock::now();s.drawField(1.f+k/60.f);best=std::min(best,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count());}
        if(v[2][0]!='-'){Image o(384,240);for(int j=0;j<240;j++)for(int i=0;i<384;i++){Color k=s.stage.original.get(s.left+i-72,s.top+j-40);o.put(i,j,k?k:s.stage.empty);}
        for(auto& q:s.actors)for(int j=0;j<q.art.h;j++)for(int i=0;i<q.art.w;i++)if(Color k=q.art.get(i,j))o.put(q.left+i-s.left+72,q.top+j-s.top+40,k);
        bmp(std::string(v[2])+"/o"+std::to_string(id)+".bmp",o);}
        if(v[2][0]!='-')bmp(std::string(v[2])+"/m"+std::to_string(id)+".bmp",s.frame);
        std::printf("m%d build=%.0fms frame=%.1fms props=%d\n",id,build,best,int(s.stage.scenery.size()));std::fflush(stdout);
    }
}
