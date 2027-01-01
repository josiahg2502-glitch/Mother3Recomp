#pragma once
// The figures that jump off whoever is hit, and the words of a combo: HITS, TOTAL DAMAGE, MISS. The game has
// them as objects in one color with a dark line around. They are read by the shape of their letters
// and set anew in the lettering of the party's cards, wherever they are on the wide stage.
#include "gba_scene.hpp"
#include "sheet.hpp"

struct Figures {
    struct Letter{char c;int x,y,w,h;};
    struct Word{std::vector<Letter> letters;Color ink,line;};
    std::vector<Word> words;                     // the one in front last
    std::array<bool,128> mine{};                 // the objects they are made of
    Sheet type;

    static char letter(uint64_t key){
        static constexpr std::pair<uint64_t,char> known[]={
            {0x7af09ec7c18870eeull,'0'},{0xc8833cfec37da52eull,'0'},{0xf43b91c7e08b485bull,'1'},{0x43bdfa77d1d7ea5bull,'1'},
            {0x08bdce9805257b16ull,'2'},{0x8bf5d2cc0f9d2cc6ull,'2'},{0x3a1fc7610171b97eull,'3'},{0xc3f571c5f4332c66ull,'3'},
            {0x44dacb485a29d153ull,'4'},{0xea4e08f2b7bd808full,'4'},{0xe6235e72d09b3cdaull,'5'},{0x3e681e415384b232ull,'5'},
            {0x507dcf5da163e993ull,'6'},{0x8e60207db004ae53ull,'6'},{0xb38c3dbeef27b01eull,'7'},{0xcb08f17f080ec5a2ull,'7'},
            {0x77b569c0ee31f7f6ull,'8'},{0xbbe26135a55e2cb6ull,'8'},{0x59c7e0d8cfa8684eull,'9'},{0x54cda6ed55c95a6eull,'9'},
            {0xdeb543597c38240cull,'A'},{0x43136bd09111a1e7ull,'D'},{0x33e1618a2242be27ull,'E'},{0xad31b12a10e5826full,'G'},
            {0x9c5b0a799906a981ull,'H'},{0x0a99c907b6f64763ull,'I'},{0x8a82cff90a415509ull,'L'},{0x4492d741f4805c11ull,'M'},
            {0x349264f426c08e5cull,'O'},{0x7d5dd4bf1046079full,'S'},{0xff03bea9d0b7cb25ull,'T'}};
        for(const auto& [k,c]:known)if(k==key)return c;
        return 0;
    }
    void read(const FieldFrame& f){
        static constexpr int high=16,room=160;
        words.clear();mine.fill(false);
        if(f.video.n<0x18000)return;
        struct Part{int x=0,y=0,w=0,pal=0,ink=0;std::vector<uint8_t> art;};
        std::array<Part,128> parts;
        const bool row=f.io.u16(0)>>6&1;
        for(int i=0;i<128;i++){
            const unsigned a=f.objects.u16(8*size_t(i)),b=f.objects.u16(8*size_t(i)+2),c=f.objects.u16(8*size_t(i)+4);
            // Upright, whole, in 16 colors; 16x16 or 32x16.
            if(a&0x2f00||b&0x3000||(c>>10&3))continue;
            const int w=(a>>14==0&&b>>14==1)?16:(a>>14==1&&b>>14==2)?32:0;
            if(!w||(a&255)==160)continue;
            Part p{int(b&511),int(a&255),w,int(c>>12),0,std::vector<uint8_t>(size_t(w)*high)};
            if(p.x>=256)p.x-=512;
            if(p.y>=160)p.y-=256;
            bool plain=true;
            for(int y=0;y<high&&plain;y++)for(int x=0;x<w;x++){
                const size_t tile=((c&1023)+(row?y/8*(w/8):y/8*32)+x/8)&1023;
                const int q=f.video.get(0x10000+32*tile+4*(y&7)+(x&7)/2)>>(x&1?4:0)&15;
                if(q&&q!=10){if(p.ink&&p.ink!=q){plain=false;break;}p.ink=q;}
                p.art[size_t(y)*w+x]=uint8_t(q);
            }
            if(plain&&p.ink)parts[size_t(i)]=std::move(p);
        }
        std::array<bool,128> used{};
        for(int i=127;i>=0;i--){
            if(!parts[size_t(i)].w||used[size_t(i)])continue;
            // A word goes on in the object that begins where this one ends, and began in the one that ends here.
            std::vector<int> all{i};
            for(bool more=true;more;){
                more=false;
                for(int n=0;n<128;n++){
                    const Part &q=parts[size_t(n)],&l=parts[size_t(all.front())],&r=parts[size_t(all.back())];
                    if(!q.w||used[size_t(n)]||q.y!=l.y||q.pal!=l.pal||q.ink!=l.ink||std::find(all.begin(),all.end(),n)!=all.end())continue;
                    if(q.x+q.w==l.x)all.insert(all.begin(),n),more=true;
                    else if(r.x+r.w==q.x)all.push_back(n),more=true;
                }
            }
            const Part& first=parts[size_t(all.front())];
            int wide=0;
            for(int n:all)wide+=parts[size_t(n)].w;
            if(wide>room)continue;
            std::vector<uint8_t> art(size_t(wide)*high);
            for(int n:all){const Part& q=parts[size_t(n)];for(int y=0;y<high;y++)std::copy_n(&q.art[size_t(y)*q.w],q.w,&art[size_t(y)*wide+q.x-first.x]);}
            Word word;
            bool known=true;
            std::vector<int> todo;
            for(int x=0;x<wide&&known;x++)for(int y=0;y<high&&known;y++){
                if(art[size_t(y)*wide+x]!=first.ink)continue;
                std::array<unsigned,room> column{};
                int l=x,r=x,t=y,b=y;
                todo.assign(1,y*wide+x);art[size_t(todo[0])]=0;
                for(size_t n=0;n<todo.size();n++){
                    const int u=todo[n]%wide,v=todo[n]/wide;
                    column[size_t(u)]|=1u<<v;
                    l=std::min(l,u);r=std::max(r,u);t=std::min(t,v);b=std::max(b,v);
                    for(int j=std::max(0,v-1);j<=std::min(high-1,v+1);j++)for(int m=std::max(0,u-1);m<=std::min(wide-1,u+1);m++)
                        if(uint8_t& at=art[size_t(j)*wide+m];at==first.ink)at=0,todo.push_back(j*wide+m);
                }
                uint64_t key=Sheet::seed;
                for(int u=l;u<=r;u++)key=Sheet::hash(key,column[size_t(u)]>>t);
                const char c=letter(key);
                // Half a letter ends where the object does: the rest of it is on its way.
                if(c)word.letters.push_back({c,first.x+l,first.y+t,r-l+1,b-t+1});
                else known=l==0||r==wide-1;
            }
            if(!known||word.letters.empty())continue;
            for(int n:all)used[size_t(n)]=mine[size_t(n)]=true;
            word.ink=Sheet::shade(f,256+16*first.pal+first.ink)|0xff000000u;
            word.line=Sheet::shade(f,256+16*first.pal+10)|0xff000000u;
            words.push_back(std::move(word));
        }
    }
    void draw(std::vector<Color>& out,int width,int height,int k,int ox,int oy){
        if(type.k!=k)type.shapes.clear(),type.k=k;
        for(const auto& w:words)for(bool rim:{true,false})for(const auto& l:w.letters){
            const auto& q=type.badge(l.c,l.w,l.h,rim);
            const Color c=rim?w.line:w.ink;
            for(int v=0;v<q.h;v++)for(int u=0;u<q.w;u++){
                const int X=(l.x+ox)*k+q.x+u,Y=(l.y+oy)*k+q.y+v;
                const float a=q.cover[size_t(v)*q.w+u];
                if(a<=0||unsigned(X)>=unsigned(width)||unsigned(Y)>=unsigned(height))continue;
                Color& d=out[size_t(Y)*width+X];
                d=hd2d::mixRgb(d,c,int(a*256))|0xff000000u;
            }
        }
    }
};
