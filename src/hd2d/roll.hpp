#pragma once
// The staff credits and the chapters' titles in clean lettering. The credits are read from the game's
// own layer, letter by letter, so that whatever it writes there is what is shown, the player's name too.
#include "leavers.hpp"
#include "sheet.hpp"

struct Roll {
    static constexpr int W=320,H=180,ox=40,oy=10;
    struct Known{uint64_t key;char c;};
    static constexpr Known letters[]={
        {0xebc0a91876d43203ull,'!'},{0xc989f3339d48209cull,'&'},{0x387c1d177f16d97dull,'('},{0x848f68559c9e5d6dull,')'},{0xeaa3711875e2154full,','},
        {0xfe4f551dafe35d27ull,'-'},{0xeaa36d1875e20e83ull,'.'},{0x703ade3f92ed18e1ull,'.'},{0xef0cbb9b34277287ull,'0'},{0xe4b3f35f997b87e7ull,'1'},
        {0x1ef3a506d21eb435ull,'2'},{0x30ce08e3fb06189dull,'3'},{0x996ea299d1f87c6bull,'4'},{0xda1630bd03396607ull,'5'},{0x2a8eeb8889c1b495ull,'6'},
        {0xe13daaf544909c27ull,'7'},{0x76a07ddb1f012b1dull,'8'},{0x51e0f19dd109d80dull,'9'},{0x10d7789db2c963c5ull,'?'},{0x1d6c206d6b15bf5dull,'A'},
        {0x26908abdd8d72a7cull,'B'},{0xe70f57cb15dad57dull,'C'},{0x69e72a7b4c9b18e4ull,'D'},{0x26b2d5bdd8f49053ull,'E'},{0x4ee2d7d49faa2853ull,'F'},
        {0x9f228dcaec5f16a5ull,'G'},{0xe72fc2dcf1cdf96dull,'H'},{0x8b72113b8ad6b367ull,'I'},{0xf21be71e9c3a84c7ull,'J'},{0x4eeeaadd2c82cd04ull,'K'},
        {0x56a31386127b4147ull,'L'},{0x7b898abc352eee5eull,'M'},{0x5f15d268eb4c4c08ull,'N'},{0xe72acfcb15f2691dull,'O'},{0x09f4ec0c6343b514ull,'P'},
        {0xc477e0533a5c143dull,'Q'},{0x09884c0c62e78654ull,'R'},{0x0e0b57a3bece07caull,'S'},{0xa6afa3200450138bull,'T'},{0xceacd42b8f2ed83dull,'U'},
        {0xa2adf7c168ee8eddull,'V'},{0x1eb52236f01235aaull,'W'},{0x14fa6c8307db1bbcull,'X'},{0x3661f1833ebbe0b3ull,'Y'},{0xfd60714f793dd2d3ull,'Z'},
        {0xa74c5e44fdde3133ull,'['},{0x6c31b7546d034353ull,']'},{0x16685cecb62787bfull,'a'},{0xa956b645cd7c8340ull,'a'},{0xa6981f625af0dd6bull,'b'},
        {0xb57e2d497435df9aull,'c'},{0x31de860b06bb9babull,'d'},{0x5832a4282ef92d95ull,'e'},{0x6bed4b7097929c82ull,'f'},{0x145cf904a5e42503ull,'g'},
        {0xe747bddcf1e282cfull,'h'},{0xeb4d471876724defull,'i'},{0x16ed1b892d87ee04ull,'j'},{0xfc7bd915796f5e2full,'k'},{0xea7b091875c01283ull,'l'},
        {0x9a73191975d7e16aull,'m'},{0xd8ad1541cb2278f3ull,'n'},{0xd8a9d341cb1fd2f6ull,'n'},{0xb5929049744730ddull,'o'},{0x406667fdec413ee3ull,'p'},
        {0xb522bf4973e87903ull,'q'},{0xd8febd41cb67ed93ull,'r'},{0xd0a19f082edd951aull,'s'},{0x35b73a1e616d3c09ull,'t'},{0x223eb16794ed209dull,'u'},
        {0xb6f89d6cd07c6e5dull,'v'},{0x9f0b632cd8cf1500ull,'w'},{0x30e96a116f9aabcdull,'x'},{0x4d7ee107de0abc9dull,'y'},{0xa80df6a3b1ffb3b7ull,'z'},
        // The heavier letters of the very last word.
        {0x94196d651b456e5full,'E'},{0x87b10eaa012dc9f7ull,'N'},{0x69e72a7b4c9b18e4ull,'D'},{0xe2714fb59e6cd1ebull,'?'},{0xe30ded4b6e231cadull,'?'},{0xa881a3784bb29623ull,'\xbf'},
        {0xbd9eed66548cbb9full,'F'},{0xbd9ef566548cc937ull,'F'},{0xbe5bd2aab0d06b03ull,'N'},{0x6aa96c1d53b70296ull,'M'},};
    // Lines known as a whole, in Latin-1: small print, and those of some versions whose letters touch or have accents.
    struct Whole{uint64_t key;bool thin;const char* words;};
    static constexpr Whole whole[]={
        {0xcbb864d50c2ae1f6ull,true,"Copyrights of Game and Scenario"},
        {0x61a76a9f25d3493bull,true,"reserved by SHIGESATO ITOI and Nintendo."},
        {0x172174805590bbd3ull,true,"Copyright of Music"},
        {0xe4c0d682d652bda1ull,true,"reserved by HAL Laboratory, Inc. and Nintendo."},
        {0x84ec087e63fe09e9ull,true,"Copyright of Program"},
        {0x5c3da58a0c63eaa4ull,true,"reserved by Nintendo."},
        {0xce85fbb2e4d5499dull,false,"CR\xc9""DITOS"},
        {0xa1fd2e55afe03147ull,false,"m\xfasica"},
        {0xae6acb6a16fa28b2ull,false,"dise\xf1o de eventos"},
        {0x738469adf1efedeaull,false,"dise\xf1o de mensaje"},
        {0xa82828fee4eb2477ull,false,"programaci\xf3n de sistema"},
        {0x21f262a5c707027aull,false,"programaci\xf3n de batalla"},
        {0x5e7897f93412ade9ull,false,"dise\xf1o de datos de batalla"},
        {0x1e3abb9e5043ed79ull,false,"director de arte"},
        {0x11088af000a2da7aull,false,"dise\xf1o de mapas"},
        {0xa4e4798df82f72d2ull,false,"dise\xf1o de personajes"},
        {0x9ccef2eb97c18b62ull,false,"dise\xf1o de monstruos"},
        {0x509a06974018b79cull,false,"dise\xf1o de efectos"},
        {0xe077b28b332140d9ull,false,"soporte t\xe9""cnico"},
        {0x68a6eea34a083021ull,false,"agradecimientos especiales"},
        {0x6663d9414e2d6b7dull,false,"agrad. muy especiales"},
        {0x96ed38f377b267c7ull,false,"supervisi\xf3n de progreso"},
        {0x79db554b533c1aaeull,false,"t\xfa"},
        {0x96d86fe5bba1e4e4ull,true,"Derechos del juego y el guion"},
        {0xe75964e730846bc7ull,true,"reservados por SHIGESATO ITOI y Nintendo."},
        {0x7ea00e2c07a3fe30ull,true,"Derechos de la m\xfasica"},
        {0xedff6436be137231ull,true,"reservados por HAL Laboratory, Inc. y Nintendo."},
        {0xe4f3bf9fe5e1be67ull,true,"Derechos del programa"},
        {0x6f0473cb41391c07ull,true,"reservados por Nintendo."},
        {0x7856b4f2d1e7a351ull,false,"CR\xc9""DITS"},
        {0x3efea768b512ae39ull,false,"histoire, sc\xe9nario"},
        {0x8f7435e997c46f81ull,false,"musique"},
        {0x692ac28fda3d417cull,false,"conception des \xe9v\xe9nements"},
        {0x7a8d21308e6f1c58ull,false,"programmation syst\xe8me"},
        {0x0072c7bb03c784d3ull,false,"conception donn\xe9""es de combat"},
        {0x39e671c7903bef8cull,false,"remerciements particuliers"},
        {0x44222aa1ef75a0a3ull,false,"supervision de l'avancement"},
        {0x0679831cdafbf3a2ull,false,"producteur ex\xe9""cutif"},
        {0xc4b784dd652a71e1ull,true,"Les copyrights du jeu et du sc\xe9nario sont"},
        {0xcc40c33205c2d354ull,true,"r\xe9serv\xe9s par SHIGESATO ITOI et Nintendo."},
        {0x3d2b6ba9868923c0ull,true,"Le copyright de la musique est r\xe9serv\xe9 par"},
        {0xfc174830e1dcfec6ull,true,"HAL Laboratory, Inc. et Nintendo."},
        {0x024cf9a0e835a569ull,true,"Le copyright du programme est r\xe9serv\xe9 par"},
        {0x286784e237e7566cull,true,"Nintendo."},
        {0x878daa75ebd5d2c7ull,false,"CR\xc9""DITOS"},
        {0x9b2ca0a57a9467e7ull,false,"m\xfasica"},
        {0xb68856435a4d90d5ull,false,"design de mensagens"},
        {0xf896f6eb2fb43f16ull,false,"programa\xe7\xe3o de sistemas"},
        {0x629fef284e55a796ull,false,"programa\xe7\xe3o de batalhas"},
        {0xbd225e6534da05feull,false,"dire\xe7\xe3o art\xedstica"},
        {0xa8cb69345be1124dull,false,"design de mapas"},
        {0x7d4fe4610958d659ull,false,"design de monstros"},
        {0xf4f33121c593b2adull,false,"artes gr\xe1""ficas"},
        {0x7a8216223d74edbeull,false,"suporte de depura\xe7\xe3o"},
        {0x0ebd816f46d2d196ull,false,"depura\xe7\xe3o sonora"},
        {0x5a0bbca7de2b346eull,false,"depura\xe7\xe3o"},
        {0x2097919f928dca17ull,false,"suporte t\xe9""cnico"},
        {0xbfb6eb5aaccc1c83ull,false,"agradecimentos especiais"},
        {0x27e7d22a81409e63ull,false,"agradecimentos"},
        {0x551bb920ab051b6dull,false,"muito especiais"},
        {0xb550ce8761cbc116ull,false,"supervis\xe3o de progresso"},};
    // Nothing else in the game has its words on a layer set up like this, with a window for the pictures.
    static bool is(const FieldFrame& f){
        return (f.io.u16(0)&0xe100)==0x2100&&f.io.u16(8)==0x9e48&&(f.io.u16(0x4a)&63)==0x21&&f.tags.size()==240*160&&f.video.n>=0x18000;
    }
    // A picture of a line at the size of the display: how much of every pixel is ink, and how much shade lies around it.
    struct Slab{int x=0,y=0,w=0,h=0;std::vector<uint8_t> ink,shade;};
    static Slab slab(std::vector<opening::Shape> shapes,int k,bool shaded){
        Slab s;
        int l=1<<20,t=1<<20,r=-(1<<20),b=-(1<<20);
        std::erase_if(shapes,[](const auto& q){return q.w<=0||q.h<=0;});
        for(const auto& q:shapes)l=std::min(l,q.x),t=std::min(t,q.y),r=std::max(r,q.x+q.w),b=std::max(b,q.y+q.h);
        if(shapes.empty())return s;
        const int rim=shaded?3*k:0;
        s.x=l-rim;s.y=t-rim;s.w=r-l+2*rim;s.h=b-t+2*rim;
        std::vector<float> ink(size_t(s.w)*s.h);
        for(const auto& q:shapes)for(int y=0;y<q.h;y++)for(int x=0;x<q.w;x++){
            float& v=ink[size_t(q.y+y-s.y)*s.w+q.x+x-s.x];
            v=std::min(1.f,v+q.cover[size_t(y)*q.w+x]);
        }
        s.ink.resize(ink.size());
        for(size_t i=0;i<ink.size();i++)s.ink[i]=uint8_t(ink[i]*255+.5f);
        if(shaded){
            const auto soft=opening::soften(ink,s.w,s.h,.75f*k);
            s.shade.resize(ink.size());
            for(size_t i=0;i<soft.size();i++)s.shade[i]=uint8_t(std::min(1.f,soft[i]*3.2f)*230);
        }
        return s;
    }
    // Words from x on, or around it. The capitals are cap pixels high.
    static std::vector<opening::Shape> set(const std::string& words,float x,float base,float cap,float track,bool bold,bool middle,int k){
        // The credits' own words only need the letters of Latin-1.
        const auto glyph=[&](char c)->const opening::Letter&{
            const auto u=static_cast<unsigned char>(c);
            return u>=128?bold?Sheet::strong(u):Sheet::outline(u):(bold?opening::bold:opening::letters)[u-32];
        };
        const float em=cap/opening::capital;
        float wide=-track;
        for(char c:words)wide+=glyph(c).wide*em+track;
        float at=middle?x-wide/2:x;
        std::vector<opening::Shape> out;
        for(char c:words){
            if(c!=' ')out.push_back(opening::draw({0,glyph(c).mark,at,base,em/1000,em/1000,0},float(k),0,0));
            at+=glyph(c).wide*em+track;
        }
        return out;
    }
    static void stamp(std::vector<uint8_t>& out,int width,int height,const Slab& s,int x,int y,Color ink,const std::function<float(int)>& part){
        for(int v=std::max(0,-(s.y+y));v<s.h&&s.y+y+v<height;v++){
            const int Y=s.y+y+v;
            const float seen=part(Y)/255;
            if(seen<=0)continue;
            for(int u=std::max(0,-(s.x+x));u<s.w&&s.x+x+u<width;u++){
                const size_t i=size_t(v)*s.w+u;
                const float a=s.ink[i]*seen,b=s.shade.empty()?0.f:s.shade[i]*seen;
                if(a<=0&&b<=0)continue;
                uint8_t* d=&out[size_t(3)*(size_t(Y)*width+s.x+x+u)];
                for(int n=0;n<3;n++)d[n]=uint8_t(d[n]*(1-b)*(1-a)+float(ink>>(16-8*n)&255)*a+.5f);
            }
        }
    }

    // What stands on the layer: a line, its place there, its colors' bank.
    struct Line{std::string words;int x=0,wide=0,top=0,base=0,bank=0;bool thin=false,rule=false;std::vector<std::array<int16_t,2>> raw;};
    std::vector<Line> lines;
    uint64_t seen=0;
    std::map<std::string,Slab> slabs;
    int scale=0;
    static uint64_t key(const std::vector<unsigned>& column,int from,int to,int top){
        uint64_t h=Sheet::hash(Sheet::seed,uint64_t(to-from));
        for(int x=from;x<to;x++)h=Sheet::hash(h,column[size_t(x)]>>top);
        return h;
    }
    // The letters of columns of ink. False if one of them is not known.
    static bool read(const std::vector<unsigned>& column,Line& l){
        const int n=int(column.size());
        int last=-1;
        for(int x=0;x<n;){
            if(!column[size_t(x)]){x++;continue;}
            int e=x;
            unsigned all=0;
            while(e<n&&column[size_t(e)])all|=column[size_t(e++)];
            const uint64_t h=key(column,x,e,std::countr_zero(all));
            const auto* c=std::find_if(std::begin(letters),std::end(letters),[&](const Known& q){return q.key==h;});
            if(c==std::end(letters))return false;
            if(last>=0&&x-last>=6)l.words+=' ';
            l.words+=c->c;last=x=e;
        }
        return !l.words.empty();
    }
    void update(const FieldFrame& f){
        uint64_t h=Sheet::seed;
        const auto over=[&](size_t from,size_t to){for(size_t i=from;i<to;i+=8){uint64_t v;std::memcpy(&v,f.video.p+i,8);h=Sheet::hash(h,v);h^=h>>29;}};
        over(0x8000,0x10000);
        if(h==seen)return;
        seen=h;
        const auto before=std::move(lines);lines.clear();
        const size_t map=(f.io.u16(8)>>8&31)*0x800,tiles=(f.io.u16(8)>>2&3)*0x4000;
        std::vector<uint8_t> ink(256*512),bank(64);
        for(int cy=0;cy<64;cy++)for(int cx=0;cx<32;cx++){
            const unsigned c=f.video.u16(map+2*size_t(cy*32+cx));
            for(int y=0;y<8;y++)for(int x=0;x<8;x++){
                const int u=c&1024?7-x:x,v=c&2048?7-y:y;
                if((f.video.get(tiles+32*size_t(c&1023)+4*size_t(v)+size_t(u)/2)>>(4*(u&1))&15)==15)ink[size_t(cy*8+y)*256+cx*8+x]=1,bank[size_t(cy)]=uint8_t(c>>12);
            }
        }
        const auto any=[&](int y){return y<512&&std::any_of(&ink[size_t(y)*256],&ink[size_t(y)*256]+256,[](uint8_t v){return v;});};
        for(int y=0;y<512;){
            if(!any(y)){y++;continue;}
            int e=y+1;
            while(any(e)||any(e+1)||any(e+2))e++;     // the dot of an i may have a row to itself
            if(e-y<=16){
                Line l;l.top=y;l.base=e;l.bank=bank[size_t(y/8)];
                std::vector<unsigned> column(256);
                int from=256,to=0;
                for(int x=0;x<256;x++)for(int v=y;v<e;v++)if(ink[size_t(v)*256+x])column[size_t(x)]|=1u<<(v-y),from=std::min(from,x),to=x+1,l.raw.push_back({int16_t(x),int16_t(v)});
                l.x=from;l.wide=to-from;
                const uint64_t all=key(column,from,to,0);
                for(const auto& w:whole)if(w.key==all)l.words=w.words,l.thin=w.thin;
                if(e-y==1&&to-from>40)l.rule=true;
                else if(l.words.empty()&&!read(column,l))l.words.clear();
                // Some letters go below the line: it is where most of them end.
                std::array<int,16> feet{};
                for(int x=from;x<to;x++)if(const unsigned c=column[size_t(x)])feet[size_t(31-std::countl_zero(c))]++;
                l.base=y+int(std::max_element(feet.begin(),feet.end())-feet.begin())+1;
                // The game writes one half of the layer at a time. A line across both keeps its words while one part is
                // gone, and waits for the other part when it is new.
                if(l.words.empty()&&!l.rule&&(y%256==0||e%256==0)){
                    const auto o=std::find_if(before.begin(),before.end(),[&](const Line& q){return !q.words.empty()&&q.top<=y&&q.top+20>e&&std::abs(q.x-l.x)<4&&q.top/256!=(q.base-1)/256;});
                    if(o!=before.end())lines.push_back(*o);
                    y=e;continue;
                }
                lines.push_back(std::move(l));
            }
            y=e;
        }
    }

    // The layer moves by a whole pixel every few frames. On a fine display it glides.
    struct Glide{int at=-1;double since=0,step=0;} glide;
    float place(int scroll,double frame){
        const int by=glide.at<0?0:((scroll-glide.at+768)&511)-256;
        if(glide.at<0||std::abs(by)>1||frame<glide.since||frame-glide.since>30)glide={scroll,frame,0};
        else if(by)glide={scroll,frame,by>0?frame-glide.since:0.};
        const double left=glide.step>0?1-std::min(1.,(frame-glide.since+1)/glide.step):0;
        return float(scroll-left);
    }
    void draw(const FieldFrame& f,std::vector<uint8_t>& out,int k,double frame){
        update(f);
        if(scale!=k)scale=k,slabs.clear();
        if(slabs.size()>200)slabs.clear();
        const float at=place(f.vofs[0]&511,frame);
        const int width=W*k,height=H*k;
        // Up to the edges of the taller picture, where a line comes and goes softly.
        // The last page comes and goes as the game blends it.
        const unsigned blend=f.io.u16(0x50);
        const float there=(blend>>6&3)==1&&(blend&1)?std::min(1.f,(f.io.u16(0x52)&31)/16.f):1.f;
        const auto part=[&](int Y){const float y=float(Y)/k;return there*std::clamp(std::min(y,H-y)/9.f,0.f,1.f);};
        for(const auto& l:lines){
            float down=float(l.top)-at;
            while(down<-120)down+=512;
            while(down>392)down-=512;
            if(down<-30||down>190)continue;
            const int y=int(std::lround((down-l.top+oy)*k));
            const Color ink=Sheet::shade(f,l.bank*16+15);
            if(l.rule){
                for(int Y=l.top*k+y+k/4;Y<l.top*k+y+k-k/4;Y++)if(unsigned(Y)<unsigned(height))for(int X=(l.x+ox)*k;X<(l.x+l.wide+ox)*k;X++)for(int n=0;n<3;n++)
                    out[size_t(3)*(size_t(Y)*width+X)+n]=uint8_t(float(ink>>(16-8*n)&255)*part(Y));
                continue;
            }
            if(l.words.empty()||!look::clean()){         // the cartridge's own pixels
                for(const auto& [x,v]:l.raw)for(int Y=v*k+y;Y<(v+1)*k+y;Y++)if(unsigned(Y)<unsigned(height))for(int X=(x+ox)*k;X<(x+1+ox)*k;X++)for(int n=0;n<3;n++)
                    out[size_t(3)*(size_t(Y)*width+X)+n]=uint8_t(float(ink>>(16-8*n)&255)*part(Y));
                continue;
            }
            const bool name=std::none_of(l.words.begin(),l.words.end(),[](char c){return c>='a'&&c<='z';}),middle=l.x>60||l.words=="&";
            auto& s=slabs[l.words+(middle?"|":"")];
            if(!s.w)s=slab(set(l.words,middle?l.x+l.wide*.5f:float(l.x),0,l.thin?6.6f:name?6.9f:7.4f,l.thin?0.f:name?.5f:.25f,name&&!l.thin,middle,k),k,true);
            stamp(out,width,height,s,ox*k,l.base*k+y,ink,part);
        }
    }

    // The words of the last screen of all, which come one letter at a time.
    Slab last;
    std::string lastWords;
    int lastScale=0;
    bool drawEnd(const Image& s,std::vector<uint8_t>& out,int k){
        std::vector<unsigned> column(240);
        int top=160,bottom=0,from=240,to=0,most=0;
        for(int y=0;y<160;y++)for(int x=0;x<240;x++)if(const Color c=s.pixel[size_t(y)*240+x]&0xffffff){
            most=std::max(most,int(std::max({c>>16&255,c>>8&255,c&255})));
            top=std::min(top,y);bottom=std::max(bottom,y+1);from=std::min(from,x);to=std::max(to,x+1);
        }
        if(most<8||bottom-top>16)return false;
        for(int y=top;y<bottom;y++)for(int x=from;x<to;x++){
            const Color c=s.pixel[size_t(y)*240+x];
            if(int(std::max({c>>16&255,c>>8&255,c&255}))*2>most)column[size_t(x)]|=1u<<(y-top);
        }
        Line l;
        if(!read(column,l))return false;
        std::replace(l.words.begin(),l.words.end(),'l','I');      // some versions' narrow I
        static constexpr const char* ends[]={"END?","\xbf""FIN?","FIN?","FINE?","FIM?"};
        if(std::none_of(std::begin(ends),std::end(ends),[&](const std::string& w){return !w.rfind(l.words,0);}))return false;
        if(!look::clean()){
            std::fill(out.begin(),out.end(),uint8_t(0));
            for(int Y=(top+oy)*k;Y<(bottom+oy)*k;Y++)for(int X=(from+ox)*k;X<(to+ox)*k;X++){
                const Color c=s.pixel[size_t(Y/k-oy)*240+X/k-ox];
                for(int n=0;n<3;n++)out[size_t(3)*(size_t(Y)*W*k+X)+n]=uint8_t(c>>(16-8*n));
            }
            return true;
        }
        if(l.words!=lastWords||lastScale!=k)lastWords=l.words,lastScale=k,last=slab(set(l.words,float(from+ox),float(bottom+oy),7.4f,.9f,true,false,k),k,false);
        std::fill(out.begin(),out.end(),uint8_t(0));
        stamp(out,W*k,H*k,last,0,0,Color(most)<<16|Color(most)<<8|Color(most),[](int){return 1.f;});
        return true;
    }

    // Which of the chapters' titles is on layer 3, counted from 1 and told by its picture; 0 if it is something else.
    struct Title{uint64_t key;std::span<const opening::Placed> words;};
    static std::span<const Title> titles(){
        static const Title all[]={
            {0xfa7672d21b198cf1ull,opening::chapter1},
            {0xebc2e9f6bb2ac45eull,opening::chapter2},
            {0xd9cbfc854c9e897eull,opening::chapter3},
            {0x02786be5e08304c9ull,opening::chapter4},
            {0x56fdd41b14e8ee69ull,opening::chapter5},
            {0xa50ebd3e33f25fabull,opening::chapter6},
            {0x7307b8582e6586dfull,opening::chapter7},
            {0xfe7e9c81a9d8c261ull,opening::chapter8},
            {0x42afeaa40501e071ull,opening::chapter1Ja},
            {0xddeb90035072290eull,opening::chapter2Ja},
            {0x2ae41ec3b6e82c19ull,opening::chapter3Ja},
            {0x27bc9a1b6ec89c20ull,opening::chapter4Ja},
            {0x5b989e6b74444816ull,opening::chapter5Ja},
            {0x281144351136bbf8ull,opening::chapter6Ja},
            {0xd4711f2147c51a90ull,opening::chapter7Ja},
            {0xe15e50ac13e4320cull,opening::chapter8Ja},
            {0x06c793c13b21186cull,opening::chapter1Es},
            {0x0652328a550de91dull,opening::chapter2Es},
            {0xf1e6e8bc67d3c21eull,opening::chapter3Es},
            {0x7ad47a312e446f58ull,opening::chapter4Es},
            {0xaf4224b06898137dull,opening::chapter5Es},
            {0x6538b95855b2246dull,opening::chapter6Es},
            {0x3c70dec54e1f5f97ull,opening::chapter7Es},
            {0x494b57199ef6e672ull,opening::chapter8Es},
            {0xd59579b14b84b4adull,opening::chapter1Pt},
            {0x733b6f43bf57e2cdull,opening::chapter2Pt},
            {0xacd029c6748c3477ull,opening::chapter3Pt},
            {0x3dfd6eb1205b5221ull,opening::chapter4Pt},
            {0x8b2e842ac35c0205ull,opening::chapter5Pt},
            {0x02e08e048120e12cull,opening::chapter6Pt},
            {0x6bf66027e10e14aaull,opening::chapter7Pt},
            {0xa63ed519b7bacfd8ull,opening::chapter8Pt},
            {0x60bda19455514cfcull,opening::chapter1De},
            {0xe5c4a97a79e6c057ull,opening::chapter2De},
            {0x3b8de1b1325c04b9ull,opening::chapter3De},
            {0xc210a358b85bfffeull,opening::chapter4De},
            {0x0d35c425be3792c9ull,opening::chapter5De},
            {0x20395511e7661174ull,opening::chapter6De},
            {0xc31692491e102fadull,opening::chapter7De},
            {0xdbaf4c548cad7049ull,opening::chapter8De},
            {0x43af1b1c2636a3c1ull,opening::chapter1Fr},
            {0x4d3bed1a0dfb4a58ull,opening::chapter2Fr},
            {0xd3ee55e4390592b4ull,opening::chapter3Fr},
            {0x4f9bf657ff7311baull,opening::chapter4Fr},
            {0x69c68846e0f30433ull,opening::chapter5Fr},
            {0x6f880e29f04b8369ull,opening::chapter6Fr},
            {0xc95997a543ad9e64ull,opening::chapter7Fr},
            {0x76e4d51c20474f8eull,opening::chapter8Fr},
            {0x7e05674bd3a2996bull,opening::chapter1It},
            {0x09a351f6c450cdfdull,opening::chapter2It},
            {0xe0a421a79528786aull,opening::chapter3It},
            {0xca27479b86135a67ull,opening::chapter4It},
            {0x5bc155d381df3560ull,opening::chapter5It},
            {0x9d3720bbcae2b306ull,opening::chapter6It},
            {0xba1ed3e75040f676ull,opening::chapter7It},
            {0x2cfccab39b2f6767ull,opening::chapter8It},
            {0x19073f3cc8a5fa4dull,opening::chapter1Ru},
            {0x4550b369cff4cc8aull,opening::chapter2Ru},
            {0xcec69f2c4a6025d6ull,opening::chapter3Ru},
            {0x00801ca3c80bc86cull,opening::chapter4Ru},
            {0x5babfb0e8c984816ull,opening::chapter5Ru},
            {0x2660349a55086c5cull,opening::chapter6Ru},
            {0x3e933e980a2ed3ecull,opening::chapter7Ru},
            {0xe27eb0b66d471584ull,opening::chapter8Ru},
        };
        return all;
    }
    static int number(int title){return (title-1)%8+1;}      // eight in every language
    static int chapter(const FieldFrame& f){
        if((f.io.u16(0)&0x1f00)!=0x800||f.video.n<0x10000)return 0;
        const unsigned layer=f.io.u16(14);
        const size_t map=(layer>>8&31)*0x800,tiles=(layer>>2&3)*0x4000;
        uint64_t key=Sheet::seed;
        for(size_t cy=6;cy<12;cy++)for(size_t cx=0;cx<30;cx++){
            const size_t from=tiles+32*size_t(f.video.u16(map+2*(cy*32+cx))&1023);
            for(size_t y=0;y<32;y+=4)key=Sheet::hash(key,f.video.u16(from+y)|uint64_t(f.video.u16(from+y+2))<<16);
        }
        int n=0;
        for(const Title& t:titles())if(n++;t.key==key)return n;
        return 0;
    }
    Slab title;
    int titled=0,titleScale=0;
    const Slab& card(int n,int k){
        if(titled!=n||titleScale!=k)titled=n,titleScale=k,title=slab(opening::draw(titles()[size_t(n-1)].words,float(k),ox,oy),k,true);
        return title;
    }

    // The pictures between the names are cut out of the game's places: the map, and where its original view began.
    struct Photo{uint64_t key;int map,left,top;bool painted;};   // painted: with figures in the picture itself
    static constexpr Photo photos[]={
        {0xdb5b52b68e446b85ull,14,208,169,true},
        {0x1ac32315bd1a18b4ull,18,255,225,false},
        {0xa82b79eb48e19c41ull,224,128,64,true},
        {0x7680d19b3bd8333dull,110,128,81,false},
        {0x124ab30f2342ff51ull,655,136,48,false},
        {0xec0d67ed8ef6fc97ull,80,94,456,false},
        {0xfb37c3846268acb1ull,123,184,32,true},
        {0x1982df88c0ae31a7ull,30,210,377,false},
        {0xc69ab4919a4ede50ull,885,136,65,true},
        {0x5f50bbe784318cbaull,301,136,40,false},
        {0x6084eb7af79e38dbull,379,537,88,true},
        {0x19ee11fc29e72382ull,58,33,144,false},
        {0x7046885320c28b94ull,429,202,234,false},
        {0x23e01075be14811cull,69,272,88,false},
        {0x997419f0f935f219ull,385,56,48,false},
        {0x6ab544711dd30cadull,91,81,424,false},
        {0xc961ea9f88dc09e9ull,228,238,145,true},
        {0x9ce5b41192c81452ull,21,144,304,false},
    };
    static int photo(const FieldFrame& f){
        uint64_t h=Sheet::seed;
        for(size_t i=0;i<0x800;i++)h=Sheet::hash(h,f.video.p[i]);
        for(size_t n=0;n<std::size(photos);n++)if(photos[n].key==h)return int(n);
        return -1;
    }
    // The part of the original screen it covers just now.
    static std::array<int,4> window(const FieldFrame& f){
        std::array<int,4> w{240,160,0,0};
        for(int y=0;y<160;y++)for(int x=0;x<240;x++)if(const unsigned t=f.tags[size_t(y)*240+x];t!=0xffff&&(t==0xfffe||(t&255)!=128))
            w={std::min(w[0],x),std::min(w[1],y),std::max(w[2],x+1),std::max(w[3],y+1)};
        return w;
    }
    int open=-1;                         // the last one shown
};
