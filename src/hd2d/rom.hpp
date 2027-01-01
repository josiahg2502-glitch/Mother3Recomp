#pragma once
// A read-only decoder for the English v1.3 cartridge. All graphics stay in memory.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>
#include <string>
#include <utility>

using Color = std::uint32_t;
using Bytes = std::vector<std::uint8_t>;
using std::size_t;
struct Image {
    int w,h;
    std::vector<Color> pixel;
    Image(int w=0,int h=0):w(w),h(h),pixel(size_t(w)*h){}
    Color get(int x,int y) const{
        return unsigned(x)<unsigned(w)&&unsigned(y)<unsigned(h)?pixel[y*w+x]:0;
    }
    void put(int x,int y,Color c){
        if(unsigned(x)<unsigned(w)&&unsigned(y)<unsigned(h))pixel[y*w+x]=c;
    }
};
// The map as the game holds it in RAM, after story events have edited it.
struct LiveMap {
    std::array<Bytes,3> cells;
    std::array<Color,256> palette{};
    std::array<Color,256> goal{};      // what it is once a fade is over
    // The cartridge leaves some colors black that the story fills in, like the clothes on the line by
    // the fire. A flash lifts all black alike, but these differ from each other.
    static std::array<bool,256> filled(const std::array<Color,256>& stored,const std::array<unsigned,256>& usage,const std::array<Color,256>& now){
        std::array<bool,256> out{};
        for(int bank=0;bank<256;bank+=16){
            int first=0;bool several=false;
            for(int i=bank+1;i<bank+16;i++){
                if(!usage[i]||stored[i]!=0xff000000u||std::max({now[i]>>16&255,now[i]>>8&255,now[i]&255})<80)continue;
                if(!first)first=i;
                for(int s:{0,8,16})several|=std::abs(int(now[i]>>s&255)-int(now[first]>>s&255))>40;
                out[i]=true;
            }
            if(!several)std::fill_n(&out[bank],16,false);
        }
        // Or it swaps a few for quite others: blue becomes orange. Where all the land does so, it is a mood.
        double all=1,turned=0;std::array<bool,256> swapped{};
        const auto warm=[](Color c){return int(c>>16&255)-int(c&255);};
        for(int i=1;i<256;i++)if(i%16&&usage[i]){
            all+=usage[i];
            if(warm(stored[i])<-60&&warm(now[i])>120)swapped[i]=true,turned+=usage[i];
        }
        if(turned<.05*all)for(int i=0;i<256;i++)out[i]=out[i]||swapped[i];
        return out;
    }
    bool repaint=false; // take the colors below instead of the cartridge's
    bool veil=false;   // layer 0 is blended over the scene, not part of it
    // One and the same cell all over: a cover the game fades in, not scenery.
    static bool cover(const Bytes& layer){
        for(size_t i=2;i<layer.size();i++)if(layer[i]!=layer[i&1])return false;
        return !layer.empty();
    }
    static std::uint64_t key(const std::array<Bytes,3>& cells,bool veil){
        std::uint64_t h=14695981039346656037ull;
        for(const auto& layer:cells){
            for(auto b:layer)h=(h^b)*1099511628211ull;
            h=(h^layer.size())*1099511628211ull;
        }
        return h^std::uint64_t(veil);
    }
};
struct FieldData {
    int columns,rows;
    Image base,front;
    std::vector<unsigned> attr,tiles;
    // The cartridge palette and how many texels use each entry.
    std::array<Color,256> palette{};
    std::array<Color,256> daytime{};       // the same, whatever the running game makes of it
    std::array<unsigned,256> usage{};
    // Entries of one color may part at night, a red roof and a red flower. In these colors each has its
    // own, a single step beside the other, so that the mood can tell them; the layers are drawn in them too.
    std::array<Color,256> tones{};
    Image baseTones,frontTones;            // empty where no two entries share a color
    Image veil;                // layer 0 when it is an effect over the scene
    std::uint64_t key=0;       // LiveMap::key of the cells drawn here
    std::vector<uint8_t> moved;// cells the running game has changed since the cartridge
    FieldData(int x,int y):columns(x),rows(y),base(x*16,y*16),front(x*16,y*16),attr(x*y),tiles(x*y){}
};

// Three scenes seen from the side, painted in layers that loop and scroll each at
// its own pace: the sunflower field, the sky over it, and the night ride in the rain.
// Pages rather than places: two patterns that slide over each other behind a text, and a map on paper.
inline bool page(int id){return id==203||id==215||id==216||id==219;}
inline bool sideOn(int id){return id==68||id==69||id==204||page(id);}

// Layer 0 as the game first shows each map: most maps carry one that stays hidden,
// for some it is scenery and for some glass or mist blended over the rest.
enum class Top{hidden,solid,glass};
inline Top topLayer(int id){
    static constexpr int solid[]={49,53,67,91,95,97,109,175,176,181,182,187,188,189,193,194,195,201,235,236,237,
        257,258,260,261,262,342,407,428,429,441,445,446,447,461,644,701,804,806,807,809,866,867,868,869,870,871,872,
        873,876,877,879,895,898};
    static constexpr int glass[]={12,42,81,92,101,130,141,161,170,173,185,214,224,233,245,246,247,248,253,268,340,341,
        455,458,462,463,464,475,639};
    for(int i:solid)if(i==id)return Top::solid;
    for(int i:glass)if(i==id)return Top::glass;
    return sideOn(id)?Top::glass:Top::hidden;
}

class Cartridge {
    Bytes bytes;
    static unsigned word(const Bytes& b,size_t p){return b.at(p)|(unsigned(b.at(p+1))<<8);}
    unsigned read(size_t p) const {return word(bytes,p)|(word(bytes,p+2)<<16);}
    size_t entry(size_t table,unsigned id) const{
        if(id>=read(table))return 0;
        unsigned value=read(table+4*(id+1));
        return value?table+value:0;
    }
    Bytes unpack(size_t table,int id) const{
        const size_t p=entry(table,id);
        return p?inflate(p):Bytes{};
    }
    Bytes inflate(size_t p) const{
        auto header=read(p);
        const size_t size=header>>8;
        if((header&255)!=16||size>0x10000)throw std::runtime_error("Bad field data");
        p+=4;
        Bytes out;out.reserve(size);
        while(out.size()<size){
            const auto mask=bytes.at(p++);
            for(int bit=128;bit&&out.size()<size;bit>>=1){
                if(!(mask&bit))out.push_back(bytes.at(p++));
                else{
                    unsigned token=bytes.at(p)*256+bytes.at(p+1);
                    p+=2;
                    size_t back=1+(token&4095);
                    for(unsigned n=3+(token>>12);n&&out.size()<size;n--)
                        out.push_back(out.at(out.size()-back));
                }
            }
        }
        return out;
    }
    using Palette=std::array<Color,16>;
    Palette colors(size_t pos) const{
        Palette pal{};
        auto expand=[](unsigned ch){return (ch&31)*255/31;};
        for(int i=1;i<16;i++){
            unsigned c=word(bytes,pos+2*i);
            pal[i]=0xff000000u|(expand(c)<<16)|(expand(c>>5)<<8)|expand(c>>10);
        }
        return pal;
    }
    static int cellsWide(unsigned control){return 16*((control&7)+1);}
    static int cellsHigh(unsigned control){return 16*(((control>>3)&7)+1);}
    static void draw8(Image& dest,const Bytes& data,size_t start,int x,int y,
                      const Palette& pal,bool flipX,bool flipY){
        for(int j=0;j<8;j++)for(int i=0;i<8;i++){
            int n=(data.at(start+j*4+i/2)>>((i&1)*4))&15;
            if(n)dest.put(x+(flipX?7-i:i),y+(flipY?7-j:j),pal[n]);
        }
    }
public:
    const Bytes& data() const {return bytes;}
    // The host has already checked the source hash. Keep one immutable
    // copy because runtime patches may subsequently modify the bus ROM.
    Cartridge(const uint8_t* rom,size_t size):bytes(rom,rom+size){}
    // The key of a map as it is stored, to tell whether the game has changed it.
    std::array<Bytes,3> stored(int id) const{
        std::array<Bytes,3> cells;
        for(int i=0;i<3;i++)cells[i]=unpack(0xf9003c,3*id+i);
        if(topLayer(id)==Top::hidden||LiveMap::cover(cells[0]))cells[0].clear();
        return cells;
    }
    // Draws single cells of a map, for the few that never stand still.
    class Painter {
        const Cartridge* from=nullptr;
        std::array<Bytes,12> art;
        Bytes spec;
        std::array<int,3> wide{},high{};
    public:
        int id=-1;
        void open(const Cartridge& cart,int map){
            from=&cart;id=map;
            for(int l=0;l<3;l++){
                const unsigned control=cart.bytes.at(0xd2e1e4+28*map+16+4*l);
                wide[l]=cellsWide(control);high[l]=cellsHigh(control);
            }
            for(int i=0;i<12;i++){
                const int sheet=word(cart.bytes,0xd34f50+26*map+2*i);
                art[i]=sheet<3000?cart.unpack(0xd3b4e0,sheet):Bytes{};
            }
            spec=cart.unpack(0x104d9cc,map);
        }
        int across(int layer)const{return wide[layer];}
        // All layers at one place, in the colors given.
        Image cell(const std::array<Bytes,3>& cells,int x,int y,bool veil,const std::array<Color,256>& colors)const{
            Image out(16,16);
            for(int l=2;l>=(veil?1:0);l--){
                if(cells[l].size()!=size_t(2*wide[l]*high[l]))continue;
                if(l<2&&(x>=wide[l]||y>=high[l]))continue;
                const unsigned code=word(cells[l],2*(size_t(y%high[l])*wide[l]+x%wide[l])),index=code&1023;
                if(index>=768||art[index/64].empty()||spec.size()<index*8+8)continue;
                const bool fx=code&0x4000,fy=code&0x8000;
                Palette pal;std::copy_n(&colors[(code>>10&15)*16],16,pal.begin());
                for(int k=0;k<4;k++)if(spec[index*8+2]&(1<<k)){
                    const unsigned q=spec[index*8+4+k];
                    draw8(out,art[index/64],32*(q&63),8*((k&1)^fx),8*((k>>1)^fy),pal,fx!=bool(q&64),fy!=bool(q&128));
                }
            }
            return out;
        }
    };
    std::uint64_t key(int id) const{
        const auto cells=stored(id);
        return LiveMap::key(cells,cells[0].size()&&topLayer(id)==Top::glass);
    }
    static inline bool parted=true;            // off only to compare
    static bool part_ways(FieldData& map,std::array<Palette,16>& pal){
        if(!parted)return false;
        bool any=false;
        std::vector<int> order;
        for(int i=1;i<256;i++)if(i%16&&map.usage[i]&&map.tones[i])order.push_back(i);
        // The one seen most keeps the color.
        std::stable_sort(order.begin(),order.end(),[&](int a,int b){return map.usage[a]>map.usage[b];});
        const auto cell=[](Color c){return (c>>19&31)<<10|(c>>11&31)<<5|(c>>3&31);};
        std::vector<uint8_t> taken(32768);
        for(int i:order)taken[cell(map.tones[i])]=1;
        std::vector<uint8_t> met(32768);
        for(int i:order){
            const Color c=map.tones[i];
            const int r=int(c>>19&31),g=int(c>>11&31),b=int(c>>3&31);
            if(!std::exchange(met[cell(c)],1)||std::max({r,g,b})<9)continue;      // ink is ink
            for(auto [x,y,z]:{std::array{0,0,-1},{0,0,1},{-1,0,0},{1,0,0},{-1,0,-1},{1,0,1},{0,-1,0},{0,1,0}}){
                const int R=r+x,G=g+y,B=b+z;
                if(std::min({R,G,B})<0||std::max({R,G,B})>31||taken[R<<10|G<<5|B])continue;
                taken[R<<10|G<<5|B]=met[R<<10|G<<5|B]=1;
                const auto wide=[](int v){return Color(v<<3|v>>2);};
                pal[i/16][i%16]=map.tones[i]=0xff000000u|wide(R)<<16|wide(G)<<8|wide(B);
                any=true;
                break;
            }
        }
        return any;
    }
    FieldData field(int id,int expectedColumns=0,const LiveMap* live=nullptr) const{
        if(unsigned(id)>=1000)throw std::runtime_error("Invalid field number");
        // Each 28-byte map header describes all three layers. The ground
        // control byte is also exposed in RAM at 0x02005c24 during play.
        const size_t header=0xd2e1e4+28*id;
        unsigned control=bytes.at(header+24),middle=bytes.at(header+20),top=bytes.at(header+16);
        int columns=cellsWide(control),rows=cellsHigh(control);
        std::array<Bytes,3> cells;
        for(int i=0;i<3;i++)cells[i]=unpack(0xf9003c,3*id+i);
        if(topLayer(id)==Top::hidden)cells[0].clear();
        const auto stored=cells;
        if(live)cells=live->cells;
        else if(LiveMap::cover(cells[0]))cells[0].clear();
        // A few grounds are a small loop (water) under larger scenery.
        const int gw=columns,gh=rows;
        if(cells[1].size()==size_t(2*cellsWide(middle)*cellsHigh(middle))){
            columns=std::max(columns,cellsWide(middle));rows=std::max(rows,cellsHigh(middle));
        }
        if(expectedColumns&&expectedColumns!=columns)throw std::runtime_error("Field width mismatch");
        const size_t record=0xd34f50+26*id;
        std::array<Bytes,12> art;
        for(int i=0;i<12;i++){
            int sheet=word(bytes,record+2*i);
            if(sheet<3000)art[i]=unpack(0xd3b4e0,sheet);
        }
        auto spec=unpack(0x104d9cc,id);
        std::array<Palette,16> pal;
        std::array<Color,256> daytime{};
        auto po=entry(0xf3c344,word(bytes,record+24));
        for(unsigned i=0;i<pal.size();i++){
            pal[i]=colors(po+i*32);
            std::copy_n(pal[i].begin(),16,&daytime[i*16]);
            if(live&&live->repaint)std::copy_n(&live->palette[i*16],16,pal[i].begin());
        }
        if(!po||spec.empty()||cells[2].size()!=size_t(2*gw*gh))
            throw std::runtime_error("Unsupported map geometry");
        FieldData map(columns,rows);
        map.daytime=daytime;
        for(int i=0;i<256;i++)map.palette[i]=map.tones[i]=pal[i/16][i%16];
        const bool veil=live?live->veil:cells[0].size()&&topLayer(id)==Top::glass;
        map.key=LiveMap::key(cells,veil);
        if(veil&&cells[0].size()==size_t(2*cellsWide(top)*cellsHigh(top)))
            map.veil=Image(16*cellsWide(top),16*cellsHigh(top));
        if(live)for(int i=0;i<3;i++)if((cells[i].size()==stored[i].size()||cells[i].empty())&&stored[i].size()==map.attr.size()*2)
            for(size_t k=0;k<map.attr.size();k++){
                // A layer the game does not show takes along all it draws.
                const unsigned was=word(stored[i],2*k);
                if(cells[i].empty()?(was&1023)>=768||!(word(spec,(was&1023)*8+2)&15):word(cells[i],2*k)==was)continue;
                map.moved.resize(map.attr.size());map.moved[k]=1;
            }
        std::array<unsigned,256> smoke{};
        auto tones=pal;
        for(bool drawn:{false,true}){
            for(int layer=2;layer>=0;layer--){
                const bool over=layer==0&&map.veil.w;
                if(layer==0&&veil&&!over)continue;
                int lw=layer==2?gw:over?map.veil.w/16:columns,lh=layer==2?gh:over?map.veil.h/16:rows;
                // The middle layer may be smaller than the ground: a cabin under an open sky.
                const bool part=layer==1&&cells[1].size()!=size_t(2*lw*lh);
                if(part)lw=cellsWide(middle),lh=cellsHigh(middle);
                if(cells[layer].size()!=size_t(2*lw*lh))continue;
                Image& target=over?map.veil:layer==2?map.base:map.front;
                const int across=over?lw:columns,down=over?lh:rows;
                for(size_t i=0;i<size_t(across)*down;i++){
                    if(part&&(int(i%across)>=lw||int(i/across)>=lh))continue;
                    unsigned code=word(cells[layer],2*((i/across%lh)*lw+i%across%lw)),index=code&1023;
                    if(index>=768||art[index/64].empty())continue;
                    const bool fx=code&0x4000,fy=code&0x8000;
                    size_t t=index*8;
                    if(over){}
                    else if(layer==2){map.attr[i]=word(spec,t);map.tiles[i]=index;}
                    else if(word(spec,t+2)&15){map.attr[i]|=word(spec,t)<<16;map.tiles[i]|=index<<16;}
                    for(int k=0;k<4;k++){
                        if(!(spec.at(t+2)&(1<<k)))continue;
                        unsigned q=spec.at(t+4+k);
                        int x=int(i%across)*16+8*((k&1)^fx),y=int(i/across)*16+8*((k>>1)^fy);
                        if(drawn){
                            draw8(target,art[index/64],32*(q&63),x,y,
                                  pal[(code>>10)&15],fx!=bool(q&64),fy!=bool(q&128));
                            if(Image& twin=layer==2?map.baseTones:map.frontTones;twin.w&&!over)
                                draw8(twin,art[index/64],32*(q&63),x,y,tones[(code>>10)&15],fx!=bool(q&64),fy!=bool(q&128));
                            continue;
                        }
                        for(int b=0;b<32;b++){
                            unsigned two=art[index/64].at(32*(q&63)+b),bank=((code>>10)&15)*16;
                            auto& usage=over?smoke:map.usage;
                            usage[bank+(two&15)]++;usage[bank+(two>>4)]++;
                        }
                    }
                }
            }
            if(!drawn&&live&&!live->repaint){
                const auto late=LiveMap::filled(map.palette,map.usage,live->goal);
                // Widened as colors() does it, or two equal ones would not pass for equal.
                const auto wide=[&](int i,int s){return Color((live->goal[i]>>s+3&31)*255/31)<<s;};
                for(int i=0;i<256;i++)if(late[i])pal[i/16][i%16]=tones[i/16][i%16]=map.palette[i]=map.tones[i]=map.daytime[i]=0xff000000u|wide(i,16)|wide(i,8)|wide(i,0);
            }
            // A map in the colors of the moment has no mood to follow.
            if(!drawn&&!sideOn(id)&&!(live&&live->repaint)&&part_ways(map,tones))map.baseTones=map.frontTones=Image(map.base.w,map.base.h);
        }
        // Smoke has colors of its own, which change with the mood as well. They weigh little.
        for(int i=0;i<256;i++)if(!map.usage[i])map.usage[i]=smoke[i]/8;
        return map;
    }
    Image character(unsigned id,int direction,int step) const{
        const size_t info=entry(0x1a442a4,id);
        const size_t anim=info+read(info+4);
        size_t seq=anim+4;
        for(int j=0;j<direction+(step<0?0:8);j++)seq+=2+word(bytes,seq)*2;
        int count=word(bytes,seq);
        const size_t rec=0x1433d88+id*12;
        return pose(id,count?bytes.at(seq+2+2*(std::max(step,0)%count)):direction,(bytes.at(rec+5)|bytes.at(rec+6))&128?bytes.at(rec+1)&15:-1);
    }
    // One of all the pictures of somebody, in their own colors or in one of the shared sets of them.
    Image pose(unsigned id,int frame,int shared=-1) const{
        const size_t gfx=entry(0x14383e4,id),info=entry(0x1a442a4,id);
        size_t po=shared<0?entry(0x1a41548,id):0;
        if(!po)po=entry(0x1a41548,0)+32*(shared<0?bytes.at(0x1433d88+id*12+1)&15:shared);
        const auto pal=colors(po);
        const size_t anim=info+read(info+4);
        size_t p=info+8;
        while(frame-->0 && p<anim)p+=4+4*word(bytes,p+2);
        if(p>=anim||!gfx)throw std::runtime_error("Missing animation");
        int parts=word(bytes,p+2);
        Image img(64,64);
        for(int k=0;k<parts;k++){
            p+=4;
            int x=32+int8_t(bytes.at(p+1)),y=48+int8_t(bytes.at(p));
            unsigned flags=bytes.at(p+3);
            const int dims[][2]={{1,1},{2,2},{4,4},{8,8},{2,1},{4,1},{4,2},{8,4},{1,2},{1,4},{2,4},{4,8}};
            if(flags>=192)continue;
            auto [w,h]=dims[flags>>4];
            bool fx=flags&4,fy=flags&8;
            unsigned tile=word(bytes,p+2)&1023;
            for(int v=0;v<h;v++)for(int u=0;u<w;u++)
                draw8(img,bytes,gfx+32*(tile+v*w+u),x+8*(fx?w-1-u:u),y+8*(fy?h-1-v:v),pal,fx,fy);
        }
        return img;
    }
    // A foe as a fight shows it from the front. Their pictures, colors and how the parts lie are in one pack.
    Image foe(unsigned id) const{
        constexpr size_t pack=0x1c90960;
        const auto part=[&](unsigned n){return pack+read(pack+8+8*n);};
        const Bytes tiles=inflate(part(8+id)+12);
        const auto pal=colors(part(377+id));
        size_t p=part(676+id);
        p+=word(bytes,p+8);
        Image img(256,256);
        for(int k=word(bytes,p+2);k--;){
            const unsigned a=word(bytes,p+4+8*k),b=word(bytes,p+6+8*k),c=word(bytes,p+8+8*k);
            constexpr int dims[][2]={{1,1},{2,2},{4,4},{8,8},{2,1},{4,1},{4,2},{8,4},{1,2},{1,4},{2,4},{4,8}};
            if(a>>14==3)continue;
            const auto [w,h]=dims[(a>>14)*4+(b>>14)];
            const bool fx=b>>12&1,fy=b>>13&1;
            const int x=128+int((b&511)^256)-256,y=128+int8_t(a&255);
            for(int v=0;v<h;v++)for(int u=0;u<w;u++)
                if(const size_t t=32*((c&1023)+v*w+u);t+32<=tiles.size())draw8(img,tiles,t,x+8*(fx?w-1-u:u),y+8*(fy?h-1-v:v),pal,fx,fy);
        }
        return img;
    }
};
