#pragma once
// The game's windows and what stands in them, put together again from its layers at the size of the
// display: smooth frames, real letters, and everything else in its own hard pixels. The same
// layers in the original's size have to give the original's picture, or this stays out of it.
#include "frame.hpp"
#include "look.hpp"
#include "opening.hpp"
#include <algorithm>
#include <tuple>
#include <mutex>
#include <memory>
#include <map>
#include <bit>
#include "sheet_data.hpp"
#include "glyph_data.hpp"
#include <unordered_map>
#include <cstring>
#include <string>
#include <optional>
#include <functional>
#include <cctype>

struct Sheet {
    static constexpr int W=240,H=160;
    int k=0,bright=0;
    std::vector<Color> px;                 // W*k x H*k, premultiplied
    std::vector<uint8_t> solid;            // W x H: something stands here
    bool good=false;
    unsigned made=0;                       // how often px was set anew

    // From here on: how it is made.
    struct Obj {
        int x,y,w,h,pri,pal;
        std::vector<uint8_t> art;          // palette indices
    };
    // Words in any language. Up to 127 the letters are numbered as in the English game.
    using Text=std::u16string;
    static constexpr char16_t kSign=1;
    struct Letter {
        uint64_t key;                      // of its pixels, column by column
        int left,wide;
        char16_t c;
        std::array<uint16_t,16> column{};  // those pixels, from the first column with ink
        bool close=false;                  // what follows begins under its last column
    };
    // How the cartridge writes the words in which an I could be an l, by what they look like: whole ones, and
    // how those begin that are still being written.
    struct Spelling{std::unordered_map<Text,Text> whole,begun;};
    struct Font {
        std::unordered_map<uint64_t,Letter> all;
        bool russian=false;                // letters that look alike may be either
        float cell=0;                      // Japanese: every letter stands in a square of its own, this is the size of an em
        std::shared_ptr<const Spelling> words;
        void add(const Letter& l){auto& q=all.try_emplace(l.key,l).first->second;q.close|=l.close;}
    };
    Font font,small,signs;                 // the game's; signs: with its arrows, hearts and the like, which have no letter
    std::vector<uint8_t> before;           // what the last picture was made from
    std::map<std::tuple<int,int,int,bool>,opening::Shape> shapes;

    static uint64_t hash(uint64_t h,uint64_t v){return (h^v)*1099511628211ull;}
    static constexpr uint64_t seed=14695981039346656037ull;

    // The pixels of a letter, column by column, as they are on the screen.
    template<size_t N>
    static void add(Font& to,const std::array<unsigned,N>& column,char16_t c,int advance=16){
        int l=0,r=int(N);
        while(l<r&&!column[l])l++;
        while(r>l&&!column[r-1])r--;
        Letter is{key(column,l,r),l,r-l,c};
        for(int x=l;x<r&&x<l+16;x++)is.column[size_t(x-l)]=uint16_t(column[x]);
        is.close=advance<r;
        if(l<r)to.add(is);
    }
    // A shape without its repeated columns and rows: of a letter drawn a little larger it is the same.
    static std::vector<unsigned> bare(const unsigned* from,int n){
        std::vector<unsigned> q;
        unsigned rows=0;
        for(int x=0;x<n;x++){if(!x||from[x]!=from[x-1])q.push_back(from[x]);rows|=from[x];}
        for(int y=std::bit_width(rows)-1;y>0;y--)if(std::all_of(q.begin(),q.end(),[&](unsigned c){return (c>>y&1)==(c>>(y-1)&1);}))
            for(auto& c:q)c=(c&((1u<<y)-1))|(c>>(y+1)<<y);
        for(rows=0;unsigned c:q)rows|=c;
        for(auto& c:q)c>>=std::countr_zero(rows);
        return q;
    }
    // The letter that somebody drew by hand, a pixel or two unlike the font's or larger, and how far
    // below its place it is. None where two come as near.
    static std::pair<const Letter*,int> nearest(const Font& font,const std::vector<unsigned>& column,int l,int r,int* off){
        int ink=0,least=99;
        unsigned rows=0;
        for(int x=l;x<r;x++)ink+=std::popcount(column[size_t(x)]),rows|=column[size_t(x)];
        std::pair<const Letter*,int> best{};
        bool two=false;
        const auto take=[&](int away,const Letter& q,int down){
            if(away<least)least=away,best={&q,down},two=false;
            else if(away==least&&best.first->c!=q.c){
                // The same letter of both Japanese alphabets: the first has the lower number.
                if(font.cell&&std::abs(best.first->c-q.c)==0x60){if(q.c<best.first->c)best={&q,down};}
                else if(letter(best.first->c)!=letter(q.c)){if(letter(q.c))best={&q,down};}
                else two=true;
            }
        };
        const auto found=[&]{if(off)*off=least;return two?std::pair<const Letter*,int>{}:best;};
        // Above an empty row stands an accent. In the font some touch their letter, so it goes by its shape.
        if(const int top=rows?std::countr_zero(rows):0,n=rows?std::countr_one(rows>>top):0;rows>>(top+n)&&n<3&&r-l>2&&!font.cell){
            const unsigned over=~(~0u<<(top+n));
            std::vector<unsigned> sign,rest=column;
            for(int x=l;x<r;x++){
                rest[size_t(x)]&=~over;
                if(const unsigned c=(column[size_t(x)]&over)>>top;c||!sign.empty())sign.push_back(c);
            }
            while(!sign.back())sign.pop_back();
            using Shape=std::vector<unsigned>;
            const int which=sign==Shape{2,1}?0:sign==Shape{1,2}?1:sign==Shape{2,1,2}?2:sign==Shape{2,1,2,1}?3:sign==Shape{1,0,1}||sign==Shape{1,0,0,1}?4:-1;
            static constexpr std::u16string_view plain=u"aeiounAEIOUN",with[]={u"áéíóúńÁÉÍÓÚŃ",u"àèìòùǹÀÈÌÒÙǸ",u"âêîôûnÂÊÎÔÛN",u"ãeiõuñÃEIÕUÑ",u"äëïöünÄËÏÖÜN"};
            const auto [q,low]=nearest(font,rest,l,r,off);
            if(which<0||!q)return {};
            if(const size_t at=plain.find(q->c);at!=plain.npos)for(const auto& [k,own]:font.all)if(own.c==with[which][at])return {&own,low};
            return {};
        }
        const auto high=[](unsigned v){return v?int(std::bit_width(v))-std::countr_zero(v):0;};
        if(ink>7||!font.cell)for(const auto& [k,q]:font.all)if(q.wide==r-l)for(int dy=-3;dy<6;dy++){
            if(!font.cell){
                unsigned its=0;
                for(int x=0;x<std::min(16,q.wide);x++)its|=q.column[size_t(x)];
                if(std::abs(high(its)-high(rows))>1)continue;
            }
            int away=0;
            for(int x=0;x<q.wide;x++)away+=std::popcount(column[size_t(l+x)]^(dy>=0?unsigned(q.column[size_t(x)])<<dy:q.column[size_t(x)]>>-dy));
            if(away<(font.cell?std::max(3,ink/5):ink>7?3:1))take(away,q,dy);
        }
        if(best.first)return found();
        const auto own=bare(&column[size_t(l)],r-l);
        for(const auto& [k,q]:font.all){
            std::array<unsigned,16> c{};
            unsigned its=0;
            for(int x=0;x<std::min(16,q.wide);x++)its|=c[size_t(x)]=q.column[size_t(x)];
            const auto tall=[](unsigned v){return int(std::bit_width(v))-std::countr_zero(v);};
            const int wider=std::abs(q.wide-(r-l)),taller=std::abs(tall(its)-tall(rows));
            if(wider<3&&taller<4&&bare(c.data(),std::min(16,q.wide))==own)take(wider+taller,q,int(std::bit_width(rows))-int(std::bit_width(its)));
        }
        // An a without its little tail.
        if(static constexpr unsigned plain[4]={0x18,0x25,0x25,0x1e};!best.first&&!font.cell&&rows&&r-l==4){
            bool same=true;
            for(int x=0;x<4;x++)same&=column[size_t(l+x)]>>std::countr_zero(rows)==plain[x];
            for(const auto& [k,q]:font.all)if(same&&q.c=='a'){if(off)*off=1;return {&q,std::countr_zero(rows)-2};}
        }
        return found();
    }
    // The search goes through the whole font, and a page asks for the same shapes in every frame: once is enough.
    static uint64_t shape(const Font& font,const std::vector<unsigned>& column,int l,int r){
        uint64_t k=hash(hash(seed,uint64_t(reinterpret_cast<uintptr_t>(&font))),uint64_t(font.all.size()));
        for(int x=l;x<r;x++)k=hash(k,column[size_t(x)]);
        return k;
    }
    static std::pair<const Letter*,int> alike(const Font& font,const std::vector<unsigned>& column,int l,int r,int* off=nullptr){
        struct Found{std::pair<const Letter*,int> is;int off;};
        static thread_local std::unordered_map<uint64_t,Found> seen;
        if(r-l>16)return {};
        if(seen.size()>20000)seen.clear();
        const auto [at,fresh]=seen.try_emplace(shape(font,column,l,r));
        if(fresh)at->second.is=nearest(font,column,l,r,&at->second.off);
        if(off)*off=at->second.off;
        return at->second.is;
    }
    // Letters painted so close that they touch, each where the one before it ends.
    struct Near{const Letter* letter;int x,low;};
    static std::vector<Near> touching(const Font& font,const std::vector<unsigned>& column,int l,int r){
        static thread_local std::unordered_map<uint64_t,std::vector<Near>> seen;
        if(r-l>(font.cell?80:48))return {};
        if(seen.size()>5000)seen.clear();
        const auto [at,fresh]=seen.try_emplace(shape(font,column,l,r));
        if(fresh){
            at->second=parted(font,column,l,r);
            for(auto& q:at->second)q.x-=l;
        }
        auto all=at->second;
        for(auto& q:all)q.x+=l;
        return all;
    }
    static std::vector<Near> parted(const Font& font,const std::vector<unsigned>& column,int l,int r){
        std::vector<std::pair<int,std::vector<Near>>> to(size_t(r-l+1),{99,{}});
        to[0].first=0;
        for(int from=l;from<r;from++)if(to[size_t(from-l)].first<99)if(!column[size_t(from)]){
            if(to[size_t(from-l)].first<to[size_t(from-l+1)].first)to[size_t(from-l+1)]=to[size_t(from-l)];
        }else for(int e=from+1;e<=std::min(r,from+(font.cell?11:9));e++){
            int off=0;
            if(!column[size_t(e-1)])continue;
            const auto [q,low]=alike(font,column,from,e,&off);
            auto& before=to[size_t(from-l)];
            auto& now=to[size_t(e-l)];
            if(!q||(!letter(q->c)&&q->c!=0x30fc)||(!font.cell&&!before.second.empty()&&before.second[0].low!=low)||before.first+off+3>=now.first)continue;
            now={before.first+off+3,before.second};
            now.second.push_back({q,from,low});
        }
        return to.back().second;
    }
    template<size_t N>
    static uint64_t key(const std::array<unsigned,N>& column,int l,int r){
        uint64_t k=seed;
        for(int x=l;x<r;x++)k=hash(k,column[x]);
        return k;
    }
    static constexpr size_t kLarge=0xce39f8,kSmall=0xd0b012,kWidths=0xd1ce78;
    static bool isJapanese(const uint8_t* rom){return rom[kLarge]==0x81&&rom[kLarge+1]==0x40&&rom[kLarge+22]==0x81&&rom[kLarge+23]==0x41;}
    template<size_t N>
    static uint64_t whole(const std::array<unsigned,N>& column){
        int l=0,r=int(N);
        while(l<r&&!column[l])l++;
        while(r>l&&!column[r-1])r--;
        return l<r?key(column,l,r):0;
    }
    static char16_t named(const auto& list,uint64_t k){
        for(const auto& q:list)if(q.key==k)return q.c;
        return kSign;
    }
    static std::array<unsigned,16> large(const uint8_t* rom,int n,bool rows){
        const uint8_t* g=rom+kLarge+size_t(n)*32;
        std::array<unsigned,16> column{};
        for(int y=0;y<16;y++)for(int x=0;x<16;x++)
            if(g[rows?2*y+(x>>3):(y>>3)*16+(x>>3)*8+(y&7)]>>(7-(x&7))&1)column[x]|=1u<<y;
        return column;
    }
    // Some translations keep the rows of a letter one after the other, the others tile by tile.
    static bool byRows(const uint8_t* rom){
        int known[2]{};
        for(int n=0;n<2;n++)for(int c=1;c<95;c++)known[n]+=named(glyph::large,whole(large(rom,c,n==1)))!=kSign;
        return known[1]>known[0];
    }
    void learn(const Cartridge& cart){
        const uint8_t* rom=cart.data().data();
        if(font.all.size()||cart.data().size()<0xd20000)return;
        if(isJapanese(rom)){japanese(rom);return;}
        const bool rows=byRows(rom);
        for(int c=1;c<0xF0;c++){
            const auto column=large(rom,c,rows);
            const char16_t is=named(glyph::large,whole(column));
            const int advance=rom[kWidths+size_t(c)];
            if(is!=kSign)add(font,column,is,advance);
            add(signs,column,is,advance);
            font.russian|=is==0x416;
        }
        // The names on the tabs of the speech panel have smaller ones.
        for(int c=1;c<0xF0;c++){
            const uint8_t* g=rom+kSmall+size_t(c)*10;
            std::array<unsigned,8> column{};
            for(int y=0;y<8;y++)for(int x=0;x<8;x++)if(g[y]>>(7-x)&1)column[x]|=1u<<y;
            if(const char16_t is=named(glyph::small,whole(column));is!=kSign)add(small,column,is);
        }
        small.russian=signs.russian=font.russian;
        small.words=signs.words=font.words=spelling(rom);
    }
    // Here the cartridge says itself which letter is which: by their Shift-JIS codes, in ten rows of
    // sixteen and in eight of eight.
    static void codes(const uint8_t* rom,const auto& each){
        for(unsigned n=0,last=0;;n++){
            const uint8_t* g=rom+kLarge+22*size_t(n);
            const unsigned code=g[0]<<8|g[1];
            if(code<=last)break;
            last=code;
            const auto* is=std::lower_bound(std::begin(glyph::codes),std::end(glyph::codes),code,[](const auto& q,unsigned c){return q.code<c;});
            const bool known=is!=std::end(glyph::codes)&&is->code==code;
            each(n,g+2,known?is->c:std::all_of(g+2,g+22,[](uint8_t v){return !v;})?u' ':kSign);
        }
    }
    void japanese(const uint8_t* rom){
        codes(rom,[&](unsigned n,const uint8_t* g,char16_t is){
            if(is==kSign||is==u' ')return;
            std::array<unsigned,16> column{};
            for(int y=0;y<10;y++)for(int x=0;x<16;x++)if((g[2*y]<<8|g[1+2*y])>>(15-x)&1)column[x]|=1u<<y;
            add(font,column,is);
            const uint8_t* t=rom+kSmall+10*size_t(n);
            std::array<unsigned,8> tag{};
            for(int y=0;y<8;y++)for(int x=0;x<8;x++)if(t[y]>>(7-x)&1)tag[x]|=1u<<y;
            add(small,tag,is);
        });
        font.cell=10;small.cell=7.9f;
        small.words=font.words=spelling(rom);
        signs=font;
    }
    static constexpr size_t kScript=0x1370000,kScriptEnd=0x140c000;
    // A short word is another beside an apostrophe: I and l', lil and li'l.
    static Text beside(Text word,char16_t before,char16_t after){
        if(before==u'\'')word.insert(word.begin(),before);
        if(after==u'\'')word+=after;
        return word;
    }
    // And the first of a sentence has a capital: Io and lo.
    static bool opens(char16_t before){return before&&Text(u"@.!?\"<(").find(before)!=Text::npos;}
    static std::shared_ptr<const Spelling> spelling(const uint8_t* rom){
        static std::mutex one;
        static std::map<uint64_t,std::shared_ptr<const Spelling>> known;
        uint64_t k=seed;
        for(size_t i=kScript;i<kScriptEnd;i+=8){uint64_t v;std::memcpy(&v,rom+i,8);k=hash(k,v);}
        const std::lock_guard lock(one);
        auto& is=known[k];
        if(is)return is;
        const Text names=numbered(rom);
        std::unordered_map<Text,std::unordered_map<Text,int>> whole,begun;
        Text word;
        char16_t last=u' ',ahead=u' ',sign=0;          // what stood before the word, what stands before the next, and the last that was no space
        const auto end=[&](char16_t by){
            Text looks=word;
            std::replace(looks.begin(),looks.end(),u'l',u'I');
            last=std::exchange(ahead,by);
            const bool first=opens(std::exchange(sign,by!=u' '?by:word.empty()?sign:u' '));
            if(first&&looks.find(u'I')!=looks.npos)++whole[u"."+looks][word];
            if(word.size()<3&&looks.find(u'I')!=looks.npos)++whole[beside(looks,last,by)][word];
            if(word.size()>2&&word.size()<24)for(size_t n=looks.find(u'I');n<looks.size();n++)++(n+1<looks.size()?begun:whole)[looks.substr(0,n+1)][word.substr(0,n+1)];
            word.clear();
        };
        if(isJapanese(rom)){
            std::array<char16_t,3> near{u' ',u' ',u' '};
            for(const auto& [a,b]:{std::array<size_t,2>{0xCFA000,0xD32000},{0x1360000,0x1440000}})for(size_t i=a;i<b;i+=2){
                const unsigned c=rom[i]|unsigned(rom[i+1])<<8;
                near={near[1],near[2],c<names.size()&&names[c]!=kSign?names[c]:u' '};
                const bool other=shared(char16_t(near[1]-0x60));
                if(!other&&!shared(near[1]))continue;
                const Text looks={near[0],char16_t(near[1]-(other?0x60:0)),near[2]};
                ++whole[looks][Text(1,near[1])];++begun[looks.substr(0,2)][Text(1,near[1])];
            }
        }
        const auto put=[&](unsigned c){
            const char16_t q=c<names.size()?names[c]:u' ';
            if(const Text several=apart(q);!several.empty())word+=several;
            else if(letter(q)&&!digit(q))word+=q;
            else end(q);
        };
        if(!isJapanese(rom)){
        // The script has a byte for a letter; from 0xEF on they steer, and 0xF1 has a value.
        for(size_t i=kScript;i<kScriptEnd;i++){
            const unsigned c=rom[i];
            if(c<0xEF){put(c);continue;}
            end(u' ');
            i+=c==0xF1?3:c<0xFF?1:0;
        }
        // Names, things and what is said of them have two.
        for(const auto& [a,b]:{std::array<size_t,2>{0xCFA000,0xD14000},{0xD1EE78,0xD25000}})for(size_t i=a;i<b;i+=2)put(rom[i]|unsigned(rom[i+1])<<8);
        end(u' ');
        }
        auto out=std::make_shared<Spelling>();
        for(const auto& [from,to]:{std::pair{&whole,&out->whole},{&begun,&out->begun}})for(const auto& [looks,ways]:*from)
            (*to)[looks]=std::max_element(ways.begin(),ways.end(),[&](const auto& a,const auto& b){
                const auto slip=[](const Text& t){for(size_t i=1;i<t.size();i++)if(t[i]=='I'&&((t[i-1]>='a'&&t[i-1]<='z')||t[i-1]>=0xDF))return 0;return 1;};
                return std::tuple(slip(a.first),a.second,a.first)<std::tuple(slip(b.first),b.second,b.first);})->first;
        return is=out;
    }
    // Every letter by the number the game's texts have for it, in Unicode; kSign: one without a name.
    static Text numbered(const uint8_t* rom){
        Text all;
        if(isJapanese(rom)){codes(rom,[&](unsigned,const uint8_t*,char16_t is){all+=is;});return all;}
        const bool rows=byRows(rom);
        bool russian=false;
        for(int n=0;n<0xF0;n++){
            const char16_t plain=char16_t(n+32);
            const auto shape=large(rom,n,rows);
            // Some have spaces of other widths besides the usual one; one pixel only parts a sign from its word.
            const bool empty=rom[kWidths+n]>1&&rom[kWidths+n]<8&&std::all_of(shape.begin(),shape.end(),[](auto c){return !c;});
            char16_t is=n&&n!=64&&!empty?named(glyph::large,whole(shape)):u' ';
            if(n<95&&(is==kSign||is==plain||(is==u'I'&&(plain==u'l'||plain==u'_'))))is=plain;
            // Those that stand where ASCII has others.
            static constexpr std::pair<char16_t,char16_t> others[]={{'#',0xB7},{'<',0x201C},{'>',0x201D},{'\\',0x3B2},{'^',0x3A9},{'[',0x3B1},{']',0x3B3},{'{','['},{'}',']'},{0x7F,0x3B2},{'|',kSign}};
            for(const auto& [from,to]:others)if(is==from){is=to;break;}
            russian|=is==0x416;
            all+=is;
        }
        // Inside a word it is no beta.
        int within=0;
        for(size_t i=kScript+1;i+1<kScriptEnd;i++)within+=rom[i]==95&&rom[i-1]>64&&rom[i-1]<91&&rom[i+1]>64&&rom[i+1]<91;
        if(within>50)all[95]=0xDF;
        if(russian)for(size_t n=95;n<all.size();n++)for(const auto& q:glyph::likes)if(all[n]==q.latin){all[n]=q.cyrillic;break;}
        return all;
    }
    static bool letter(char16_t c){
        if(c<128)return std::isalnum(c)!=0;
        return (c>=0xC0&&c<0x2000&&c!=0xD7&&c!=0xF7)||(c>=0x3041&&c<0xA000&&c!=0x30FB&&c!=0x30FC&&c!=0x4E00&&c!=0x53E3)||(c>=0xFF10&&c<0xFF5B&&c!=0xFF29&&std::isalnum(c-0xFEE0));
    }
    static bool digit(char16_t c){return c>='0'&&c<='9';}

    // Pieces of text with their place: x of the first ink, width of the original.
    struct Run{Text words;int x,wide;std::vector<int> spots;int moved=0;float cell=0;};   // spots: of every letter, from x on; of its square, where they have some
    struct Hit{const Letter* l;int x;};
    static bool parse(const Font& font,const std::vector<unsigned>& column,int x,std::vector<Hit>& out,std::vector<uint8_t>& dead){
        const int n=int(column.size());
        while(x<n&&!column[x])x++;
        if(x>=n)return true;
        if(dead[size_t(x)])return false;
        uint64_t key=seed;
        std::array<uint64_t,17> keys{};
        for(int w=1;w<=16&&x+w<=n;w++)keys[w]=key=hash(key,column[x+w-1]);
        for(int w=std::min(16,n-x);w;w--){
            const auto i=font.all.find(keys[w]);
            if(i==font.all.end()||i->second.wide!=w||(w==1&&x+1<n&&column[x+1]==column[x]))continue;   // a solid bar is no row of strokes
            out.push_back({&i->second,x});
            if(parse(font,column,x+w,out,dead))return true;
            out.pop_back();
        }
        dead[size_t(x)]=1;
        return false;
    }
    // A small l and a capital I are the same stroke: the cartridge has nearly all words, and in the rest what
    // stands around it tells.
    static void spell(const Font& font,Text& s){
        if(!font.russian)guess(s);
        if(font.words)for(size_t i=0,e;i<s.size();i=e+1){
            for(e=i;e<s.size()&&letter(s[e])&&!digit(s[e]);)e++;
            Text looks=s.substr(i,e-i);
            std::replace(looks.begin(),looks.end(),u'l',u'I');
            if(looks.find(u'I')==looks.npos)continue;
            size_t b=i;
            while(b&&s[b-1]==u' ')b--;
            auto q=b&&opens(s[b-1])?font.words->whole.find(u"."+looks):font.words->whole.end();
            if(q!=font.words->whole.end());
            else if(e-i<3)q=font.words->whole.find(beside(looks,i?s[i-1]:u' ',e<s.size()?s[e]:u' '));
            else q=font.words->whole.find(looks);
            if(q==font.words->whole.end()&&(q=font.words->begun.find(looks),q==font.words->begun.end()||e<s.size()))continue;
            s.replace(i,e-i,q->second);
        }
        // Who stutters begins the same word again.
        for(size_t i=s.size();i-->0;)if((s[i]=='I'||s[i]=='l')&&i+2<s.size()&&s[i+1]=='-'&&(!i||!letter(s[i-1])))s[i]=s[i+2]=='l'?'l':s[i+2]=='I'||s[i+2]=='i'?'I':s[i];
    }
    // Three letters are the same in both Japanese alphabets: what stands beside them tells.
    static bool shared(char16_t c){return c==0x3078||c==0x3079||c==0x307a;}
    static void kana(const Font& font,Text& s){
        if(font.words)for(size_t i=0;i<s.size();i++)if(shared(s[i])){
            const Text beside={i?s[i-1]:u' ',s[i],i+1<s.size()?s[i+1]:u' '};
            auto q=font.words->whole.find(beside);
            if(q==font.words->whole.end())q=font.words->begun.find(beside.substr(0,2));
            if(q!=font.words->whole.end()&&q!=font.words->begun.end())s[i]=q->second[0];
        }
    }
    static void guess(Text& s){
        const auto small=[](char16_t c){return (c>='a'&&c<='z')||(c>=0xDF&&c<0x100)||c==0x153;};
        const auto big=[](char16_t c){return (c>='A'&&c<='Z')||(c>=0xC0&&c<0xDF)||c==0x152;};
        for(size_t i=0;i<s.size();i++)if(s[i]=='I'){
            const char16_t b=i?s[i-1]:u' ',a=i+1<s.size()?s[i+1]:u' ';
            const bool first=!small(b)&&!big(b);
            if(first)s[i]=(a<128?std::strchr("aeiuy",a)&&a:small(a))?'l':a=='o'&&s.compare(i+1,3,u"oni")?'l':a=='I'&&i+2<s.size()&&small(s[i+2])?'l':'I';
            else if(small(b)||small(a))s[i]='l';
        }
    }
    // Of the Russian letters some look like Latin ones, and one like a 3. A word is of one alphabet.
    static void alphabet(Text& s){
        const auto find=[](char16_t c){return std::find_if(std::begin(glyph::likes),std::end(glyph::likes),[&](const auto& q){return q.latin==c;});};
        for(size_t i=0;i<s.size();){
            size_t e=i;
            bool latin=false,number=true;
            for(;e<s.size()&&(letter(s[e])||s[e]=='-');e++){
                const char16_t c=s[e];
                number&=digit(c);
                latin|=c<0x400&&!digit(c)&&c!='-'&&find(c)==std::end(glyph::likes);
            }
            if(!latin&&!number)for(size_t j=i;j<e;j++)if(const auto q=find(s[j]);q!=std::end(glyph::likes)&&(!digit(s[j])||j==i||!digit(s[j-1])))s[j]=q->cyrillic;
            i=e+1;
        }
    }
    // French has a few signs of several letters.
    static Text apart(char16_t c){
        static constexpr const char16_t* several[]={u"ur",u"ra",u"ill",u"ff",u"oi"};
        return c>=0xe000&&c<0xe005?several[c-0xe000]:u"";
    }
    static bool read(const Font& font,const std::vector<unsigned>& column,std::vector<Run>& runs,std::vector<std::array<int,2>>* marks=nullptr){
        std::vector<Hit> s;
        std::vector<uint8_t> dead(column.size());
        if(!parse(font,column,0,s,dead)||s.empty())return false;
        for(size_t i=0;i<s.size();i++){
            const char16_t c=s[i].l->c,b=i?s[i-1].l->c:u' ';
            const int x=s[i].x,gap=i?x-s[i-1].x-s[i-1].l->wide:0;
            if(c==kSign){if(marks)marks->push_back({x,x+s[i].l->wide});continue;}
            if(!i||gap>9||b==kSign)runs.push_back({{},x,0,{},0,font.cell});
            // A 1 keeps its distance from what follows.
            else if(!font.cell&&gap>(digit(b)&&(digit(c)||(c<128&&std::strchr(".,!?%:",c)))?4:2)-(i&&s[i-1].l->close))runs.back().words+=u' ',runs.back().spots.push_back(0);
            if(const Text several=apart(c);!several.empty())
                for(size_t n=0;n<several.size();n++)runs.back().words+=several[n],runs.back().spots.push_back(x-runs.back().x+int(n)*s[i].l->wide/int(several.size()));
            else
            runs.back().words+=c,runs.back().spots.push_back(x-runs.back().x-(font.cell?s[i].l->left:0));
            runs.back().wide=x+s[i].l->wide-runs.back().x;
        }
        for(auto& r:runs){if(font.russian)alphabet(r.words);if(font.cell)kana(font,r.words);else spell(font,r.words);}
        return true;
    }

    // A line that somebody painted: every letter of it is nearly one of the font, all on one level, which is returned.
    static std::optional<int> painted(const Font& font,const std::vector<unsigned>& column,std::vector<Run>& runs){
        for(int wide=0;unsigned c:column){
            wide=c?wide+1:0;
            if(wide>48)return std::nullopt;           // the rim of a window
        }
        std::vector<Near> all;
        std::vector<int> ends;
        for(int x=0,n=int(column.size());x<n;){
            if(!column[size_t(x)]){x++;continue;}
            int e=x;
            while(e<n&&column[size_t(e)])e++;
            auto some=touching(font,column,x,e);
            if(some.empty()){
                const auto [q,low]=alike(font,column,x,e);
                if(!q)return std::nullopt;
                some.push_back({q,x,low});
            }
            for(size_t i=0;i<some.size();i++)all.push_back(some[i]),ends.push_back(i+1<some.size()?some[i+1].x:e);
            x=e;
        }
        int letters=0,low=0,astray=0;
        for(const auto& q:all)if(letter(q.letter->c)&&!letters++)low=q.low;
        if(letters<6)return std::nullopt;
        for(size_t i=0;i<all.size();i++){
            if(!apart(all[i].letter->c).empty())return std::nullopt;
            if(letter(all[i].letter->c)&&all[i].low!=low&&++astray*5>letters)return std::nullopt;    // one may have a shorter foot
            const int gap=i?all[i].x-ends[i-1]:0;
            if(!i||gap>9)runs.push_back({{},all[i].x,0,{}});
            else if(gap>2)runs.back().words+=u' ',runs.back().spots.push_back(0);
            runs.back().words+=all[i].letter->c;runs.back().spots.push_back(all[i].x-runs.back().x);
            runs.back().wide=ends[i]-runs.back().x;
        }
        for(auto& r:runs){if(font.russian)alphabet(r.words);spell(font,r.words);}
        return low;
    }

    void over(int X,int Y,Color c,float a){
        if(a<=0||unsigned(X)>=unsigned(W*k)||unsigned(Y)>=unsigned(H*k))return;
        Color& d=px[size_t(Y)*W*k+X];
        if(a>=.998f){d=c|0xff000000u;return;}
        Color out=0;
        for(int s:{0,8,16})out|=Color(float(c>>s&255)*a+float(d>>s&255)*(1-a)+.5f)<<s;
        d=out|Color((a+float(d>>24)/255*(1-a))*255+.5f)<<24;
    }
    void stamp(const opening::Shape& q,int x,int y,Color c){
        for(int v=0;v<q.h;v++)for(int u=0;u<q.w;u++)over(q.x+x+u,q.y+y+v,c,q.cover[size_t(v)*q.w+u]);
    }
    // A line of words: its capitals as high as the game's. On a page it is no wider than it was;
    // where it grows while someone speaks, no letter may move for those that follow.
    static constexpr float em=7.1f/opening::capital,loose=.98f;
    static const opening::Letter& outline(char16_t c){
        if(c<128)return opening::own[std::max<int>(c,32)-32];
        const auto* i=std::lower_bound(std::begin(opening::more),std::end(opening::more),c,[](const auto& q,char16_t to){return q.c<to;});
        return i==std::end(opening::more)||i->c!=c?opening::own[0]:i->letter;
    }
    static const opening::Letter& strong(char16_t c){
        if(c<128)return opening::bold[c-32];
        return std::find_if(std::begin(opening::heavy),std::end(opening::heavy)-1,[&](const auto& q){return q.c==c;})->letter;
    }
    static float wide(const Text& words){
        float w=0;
        for(char16_t l:words)w+=outline(l).wide*em;
        return w;
    }
    // By how many of the original's pixels it is too wide where nothing squeezes it.
    static int excess(const Run& r){return r.cell?r.moved:r.moved+std::max(0,int(std::ceil(wide(r.words)*loose-float(r.wide)-.8f)));}
    template<class Put>
    static void set(const Run& r,float x,float y,int k,bool steady,const Put& put){
        const float squeeze=steady?loose:std::clamp((r.wide+1.5f)/wide(r.words),.8f,1.f);
        float at=x+r.x-.2f;
        for(size_t i=0;i<r.words.size();i++){
            const auto& g=outline(r.words[i]);
            // After the mark that begins a speech, in line with the lines below.
            if(steady&&i==1&&r.words[0]=='@')at=x+r.x+r.spots[i]-.2f;
            // In the middle of its square: the ink begins one pixel in, and is an em less one wide and high.
            const float e=r.cell/1000;
            const auto q=r.cell?opening::draw({0,g.mark,x+r.x+r.spots[i]+.55f,y+(r.cell-1)*.5f+.377f*r.cell,e,e,0},float(k),0,0)
                :opening::draw({0,g.mark,at,y+7.8f,em*squeeze/1000,em/1000,0},float(k),0,0);
            for(int v=0;v<q.h;v++)for(int u=0;u<q.w;u++)if(const float a=q.cover[size_t(v)*q.w+u];a>0)put(q.x+u,q.y+v,a);
            at+=g.wide*em*squeeze;
        }
    }
    void write(const Run& r,int x,int y,Color c){
        set(r,float(x),float(y),k,false,[&](int X,int Y,float a){over(X,Y,c,a);});
    }

    // What somebody says, line by line, wherever it has scrolled to; and who it is.
    struct Line{Run run;int y;Color ink,paper;std::vector<int> pixels,signs;};   // signs: what among it is no letter
    // In the panel at the foot of the screen, or, without one, anywhere on it.
    std::vector<Line> speech(const FieldFrame& f,bool panel=true)const{
        std::vector<Line> out;
        if(!look::clean())return out;              // they stay in their own pixels
        if(f.talk.size()!=size_t(H)||f.video.n<0x18000)return out;
        std::vector<uint8_t> told(W*H);
        for(int y=panel?104:0;y<H;y++){
            const auto [side,down]=f.talk[size_t(std::min(H-1,panel?std::max(y,124):y))];
            const int from=y+down;
            if(from&7)continue;
            std::vector<unsigned> column(W+16);
            std::vector<int> inks(W+16);
            bool single=true;
            // White on black: the paper is a color too.
            for(int v=0;v<16;v++)for(int x=0;x<W;x++)if(const int q=int(at(f,0,x+side,from+v));q&&shade(f,q)){
                int& ink=inks[size_t(x)];
                single&=!ink||ink==q;ink=q;column[size_t(x)]|=1u<<v;
            }
            if(!single)continue;
            // The button to press stands out in a color of its own: every stretch of one color by itself.
            struct Part{int from,to,ink;};
            std::vector<Part> parts;
            for(int x=0;x<W;x++)if(const int q=inks[size_t(x)]){
                if(parts.empty()||parts.back().ink!=q)parts.push_back({x,x+1,q});
                else parts.back().to=x+1;
            }
            if(parts.empty()||parts.size()>7)continue;
            std::vector<Line> line;
            int moved=0;
            for(const auto& p:parts){
            std::vector<Run> runs;
            std::vector<std::array<int,2>> marks;
            std::vector<unsigned> own(W+16);
            std::copy(column.begin()+p.from,column.begin()+p.to,own.begin()+p.from);
            if(!read(font,own,runs)&&(runs.clear(),!read(signs,own,runs,&marks))){
                if(parts.size()<2||p.to-p.from>16){line.clear();break;}
                runs.clear();marks.assign(1,{p.from,p.to});       // a sign, as it is
            }
            if(runs.empty())runs.emplace_back();
            Line l{{},y,shade(f,p.ink)|0xff000000u,0,{},{}};
            for(int v=std::max(0,-y);v<16&&y+v<H;v++)for(int x=0;x<W;x++)if(own[size_t(x)]>>v&1)l.pixels.push_back((y+v)*W+x);
            for(const auto& m:marks)for(auto i=l.pixels.begin();i!=l.pixels.end();)
                if(*i%W>=m[0]&&*i%W<m[1])l.signs.push_back(*i),i=l.pixels.erase(i);else ++i;
            // What follows gives way where the words before it have become wider.
            for(auto& r:runs){
                if(r.words.size()&&parts.size()>1)r.x+=moved,r.moved=moved,moved=excess(r);
                l.run=std::move(r);line.push_back(l);l.pixels.clear();l.signs.clear();
            }
            }
            if(line.empty())continue;
            bool fresh=false;
            for(const auto& l:line)for(const auto* list:{&l.pixels,&l.signs})for(const int i:*list)fresh|=!told[i],told[i]=1;
            if(!fresh)continue;
            for(auto& l:line)out.push_back(std::move(l));
            y+=8;
        }
        return out;
    }
    // text: the picture from line 111 on. Without words where it is to stay in its own pixels.
    std::optional<Line> name(const FieldFrame& f,const Image& text)const{
        std::vector<unsigned> column(W+16);
        Line l{{},-1,0,0,{},{}};
        for(int i=0;i<128;i++){
            const unsigned a=f.objects.u16(8*size_t(i)),b=f.objects.u16(8*size_t(i)+2),c=f.objects.u16(8*size_t(i)+4);
            const int y=int(a&255),x=int(b&511);
            const int size=8<<(b>>14);             // the original has larger pictures, and so have some translations
            if(a>>8&3||a>>14||size>16||y<111||y>116||(c>>10&3)||c>>12!=15||x>=W)continue;
            if(l.y>=0&&l.y!=y)return std::nullopt;
            l.y=y;
            for(int v=0;v<size;v++)for(int u=0;u<size;u++)if(const unsigned q=f.video.get(0x10000+32*size_t((c&1023)+unsigned(v/8*(f.io.u16(0)>>6&1?size/8:32)+u/8))+4*size_t(v&7)+size_t(u&7)/2)>>(u&1?4:0)&15){
                column[size_t(x+u)]|=1u<<v;l.ink=shade(f,256+240+int(q))|0xff000000u;
                if(x+u<W)l.pixels.push_back((y+v)*W+x+u);
            }
        }
        if(l.y>=0&&!look::clean())return l;
        std::vector<Run> runs;
        if(l.y<0||!read(small,column,runs)||runs.size()!=1)return std::nullopt;
        l.run=std::move(runs[0]);
        l.paper=text.pixel[size_t(7)*W+2];
        return l;
    }

    // One of the bold letters with a line around it, in the box of the original.
    const opening::Shape& badge(char16_t c,int w,int h,bool line){
        auto [i,fresh]=shapes.try_emplace({c,w,h,line});
        auto& q=i->second;
        if(!fresh)return q;
        if(line){
            const auto& in=badge(c,w,h,false);
            const float reach=.95f*k;
            const int r=int(reach+1);
            q.x=in.x-r;q.y=in.y-r;q.w=in.w+2*r;q.h=in.h+2*r;q.cover.assign(size_t(q.w)*q.h,0.f);
            for(int y=0;y<in.h;y++)for(int x=0;x<in.w;x++)if(const float a=in.cover[size_t(y)*in.w+x];a>0)
                for(int j=-r;j<=r;j++)for(int n=-r;n<=r;n++){
                    float& to=q.cover[size_t(y+j+r)*q.w+x+n+r];
                    to=std::max(to,a*std::clamp(reach+.5f-std::sqrt(float(j*j+n*n)),0.f,1.f));
                }
            return q;
        }
        if(c=='<'||c=='>'||c=='|'){
            // Half a disc that points to the side, or down.
            q.x=q.y=0;q.w=w*k;q.h=h*k;q.cover.resize(size_t(q.w)*q.h);
            for(int y=0;y<q.h;y++)for(int x=0;x<q.w;x++){
                const bool down=c=='|';
                const float along=float(down?h:w),u=(down?y+.5f:x+.5f)/k,side=c=='<'?along-u:u,r=(down?w:h)*.5f,v=((down?x+.5f:y+.5f)/k-r)/r,o=std::max(0.f,side-along*.25f)/(along*.75f);
                q.cover[size_t(y)*q.w+x]=std::clamp(.5f+(1-std::sqrt(o*o+v*v))*r*k,0.f,1.f);
            }
            return q;
        }
        const auto& g=strong(c);
        const bool tall=(c>='0'&&c<='9')||(c>='A'&&c<='Z')||c>=128;
        const float em=(tall?h:6.f)/opening::capital/1000;
        const auto probe=opening::draw({0,g.mark,0,0,em,em,0},64,0,0);
        const float l=probe.x/64.f,t=probe.y/64.f,own=(probe.w-1)/64.f,high=probe.h/64.f;
        const float stretch=tall?std::clamp((w+.3f)/own,.75f,1.3f):1.f;
        q=opening::draw({0,g.mark,w*.5f-(l+own*.5f)*stretch,tall?float(h):h*.5f-t-high*.5f,em*stretch,em,0},float(k),0,0);
        return q;
    }

    // Where each line of each layer comes from: some pages set their text line by line.
    struct Scroll{std::array<int,4> h{},v{};};
    std::array<Scroll,160> scroll;

    bool update(const FieldFrame& f,const std::array<Scroll,160>& lines,const std::vector<uint8_t>& bare,int scale){
        // Only again when something of it is new. The feather that points moves all the time; it is
        // taken off and put back by itself.
        std::vector<uint8_t> now;
        const auto keep=[&](const FieldFrame::RegionView& v,size_t from,size_t n){if(from+n<=v.n)now.insert(now.end(),v.p+from,v.p+from+n);};
        keep(f.io,0,0x60);keep(f.pal,0,0x400);keep(f.video,0,0x18000);
        std::array<uint8_t,0x400> figures{};
        std::vector<uint16_t> hand;
        for(int i=0;i<128;i++){
            const unsigned tile=f.objects.u16(8*size_t(i)+4)&1023;
            const bool points=tile>=608&&tile<612&&!(f.objects.u16(8*size_t(i))&0x300);
            for(size_t j=8*size_t(i);j<8*size_t(i)+6;j++)if(!points)figures[j]=uint8_t(f.objects.get(j));
            if(points)for(int j=0;j<3;j++)hand.push_back(uint16_t(f.objects.u16(8*size_t(i)+2*size_t(j))));
        }
        now.insert(now.end(),figures.begin(),figures.end());
        now.insert(now.end(),reinterpret_cast<const uint8_t*>(&lines),reinterpret_cast<const uint8_t*>(&lines)+sizeof lines);
        if(only)now.insert(now.end(),only->begin(),only->end());
        now.push_back(uint8_t(scale));now.push_back(look::clean());now.insert(now.end(),bare.begin(),bare.end());
        const bool same=now==before;
        if(same&&(!good||hand==pointed))return good;
        before.swap(now);pointed=hand;
        if(k!=scale)shapes.clear();
        k=scale;scroll=lines;
        if(!same)good=make(f,bare),made++;
        else for(auto i=under.rbegin();i!=under.rend();++i)px[i->first]=i->second;
        under.clear();
        if(good)point(f);
        return good;
    }
    // The windows the game opens over the field: only what stands in front of it, compared where
    // window says so.
    const std::vector<uint8_t>* only=nullptr;
    bool over(const FieldFrame& f,const std::vector<uint8_t>& bare,const std::vector<uint8_t>& window,int scale){
        std::array<Scroll,160> lines;
        if(f.talk.size()!=size_t(H))return false;
        for(int y=0;y<H;y++)lines[size_t(y)].h[0]=f.talk[size_t(y)][0],lines[size_t(y)].v[0]=f.talk[size_t(y)][1];
        only=&window;
        const bool done=update(f,lines,bare,scale);
        only=nullptr;
        return done;
    }
    std::vector<uint16_t> pointed;
    std::vector<std::pair<size_t,Color>> under;      // what the feather covers
    void point(const FieldFrame& f){
        for(size_t i=pointed.size();i;){
            i-=3;
            const unsigned a=pointed[i],b=pointed[i+1],c=pointed[i+2];
            const int w=a>>14==1?16:8,h=a>>14==2?16:8,x0=int(b&511)-(b&256?512:0),y0=int(a&255)-((a&255)>=160?256:0);
            for(int y=0;y<h;y++)for(int x=0;x<w;x++){
                const int u=b>>12&1?w-1-x:x,v=b>>13&1?h-1-y:y,X=x0+x,Y=y0+y;
                const unsigned q=f.video.get(0x10000+32*size_t((c&1023)+v/8*(w/8)+u/8)+4*(v&7)+(u&7)/2)>>(u&1?4:0)&15;
                if(!q||unsigned(X)>=unsigned(W)||unsigned(Y)>=unsigned(H))continue;
                const Color ink=shade(f,256+int(c>>12)*16+int(q))|0xff000000u;
                for(int j=0;j<k;j++)for(int n=0;n<k;n++){
                    const size_t at=size_t(Y*k+j)*W*k+X*k+n;
                    under.push_back({at,px[at]});px[at]=ink;
                }
            }
        }
    }
    static Color shade(const FieldFrame& f,int i){
        const unsigned v=f.pal.u16(2*size_t(i));
        const auto up=[&](unsigned n){n&=31;return Color(n<<3|n>>2);};
        return up(v)<<16|up(v>>5)<<8|up(v>>10);
    }

    // The palette index a layer has at a place of its map.
    static unsigned at(const FieldFrame& f,int n,int u,int v){
        const unsigned c=f.io.u16(8+2*size_t(n)),size=c>>14;
        const int col=(u&511)>>3&(size&1?63:31),row=(v&511)>>3&(size&2?63:31);
        const int block=(row/32)*(size==3?2:1)+col/32;
        const unsigned e=f.video.u16((c>>8&31)*0x800+size_t(block)*0x800+2*(size_t(row&31)*32+(col&31)));
        const int a=e&1024?7-(u&7):u&7,b=e&2048?7-(v&7):v&7;
        const size_t base=(c>>2&3)*0x4000;
        if(c>>7&1)return f.video.get(base+64*(e&1023)+8*b+a);
        const unsigned q=f.video.get(base+32*(e&1023)+4*b+a/2)>>(a&1?4:0)&15;
        return q?(e>>12)*16+q:0;
    }

    bool make(const FieldFrame& f,const std::vector<uint8_t>& bare){
        const unsigned d=f.io.u16(0);
        const unsigned blend=f.io.u16(0x50)>>6&3;
        if((d&7)||f.video.n<0x18000||bare.size()!=W*H)return false;
        if(!only&&(d&0xe000||(blend==1&&f.io.u16(0x50)&63)))return false;
        const unsigned front=f.io.u16(8)&3;
        const auto color=[&](int i){return shade(f,i);};
        // The figures and letters, by themselves.
        std::vector<Obj> objs;
        for(int i=0;i<128&&d&0x1000;i++){
            const unsigned a=f.objects.u16(8*i),b=f.objects.u16(8*i+2),c=f.objects.u16(8*i+4);
            if(const unsigned pri=c>>10&3;only&&pri>front&&!(pri<2&&c>>12>=12))continue;
            if(a>>8&1){if(a>>14<3&&(a&255)<160)return false;continue;}
            if(a>>9&1||a>>14==3)continue;
            static constexpr int wide[3][4]={{8,16,32,64},{16,32,32,64},{8,8,16,32}},high[3][4]={{8,16,32,64},{8,8,16,32},{16,32,32,64}};
            Obj o{int(b&511),int(a&255),wide[a>>14][b>>14],high[a>>14][b>>14],int(c>>10&3),int(c>>12),{}};
            if(o.x>=256)o.x-=512;
            if(o.y>=160)o.y-=256;
            if(o.x>=W||o.x+o.w<=0||o.y+o.h<=0||o.y>=H)continue;
            if(a>>10&3||a>>13&1)return false;
            o.art.resize(size_t(o.w)*o.h);
            bool any=false;
            for(int y=0;y<o.h;y++)for(int x=0;x<o.w;x++){
                const int u=b>>12&1?o.w-1-x:x,v=b>>13&1?o.h-1-y:y;
                const size_t tile=((c&1023)+(d>>6&1?v/8*(o.w/8):v/8*32)+u/8)&1023;
                const unsigned q=f.video.get(0x10000+32*tile+4*(v&7)+(u&7)/2)>>(u&1?4:0)&15;
                o.art[size_t(y)*o.w+x]=uint8_t(q);any|=q!=0;
            }
            if(any&&((c&1023)<608||(c&1023)>=612))objs.push_back(std::move(o));
        }
        // The four layers as palette indices.
        struct Layer{bool on=false;int pri=0;std::vector<uint8_t> art;std::vector<uint8_t> piece;};
        std::array<Layer,4> layers;
        // Writing over a scene is there only between its two edges, and off again when the frame ends.
        for(int n=0;n<(only?1:4);n++)if(only||d>>(8+n)&1){
            Layer& l=layers[n];
            const unsigned c=f.io.u16(8+2*size_t(n));
            l.on=true;l.pri=c&3;l.art.assign(W*H,0);
            for(int y=0;y<H;y++)for(int x=0;x<W;x++)l.art[y*W+x]=uint8_t(at(f,n,x+scroll[y].h[n],y+scroll[y].v[n]));
        }
        // The original's picture out of them.
        std::vector<int8_t> top(W*H,-1);     // which layer shows, 4 for a figure
        solid.assign(W*H,0);bright=0;
        std::vector<Color> plain(W*H,color(0));
        std::vector<uint8_t> empty=bare;       // the paper of a window never is, however dark it gets
        for(int pri=3;pri>=0;pri--){
            for(int n=3;n>=0;n--)if(layers[n].on&&layers[n].pri==pri)
                for(int i=0;i<W*H;i++)if(const int q=layers[n].art[i]){plain[i]=color(q);top[i]=int8_t(n);if((q&15)==13||(q&15)==14)empty[i]=0;}
            for(size_t i=objs.size();i--;)if(objs[i].pri==pri){
                const Obj& o=objs[i];
                for(int y=std::max(0,-o.y);y<o.h&&o.y+y<H;y++)for(int x=std::max(0,-o.x);x<o.w&&o.x+x<W;x++)
                    if(const int q=o.art[size_t(y)*o.w+x])plain[(o.y+y)*W+o.x+x]=color(256+16*o.pal+q),top[(o.y+y)*W+o.x+x]=4;
            }
        }
        // A single color behind everything is no more a thing than black would be.
        int sheet=-1;
        for(int pri=3;pri>=0&&sheet<0;pri--)for(int n=3;n>=0&&sheet<0;n--)if(layers[n].on&&layers[n].pri==pri&&std::any_of(layers[n].art.begin(),layers[n].art.end(),[](int q){return q!=0;}))sheet=n;
        if(only)sheet=-1;
        if(sheet>=0&&std::any_of(layers[sheet].art.begin(),layers[sheet].art.end(),[&](int q){return q!=layers[sheet].art[0];}))sheet=-1;
        // Its colors may be a frame apart while they fade, and so may a cursor.
        int wrong=0;
        for(int i=0;i<W*H;i++){
            if(!only||(*only)[i])wrong+=opening::apart(top[i]<0?0:plain[i],f.screen.pixel[i])>40;
            if(empty[i]||top[i]<0||top[i]==sheet)continue;
            solid[i]=1;
            bright=std::max({bright,int(plain[i]>>16&255),int(plain[i]>>8&255),int(plain[i]&255)});
        }
        if(wrong>(only?150:400))return false;

        px.assign(size_t(W*k)*H*k,0);
        for(int pri=3;pri>=0;pri--){
            for(int n=3;n>=0;n--)if(layers[n].on&&layers[n].pri==pri&&n!=sheet)paint(f,n,layers[n].art,empty,top,color);
            std::vector<uint8_t> done(objs.size());
            for(size_t i=objs.size();i--;)if(objs[i].pri==pri&&!done[i])figure(objs,i,done,color);
        }
        return true;
    }

    // The windows over what lies behind them, with a soft shade that falls to the lower right.
    template<class Back>
    void lay(std::vector<uint8_t>& out,int w,int h,int ox,int oy,const Back& back)const{
        std::vector<float> shade(size_t(w)*h,0.f);
        for(int i=0;i<W*H;i++)if(solid[i])if(const int x=i%W+ox+2,y=i/W+oy+3;x<w&&y<h)shade[size_t(y)*w+x]=1;
        shade=opening::soften(shade,w,h,2.6f);
        parallel::rows(h*k,[&](int from,int to){for(int Y=from;Y<to;Y++){
            uint8_t* to3=&out[size_t(3)*Y*w*k];
            const float v=std::clamp((Y+.5f)/k-.5f,0.f,h-1.01f),b=v-int(v);
            const int inY=Y-oy*k;
            for(int X=0;X<w*k;X++,to3+=3){
                const int inX=X-ox*k;
                const Color c=unsigned(inX)<unsigned(W*k)&&unsigned(inY)<unsigned(H*k)?px[size_t(inY)*W*k+inX]:0;
                if(c>>24==255){to3[0]=uint8_t(c>>16);to3[1]=uint8_t(c>>8);to3[2]=uint8_t(c);continue;}
                float q[3];
                back(X,Y,q);
                const float u=std::clamp((X+.5f)/k-.5f,0.f,w-1.01f),a=u-int(u);
                const float* s=&shade[size_t(int(v))*w+int(u)];
                const float dim=(1-.6f*((s[0]*(1-a)+s[1]*a)*(1-b)+(s[w]*(1-a)+s[w+1]*a)*b))*(1-float(c>>24)/255);
                for(int n=0;n<3;n++)to3[n]=uint8_t(std::min(255.f,q[n]*dim+float(c>>(16-8*n)&255)+.5f));
            }
        }});
    }

    // Frames are made of three tiles: a corner, an edge along the top and one down the side.
    // 1, 2, 3 for these; the line, the rim and the paper go to ink. Windows that lie over
    // others keep their outermost pixel free.
    static int frame(const uint8_t* t,int* ink){
        static constexpr char pieces[6][65]={
            "ooooooooooooooooooorrrrroorrrrrroorrrppp" "oorrpppp" "oorrpppp" "oorrpppp",
            "oooooooooooooooorrrrrrrrrrrrrrrrpppppppppppppppppppppppppppppppp",
            "oorrppppoorrppppoorrppppoorrppppoorrppppoorrppppoorrppppoorrpppp",
            "...........ooooo..orrrrr.orrrrrr.orrrppp.orrpppp.orrpppp.orrpppp",
            "........oooooooorrrrrrrrrrrrrrrrpppppppppppppppppppppppppppppppp",
            ".orrpppp.orrpppp.orrpppp.orrpppp.orrpppp.orrpppp.orrpppp.orrpppp"};
        for(int n=0;n<6;n++){
            int o=0,r=0,p=0;
            bool is=true;
            for(int i=0;i<64&&is;i++){
                const char c=pieces[n][i];
                if(c=='.'){is=!t[i];continue;}
                int& known=c=='o'?o:c=='r'?r:p;
                if(!known)known=t[i];
                is=t[i]&&t[i]==known;
            }
            if(!is||o==r||r==p||o==p)continue;
            ink[0]=o;ink[1]=r;ink[2]=p;
            return n%3+1;
        }
        return 0;
    }

    template<class C>
    void paint(const FieldFrame& f,int n,const std::vector<uint8_t>& art,const std::vector<uint8_t>& bare,const std::vector<int8_t>& top,const C& color){
        const bool calm=std::all_of(scroll.begin(),scroll.end(),[&](const Scroll& q){return q.h[n]==scroll[0].h[n]&&q.v[n]==scroll[0].v[n];});
        const int ox=-(scroll[0].h[n]&7),oy=-(scroll[0].v[n]&7);
        // Words in it, each color by itself. They fill two rows of the map from its first line on.
        std::vector<uint8_t> told(W*H);
        std::vector<std::tuple<Run,int,Color>> words;
        const bool clean=look::clean();
        for(int y=-15;y<H&&clean;y++){         // a line may have left at the top but for its foot
            const auto& lie=scroll[size_t(std::max(0,y))];
            const int from=y+lie.v[n],side=lie.h[n];
            if(from&7)continue;
            std::vector<uint8_t> inks;
            for(int v=0;v<8;v++)for(int x=0;x<W;x++)if(const auto q=uint8_t(at(f,n,x+side,from+v));q&&std::find(inks.begin(),inks.end(),q)==inks.end())inks.push_back(q);
            if(inks.empty()||inks.size()>6)continue;
            for(uint8_t one:inks){
                std::vector<unsigned> column(W+16);
                for(int x=0;x<W;x++)for(int v=0;v<16;v++)if(at(f,n,x+side,from+v)==one)column[x]|=1u<<v;
                std::vector<Run> runs;
                if(!read(font,column,runs))continue;
                int letters=0,lines=0,other=0;
                for(const auto& r:runs)for(char16_t c:r.words)(letter(c)?letters:c=='-'?lines:other)++;
                if(!letters&&(lines<3||other))continue;
                bool fresh=false;
                for(int j=std::max(0,y);j<std::min(H,y+20);j++)if(const int v=j+scroll[j].v[n]-from;v>=0&&v<16)
                    for(int x=0;x<W;x++)if(art[j*W+x]==one)fresh|=!told[j*W+x],told[j*W+x]=1;
                if(fresh)for(auto& r:runs)words.push_back({std::move(r),y,color(one)});
            }
        }
        // Lines of a list may begin on any row.
        for(int y=0;y<H-8&&clean;y++){
            const auto free=[&](int x,int v)->uint8_t{return y+v<H&&!told[(y+v)*W+x]?art[(y+v)*W+x]:0;};
            std::vector<uint8_t> inks;
            for(int x=0;x<W&&inks.size()<9;x++)if(const uint8_t q=free(x,0);q&&std::find(inks.begin(),inks.end(),q)==inks.end())inks.push_back(q);
            if(inks.size()>8)continue;
            for(uint8_t one:inks){
                std::vector<unsigned> column(W+16);
                for(int x=0;x<W;x++)for(int v=0;v<11;v++)if(free(x,v)==one)column[x]|=1u<<v;
                std::vector<Run> runs;
                int least=2,level=0;
                if(!read(font,column,runs)){
                    runs.clear();least=4;
                    if(!read(small,column,runs)){
                        runs.clear();
                        // Above a line of letters there is nothing of its color.
                        bool begins=!font.cell&&y;
                        for(int x=0;x<W&&begins;x++)begins=art[(y-1)*W+x]!=one;
                        if(!begins)continue;
                        const auto low=painted(font,column,runs);
                        if(!low)continue;
                        level=*low;
                    }
                }
                int letters=0;
                for(const auto& r:runs)for(char16_t c:r.words)letters+=letter(c)&&(least==2||(c!='I'&&c!='l'));   // so looks the side of a window
                if(letters<least)continue;
                for(int v=0;v<11&&y+v<H;v++)for(int x=0;x<W;x++)if(column[x]>>v&1)told[(y+v)*W+x]=1;
                for(auto& r:runs)words.push_back({std::move(r),y+level,color(one)});
            }
        }
        struct After {std::function<void()> go;~After(){go();}} after{[&]{for(const auto& [r,y,c]:words)write(r,0,y,c);}};
        if(!calm||!clean){
            for(int y=0;y<H;y++)for(int x=0;x<W;x++)if(const int q=art[y*W+x];q&&!told[y*W+x]&&!bare[y*W+x])
                for(int v=0;v<k;v++)std::fill_n(&px[size_t(y*k+v)*W*k+x*k],k,color(q)|0xff000000u);
            return;
        }
        prepareFall();
        parallel::rows(21,[&](int from,int to){for(int row=from;row<to;row++)for(int col=0;col<31;col++){
            const int l=col*8+ox,t=row*8+oy;
            uint8_t a[64],turned[64];
            bool any=false,same=true,cut=false;
            for(int i=0;i<64;i++){
                const int x=l+(i&7),y=t+(i>>3);
                const bool in=unsigned(x)<unsigned(W)&&unsigned(y)<unsigned(H);
                a[i]=in&&!told[y*W+x]?art[y*W+x]:0;cut|=!in;
                any|=a[i]!=0;same&=a[i]==a[0];
            }
            if(!any)continue;
            int kind=0,ink[3]{},turn=0;
            if(!cut&&!same)for(;turn<4&&!kind;turn++){
                for(int i=0;i<64;i++)turned[i]=a[(turn&2?7-(i>>3):i>>3)*8+(turn&1?7-(i&7):i&7)];
                kind=frame(turned,ink);
                if(kind)break;
            }
            if(!kind&&!same&&soft(art,told,l,t)){
                curve(art,told,bare,l,t,color);
                continue;
            }
            if(!kind){
                const Color first=color(a[0]);
                const bool dark=same&&(a[0]&15)!=13&&(a[0]&15)!=14&&((first&0xffffff)==0x212121||!(first&0xffffff));
                for(int i=0;i<64;i++)if(a[i]){
                    const int x=l+(i&7),y=t+(i>>3),at=y*W+x;
                    if(bare[at]||(dark&&top[at]!=n))continue;
                    const Color c=color(a[i])|0xff000000u;
                    for(int v=0;v<k;v++)std::fill_n(&px[size_t(y*k+v)*W*k+x*k],k,c);
                }
                continue;
            }
            const Color inks[3]={color(ink[0]),color(ink[1]),color(ink[2])};
            static constexpr float start[3]={.6f,2.f,4.f},round[3]={4.f,3.f,1.6f};
            for(int Y=0;Y<8*k;Y++)for(int X=0;X<8*k;X++){
                const float u=(turn&1?8*k-1-X+.5f:X+.5f)/k,v=(turn&2?8*k-1-Y+.5f:Y+.5f)/k;
                for(int s=0;s<3;s++){
                    float out=kind==2?start[s]-v:start[s]-u;
                    if(kind==1){
                        const float a1=start[s]+round[s]-u,b1=start[s]+round[s]-v;
                        out=a1>0&&b1>0?std::sqrt(a1*a1+b1*b1)-round[s]:std::max(start[s]-u,start[s]-v);
                    }
                    over(l*k+X,t*k+Y,inks[s],std::clamp(.5f-out*k,0.f,1.f));
                }
            }
        }});
    }

    // Nothing but the line, the rim and the paper of windows, here and as far as curve() looks.
    static bool soft(const std::vector<uint8_t>& art,const std::vector<uint8_t>& told,int l,int t){
        int bank=-1;
        for(int y=std::max(0,t-2);y<std::min(H,t+10);y++)for(int x=std::max(0,l-2);x<std::min(W,l+10);x++)if(const int q=art[y*W+x];q&&!told[y*W+x]){
            const int c=q&15;
            if((c!=1&&c!=9&&c!=13&&c!=14)||(bank>=0&&bank!=q>>4))return false;
            bank=q>>4;
        }
        return true;
    }
    // Steps become curves: every color weighs in from around, and the heaviest has the place. Straight edges stay where they are.
    std::vector<float> fall;               // how much a pixel weighs, by its distance
    void prepareFall(){
        if(fall.size()!=size_t(5*k)){
            fall.resize(size_t(5*k));
            for(int i=0;i<k;i++)for(int j=0;j<5;j++){const float d=j-1.5f-(i+.5f)/k;fall[size_t(5*i+j)]=std::exp(-d*d/(2*.75f*.75f));}
        }
    }
    template<class C>
    void curve(const std::vector<uint8_t>& art,const std::vector<uint8_t>& told,const std::vector<uint8_t>& bare,int l,int t,const C& color){
        for(int cy=std::max(0,t);cy<std::min(H,t+8);cy++)for(int cx=std::max(0,l);cx<std::min(W,l+8);cx++){
            int around[25];
            bool one=true;
            for(int j=0;j<25;j++){
                const int at=std::clamp(cy+j/5-2,0,H-1)*W+std::clamp(cx+j%5-2,0,W-1);
                around[j]=told[at]?-1:bare[at]?0:art[at];
                one&=around[j]==around[0];
            }
            if(one){
                if(around[0]>0)for(int v=0;v<k;v++)std::fill_n(&px[size_t(cy*k+v)*W*k+cx*k],k,color(around[0])|0xff000000u);
                continue;
            }
            for(int Y=0;Y<k;Y++)for(int X=0;X<k;X++){
            std::array<std::pair<int,float>,8> seen{};
            int n=0;
            float all=0;
            for(int j=0;j<25;j++)if(around[j]>=0){
                const float w=fall[size_t(5*Y+j/5)]*fall[size_t(5*X+j%5)];
                int i=0;
                while(i<n&&seen[i].first!=around[j])i++;
                if(i==n){if(n==8)continue;seen[n++]={around[j],0};}
                seen[i].second+=w;all+=w;
            }
            if(!n)continue;
            std::sort(seen.begin(),seen.begin()+n,[](const auto& a,const auto& b){return a.second>b.second;});
            const float first=n>1?std::clamp(.5f+(seen[0].second-seen[1].second)/all*k*.47f,0.f,1.f):1.f;
            // The second lies under the first, so nothing shines through between two colors.
            if(n>1&&seen[1].first&&first<1)over(cx*k+X,cy*k+Y,color(seen[1].first),seen[0].first?1.f:1-first);
            if(seen[0].first)over(cx*k+X,cy*k+Y,color(seen[0].first),first);
        }}
    }

    template<class C>
    void figure(const std::vector<Obj>& objs,size_t i,std::vector<uint8_t>& done,const C& color){
        const Obj& o=objs[i];
        const auto ink=[&](const Obj& q){return color(256+16*q.pal+*std::find_if(q.art.begin(),q.art.end(),[](int v){return v!=0;}));};
        const auto single=[](const Obj& q){
            int one=0;
            for(int v:q.art)if(v){if(one&&v!=one)return false;one=v;}
            return true;
        };
        const bool clean=look::clean();
        if(clean&&o.h==16&&single(o)){
            // Letters stand in a row of small pictures that touch or, one to a letter, overlap.
            std::vector<size_t> line{i};
            int left=o.x,right=o.x+o.w;
            for(bool more=true;more;){
                more=false;
                for(size_t j=0;j<objs.size();j++){
                    const Obj& q=objs[j];
                    if(done[j]||std::find(line.begin(),line.end(),j)!=line.end()||q.y!=o.y||q.h!=16||q.pri!=o.pri||q.pal!=o.pal||!single(q)||ink(q)!=ink(o)||q.x>right||q.x+q.w<left)continue;
                    line.push_back(j);left=std::min(left,q.x);right=std::max(right,q.x+q.w);more=true;
                }
            }
            std::vector<unsigned> column(size_t(right-left));
            for(size_t j:line)for(int x=0;x<objs[j].w;x++)for(int y=0;y<16;y++)
                if(objs[j].art[size_t(y)*objs[j].w+x])column[size_t(objs[j].x-left+x)]|=1u<<y;
            std::vector<Run> runs;
            if(read(font,column,runs)||(runs.clear(),read(small,column,runs))){
                for(size_t j:line)done[j]=1;
                for(const auto& r:runs)write(r,left,o.y,ink(o));
                return;
            }
        }
        done[i]=1;
        if(clean&&o.h==8&&badges(o,color))return;
        for(int y=0;y<o.h;y++)for(int x=0;x<o.w;x++)if(const int q=o.art[size_t(y)*o.w+x]){
            const int X=o.x+x,Y=o.y+y;
            if(unsigned(X)>=unsigned(W)||unsigned(Y)>=unsigned(H))continue;
            const Color c=color(256+16*o.pal+q)|0xff000000u;
            for(int v=0;v<k;v++)std::fill_n(&px[size_t(Y*k+v)*W*k+X*k],k,c);
        }
    }

    // Small capitals and figures with a dark line around them.
    template<class C>
    bool badges(const Obj& o,const C& color){
        struct One{char16_t c;int x,y,w,h,ink;};
        std::vector<One> all;
        // What cannot be used now has its line in color 8.
        const int edge=std::find(o.art.begin(),o.art.end(),1)==o.art.end()&&std::find(o.art.begin(),o.art.end(),8)!=o.art.end()?8:1;
        for(int x=0;x<o.w;){
            const auto column=[&](int u){unsigned c=0;for(int y=0;y<8;y++)if(const int q=o.art[size_t(y)*o.w+u];q>edge)c|=1u<<y;return c;};
            if(!column(x)){x++;continue;}
            int r=x;
            unsigned rows=0;
            uint64_t key=seed;
            int ink=0;
            for(;r<o.w&&column(r);r++)rows|=column(r);
            const int t=std::countr_zero(rows),b=32-std::countl_zero(rows);
            for(int u=x;u<r;u++){
                key=hash(key,column(u)>>t);
                for(int y=t;y<b;y++)if(const int q=o.art[size_t(y)*o.w+u];q>edge){if(ink&&q!=ink)return false;ink=q;}
            }
            const auto* known=std::find_if(std::begin(sheet::badges),std::end(sheet::badges),[&](const auto& q){return q.key==key;});
            if(known==std::end(sheet::badges))return false;
            all.push_back({known->c,x,t,r-x,b-t,ink});
            x=r;
        }
        if(all.empty())return false;
        const Color line=color(256+16*o.pal+edge);
        for(bool rim:{true,false})for(const auto& q:all)
            stamp(badge(q.c,q.w,q.h,rim),(o.x+q.x)*k,(o.y+q.y)*k,rim?line:color(256+16*o.pal+q.ink));
        return true;
    }
};
