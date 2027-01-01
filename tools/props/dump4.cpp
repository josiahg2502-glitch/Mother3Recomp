// dump4 <rom> <dir>: palette index of every pixel, attributes, tiles; outdoor flag
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>
#include <string>
#include <utility>
#define class struct
#include "rom.hpp"
#undef class
#include "scene.hpp"
#include <cstdio>
#include <fstream>
#include <iterator>
int main(int,char** v){
    std::ifstream in(v[1],std::ios::binary);std::vector<uint8_t> rom((std::istreambuf_iterator<char>(in)),{});
    Cartridge cart(rom.data(),rom.size());
    for(int id=1;id<1000;id++){
        FieldData f{1,1},r{1,1};LiveMap live;Stage s;
        try{r=cart.field(id);if(r.base.w<240)continue;
            for(int i=0;i<3;i++)live.cells[i]=cart.unpack(0xf9003c,3*id+i);
            live.repaint=true;live.veil=id==12||id==248;for(int i=0;i<256;i++)live.palette[i]=0xff000000u|i;
            f=cart.field(id,0,&live);s.build(id,r,0);}catch(const std::exception&){continue;}
        FILE* o=std::fopen((std::string(v[2])+"/"+std::to_string(id)+".idx").c_str(),"wb");
        int W=f.base.w,H=f.base.h,h[4]={W,H,s.room,s.illustrated};std::fwrite(h,4,4,o);
        std::vector<uint8_t> a(size_t(W)*H),b(size_t(W)*H);
        for(size_t i=0;i<a.size();i++){a[i]=uint8_t(f.base.pixel[i]);b[i]=uint8_t(f.front.pixel[i]);if(!f.base.pixel[i])a[i]=0;if(!f.front.pixel[i])b[i]=0;}
        std::fwrite(a.data(),1,a.size(),o);std::fwrite(b.data(),1,b.size(),o);
        std::fwrite(r.palette.data(),4,256,o);std::fwrite(r.attr.data(),4,r.attr.size(),o);std::fwrite(r.tiles.data(),4,r.tiles.size(),o);std::fclose(o);
    }
}
