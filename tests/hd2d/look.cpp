// look <rom> <out.bin> <first> <count>: four poses of each character, plain and in full
// color, 64x64 BGRA each, for a side by side sheet.
#include "sprite32.hpp"
#include <fstream>
#include <iterator>
int main(int,char** v){
    std::ifstream in(v[1],std::ios::binary);std::vector<uint8_t> rom((std::istreambuf_iterator<char>(in)),{});
    Cartridge cart(rom.data(),rom.size());std::ofstream o(v[2],std::ios::binary);
    for(int id=std::atoi(v[3]),end=id+std::atoi(v[4]);id<end;id++)for(int d=0;d<8;d+=2){
        Image a(64,64);
        try{const Image b=cart.character(id,d,-1);for(int y=0;y<64;y++)for(int x=0;x<64;x++)a.put(x,y,b.get(x,y));}catch(...){}
        const Image b=sprite32::shade(a);
        for(const Image* i:{static_cast<const Image*>(&a),&b})o.write(reinterpret_cast<const char*>(i->pixel.data()),64*64*4);
    }
}
