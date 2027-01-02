#pragma once
// The windows of a fight and the cards of the party, drawn anew at the size of the display. Colors
// are read off the finished native frame, so that they flash and fade as the original does; what is
// not recognized is left to the caller, who copies its pixels.
#include <optional>
#include <span>
#include "sheet.hpp"
#include <cstring>

struct FightPanels {
    static constexpr int W=Sheet::W,H=Sheet::H,CW=60,CH=35;
    Sheet window,card,proof,side;
    std::vector<uint8_t> flat;                   // whose pixels are taken: 1 by a window, 2 by a card or an arrow; 5 and 6 for the rim around these
    bool open=false,there=false;                 // a window, something else
    void learn(const Cartridge& cart){window.learn(cart);card.learn(cart);side.learn(cart);}

    struct Sprite{int x,y,w,h,pri,pal;std::vector<uint8_t> art;};
    static std::array<Sprite,128> sprites(const FieldFrame& f){
        static constexpr int wide[3][4]={{8,16,32,64},{16,32,32,64},{8,8,16,32}},high[3][4]={{8,16,32,64},{8,8,16,32},{16,32,32,64}};
        std::array<Sprite,128> out{};
        const bool row=f.io.u16(0)>>6&1;
        for(int i=0;i<128;i++){
            const unsigned a=f.objects.u16(8*size_t(i)),b=f.objects.u16(8*size_t(i)+2),c=f.objects.u16(8*size_t(i)+4);
            if(a&0x2f00||a>>14==3)continue;       // turned, hidden, see-through or in 256 colors
            Sprite s{int(b&511),int(a&255),wide[a>>14][b>>14],high[a>>14][b>>14],int(c>>10&3),int(c>>12),{}};
            if(s.x>=256)s.x-=512;
            if(s.y>=160)s.y-=256;
            if(s.x>=W||s.y>=H||s.x+s.w<=0||s.y+s.h<=0)continue;
            s.art.resize(size_t(s.w)*s.h);
            for(int y=0;y<s.h;y++)for(int x=0;x<s.w;x++){
                const int u=b>>12&1?s.w-1-x:x,v=b>>13&1?s.h-1-y:y;
                const size_t tile=((c&1023)+(row?v/8*(s.w/8):v/8*32)+u/8)&1023;
                s.art[size_t(y)*s.w+x]=uint8_t(f.video.get(0x10000+32*tile+4*(v&7)+(u&7)/2)>>(u&1?4:0)&15);
            }
            out[size_t(i)]=std::move(s);
        }
        return out;
    }

    static bool words(unsigned t){return t<0xfffe&&((t&255)==128||(t&255)==129);}
    void update(const FieldFrame& f,const std::vector<uint16_t>& tags,const std::vector<Color>& pixel,int scale){
        flat.assign(W*H,0);open=there=false;
        if(f.video.n<0x18000||!look::clean())return;
        windows(f,tags,pixel,scale);
        cards(f,tags,pixel,scale);
        // Round corners reach a little into what stands around them, unless that is in front.
        const auto own=flat;
        for(int y=1;y<H-1;y++)for(int x=1;x<W-1;x++)if(const int i=y*W+x;!own[i])
            for(int n:{i-1,i+1,i-W,i+W,i-W-1,i-W+1,i+W-1,i+W+1})if(own[n]&&(tags[i]==0xffff||tags[i]>tags[n])){flat[i]=uint8_t(4+own[n]);break;}
    }

    // How far a place lies outside a box with round corners.
    static float beyond(float x,float y,float l,float t,float r,float b,float round){
        const float u=std::max(l-x,x-r)+round,v=std::max(t-y,y-b)+round;
        return std::hypot(std::max(u,0.f),std::max(v,0.f))+std::min(std::max(u,v),0.f)-round;
    }
    struct Box{int l,t,r,b,line,rim,paper,in=3;};      // in: where the paper begins, behind a field for a picture
    // The windows among the pixels of their layer, which are taken out of it.
    // odd takes what else stands in them.
    static std::vector<Box> boxes(std::vector<uint8_t>& art,std::vector<size_t>* odd=nullptr){
        std::vector<Box> out;
        std::vector<uint8_t> been(W*H);
        std::vector<int> todo;
        for(int i=0;i<W*H;i++)if(art[i]&&!been[i]){
            Box b{W,H,0,0,0,0,0};
            size_t many=0;
            todo.assign(1,i);been[i]=1;
            while(many<todo.size()){
                const int at=todo[many++],x=at%W,y=at/W;
                b.l=std::min(b.l,x);b.r=std::max(b.r,x+1);b.t=std::min(b.t,y);b.b=std::max(b.b,y+1);
                const auto go=[&](bool in,int n){if(in&&art[n]&&!been[n])been[n]=1,todo.push_back(n);};
                go(x>0,at-1);go(x<W-1,at+1);go(y>0,at-W);go(y<H-1,at+W);
            }
            if(b.r-b.l<14||b.b-b.t<12)continue;
            const auto q=[&](int x,int y){return int(art[size_t(y)*W+x]);};
            const int mx=(b.l+b.r)/2;
            b.line=q(mx,b.t);b.rim=q(mx,b.t+1);b.paper=q(mx,b.t+4);
            const int my=(b.t+b.b)/2;
            for(b.in=mx-b.l;b.in>0&&q(b.l+b.in-1,my)==b.paper;)b.in--;
            if(b.in<3||b.in>40)continue;
            std::vector<size_t> strange;
            bool is=(odd||b.line!=b.rim)&&b.rim!=b.paper;
            for(int y=b.t;y<b.b&&is;y++)for(int x=b.l;x<b.r&&is;x++){
                const int dx=std::min(x-b.l,b.r-1-x),dy=std::min(y-b.t,b.b-1-y),d=std::min(dx,dy);
                const int into=x-b.l-b.in;
                is=(dx<4&&dy<4)||(b.in>3&&into>=0&&into<3&&dy<6)||q(x,y)==(d<1?b.line:d<3||into<0?b.rim:b.paper);
                if(!is&&odd&&d>=3)is=strange.size()<size_t(b.r-b.l)*(b.b-b.t)/2,strange.push_back(size_t(y)*W+x);
            }
            if(!is)continue;
            out.push_back(b);
            if(odd)odd->insert(odd->end(),strange.begin(),strange.end());
            for(int at:todo)art[size_t(at)]=0;
        }
        return out;
    }
    template<class C>
    static void draw(Sheet& s,const Box& b,const C& color){
        const int k=s.k;
        parallel::rows((b.b-b.t)*k,[&](int from,int to){for(int Y=b.t*k+from;Y<b.t*k+to;Y++)for(int X=b.l*k;X<b.r*k;X++){
            const float x=(X+.5f)/k,y=(Y+.5f)/k;
            const auto fill=[&](int q,float in,float round){s.over(X,Y,color(q),std::clamp(.5f-beyond(x,y,b.l+in,b.t+in,b.r-in,b.b-in,round)*k,0.f,1.f));};
            fill(b.line,0,2.4f);fill(b.rim,1,1.8f);s.over(X,Y,color(b.paper),std::clamp(.5f-beyond(x,y,float(b.l+b.in),b.t+3.f,b.r-3.f,b.b-3.f,b.in>3?2.f:1.f)*k,0.f,1.f));
        }});
    }

    // Layer 1 has the windows, layer 0 the words in them.
    std::vector<uint8_t> before;
    bool good=false;
    std::array<int,2> used{H,0};                 // the rows of the windows as they stand
    void windows(const FieldFrame& f,const std::vector<uint16_t>& tags,const std::vector<Color>& pixel,int scale){
        if(f.talk.size()!=size_t(H)||std::none_of(tags.begin(),tags.end(),words))return;
        for(int y=0;y<H;y++)window.scroll[size_t(y)]={{f.talk[size_t(y)][0],f.hofs[1],0,0},{f.talk[size_t(y)][1],f.vofs[1],0,0}};
        std::array<std::vector<uint8_t>,2> art;
        std::array<Color,256> seen{};
        for(int n=0;n<2;n++){
            art[n].assign(W*H,0);
            if(!(f.io.u16(0)>>(8+n)&1))continue;
            for(int y=0;y<H;y++)for(int x=0;x<W;x++)art[n][y*W+x]=uint8_t(Sheet::at(f,n,x+window.scroll[y].h[n],y+window.scroll[y].v[n]));
        }
        // The colors as they are on the screen. A see-through effect has no single one.
        std::vector<uint8_t> bare(W*H);
        std::vector<int8_t> top(W*H,-1);
        int wrong=0;
        for(int i=0;i<W*H;i++){
            const bool here=words(tags[i]);
            bare[i]=!here&&(tags[i]>=0xfffe||(tags[i]&255)>=130);
            const int n=here?(tags[i]&255)-128:art[0][i]?0:art[1][i]?1:-1;
            top[i]=int8_t(n);
            if(!here)continue;
            const int q=art[n][i];
            if(!q){wrong++;continue;}
            if(!seen[q])seen[q]=pixel[i]|0xff000000u;
            wrong+=opening::apart(seen[q],pixel[i])>24;
        }
        if(wrong>60)return;
        for(int q=0;q<256;q++)if(!seen[q])seen[q]=Sheet::shade(f,q)|0xff000000u;
        std::vector<uint8_t> now;
        const auto keep=[&](const void* p,size_t n){const auto* b=static_cast<const uint8_t*>(p);now.insert(now.end(),b,b+n);};
        keep(art[0].data(),W*H);keep(art[1].data(),W*H);keep(bare.data(),W*H);keep(seen.data(),sizeof seen);keep(&scale,sizeof scale);
        if(now!=before){
            before.swap(now);
            if(window.k!=scale||window.px.empty())window.shapes.clear(),window.k=scale,window.px.assign(size_t(W*scale)*H*scale,0),used={H,0};
            // Only the rows that had something, or a letter more would clear the whole layer.
            parallel::rows((used[1]-used[0])*scale,[&](int from,int to){std::fill_n(&window.px[size_t(used[0]*scale+from)*W*scale],size_t(to-from)*W*scale,Color(0));});
            used={H,0};
            for(int i=0;i<W*H;i++)if(art[0][i]||art[1][i])used={std::min(used[0],std::max(0,i/W-3)),std::max(used[1],std::min(H,i/W+4))};
            const auto color=[&](int q){return seen[size_t(q)];};
            // The words are set last, over everything; their pixels are gone from the layer before.
            const std::vector<uint8_t> papers=art[1];
            const auto lines=read(art[0]);
            const auto framed=boxes(art[1]);
            for(const Box& b:framed)draw(window,b,color);
            for(int n=1;n>=0;n--)window.paint(f,n,art[n],bare,top,color);
            for(const auto& l:lines)for(int x:l.worn){
                // A disc with a letter cut out of it: this one is worn.
                for(int Y=l.y*scale;Y<(l.y+9)*scale;Y++)for(int X=x*scale;X<(x+8)*scale;X++)
                    window.over(X,Y,color(l.ink),std::clamp(.5f-(std::hypot((X+.5f)/scale-x-4,(Y+.5f)/scale-l.y-4.5f)-3.85f)*scale,0.f,1.f));
                const auto& g=opening::bold['E'-32];
                const float em=4.8f/opening::capital;
                window.stamp(opening::draw({0,g.mark,x+4-g.wide*em*.5f+.1f,l.y+6.9f,em/1000,em/1000,0},float(scale),0,0),0,0,color(papers[size_t(l.y+4)*W+x]));
            }
            for(const auto& l:lines)Sheet::set(l.run,0,float(l.y),scale,true,[&](int X,int Y,float a){window.over(X,Y,color(l.ink),a);});
        }
        open=true;
        for(int i=0;i<W*H;i++)if(words(tags[i]))flat[i]=1;
    }

    struct Words{Sheet::Run run;int y,ink;std::vector<int> worn;};      // worn: where the sign for it stands
    // Lines may begin on any row, and eleven rows on the next one follows.
    std::vector<Words> read(std::vector<uint8_t>& art)const{
        std::vector<Words> out;
        std::vector<uint8_t> inks;
        for(uint8_t q:art)if(q&&std::find(inks.begin(),inks.end(),q)==inks.end())inks.push_back(q);
        if(inks.size()>8)return out;
        for(uint8_t one:inks)for(int y=0;y<H-8;y++)for(unsigned part:{0xffffu,0x7ffu}){
            std::vector<unsigned> column(W+16);
            bool any=false,tall=false;
            for(int v=0;v<16;v++)if(part>>v&1&&unsigned(y+v)<unsigned(H))for(int x=0;x<W;x++)if(art[size_t(y+v)*W+x]==one)column[size_t(x)]|=1u<<v,any=true,tall|=v==0;
            if(!any||!tall)break;
            const auto whole=column;
            std::vector<int> worn;
            for(int x=0;x<W;x++){
                static constexpr unsigned sign[8]={0x38,0x7c,0x82,0xaa,0xaa,0xaa,0x7c,0x38};
                if(std::equal(sign,sign+8,&column[size_t(x)]))worn.push_back(x),std::fill_n(&column[size_t(x)],8,0u);
            }
            std::vector<Sheet::Run> runs;
            if(!Sheet::read(window.font,column,runs))continue;
            if(std::none_of(runs.begin(),runs.end(),[](const auto& r){return std::any_of(r.words.begin(),r.words.end(),Sheet::letter);}))continue;
            for(int v=0;v<16;v++)for(int x=0;x<W;x++)if(whole[size_t(x)]>>v&1)art[size_t(y+v)*W+x]=0;
            for(auto& r:runs)out.push_back({std::move(r),y,one,std::exchange(worn,{})});
            break;
        }
        return out;
    }

    // The strip of digits behind the little windows of a card: seven rows each, one row apart.
    static constexpr uint8_t digits[10][7]={
        {0x1c,0x36,0x36,0x36,0x36,0x36,0x1c},{0x0c,0x1c,0x0c,0x0c,0x0c,0x0c,0x1e},{0x1c,0x36,0x36,0x0e,0x1c,0x38,0x3e},
        {0x1c,0x36,0x36,0x0c,0x36,0x36,0x1c},{0x0c,0x1c,0x3c,0x6c,0x6c,0x7e,0x0c},{0x3e,0x30,0x3c,0x06,0x36,0x36,0x1c},
        {0x1c,0x32,0x3c,0x36,0x36,0x36,0x1c},{0x3e,0x32,0x06,0x0c,0x0c,0x0c,0x0c},{0x1c,0x36,0x36,0x1c,0x36,0x36,0x1c},
        {0x1c,0x36,0x36,0x36,0x1e,0x26,0x1c}};
    // Ten times eight rows; which of them is the first to be seen, or -1.
    static int turned(const std::array<uint8_t,7>& rows){
        for(int at=0;at<80;at++){
            bool is=true;
            for(int y=0;y<7&&is;y++){const int r=(at+y)%80;is=rows[size_t(y)]==(r%8==7?0:digits[r/8][r%8]);}
            if(is)return at;
        }
        return -1;
    }
    // What a card calls health and power, by the pixels of its four letters: HP and PP, PV, KP or the Russian ones. Zeros: no card.
    using Labels=std::array<char16_t,4>;
    static Labels labels(const Sprite& s){
        static constexpr struct{char16_t c;uint8_t rows[5];} known[]={
            {'H',{27,27,31,27,27}},{'P',{31,27,31,24,24}},{'V',{27,27,31,14,4}},{'V',{27,27,27,14,4}},{'K',{27,27,30,27,27}},
            {0x41e,{14,27,27,27,14}},{0x417,{30,3,14,3,30}},{0x41f,{31,27,27,27,27}}};
        Labels out{};
        for(int n=0;n<4;n++){
            uint8_t rows[5]{};
            for(int y=0;y<5;y++)for(int x=0;x<5;x++)if(s.art[size_t(14+n/2*10+y)*64+8+n%2*8+x]==7)rows[y]|=uint8_t(16>>x);
            for(const auto& q:known)if(std::equal(rows,rows+5,q.rows))out[size_t(n)]=q.c;
            if(!out[size_t(n)])return {};
        }
        return out;
    }
    static bool isCard(const Sprite& s){
        if(s.w!=64||s.h!=64||s.art.empty())return false;
        const auto all=[&](int y,int l,int r,int q){for(int x=l;x<r;x++)if(s.art[size_t(y)*64+x]!=q)return false;return true;};
        return all(0,1,58,1)&&all(1,2,57,15)&&all(32,1,58,15)&&all(12,28,53,1)&&all(20,28,53,1)&&all(22,28,53,1)&&all(30,28,53,1)&&labels(s)[0];
    }

    // An empty card, for each set of colors it was seen in.
    // It is drawn once, as the share each of its five inks has in a pixel: a flash gives it new colors every frame.
    std::map<std::array<Color,16>,std::vector<Color>> blank;
    std::array<std::vector<Color>,2> shares;
    Labels said{'H','P','P','P'};
    const std::vector<Color>& empty(const std::array<Color,16>& ink,int k){
        if(proof.k!=k){
            blank.clear();proof.shapes.clear();
            std::array<Color,16> one{},two{};
            one.fill(0xff000000u);two=one;
            one[1]=0xffff0000u;one[2]=0xff00ff00u;one[3]=0xff0000ffu;two[7]=0xffff0000u;two[15]=0xff00ff00u;
            shares={plain(one,k),plain(two,k)};
        }
        if(blank.size()>12)blank.clear();
        auto [i,fresh]=blank.try_emplace(ink);
        if(!fresh)return i->second;
        auto& out=i->second;
        out.resize(shares[0].size());
        parallel::rows(CH*k,[&](int from,int to){for(int n=from*CW*k;n<to*CW*k;n++){
            const Color a=shares[0][n],b=shares[1][n];
            if(!(a>>24))continue;
            const unsigned part[5]={a>>16&255,a>>8&255,a&255,b>>16&255,b>>8&255};
            Color c=a&0xff000000u;
            for(int s:{0,8,16}){
                unsigned sum=127;int q=0;
                for(int which:{1,2,3,7,15})sum+=part[q++]*(ink[size_t(which)]>>s&255);
                c|=std::min(255u,sum/255)<<s;
            }
            out[size_t(n)]=c;
        }});
        return out;
    }
    std::vector<Color> plain(const std::array<Color,16>& ink,int k){
        proof.k=k;proof.px.assign(size_t(W*k)*H*k,0);
        parallel::rows(CH*k,[&](int from,int to){for(int Y=from;Y<to;Y++)for(int X=0;X<CW*k;X++){
            const float x=(X+.5f)/k,y=(Y+.5f)/k;
            const auto fill=[&](int q,float d){proof.over(X,Y,ink[size_t(q)],std::clamp(.5f-d*k,0.f,1.f));};
            fill(1,beyond(x,y,0,0,CW,CH,2.2f));
            fill(15,beyond(x,y,1,1,CW-1,CH-1,1.7f));
            const float panel=beyond(x,y,3,3,CW-3,CH-3,1);
            fill(3,panel);
            // Diamonds, six pixels from one to the next.
            const auto fold=[](float v,float mid){const float d=std::abs(v-mid);return std::abs(d-6*std::floor(d/6+.5f));};
            fill(2,std::max(panel,(fold(x,9)+fold(y,5.5f)-3)*.7071f));
            for(float t:{12.f,22.f}){
                fill(1,beyond(x,y,28,t,53,t+9,.9f));
                for(int n=0;n<3;n++)fill(15,beyond(x,y,29.f+8*n,t+1,36.f+8*n,t+8,.3f));
            }
        }});
        for(int row:{14,24})for(bool rim:{true,false})for(int n=0;n<2;n++)
            proof.stamp(proof.badge(said[size_t(row/20*2+n)],5,5,rim),(8+8*n)*k,row*k,ink[rim?1:7]);
        std::vector<Color> out(size_t(CW*k)*CH*k);
        for(int y=0;y<CH*k;y++)std::copy_n(&proof.px[size_t(y)*W*k],CW*k,&out[size_t(y)*CW*k]);
        return out;
    }

    std::vector<uint8_t> shown;
    std::vector<int> ours;                       // what the picture of the cards covers, for the next one to clear
    // A blow shakes the cards past the old edge. What hangs over is drawn once more, moved in by this much.
    static constexpr int OVER=20;
    int aside=0;
    void beside(Color* out,size_t stride,int ox,int oy)const{
        if(!there||!aside)return;
        const int k=side.k,from=aside>0?-OVER:W;
        for(int Y=0;Y<H*k;Y++)for(int X=from*k;X<(from+OVER)*k;X++)if(const Color c=side.px[size_t(Y)*W*k+X+aside*k];c>>24){
            Color& d=out[size_t(Y+oy*k)*stride+X+ox*k];
            const unsigned rest=255-(c>>24);
            Color sum=0xff000000u;
            for(int n=0;n<24;n+=8)sum|=std::min(255u,(c>>n&255)+(d>>n&255)*rest/255)<<n;
            d=sum;
        }
    }
    void cards(const FieldFrame& f,const std::vector<uint16_t>& tags,const std::vector<Color>& pixel,int k){
        auto all=sprites(f);
        std::array<Color,256> seen{};
        std::vector<int> found,arrows;
        std::vector<Cheer> cheers;
        for(int i=0;i<128;i++){
            const Sprite& s=all[size_t(i)];
            if(isCard(s))found.push_back(i);
            else if(auto c=letter(s))c->i=i,cheers.push_back(*c);
            else if(s.w<=16&&s.h<=16&&s.pri==0&&!s.art.empty()){
                // A few colors in the lower corner of a window: it asks for a button.
                unsigned inks=0;
                for(int q:s.art)inks|=1u<<q;
                if(std::popcount(inks&~1u)<5&&s.x>0&&s.x+s.w<W&&s.y>0&&s.y+s.h<H&&words(tags[(s.y-1)*W+s.x+s.w/2])&&words(tags[(s.y+s.h/2)*W+s.x-1]))arrows.push_back(i);
            }
        }
        if(found.empty()&&arrows.empty()&&cheers.empty())return;
        for(int i=0;i<W*H;i++)if(tags[i]<0xfffe&&(tags[i]&255)<128)if(const Sprite& s=all[tags[i]&127];!s.art.empty()){
            // A tag from the finished frame may predate a sprite move.
            const int x=i%W-s.x,y=i/W-s.y;
            if(x<0||x>=s.w||y<0||y>=s.h)continue;
            if(const int q=s.art[size_t(y)*s.w+x])if(Color& c=seen[size_t(s.pal*16+q)];!c)c=pixel[i]|0xff000000u;
        }
        for(int q=0;q<256;q++)if(!seen[size_t(q)])seen[size_t(q)]=Sheet::shade(f,256+q)|0xff000000u;
        std::array<uint8_t,128> mine{};
        std::vector<uint8_t> now;
        const auto keep=[&](const Sprite& s,int i){
            mine[size_t(i)]=1;
            for(int v:{s.x,s.y,s.w,i})now.push_back(uint8_t(v));
            now.insert(now.end(),s.art.begin(),s.art.end());
            for(int q=0;q<16;q++)for(int n:{0,8,16})now.push_back(uint8_t(seen[size_t(s.pal*16+q)]>>n));
        };
        struct One{int card;std::vector<int> names,drums;};
        std::vector<One> party;
        for(int c:found){
            const Sprite& s=all[size_t(c)];
            One one{c,{},{}};
            bool known=true;
            for(int i=0;i<c;i++){
                const Sprite& q=all[size_t(i)];
                if(q.w!=32||q.h!=8||q.art.empty()||q.pri!=s.pri)continue;
                if((q.y==s.y+3||q.y==s.y+4)&&q.x>=s.x&&q.x<s.x+64)one.names.push_back(i);
                else if(q.x==s.x+29&&(q.y==s.y+12||q.y==s.y+22)&&q.pal==s.pal)one.drums.push_back(i);
            }
            for(int i:one.drums)for(int n=0;n<4;n++){
                std::array<uint8_t,7> rows{};
                if(drum(all[size_t(i)],n,rows))known&=turned(rows)>=0;
            }
            if(!known)continue;
            for(int i:one.names)keep(all[size_t(i)],i);
            for(int i:one.drums)keep(all[size_t(i)],i);
            keep(s,c);
            party.push_back(std::move(one));
        }
        for(int i:arrows)keep(all[size_t(i)],i);
        for(const Cheer& c:cheers)keep(all[size_t(c.i)],c.i);
        for(int i=0;i<W*H;i++)if(tags[i]<0xfffe&&(tags[i]&255)<128&&mine[tags[i]&127])flat[i]=2;
        // The letters of a victory stand on a window, and do not end where the original's did.
        for(const Cheer& c:cheers){
            const Sprite& s=all[size_t(c.i)];
            for(int y=std::max(0,s.y-1);y<std::min(H,s.y+9);y++)for(int x=std::max(0,s.x-1);x<std::min(W,s.x+s.w+1);x++)
                if(words(tags[y*W+x]))flat[size_t(y)*W+x]=2;
        }
        there=true;
        now.push_back(uint8_t(k));
        if(now==shown)return;
        shown.swap(now);
        if(card.k!=k||card.px.empty())card.shapes.clear(),card.k=k,card.px.assign(size_t(W*k)*H*k,0),ours.clear();
        for(int y:ours)std::fill_n(&card.px[size_t(y*k)*W*k],size_t(W*k)*k,0u);
        ours.clear();
        const auto rows=[&](int from,int to){for(int y=std::max(0,from);y<std::min(H,to);y++)if(std::find(ours.begin(),ours.end(),y)==ours.end())ours.push_back(y);};
        const auto lay=[&]{for(const One& one:party){
            const Sprite& s=all[size_t(one.card)];
            std::array<Color,16> ink;
            std::copy_n(&seen[size_t(s.pal*16)],16,ink.begin());
            if(const Labels is=labels(s);is!=said)said=is,proof.k=0;
            const auto& art=empty(ink,k);
            parallel::rows(CH*k,[&](int a,int b){for(int y=a;y<b;y++)if(const int Y=s.y*k+y;Y>=0&&Y<H*k)
                for(int x=std::max(0,-s.x*k);x<CW*k&&s.x*k+x<W*k;x++)card.px[size_t(Y)*W*k+s.x*k+x]=art[size_t(y)*CW*k+x];});
            for(int i:one.drums)for(int n=0;n<4;n++)roll(all[size_t(i)],n,ink,k);
            name(all,one.names,s,seen);
        }};
        aside=0;
        for(const One& one:party){
            const Sprite& s=all[size_t(one.card)];
            rows(s.y,s.y+CH);
            if(s.x<0)aside=OVER;else if(s.x+CW>W)aside=-OVER;
        }
        lay();
        if(aside){
            for(auto& s:all)s.x+=aside;
            if(side.k!=k)side.shapes.clear(),side.k=k;
            side.px.assign(size_t(W*k)*H*k,0);
            std::swap(card,side);lay();std::swap(card,side);
            for(auto& s:all)s.x-=aside;
        }
        for(const Cheer& c:cheers){
            // As high as the original's, its middle where theirs is.
            const Sprite& s=all[size_t(c.i)];
            rows(s.y-1,s.y+9);
            int l=16,r=0,q=0;
            for(int n=0;n<s.w*8;n++)if(s.art[size_t(n)])l=std::min(l,n%s.w),r=std::max(r,n%s.w+1),q=s.art[size_t(n)];
            const Color ink=seen[size_t(s.pal*16+q)];
            const auto shape=[&](char16_t letter,float l,float r){
                const opening::Letter* g=letter<127?&opening::bold[letter-32]:nullptr;
                for(const auto& m:opening::heavy)if(m.c==letter)g=&m.letter;
                if(!g)return opening::Shape{};
                const float em=8/opening::capital,across=em*std::min(1.f,(r-l+.3f)/(g->wide*em));
                return opening::draw({0,g->mark,s.x+(l+r-g->wide*across)*.5f,s.y+8.f,across/1000,em/1000,0},float(k),0,0);
            };
            if(c.word<0){card.stamp(shape(c.c,float(l),float(r)),0,0,ink);continue;}
            const auto word=cheer(c.word);
            const int from=c.from<=word.front().l?-W:s.x*k,to=c.from+c.wide>=word.back().r?W*k:(s.x+c.wide)*k;
            for(const Sign& b:word)if(b.r>c.from-2&&b.l<c.from+c.wide+2){
                const auto g=shape(b.c,float(b.l-c.from),float(b.r-c.from));
                for(int v=0;v<g.h;v++)for(int u=0;u<g.w;u++)if(const int x=g.x+u,y=g.y+v;x>=std::max(0,from)&&x<std::min(to,W*k)&&y>=0&&y<H*k)
                    if(const float a=g.cover[size_t(v)*g.w+u];a>0)card.over(x,y,ink,a);
            }
        }
        if(arrows.empty())return;
        card.prepareFall();
        const std::vector<uint8_t> none(W*H);
        for(int i:arrows){
            const Sprite& s=all[size_t(i)];
            rows(s.y-1,s.y+17);
            std::vector<uint8_t> art(W*H);
            for(int y=0;y<s.h;y++)for(int x=0;x<s.w;x++)art[(s.y+y)*W+s.x+x]=s.art[size_t(y)*s.w+x];
            const auto color=[&](int q){return seen[size_t(s.pal*16+q)];};
            for(int y=s.y;y<s.y+s.h;y+=8)for(int x=s.x;x<s.x+s.w;x+=8)card.curve(art,none,none,x,y,color);
        }
    }
    // The big letters of a victory, by the shape of their pixels.
    struct Cheer{int i;char16_t c;int word,from,wide;};       // one letter, or the part of a word from a column on
    struct Sign{char16_t c;int l,r;};
    // The other versions have the whole word painted and cut it anywhere.
    static std::span<const Sign> cheer(int word){
        static constexpr Sign all[][11]={
            {{u'Y',84,94},{u'O',94,102},{u'U',102,112},{u'W',116,127},{u'I',128,135},{u'N',136,146},{u'!',150,154}},
            {{u'\u00a1',76,79},{u'H',80,89},{u'A',90,97},{u'S',98,105},{u'G',111,118},{u'A',119,126},{u'N',127,136},{u'A',137,144},{u'D',145,152},{u'O',153,160},{u'!',161,164}},
            {{u'\u041f',87,94},{u'\u0411',103,110},{u'\u0415',112,118},{u'\u0414',120,128},{u'\u0410',128,135}},
            {{u'G',84,91},{u'E',92,99},{u'W',100,109},{u'O',110,117},{u'N',118,127},{u'N',128,137},{u'E',138,145},{u'N',146,155}},
            {{u'V',85,94},{u'I',96,100},{u'T',102,110},{u'\u00d3',111,118},{u'R',118,126},{u'I',128,132},{u'A',134,144},{u'!',145,149}},
            {{u'H',85,92},{u'A',94,101},{u'I',103,105},{u'V',111,118},{u'I',120,122},{u'N',124,131},{u'T',132,138},{u'O',139,146}},
            {{u'V',90,98},{u'I',98,102},{u'C',103,109},{u'T',110,116},{u'O',117,124},{u'I',125,129},{u'R',130,137},{u'E',138,144},{u'!',146,150}},
        };
        const auto& w=all[word];
        size_t n=0;
        while(n<std::size(w)&&w[n].c)n++;
        return {w,n};
    }
    static std::optional<Cheer> letter(const Sprite& s){
        static constexpr std::pair<uint64_t,char> known[]={{0xb08299500fd7b6d3ull,'Y'},{0xc8833cfec37da52eull,'O'},{0x95d4e6d5fcf08d4full,'U'},{0x15b5b2bc8f4c4e7full,'W'},{0x900c17f07b68189dull,'N'},{0x0bce1c1c7ef4606cull,'!'}};
        if(s.h!=8||s.w>16||s.pri||s.art.empty())return std::nullopt;
        uint64_t key=Sheet::seed;
        int one=0,held=0;
        for(int x=0;x<s.w;x++){
            unsigned c=0;
            for(int y=0;y<8;y++)if(const int q=s.art[size_t(y)*s.w+x]){if(one&&one!=q)return std::nullopt;one=q;c|=1u<<y;}
            if(!c){held+=one!=0;continue;}
            for(;held;held--)key=Sheet::hash(key,0);
            key=Sheet::hash(key,c);
        }
        for(const auto& [k,c]:known)if(k==key)return Cheer{0,char16_t(c),-1,0,0};
        struct Part{uint64_t key;int word,from,wide;};
        static constexpr Part parts[]={
            {0xcee44a512683462eull,0,84,10},{0x63da60906857db73ull,0,94,8},{0x0e2c1df86f463088ull,0,102,14},{0x22d781f38d52f327ull,0,116,12},{0xc2967aff16e0e3f4ull,0,128,8},
            {0x7e6dc10de8a2e101ull,0,136,12},{0x015f3f6bb75ac2e9ull,0,148,8},{0xd4472ace4330836cull,1,76,16},{0xd8b1a238eb5e0cb6ull,1,92,8},{0x5b14b9f4d6c5a6c1ull,1,100,16},
            {0xe1257a3edd196bdcull,1,116,16},{0x06a0ce3edef26873ull,1,132,8},{0x597a730a8697c17aull,1,140,16},{0x5de0e064f0225181ull,1,156,8},{0xe748e670aa1181f4ull,2,84,10},
            {0x7fe67aa09d8f96f4ull,2,102,14},{0x57bf6a18cf1976acull,2,116,12},{0x23faba27702527b8ull,2,128,8},{0x01495d62b25da0ecull,2,116,12},{0x7cc7f013beeb711aull,3,84,10},
            {0x082fc907b4e9a889ull,3,94,8},{0x3ec65d3bc423b232ull,3,102,14},{0xcf896fc742a82a05ull,3,116,12},{0xb8795f475ea7ab28ull,3,128,8},{0x3e53655d3c0782b9ull,3,136,12},
            {0x1de80f45d6e7d6abull,3,148,8},{0x4bce3f4ac1cc6fcfull,4,84,10},{0xaabafaa0b07c3e99ull,4,94,8},{0xe1e7191c7e8fed32ull,4,102,14},{0xe8085f555ac24b1bull,4,116,12},
            {0x072bbe278e92cf69ull,4,128,8},{0x2287803ec283fcbeull,4,136,16},{0xe3519dbfbe022e6full,5,84,10},{0x670ca55a75726568ull,5,94,8},{0x013c05ae0ca59b81ull,5,102,14},
            {0xd4ae288da6211785ull,5,116,12},{0xdbfc7c71085c521bull,5,128,8},{0xe41696ccc7c87b4aull,5,136,16},
            {0xf1e422539e080ba4ull,6,83,10},{0x0a99c907b6f64763ull,6,93,8},{0x698d90c8add03b00ull,6,101,14},{0x13dfc4d592429a93ull,6,115,12},{0xfcd52e64e55f85bfull,6,127,8},
            {0x83fdcab752b43199ull,6,135,16},
        };
        for(const Part& p:parts)if(p.key==key&&(p.word<6||p.from==s.x))return Cheer{0,0,p.word,p.from,p.wide};
        return std::nullopt;
    }
    // One of the four places on a strip of numbers: the ink of its seven rows. False where no number is.
    static bool drum(const Sprite& s,int n,std::array<uint8_t,7>& rows){
        if(s.art[size_t(8*n)]!=1)return false;
        for(int y=0;y<7;y++)for(int x=0;x<7;x++)if(s.art[size_t(y+1)*32+8*n+x]==1)rows[size_t(y)]|=uint8_t(64>>x);
        return true;
    }
    // The drum with its numbers, wherever it has turned to.
    void roll(const Sprite& s,int n,const std::array<Color,16>& ink,int k){
        std::array<uint8_t,7> rows{};
        if(!drum(s,n,rows))return;
        const int at=turned(rows),l=(s.x+8*n)*k,t=(s.y+1)*k;
        static constexpr int bow[7]={2,3,15,15,15,3,2};
        const auto level=[&](int y){return ink[size_t(bow[std::clamp(y,0,6)])];};
        for(int y=0;y<7*k;y++){
            const float v=(y+.5f)/k-.5f;
            const int i=int(std::floor(v));
            const Color c=hd2d::mixRgb(level(i),level(i+1),int((v-i)*256))|0xff000000u;
            for(int x=0;x<7*k;x++)card.over(l+x,t+y,c,1);
        }
        for(int d=at/8;d<=at/8+1;d++){
            const auto& q=card.badge(char('0'+d%10),5,6,false);
            const int down=(d*8-at)*k+k/2;
            for(int v=0;v<q.h;v++)if(const int y=q.y+v+down;y>=0&&y<7*k)
                for(int u=0;u<q.w;u++)if(const int x=q.x+u+k;x>=0&&x<7*k)card.over(l+x,t+y,ink[1],q.cover[size_t(v)*q.w+u]);
        }
    }
    void name(const std::array<Sprite,128>& all,const std::vector<int>& parts,const Sprite& s,const std::array<Color,256>& seen){
        std::vector<unsigned> column(80);
        Color ink=0;
        for(int i:parts){
            const Sprite& q=all[size_t(i)];
            for(int y=0;y<8;y++)for(int x=0;x<32;x++)if(const int v=q.art[size_t(y)*32+x])if(const int at=q.x-s.x+x;at>=0&&at<80)column[size_t(at)]|=1u<<y,ink=seen[size_t(q.pal*16+v)];
        }
        if(!ink)return;
        const int down=all[size_t(parts[0])].y;        // Japanese names stand a row lower
        std::vector<Sheet::Run> runs;
        if(Sheet::read(card.small,column,runs)&&runs.size()==1){
            // In the middle, where the original has it.
            const auto& r=runs[0];
            const float wide=r.cell?float(r.wide):Sheet::wide(r.words)*Sheet::loose;
            Sheet::set(r,s.x+(r.wide-wide)*.5f+.2f,down-.6f,card.k,true,[&](int X,int Y,float a){card.over(X,Y,ink,a);});
            return;
        }
        for(int x=0;x<80;x++)for(int y=0;y<8;y++)if(column[size_t(x)]>>y&1)
            for(int v=0;v<card.k;v++)for(int u=0;u<card.k;u++)card.over((s.x+x)*card.k+u,(down+y)*card.k+v,ink,1);
    }

    // Over one native pixel of the stage, which begins at to. False when what belongs there is still to be drawn.
    bool put(int x,int y,Color* to,size_t stride,bool rim=false)const{
        const int own=flat[size_t(y)*W+x];
        if(!own||(own>4)!=rim)return false;
        const auto lay=[&](const Sheet& s){
            Color* row=to;
            for(int v=0;v<s.k;v++,row+=stride){
                const Color* c=&s.px[size_t(y*s.k+v)*W*s.k+x*s.k];
                Color* d=row;
                for(int u=0;u<s.k;u++,d++,c++)if(*c>>24){
                    const unsigned rest=255-(*c>>24);
                    Color all=0xff000000u;
                    for(int n=0;n<24;n+=8)all|=std::min(255u,(*c>>n&255)+(*d>>n&255)*rest/255)<<n;
                    *d=all;
                }
            }
        };
        // Preserve the native front layer where the two panels overlap.
        const bool textFirst=own==2||own==6;
        if(open&&textFirst)lay(window);
        if(there)lay(card);
        if(open&&!textFirst)lay(window);
        return true;
    }
};
