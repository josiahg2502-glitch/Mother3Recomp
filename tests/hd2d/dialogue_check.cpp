// Every map must keep its HD view under a conversation, and stay native for
// menus and finished fades. Usage: dialogue_check <rom> [sheet.bmp]
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include "scene.hpp"

static void bmp(const char* path,const Image& m){
    int row=(m.w*3+3)&~3,sz=row*m.h;std::vector<uint8_t> b(54+sz);
    auto p=[&](int o,uint32_t v,int n){std::memcpy(&b[o],&v,n);};
    b[0]='B';b[1]='M';p(2,54+sz,4);p(10,54,4);p(14,40,4);p(18,m.w,4);p(22,m.h,4);p(26,1,2);p(28,24,2);p(34,sz,4);
    for(int y=0;y<m.h;y++)for(int x=0;x<m.w;x++){Color c=m.pixel[y*m.w+x];std::memcpy(&b[54+(m.h-1-y)*row+x*3],&c,3);}
    std::ofstream(path,std::ios::binary).write((char*)b.data(),b.size());
}
int main(int argc,char** argv){
    if(argc<2)return 2;
    std::ifstream in(argv[1],std::ios::binary);
    std::vector<uint8_t> rom((std::istreambuf_iterator<char>(in)),{});
    Cartridge cart(rom.data(),rom.size());
    std::vector<uint8_t> ram(0x40000),io(0x400),pal(0x400),vid(0x18000),oam(0x400);
    auto w16=[](std::vector<uint8_t>& v,int o,unsigned x){v[o]=x;v[o+1]=x>>8;};
    for(int i=0;i<128;i++)w16(oam,i*8,0x200);
    w16(ram,0x9c88,0x9c8c);w16(ram,0x9c8a,0x0200);
    FieldFrame f;f.ram={ram.data(),ram.size()};f.io={io.data(),io.size()};f.pal={pal.data(),pal.size()};
    f.video={vid.data(),vid.size()};f.objects={oam.data(),oam.size()};
    const int show[]={1,2,31,71,49,131,110,255,68};
    Image sheet(480*3,270*3);
    int maps=0,open=0,talk=0,pan=0,lead=0,menu=0,fade=0,moved=0;double worst=0;int worstId=0;
    int lostHD=0;
    for(int id=1;id<1000;id++){
        FieldData fd{1,1};
        try{fd=cart.field(id);}catch(const std::exception&){continue;}
        if(fd.base.w<240||fd.base.h<160)continue;
        Scene s;
        try{s.stage.build(id,fd,s.light);}catch(const std::exception&){continue;}
        maps++;
        int L=(fd.base.w-240)/2,T=(fd.base.h-160)/2;
        w16(ram,0xc3ac,id);w16(ram,0x1004,L);w16(ram,0x1006,T);
        ram[0x5c24]=(fd.base.w/256-1)|((fd.base.h/256-1)<<3);
        Image field(240,160);
        for(int y=0;y<160;y++)for(int x=0;x<240;x++)field.put(x,y,s.stage.original.get(L+x,T+y)|0xff000000u);
        auto go=[&](unsigned display){
            w16(io,0,display);auto t=std::chrono::steady_clock::now();bool ok=s.render(cart,f,1.f);
            double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();
            if(ok&&ms>worst){worst=ms;worstId=id;}return ok;};
        auto person=[&](Image& m){for(int y=0;y<24;y++)for(int x=0;x<14;x++)m.put(113+x,70+y,y<9?0xffe8c090u:0xffd03060u);};
        f.screen=field;person(f.screen);bool plain=go(0x1e40);
        float cx=s.cx,cy=s.cy,zoom=s.zoom;
        open+=plain;
        if(!plain)std::printf("map %d: native field (%s %d)\n",id,s.why,s.whyValue);
        auto bars=[&]{for(int y=0;y<160;y++)if(y<16||y>=124)for(int x=0;x<240;x++)f.screen.put(x,y,0xff000000u);};
        bars();bool p=go(0x1f40);pan+=p;
        if(plain&&!p)std::printf("map %d: HD field lost during pan (%s %d)\n",id,s.why,s.whyValue);
        for(int r=0;r<2;r++)for(int g=0;g<26;g++)for(int y=0;y<9;y++)for(int x=0;x<5;x++)
            if((x==0||y==0||y==4)&&(g*7+r)%6)f.screen.put(12+g*8+x,129+r*14+y,0xffffffffu);
        bool t=go(0x1f40);talk+=t;
        if(t&&id!=14&&id!=21&&id!=103&&id!=141)moved+=s.cx!=cx||s.cy!=cy||s.zoom!=zoom;
        if(argc>3)std::ofstream(argv[3],std::ios::app)<<id<<"\n";
        if(plain&&!t)std::printf("map %d: HD field lost during conversation (%s %d)\n",id,s.why,s.whyValue);
        // A different map gaining HD can hide a regression in the totals.
        if(plain&&(!p||!t))++lostHD;
        for(int k=0;k<9;k++)if(show[k]==id&&t)for(int y=0;y<270;y++)for(int x=0;x<480;x++)
            sheet.put(k%3*480+x,k/3*270+y,s.frame.get(x*2,y*2));
        f.screen=field;lead+=go(0x1f40);
        f.screen=field;for(int y=8;y<100;y++)for(int x=8;x<78;x++)f.screen.put(x,y,(x+y)%9?0xff102040u:0xffffffffu);
        bool m=go(0x1f40);menu+=m;if(m)std::printf("map %d: MENU went HD\n",id);
        std::fill(f.screen.pixel.begin(),f.screen.pixel.end(),0xff000000u);
        bool b=go(0x1f40);fade+=b;if(b)std::printf("map %d: BLACK SCREEN went HD\n",id);
    }
    if(argc>2)bmp(argv[2],sheet);
    std::printf("maps=%d field=%d talk=%d pan=%d lead_in=%d menu=%d black=%d camera_moved=%d worst=%.1fms (m%d)\n",
                maps,open,talk,pan,lead,menu,fade,moved,worst,worstId);
    return !open||lostHD||menu||fade||moved;
}
