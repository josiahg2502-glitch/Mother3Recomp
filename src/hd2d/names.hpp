#pragma once
// The panels of the naming screen, drawn anew at the size of the display: the keyboard, the name and
// what is said about who is named. What is not recognized is left to the caller.
#include "fight.hpp"

struct NamePanels {
    static constexpr int W=Sheet::W,H=Sheet::H;
    Sheet board;
    std::vector<uint8_t> mine;                   // whose pixels are taken
    std::vector<uint8_t> other;                  // beside letters it knows nothing of
    std::vector<uint8_t> before;
    bool said=false;                             // there are words among the figures
    unsigned made=0;                             // how often it was drawn
    Sheet::Font low;                             // its letters in tiles eight rows high: what hangs lower is cut
    void learn(const Cartridge& cart){
        board.learn(cart);
        if(!low.all.empty())return;
        low=board.font;
        for(auto [k,q]:board.font.all){
            std::array<unsigned,16> column{};
            for(size_t x=0;x<16;x++)column[x]=q.column[x]&255;
            Sheet::add(low,column,q.c);
        }
    }

    struct Words{Sheet::Run run;int y;Color ink;};
    std::vector<uint8_t> lastArt,lastLeft;       // what the words were last read from, and what was left of it
    std::vector<int> lastInks,lastInk;
    std::vector<size_t> lastOdd;
    std::vector<Words> lastWords;
    // Every word by itself: the letters of a keyboard stand far apart, and next to signs that have no letter.
    template<class Known>
    static int pieces(const Sheet::Font& font,const std::vector<unsigned>& column,const Known& known){
        int letters=0;
        char16_t last=0;
        for(int x=0,n=int(column.size());x<n;){
            if(!column[size_t(x)]){x++;continue;}
            int r=x+1;
            for(int gap=0;r+gap<n&&gap<6;)if(column[size_t(r+gap)])r+=gap+1,gap=0;else gap++;
            std::vector<unsigned> part(column.begin(),column.begin()+r);
            std::fill_n(part.begin(),x,0u);
            std::vector<Sheet::Run> runs;
            if(Sheet::read(font,part,runs)&&runs.size()==1){
                auto& w=runs[0].words;
                if(w==u"I"&&last=='k')w=u"l";
                last=w.back();
                for(char16_t c:w)letters+=Sheet::letter(c)&&c!='I'&&c!='l';   // so may the sides of a frame look
                known(runs[0],x,r);
            }
            x=r;
        }
        return letters;
    }

    // True when anything of it was recognized.
    bool update(const FieldFrame& f,int k){
        // Its windows are on layer 2, but for one list of the player for the music.
        size_t shows[2]{};
        for(auto t:f.tags)if((t&255)==129||(t&255)==130)shows[(t&255)-129]++;
        const int layer=shows[0]>shows[1]?1:2;
        mine.assign(W*H,0);said=false;
        if(!look::clean())return false;
        if(f.video.n<0x18000||f.tags.size()!=size_t(W*H))return false;
        const auto& pixel=f.screen.pixel;
        std::vector<uint8_t> art(W*H);
        std::array<Color,256> seen{};
        for(int y=0;y<H;y++)for(int x=0;x<W;x++){
            const int i=y*W+x;
            art[size_t(i)]=uint8_t(Sheet::at(f,layer,x+f.hofs[layer],y+f.vofs[layer]));
            if((f.tags[size_t(i)]&255)!=128u+layer)continue;
            Color& c=seen[art[size_t(i)]];
            if(!c)c=pixel[size_t(i)]|0xff000000u;
            else if(opening::apart(c,pixel[size_t(i)])>24)return false;
        }
        std::vector<Words> words;
        std::vector<size_t> odd;
        // The keyboard is one painted sheet, its lines thirteen rows apart.
        std::vector<int> inks;
        for(int q=1;q<256;q++)if(seen[size_t(q)])inks.push_back(q);
        const auto line=[&](int one,int y,int rows=11){
            std::vector<unsigned> column(W+16);
            for(int v=0;v<rows;v++)if(unsigned(y+v)<unsigned(H))for(int x=0;x<W;x++)if(art[size_t(y+v)*W+x]==one)column[size_t(x)]|=1u<<v;
            return column;
        };
        // While a page only fades its words stay the same.
        const bool known=art==lastArt&&inks==lastInks;
        if(known){
            art=lastLeft;odd=lastOdd;words=lastWords;
            for(size_t n=0;n<words.size();n++)words[n].ink=seen[size_t(lastInk[n])];
        }else lastArt=art,lastInks=inks,lastInk.clear();
        // A small letter of Russian, painted in two parts, is not these two.
        const auto joined=[](Sheet::Run& own){
            if(own.spots.size()!=own.words.size())return;
            for(size_t n=0;n+1<own.words.size();n++)if((own.words[n]==0x42c||own.words[n]==0x44c)&&(own.words[n+1]=='I'||own.words[n+1]=='l'||own.words[n+1]=='|'||own.words[n+1]==0x406))
                own.words[n]=0x44b,own.words.erase(n+1,1),own.spots.erase(own.spots.begin()+long(n)+1);
        };
        if(!known)for(int one:inks){
            std::vector<int> lines;
            const auto take=[&](const Sheet::Font& font,int y,const std::vector<unsigned>& column){
                pieces(font,column,[&](const Sheet::Run& r,int from,int to){
                    words.push_back({r,y,seen[size_t(one)]});
                    // The foot of a long L is no full stop.
                    joined(words.back().run);
                    if(auto& own=words.back().run;own.words.size()>2&&own.words[0]=='L'&&own.words[1]=='.'&&Sheet::letter(own.words[2])&&own.spots.size()==own.words.size())
                        own.words.erase(1,1),own.spots.erase(own.spots.begin()+1);
                    for(int x=from;x<to;x++)for(int v=0;v<11;v++)if(column[size_t(x)]>>v&1)art[size_t(y+v)*W+x]=art[size_t(y+v)*W+x-1];   // paper
                });
            };
            // A line begins where most of its letters are read.
            const auto scan=[&](const Sheet::Font& font){for(int y=0;y<H-8;y++){
                int most=1,at=0;
                for(int v=y;v<std::min(y+4,H-8);v++){
                    const auto column=line(one,v);
                    if(v==y&&std::none_of(column.begin(),column.end(),[](unsigned c){return c&1;}))break;
                    // A line of small letters alone begins above them.
                    for(int u=v;u>=std::max(0,v==y?y-3:y);u--)if(const int n=pieces(font,u==v?column:line(one,u),[](const auto&,int,int){});n>most)most=n,at=u;
                }
                if(most<2)continue;
                take(font,at,line(one,at));
                lines.push_back(at);
                y=std::max(y,at+10);
            }};
            scan(board.font);
            // The last line may have a single letter.
            for(size_t n=lines.size();n--;)if(const int y=lines[n]+13;y<H-20&&std::none_of(lines.begin(),lines.end(),[&](int o){return std::abs(o-y)<6;}))
                if(const auto column=line(one,y);std::any_of(column.begin(),column.end(),[](unsigned c){return c;}))take(board.font,y,column),lines.push_back(y);
            // Some signs sit a little higher or lower than the letters beside them.
            for(int y:lines)for(int d:{-1,1,-2,2,-3,3})take(board.font,y+d,line(one,y+d));
            scan(board.small);
            lastInk.resize(words.size(),one);
            if(lines.empty())continue;
            // Two are painted unlike the font: a percent sign, and a ring.
            static constexpr unsigned percent[9]={0xc,0x12,0x92,0x6c,0x10,0x6c,0x92,0x90,0x60},ring[7]={0xfc,0x102,0x201,0x201,0x201,0x102,0xfc};
            for(int y:lines){
                const auto column=line(one,y);
                for(int x=1;x<W;x++){
                    const bool part=std::equal(percent,percent+9,&column[size_t(x)]),round=std::equal(ring,ring+7,&column[size_t(x)]);
                    if(!part&&!round)continue;
                    words.push_back({{part?u"%":u"",x,part?9:7,{}},y,seen[size_t(one)]});
                    for(int u=x;u<x+9;u++)for(int v=0;v<11;v++)if(column[size_t(u)]>>v&1)art[size_t(y+v)*W+u]=art[size_t(y+v)*W+u-1];
                }
            }
            // Some were painted by hand, not quite as they are in the font; these are too far from it.
            struct Painted{char16_t c;int wide,top;unsigned column[7];};     // top: of its ink, in the font with letters side by side
            static constexpr Painted painted[]={
                {0x24,5,0,{0x24,0x4a,0xff,0x52,0x24}},
                {0x3078,7,1,{0xc,0x2,0x1,0x2,0xc,0x10,0x20}},
                {0x3060,7,0,{0x32,0xf,0x22,0x4a,0x4b,0x48,0x3}},
                {0x307a,7,0,{0x18,0x4,0x2,0x4,0x1a,0x25,0x42}},
                {0x307d,7,0,{0x7f,0x0,0x25,0x55,0x7f,0x15,0x23}},
                {0x3063,6,2,{0x2,0x1,0x11,0x11,0x11,0xe}},
                {0x30fb,2,3,{0x3,0x3}},
                {0x30fc,6,4,{0x1,0x1,0x1,0x1,0x1,0x1}},
                {0x7d,3,0,{0x401,0x401,0x7ff}},
                {0xf6,4,-1,{0xf9,0x104,0x104,0xf9}},
                {0xfc,5,-1,{0xfd,0x100,0x100,0x100,0x1fd}},
                {0x63,4,2,{0x1e,0x21,0x21,0x21}},
                {0x7a,5,2,{0x21,0x31,0x29,0x25,0x23}}};
            // Three window colors of the original, whole: their letters are like no others. Where each begins.
            struct Whole{std::u16string_view words;int at[6],wide;unsigned column[47];};
            static constexpr Whole wholes[]={
                {u"\u30d7\u30ec\u30fc\u30f3",{0,9,17,25},32,{0x8,0x108,0x108,0x88,0x78,0x14,0xc,0,0,0x1fc,0x100,0x100,0x80,0x40,0x20,0,0,0x20,0x20,0x20,0x20,0x20,0x20,0,0,0x104,0x104,0x108,0x100,0x80,0x40,0x38}},
                {u"\u30b9\u30c8\u30ed\u30d9\u30ea\u30fc",{0,10,16,24,33,41},47,{0x104,0x84,0x44,0x24,0x54,0x8c,0x100,0,0,0,0x1fc,0x10,0x20,0x40,0,0,0x1fc,0x104,0x104,0x104,0x104,0x1fc,0,0,0xc0,0x20,0x10,0x20,0x48,0x80,0x108,0,0,0x3c,0,0x100,0x100,0x80,0x7c,0,0,0x10,0x10,0x10,0x10,0x10,0x10}},
                {u"\u30b0\u30ec\u30fc\u30d7",{0,9,17,25},32,{0x20,0x110,0x10c,0x88,0x48,0x38,0xc,0,0,0x1fc,0x100,0x100,0x80,0x40,0x30,0,0,0x10,0x10,0x10,0x10,0x10,0x10,0,0,0x8,0x108,0x108,0x88,0x78,0x14,0xc}}};
            // Lines that are all painted stand between those and beside them.
            for(size_t n=0;n<lines.size()&&lines.size()>2&&lines.size()<12;n++)for(int y:{lines[n]-13,lines[n]+13}){
                if(y<2||y>H-12||std::any_of(lines.begin(),lines.end(),[&](int o){return std::abs(o-y)<9;}))continue;
                const auto column=line(one,y);
                if(std::any_of(column.begin(),column.end(),[](unsigned c){return c&0xfc&&!(c>>9);}))lines.push_back(y);
            }
            if(lines.size()>4)for(int y:lines){
                constexpr int above=2,rows=13;
                const auto column=line(one,y-above,rows);
                for(int x=0;x<W;){
                    if(!column[size_t(x)]){x++;continue;}
                    const int from=x;
                    Sheet::Run run{{},x,0,{},0,board.small.cell};
                    int down=0;
                    if(run.cell)for(const auto& q:wholes){
                        const int wide=q.wide;
                        if(x+wide>W||column[size_t(x+wide)]||!std::equal(q.column,q.column+wide,&column[size_t(x)]))continue;
                        run.words=q.words;run.wide=wide;down=above;
                        for(size_t n=0;n<q.words.size();n++)run.spots.push_back(int(std::lround(float(q.at[q.words.size()-1]*int(n))/float(q.words.size()-1)))-1);
                        x+=wide;
                        break;
                    }
                    if(run.words.empty())for(int e;x<W;x=e){
                        e=x+1;
                        for(int gap=0;e+gap<W&&gap<(run.cell?4:1);)if(column[size_t(e+gap)])e+=gap+1,gap=0;else gap++;
                        auto [l,low]=Sheet::alike(board.font,column,x,e);
                        Sheet::Letter own{};
                        unsigned rows=0;
                        for(int u=x;u<e;u++)rows|=column[size_t(u)];
                        for(const auto& q:painted)if(q.wide==e-x){
                            bool same=true;
                            for(int u=0;u<q.wide;u++)same&=column[size_t(x+u)]>>std::countr_zero(rows)==q.column[u];
                            if(same)own.c=q.c,own.wide=q.wide,own.left=q.c==0x30fb?3:q.c==0x30fc,l=&own,low=run.cell?above:std::countr_zero(rows)-q.top;
                        }
                        std::vector<Sheet::Near> several;
                        if(!l)several=Sheet::touching(board.font,column,x,e);
                        if(!l&&several.empty()){run.words.clear();x=e;break;}
                        if(several.size()>1){
                            if(run.words.empty())down=several[0].low;
                            for(size_t n=0;n+1<several.size();n++)run.words+=several[n].letter->c,run.spots.push_back(several[n].x-from-(run.cell?several[n].letter->left:0));
                            x=several.back().x;
                            l=several.back().letter;
                        }
                        if(run.words.empty())down=low;
                        run.words+=l->c;run.spots.push_back(x-from-(run.cell?l->left:0));run.wide=e-from;
                        int next=e;
                        while(next<W&&next<e+3&&!column[size_t(next)])next++;
                        if(run.cell||next==W||!column[size_t(next)]){x=e;break;}
                        e=next;
                    }
                    if(run.words.empty())continue;
                    if(board.font.russian){
                        joined(run);
                        Sheet::alphabet(run.words);
                        // This one has the same shape in both sizes.
                        for(size_t n=1;n+1<run.words.size();n++)if(run.words[n]==0x42b&&run.words[n+1]>=0x430)run.words[n]=0x44b;
                    }else if(!run.cell)for(size_t n=1;n<run.words.size();n++)if(run.words[n]=='I'&&Sheet::letter(run.words[n-1]))run.words[n]='l';
                    words.push_back({run,y-above+down,seen[size_t(one)]});
                    for(int u=from;u<from+run.wide;u++)for(int v=0;v<rows;v++)if(column[size_t(u)]>>v&1)art[size_t(y-above+v)*W+u]=art[size_t(y-above+v)*W+u-1];
                }
            }
            // What is left has no letter and keeps its pixels.
            for(size_t i=1;i<art.size();i++)if(art[i]==one)art[i]=art[i-1],odd.push_back(i);
            lastInk.resize(words.size(),one);
        }
        if(!known)lastLeft=art,lastOdd=odd,lastWords=words;
        // A window may be parted by an upright bar of its rim.
        struct Bar{int l,r,t,b;uint8_t ink;};
        std::vector<Bar> bars;
        for(int y=0;y<H-60;y++)for(int x=8;x<W-8;x++){
            const uint8_t ink=art[size_t(y)*W+x];
            const auto level=[&](int u){int v=y;while(v<H&&art[size_t(v)*W+u]==ink)v++;return v-y;};
            if(!ink||level(x)<60||(art[size_t(y)*W+x-1]==ink&&level(x-1)>=60))continue;
            Bar b{x,x,y,y+level(x),ink};
            while(b.r<W-8&&level(b.r)>=60)b.r++;
            const int middle=(b.t+b.b)/2;
            const uint8_t paper=art[size_t(middle)*W+b.l-3];
            if(b.r-b.l>6||!paper||paper==ink||paper!=art[size_t(middle)*W+b.r+2]||paper!=art[size_t(middle)*W+b.l-1]||paper!=art[size_t(middle)*W+b.r])continue;
            // From rim to rim: the first and last rows where the paper stands on both sides.
            const auto open=[&](int v){return art[size_t(v)*W+b.l-3]==paper&&art[size_t(v)*W+b.r+2]==paper;};
            while(b.t<middle&&!open(b.t))b.t++;
            while(b.b>middle&&!open(b.b-1))b.b--;
            for(int v=b.t;v<b.b;v++)for(int u=b.l-2;u<b.r+2;u++)if(art[size_t(v)*W+u]==ink)art[size_t(v)*W+u]=paper;
            bars.push_back(b);
        }
        // The same color may be there more than once.
        std::array<uint8_t,256> same{};
        for(int q=1;q<256;q++){
            same[size_t(q)]=uint8_t(q);
            for(int p=1;p<q&&seen[size_t(q)];p++)if(seen[size_t(p)]==seen[size_t(q)]){same[size_t(q)]=uint8_t(p);break;}
        }
        for(auto& q:art)q=same[q];
        const auto framed=FightPanels::boxes(art,&odd);
        if(framed.empty())return false;
        std::array<bool,128> told{};
        // The rest are figures in rows of small tiles.
        const auto figures=FightPanels::sprites(f);
        for(size_t n=0;n<figures.size();n++){
            const auto& s=figures[n];
            if(told[n]||s.art.empty()||(s.h!=8&&s.h!=16)||s.pal!=14)continue;
            std::vector<unsigned> column(W+16);
            std::vector<size_t> row;
            Color ink=0;
            int one=0;
            for(size_t m=n;m<figures.size();m++){
                const auto& q=figures[m];
                if(q.art.empty()||q.h!=s.h||q.y!=s.y||q.pal!=s.pal||q.x<0||q.x>=W||q.x+q.w>W+16)continue;   // a long line ends past the edge
                row.push_back(m);
                for(int v=0;v<s.h;v++)for(int u=0;u<q.w;u++)if(const int c=q.art[size_t(v)*q.w+u]){
                    if(one&&one!=c)one=-1;
                    if(!one)one=c;
                    column[size_t(q.x+u)]|=1u<<v;
                    const size_t i=size_t(q.y+v)*W+q.x+u;
                    if(q.y+v<H&&q.x+u<W&&(f.tags[i]&255)==m)ink=pixel[i]|0xff000000u;
                }
            }
            if(one<=0||!ink)continue;
            size_t found=0;
            std::vector<unsigned> open=column;
            for(const auto* font:{&board.small,&board.font,&low}){
                pieces(*font,column,[&](const Sheet::Run& r,int from,int to){
                    if(std::all_of(open.begin()+from,open.begin()+to,[](unsigned c){return !c;}))return;
                    std::fill(open.begin()+from,open.begin()+to,0u);
                    words.push_back({r,s.y,ink});found++;
                });
                column=open;
            }
            if(!found)continue;
            said=true;
            for(size_t m:row){
                told[m]=true;
                const auto& q=figures[m];
                for(int u=0;u<q.w&&q.x+u<W;u++)if(!open[size_t(q.x+u)])for(int v=0;v<s.h&&q.y+v<H;v++)if((f.tags[size_t(q.y+v)*W+q.x+u]&255)==m)mine[size_t(q.y+v)*W+q.x+u]=1;
            }
        }
        for(const auto& b:framed)for(int y=b.t;y<b.b;y++)for(int x=b.l;x<b.r;x++)if(const int i=y*W+x;(f.tags[size_t(i)]&255)==128u+layer&&!art[size_t(i)])mine[size_t(i)]=1;
        for(size_t i:odd)mine[i]=0;
        // Other lettering, which the page below has.
        other.assign(W*H,0);
        const auto beside=[&](int i){for(int y=std::max(0,i/W-1);y<std::min(H,i/W+2);y++)for(int x=std::max(0,i%W-2);x<std::min(W,i%W+3);x++)other[size_t(y)*W+x]=1;};
        for(size_t i:odd)beside(int(i));       // that page may know these
        std::array<bool,128> letters{};
        for(size_t n=0;n<figures.size();n++)if(const auto& s=figures[n];!s.art.empty()&&s.h==16){
            int one=0;
            for(int q:s.art)if(q)one=one&&one!=q?-1:q;
            letters[n]=one>0;
        }
        for(int i=0;i<W*H;i++)if(const unsigned t=f.tags[size_t(i)];t<0xfffe&&((t&255)==128||((t&255)<128&&letters[t&255])))beside(i);
        // The number of a song, in three little windows.
        int number=-1;
        const FightPanels::Sprite* counter=nullptr;
        for(const auto& s:figures)if(s.w==32&&s.h==8&&!s.art.empty()&&!counter){
            number=0;
            for(int n=0;n<3&&number>=0;n++){
                int is=-1;
                for(int d=0;d<10;d++){
                    bool all=true;
                    for(int y=0;y<8&&all;y++)for(int x=0;x<8&&all;x++)all=(s.art[size_t(y)*32+8*n+x]==1)==(!y||x==7||(FightPanels::digits[d][y-1]>>(6-x)&1));
                    if(all)is=d;
                }
                number=is<0?-1:number*10+is;
            }
            if(number>=0)counter=&s;
        }
        if(counter)for(int y=counter->y-1;y<counter->y+10;y++)for(int x=counter->x-2;x<counter->x+25;x++)if(unsigned(x)<unsigned(W)&&unsigned(y)<unsigned(H))mine[size_t(y)*W+x]=1;

        std::vector<uint8_t> now;
        const auto keep=[&](const void* p,size_t n){const auto* b=static_cast<const uint8_t*>(p);now.insert(now.end(),b,b+n);};
        keep(&k,sizeof k);keep(&number,sizeof number);keep(seen.data(),sizeof seen);
        for(const auto& b:framed)keep(&b,sizeof b);
        for(const auto& b:bars)keep(&b.l,sizeof b.l),keep(&b.t,sizeof b.t),keep(&b.ink,1);
        for(const auto& w:words)keep(&w.y,sizeof w.y),keep(&w.ink,sizeof w.ink),keep(&w.run.x,sizeof w.run.x),keep(w.run.words.data(),2*w.run.words.size()+2);
        if(now==before)return true;
        if(board.k!=k)board.shapes.clear();
        before.swap(now);made++;
        board.k=k;board.px.assign(size_t(W*k)*H*k,0);
        for(const auto& b:framed)FightPanels::draw(board,b,[&](int q){return seen[size_t(q)];});
        if(counter){
            const auto ink=[&](int q){return Sheet::shade(f,256+16*counter->pal+q)|0xff000000u;};
            const float l=float(counter->x-1),t=float(counter->y);
            for(int Y=int(t-1)*k;Y<int(t+10)*k;Y++)for(int X=int(l-1)*k;X<int(l+26)*k;X++){
                const float x=(X+.5f)/k,y=(Y+.5f)/k;
                board.over(X,Y,ink(1),std::clamp(.5f-FightPanels::beyond(x,y,l,t,l+25,t+9,1.2f)*k,0.f,1.f));
                const float d=std::abs(y-t-4.5f)/3.5f;
                const Color light=ink(15),dark=ink(2);
                Color c=0xff000000u;
                for(int s:{0,8,16})c|=Color(float(light>>s&255)+(float(dark>>s&255)-float(light>>s&255))*std::clamp(d*d*d*d*.6f,0.f,1.f))<<s;
                for(int n=0;n<3;n++)board.over(X,Y,c,std::clamp(.5f-FightPanels::beyond(x,y,l+1+8*n,t+1,l+8+8*n,t+8,.5f)*k,0.f,1.f));
            }
            for(int n=0,part=100;n<3;n++,part/=10)
                board.stamp(board.badge(char('0'+number/part%10),5,6,false),(counter->x+8*n+1)*k,(counter->y)*k+k*3/2,ink(1));
        }
        for(const auto& b:bars)for(int Y=b.t*k;Y<b.b*k;Y++)for(int X=(b.l-2)*k;X<(b.r+2)*k;X++){
            const float x=(X+.5f)/k,y=(Y+.5f)/k,left=FightPanels::beyond(x,y,b.l-9.f,float(b.t),float(b.l),float(b.b),1),right=FightPanels::beyond(x,y,float(b.r),float(b.t),b.r+9.f,float(b.b),1);
            board.over(X,Y,seen[b.ink],std::clamp(.5f+std::min(left,right)*k,0.f,1.f));
        }
        for(const auto& w:words){
            if(!w.run.words.empty()){board.write(w.run,0,w.y,w.ink);continue;}
            for(int Y=(w.y-1)*k;Y<(w.y+11)*k;Y++)for(int X=(w.run.x-1)*k;X<(w.run.x+8)*k;X++){
                const float d=FightPanels::beyond((X+.5f)/k,(Y+.5f)/k,w.run.x+.1f,w.y+.1f,w.run.x+6.9f,w.y+9.9f,3.4f);
                board.over(X,Y,w.ink,std::clamp(.5f-(std::abs(d+.45f)-.45f)*k,0.f,1.f));
            }
        }
        return true;
    }
    // A message in a window of its own over all else: a name that is taken.
    bool notice(const FieldFrame& f,int k){
        mine.assign(W*H,0);
        if(f.video.n<0x18000||f.tags.size()!=size_t(W*H))return false;
        const auto& pixel=f.screen.pixel;
        std::vector<uint8_t> art(W*H);
        std::array<Color,256> seen{};
        size_t shows=0;
        for(int i=0;i<W*H;i++)if((f.tags[size_t(i)]&255)==128){
            Color& c=seen[art[size_t(i)]=uint8_t(Sheet::at(f,0,i%W+f.hofs[0],i/W+f.vofs[0]))];
            c=pixel[size_t(i)]|0xff000000u;shows++;
        }
        if(shows<600)return false;
        // The words stand on its paper.
        const auto figures=FightPanels::sprites(f);
        std::vector<Words> words;
        std::vector<size_t> ours;
        std::array<bool,128> told{};
        for(size_t n=0;n<figures.size();n++){
            const auto& s=figures[n];
            if(told[n]||s.art.empty()||s.h!=16)continue;
            std::vector<unsigned> column(W+16);
            std::vector<size_t> at;
            Color ink=0;
            for(size_t m=n;m<figures.size();m++){
                const auto& q=figures[m];
                if(q.art.empty()||q.h!=16||q.y!=s.y||q.pal!=s.pal||q.x<0||q.x+q.w>W||q.y<0||q.y+16>H)continue;
                told[m]=true;
                for(int v=0;v<16;v++)for(int u=0;u<q.w;u++)if(q.art[size_t(v)*q.w+u]){
                    const size_t i=size_t(q.y+v)*W+q.x+u;
                    if((f.tags[i]&255)!=m)continue;
                    if(v<11)column[size_t(q.x+u)]|=1u<<v;
                    ink=pixel[i]|0xff000000u;at.push_back(i);
                }
            }
            std::vector<Sheet::Run> runs;
            if(!ink||!Sheet::read(board.font,column,runs))continue;
            for(auto& r:runs)words.push_back({std::move(r),s.y,ink});
            ours.insert(ours.end(),at.begin(),at.end());
        }
        if(words.empty())return false;
        for(size_t i:ours)art[i]=uint8_t(Sheet::at(f,0,int(i%W)+f.hofs[0],int(i/W)+f.vofs[0]));
        const auto drawn=art;
        const auto framed=FightPanels::boxes(art,nullptr);
        if(framed.empty())return false;
        for(const auto& b:framed)for(int y=b.t;y<b.b;y++)for(int x=b.l;x<b.r;x++)if(const size_t i=size_t(y)*W+x;drawn[i]&&!art[i])mine[i]=1;
        if(board.k!=k)board.shapes.clear();
        board.k=k;board.px.assign(size_t(W*k)*H*k,0);
        for(const auto& b:framed)FightPanels::draw(board,b,[&](int q){return seen[size_t(q)];});
        for(const auto& w:words)board.write(w.run,0,w.y,w.ink);
        return true;
    }
    // Words with no window around them, as after a lost fight. They leave the picture they stood on, which is black there.
    bool bare(const FieldFrame& f,int k,Image& picture){
        if(f.video.n<0x18000||f.tags.size()!=size_t(W*H))return false;
        std::vector<Words> words;
        std::vector<size_t> gone;
        const auto figures=FightPanels::sprites(f);
        std::array<bool,128> told{};
        for(size_t n=0;n<figures.size();n++){
            const auto& s=figures[n];
            const bool hand=s.w==8&&s.h==8;
            if(told[n]||s.art.empty()||(s.h!=16&&!hand))continue;
            std::vector<unsigned> column(W+16);
            std::vector<size_t> at;
            Color ink=0;
            int one=0;
            for(size_t m=n;m<(hand?n+1:figures.size());m++){
                const auto& q=figures[m];
                if(q.art.empty()||q.h!=s.h||q.y!=s.y||q.pal!=s.pal||q.x<0||q.x+q.w>W||q.y<0||q.y+11>H+(hand?3:0))continue;
                told[m]=true;
                for(int v=0;v<q.h&&q.y+v<H;v++)for(int u=0;u<q.w;u++)if(const int c=q.art[size_t(v)*q.w+u]){
                    const size_t i=size_t(q.y+v)*W+q.x+u;
                    if((f.tags[i]&255)==m)at.push_back(i);
                    if(hand&&c==1)continue;                  // its dark line
                    one=one&&one!=c?-1:c;
                    if(v<11)column[size_t(q.x+u)]|=1u<<v;
                    if((f.tags[i]&255)==m)ink=std::max(ink,picture.pixel[i]|0xff000000u);
                }
            }
            if(one<=0||!ink)continue;
            if(hand){
                // The hand that points: a half disc.
                static constexpr unsigned disc[]={0x7c,0x7c,0x38,0x10};
                if(!std::equal(disc,disc+4,&column[size_t(s.x+2)]))continue;
                words.push_back({{u"",s.x+2,4,{}},s.y+2,ink});
            }else{
                std::vector<Sheet::Run> runs;
                if(!Sheet::read(board.font,column,runs))continue;
                for(auto& r:runs)words.push_back({std::move(r),s.y,ink});
            }
            gone.insert(gone.end(),at.begin(),at.end());
        }
        if(words.empty())return false;
        for(size_t i:gone)picture.pixel[i]=0xff000000u;
        if(board.k!=k)board.shapes.clear();
        before.clear();
        board.k=k;board.px.assign(size_t(W*k)*H*k,0);
        for(const auto& w:words)
            if(!w.run.words.empty())board.write(w.run,0,w.y,w.ink);
            else board.stamp(board.badge('>',4,5,false),w.run.x*k,w.y*k,w.ink);
        return true;
    }
    // Somebody speaks while the screen is dark: the words alone, and the arrow that asks for a button.
    bool spoken(const FieldFrame& f,int k,Image& picture){
        if(f.tags.size()!=size_t(W*H)||!look::clean())return false;
        auto lines=board.speech(f,false);
        if(lines.empty())return false;
        Image rest=picture;
        for(auto& l:lines){
            l.ink=0;
            for(const int i:l.pixels)l.ink=std::max(l.ink,picture.pixel[size_t(i)]&0xffffffu),rest.pixel[size_t(i)]=0xff000000u;
        }
        // Several runs of one line share their pixels, which the first of them has.
        for(size_t n=1;n<lines.size();n++)if(lines[n].pixels.empty())lines[n].ink=lines[n-1].ink;
        std::map<unsigned,std::array<int,4>> arrows;
        std::map<unsigned,Color> inks;
        for(int i=0;i<W*H;i++)if(const Color c=rest.pixel[size_t(i)]&0xffffffu){
            const unsigned n=f.tags[size_t(i)]&255;
            if(f.tags[size_t(i)]>=0xfffe||n>=128)return false;       // there is more to see than words
            const unsigned a=f.objects.u16(8*n),b=f.objects.u16(8*n+2);
            if(a>>8&3||a>>14||b>>14)return false;
            auto& box=arrows.try_emplace(n,std::array<int,4>{W,H,0,0}).first->second;
            box={std::min(box[0],i%W),std::min(box[1],i/W),std::max(box[2],i%W+1),std::max(box[3],i/W+1)};
            inks[n]=std::max(inks[n],c);
        }
        if(arrows.size()>2)return false;
        std::fill(picture.pixel.begin(),picture.pixel.end(),0xff000000u);
        if(board.k!=k)board.shapes.clear();
        before.clear();
        board.k=k;board.px.assign(size_t(W*k)*H*k,0);
        for(const auto& l:lines)if(l.ink)board.set(l.run,0,float(l.y),k,true,[&](int X,int Y,float a){board.over(X,Y,l.ink|0xff000000u,a);});
        for(const auto& [n,q]:arrows)board.stamp(board.badge(q[2]-q[0]>q[3]-q[1]?'|':'>',q[2]-q[0],q[3]-q[1],false),q[0]*k,q[1]*k,inks[n]|0xff000000u);
        return true;
    }
    // Over a page whose other things were drawn before.
    std::pair<unsigned,unsigned> laid;
    void lay(Sheet& on){
        if(laid==std::pair(made,on.made))return;
        laid={made,on.made};
        const int k=board.k;
        for(int i=0;i<W*H;i++)if(mine[size_t(i)]&&!other[size_t(i)])for(int v=0;v<k;v++){
            const size_t at=size_t(i/W*k+v)*W*k+i%W*k;
            std::copy_n(&board.px[at],k,&on.px[at]);
        }
    }
};
