#pragma once
#include <emmintrin.h>
// Battles in HD. The game paints a fight as two scrolling pattern layers with
// the foes, text and party panels on top. Here the same live pattern covers a
// wide stage, as flat and as sharp as the game draws it but lit, and everything in
// front of it is copied from the finished native frame, pixel for pixel.
#include "gba_scene.hpp"
#include "scene.hpp"
#include "parallel.hpp"
#include "sprite32.hpp"
#include "fight.hpp"
#include "figures.hpp"
#include <cstring>
#include <utility>

// The picture effect a fight plays: its number, and a count that goes up with every one.
struct BattleEffect{int number=0;unsigned count=0;};

struct BattleStage {
    static constexpr int N=256,W=320,H=180;       // pattern size, canvas in native pixels
    static constexpr int FINE=8,CARVED=4;         // steps of a pattern's outlines and of its surface in one of its pixels
    static constexpr int ox=40,oy=20;             // the native view sits on the canvas's bottom edge, like its panels
    static constexpr float seam=86;               // below this row the light falls on the ground they stand on
    struct Line { int hofs[2],vofs[2]; };         // pattern scroll of one native row
    struct Pattern {
        std::vector<uint8_t> raw,shape;           // palette index and label per pixel
        std::array<uint8_t,256> label{};          // palette index -> label
        std::vector<uint8_t> index;               // label -> palette index
        std::vector<uint8_t> fine;                // the labels again at FINE times the size, with smooth outlines
        std::vector<float> height;                // label -> how far it stands out, by the brightness it has now
        std::vector<int8_t> relief;               // the light on that surface at CARVED times the size, in 1/256 of the color
    } pattern[2];
    std::vector<Color> out;                       // the alpha is the light beyond white, for an HDR display (gpu3d.hpp)
    sprite32::Cache sprites32{24};
    int width=0,height=0;
    const char* why="";
    uint64_t paletteFrame=0;
    std::array<uint16_t,512> shown{};             // the palette the finished frame was drawn with
    enum class Lifted{off,due,on} lifted=Lifted::off;
    bool wide=false;                              // the effect is made for the whole native screen
    unsigned plays=0;
    uint64_t smash=0;                             // the frame a SMAAAASH began in
    int since=1000;                               // and how many frames ago that was
    int rows[2]={0,160};                          // the rows the pattern showed in before an effect hid it
    std::vector<float> dark,glow,ember;           // ember: the light as it dies down after an effect
    struct Smooth {                               // the effect with smooth outlines, FINE times the size
        std::vector<uint8_t> shape,fine;
        std::vector<Color> tone;                  // label -> color; 0 is nothing
    } smooth[2];                                  // on the text's layer, and made of objects
    std::array<bool,16> held{};                   // palettes of the party's faces, names and numbers
    uint64_t met=0;                               // the last frame of a fight asked for
    std::array<bool,16> crowd{};                  // palettes of an effect in front of the party
    int idle=0;                                   // frames since an effect last showed

    // What one frame of the fight shows, worked out once and painted for each moment on screen.
    std::vector<std::array<int,4>> shaded;      // middle and foot of a foe, whether its shadow is drawn, frames that say otherwise
    struct Foe{int x0,y0,x1,y1,pal;bool ally;int foot=0,head=160,left=240,right=0,base=0;bool hovers=false;};
    struct Shot {
        std::array<Line,160> lines{};
        int top=0,bottom=0,scale=0;
        unsigned control=0;
        int eva=0,evb=0;
        bool lit=false;
        std::vector<Color> mix,front;
        std::vector<uint16_t> tags;               // the frame without an effect drawn for the whole screen
        std::vector<Color> pixel,effect[2];       // the same, and that effect on its own (empty without one)
        std::vector<Foe> foes;
        std::array<int,128> owner{};
        std::array<bool,128> ours{};              // the objects of an effect
    } shot;
    FightPanels panels;
    Figures figures;
    bool flowing=true;                            // patterns and effects with smooth outlines and a surface, not in their own pixels
    std::array<Line,160> last{};                  // the scroll of the frame before
    uint64_t drawn=0;                             // the frame shot shows, counted by the host
    bool follows=false;                           // that frame came right after the one before it
    bool pending=false;                           // out is still to be painted
    bool calm=false;                              // this frame came right after the one before it
    int foeAt(int x,int y) const {
        if(x<0||y<0||x>=240||y>=160)return -1;
        const unsigned t=shot.tags[y*240+x];
        return t<0xfffe&&(t&255)<128?shot.owner[t&127]:-1;
    }
    int pairAt(int x,int y) const {
        const auto &a=pattern[0],&b=pattern[1];
        const Line& l=shot.lines[y];
        return a.label[a.raw[((y+l.vofs[0])&255)*N+((x+l.hofs[0])&255)]]*int(b.index.size())+b.label[b.raw[((y+l.vofs[1])&255)*N+((x+l.hofs[1])&255)]];
    }

    static bool layout(const FieldFrame& f){
        const unsigned d=f.io.u16(0);
        return (d&7)==0&&(d&0xc00)==0xc00&&(f.io.u16(0xc)>>8&31)==29&&(f.io.u16(0xe)>>8&31)==28&&
               !(f.io.u16(0xc)&0xc080)&&!(f.io.u16(0xe)&0xc080);
    }

    // Effects made for the whole native screen, on the text's layer. Each one was
    // looked at; the others belong to one fighter and stay where they are.
    static bool fillsScreen(int number){
        static constexpr uint8_t list[]={
            5,6,7,8,9,10,11,12,21,22,23,25,29,33,42,43,49,52,55,58,61,62,79,80,82,83,84,85,118,119,120,125};
        return std::find(std::begin(list),std::end(list),number)!=std::end(list);
    }
    // Takes an effect off the frame: what it hid comes back, and the effect is kept
    // to be drawn with smooth outlines, and as wide as the stage if it fills the screen.
    void lift(const FieldFrame& f,const BattleEffect& now,const std::array<uint16_t,512>& palette){
        shot.tags=f.tags;shot.pixel=f.screen.pixel;for(auto& e:shot.effect)e.clear();
        shot.ours.fill(false);
        const auto party=[&](int i){return (f.objects.u16(8*size_t(i)+4)>>10&3)==1&&(f.objects.u16(8*size_t(i))&0x300)!=0x200;};
        if(now.count!=plays)plays=now.count,lifted=Lifted::due,idle=0,wide=fillsScreen(now.number);
        if(lifted==Lifted::off){                  // what the party shows now is none of an effect's
            for(int i=0;i<128;i++)if(party(i))held[f.objects.u16(8*size_t(i)+4)>>12]=true;
            return;
        }
        for(int i=0;i<128;i++)shot.ours[i]=party(i)&&!held[f.objects.u16(8*size_t(i)+4)>>12];
        // The frontmost objects are an effect too if they are many or large. A damage number is neither.
        std::array<int,16> many{};
        const auto front=[&](int i){return (f.objects.u16(8*size_t(i)+4)>>10&3)==0&&(f.objects.u16(8*size_t(i))&0x300)!=0x200&&(f.objects.u16(8*size_t(i))&255)!=160&&!figures.mine[size_t(i)];};
        for(int i=0;i<128;i++)if(front(i)){
            const unsigned shape=f.objects.u16(8*size_t(i))>>14,size=f.objects.u16(8*size_t(i)+2)>>14;
            many[f.objects.u16(8*size_t(i)+4)>>12]+=size==3||(size==2&&shape==0)?4:1;
        }
        for(int p=0;p<16;p++)crowd[p]=many[p]&&(crowd[p]||many[p]>=4);
        for(int i=0;i<128;i++)if(front(i)&&crowd[f.objects.u16(8*size_t(i)+4)>>12])shot.ours[i]=true;
        const auto object=[&](unsigned t){return t<0xfffe&&(t&255)<128&&shot.ours[t&127];};
        const auto layer=[](unsigned t){return t<0xfffe&&(t&255)==129;};
        int left=240,right=0,top=160,bottom=0,count=0,paper=0,sparks=0;
        unsigned self=0;
        for(int i=0;i<240*160;i++)if(layer(f.tags[i])){
            left=std::min(left,i%240);right=std::max(right,i%240+1);top=std::min(top,i/240);bottom=std::max(bottom,i/240+1);
            self=f.tags[i];count++;paper+=isPaper(f.screen.pixel[i]);
        }else sparks+=object(f.tags[i]);
        // The message box is on the same layer: a plain slab at the top, clear of the sides. So is every other window.
        const bool box=count&&top>0&&bottom<=32&&left>0&&right<240&&count*10>(right-left)*(bottom-top)*8;
        const bool text=count&&!box&&(wide||paper*4<=count);
        if(!text&&!sparks){
            if((box&&lifted==Lifted::on)||++idle>60)lifted=Lifted::off;
            return;
        }
        lifted=Lifted::on;idle=0;
        std::array<uint8_t,1024> bytes;
        std::memcpy(bytes.data(),palette.data(),bytes.size());
        const auto view=[](const FieldFrame::RegionView& v){return gba_scene::MemView{v.p,v.n};};
        const auto snap=gba_scene::Snapshot::capture(view(f.io),{bytes.data(),bytes.size()},view(f.video),view(f.objects));
        if(text)shot.effect[0].assign(240*160,0);
        if(sparks)shot.effect[1].assign(240*160,0);
        const unsigned words=(f.io.u16(0xa)&3)*256+129;
        parallel::rows(160,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<240;x++){
            const int i=y*240+x;
            const unsigned t=f.tags[i];
            const bool mine=text&&layer(t),spark=object(t);
            if(text&&!mine&&t<self)shot.effect[0][i]=snap.sampleBgPixel(1,x+f.hofs[1],y+f.vofs[1]);   // behind text and panels
            if(!mine&&!spark)continue;
            shot.effect[spark][i]=f.screen.pixel[i];
            shot.tags[i]=0xffff;
            int best=1<<16;
            if(spark&&count)if(const Color c=snap.sampleBgPixel(1,x+f.hofs[1],y+f.vofs[1])){
                if(text)shot.effect[0][i]=c;
                else best=int(words),shot.tags[i]=uint16_t(words),shot.pixel[i]=c;
            }
            for(const auto& s:snap.sprites)if(const int key=s.priority*256+s.oamIndex;key<best&&!s.objMode&&!shot.ours[s.oamIndex&127])
                if(const Color c=snap.sampleSpritePixel(s,x-s.x,y-s.y))best=key,shot.tags[i]=uint16_t(key),shot.pixel[i]=c;
        }});
    }

    // The figures and words are set anew, over everything: what they hide comes back.
    void uncover(const FieldFrame& f,const std::array<uint16_t,512>& palette){
        if(figures.words.empty()||!look::clean())return;
        std::array<uint8_t,1024> bytes;
        std::memcpy(bytes.data(),palette.data(),bytes.size());
        const auto view=[](const FieldFrame::RegionView& v){return gba_scene::MemView{v.p,v.n};};
        const auto snap=gba_scene::Snapshot::capture(view(f.io),{bytes.data(),bytes.size()},view(f.video),view(f.objects));
        for(int y=0;y<160;y++)for(int x=0;x<240;x++){
            const int i=y*240+x;
            const unsigned t=f.tags[i];
            if(t>=0xfffe||(t&255)>=128||!figures.mine[t&127])continue;
            shot.tags[i]=0xffff;
            int best=1<<16;
            for(const auto& s:snap.sprites)if(const int key=s.priority*256+s.oamIndex;key<best&&!s.objMode&&!figures.mine[s.oamIndex&127]&&!shot.ours[s.oamIndex&127])
                if(const Color c=snap.sampleSpritePixel(s,x-s.x,y-s.y))best=key,shot.tags[i]=uint16_t(key),shot.pixel[i]=c;
            for(int n=0;n<2;n++)if(f.io.u16(0)>>(8+n)&1)if(const int key=(f.io.u16(8+2*size_t(n))&3)*256+128+n;key<best){
                const bool lines=!n&&f.talk.size()==160;
                const Color c=snap.sampleBgPixel(n,x+(lines?f.talk[size_t(y)][0]:f.hofs[n]),y+(lines?f.talk[size_t(y)][1]:f.vofs[n]));
                if(!c)continue;
                if(n&&!shot.effect[0].empty())shot.effect[0][i]=c;          // it belongs to the effect
                else best=key,shot.tags[i]=uint16_t(key),shot.pixel[i]=c;
            }
        }
    }

    // Photo mode can leave out the windows, the party's cards and the numbers: whoever stands behind them is whole.
    bool bare=false;
    void strip(const FieldFrame& f,const std::array<uint16_t,512>& palette){
        std::array<uint8_t,1024> bytes;
        std::memcpy(bytes.data(),palette.data(),bytes.size());
        const auto view=[](const FieldFrame::RegionView& v){return gba_scene::MemView{v.p,v.n};};
        const auto snap=gba_scene::Snapshot::capture(view(f.io),{bytes.data(),bytes.size()},view(f.video),view(f.objects));
        parallel::rows(160,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<240;x++){
            const int i=y*240+x;
            const unsigned t=shot.tags[i];
            if(t>=0xfffe||((t&255)>=128?(t&255)>129:t>=512))continue;
            shot.tags[i]=0xffff;
            int best=1<<16;
            for(const auto& s:snap.sprites)if(const int key=s.priority*256+s.oamIndex;s.priority>1&&key<best&&!s.objMode&&!shot.ours[s.oamIndex&127])
                if(const Color c=snap.sampleSpritePixel(s,x-s.x,y-s.y))best=key,shot.tags[i]=uint16_t(key),shot.pixel[i]=c;
        }});
    }

    static bool isPaper(Color c){const int r=c>>16&255,l=c&255;return r>200&&r-l>=10&&r-l<60;}
    void round(int which){
        const auto& effect=shot.effect[which];
        auto& smooth=this->smooth[which];
        std::vector<Color> tone;
        for(const Color c:effect)if(c&&(tone.empty()||tone.back()!=c)&&std::find(tone.begin(),tone.end(),c)==tone.end()){
            tone.push_back(c);
            if(tone.size()>200)break;
        }
        const auto bright=[](Color c){return 2*(c>>16&255)+5*(c>>8&255)+(c&255);};
        std::sort(tone.begin(),tone.end(),[&](Color p,Color q){return bright(p)!=bright(q)?bright(p)<bright(q):p<q;});
        tone.insert(tone.begin(),2,Color(0));     // nothing, and a gap, for neighbors count as one ramp
        std::vector<uint8_t> shape(240*160);
        parallel::rows(160,[&](int from,int to){for(int i=from*240;i<to*240;i++)if(const Color c=effect[i])
            shape[i]=i%240&&effect[i-1]==c?shape[i-1]:uint8_t(std::min<ptrdiff_t>(255,std::find(tone.begin(),tone.end(),c)-tone.begin()));});
        for(auto& v:shape)if(v>=tone.size())v=uint8_t(tone.size()-1);
        smooth.tone=std::move(tone);
        if(shape==smooth.shape)return;
        smooth.shape=std::move(shape);
        strokes(smooth.shape,int(smooth.tone.size()),smooth.fine);
    }
    // Lines one pixel thin would come out as beads. They are followed from pixel to pixel instead, their
    // path is evened out, and they are drawn along it, over the smooth outlines of the rest.
    static void strokes(const std::vector<uint8_t>& shape,int n,std::vector<uint8_t>& fine){
        constexpr int w=240,h=160;
        if(!look::flowing())return outline(shape,w,h,false,n,fine);
        const auto at=[&](int x,int y){return x<0||y<0||x>=w||y>=h?0:int(shape[y*w+x]);};
        struct Point{int link[2]={-1,-1},many=0;float x=0,y=0;};
        std::vector<Point> points;
        std::vector<int> where(w*h,-1),spots;
        const auto links=[&](int x,int y,int (&to)[8]){        // a corner counts only where no side joins the two
            const int own=at(x,y);int many=0;
            for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++){
                if((!i&&!j)||at(x+i,y+j)!=own||(i&&j&&(at(x+i,y)==own||at(x,y+j)==own)))continue;
                to[many++]=(y+j)*w+x+i;
            }
            return many;
        };
        std::vector<uint8_t> thin(w*h);
        parallel::rows(h,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<w;x++)if(const int own=at(x,y)){
            bool thick=false;
            for(int k=0;k<4&&!thick;k++){const int i=k&1?1:-1,j=k&2?1:-1;thick=at(x+i,y)==own&&at(x,y+j)==own&&at(x+i,y+j)==own;}
            int to8[8];
            thin[y*w+x]=!thick&&links(x,y,to8);
        }});
        for(int i=0;i<w*h;i++)if(thin[i])where[i]=int(spots.size()),spots.push_back(i);
        if(spots.empty())return outline(shape,w,h,false,n,fine);
        std::vector<uint8_t> rest=shape;
        points.resize(spots.size());
        // What the line lay on goes on beneath it.
        const auto clear=[&](int x,int y){
            int best=0,most=-1;
            for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++)if(const int v=at(x+i,y+j);v!=shape[y*w+x]){
                int same=0;for(int b=-1;b<=1;b++)for(int a=-1;a<=1;a++)same+=at(x+a,y+b)==v;
                if(same>most)most=same,best=v;
            }
            rest[y*w+x]=uint8_t(best);
        };
        // Where two lines meet in a tip there is often a square of four pixels: it is the corner between them.
        std::vector<int> tip(w*h,-1);
        for(int y=1;y<h-1;y++)for(int x=1;x<w-1;x++)if(const int own=at(x,y);own&&at(x+1,y)==own&&at(x,y+1)==own&&at(x+1,y+1)==own){
            int lines=0,others=0;
            for(int j=-1;j<=2;j++)for(int i=-1;i<=2;i++){
                if((i==0||i==1)&&(j==0||j==1))continue;
                if(at(x+i,y+j)==own)(x+i<w&&y+j<h&&where[(y+j)*w+x+i]>=0?lines:others)++;
            }
            if(others||lines<2)continue;
            for(int j=0;j<2;j++)for(int i=0;i<2;i++)tip[(y+j)*w+x+i]=y*w+x,clear(x+i,y+j);
        }
        for(size_t p=0;p<spots.size();p++){
            const int x=spots[p]%w,y=spots[p]/w;
            int to[8];const int many=links(x,y,to);
            points[p].x=x+.5f;points[p].y=y+.5f;points[p].many=many;
            for(int k=0;k<std::min(2,many);k++)points[p].link[k]=to[k];
            clear(x,y);
        }
        outline(rest,w,h,false,n,fine);
        const auto spot=[&](int cell,const std::vector<Point>& from){
            if(tip[cell]>=0)return std::array<float,2>{tip[cell]%w+1.f,tip[cell]/w+1.f};
            const int p=where[cell];
            return p<0?std::array<float,2>{cell%w+.5f,cell/w+.5f}:std::array<float,2>{from[p].x,from[p].y};
        };
        for(int round=0;round<8;round++){
            const auto from=points;
            for(auto& p:points)if(p.many==2){
                const auto a=spot(p.link[0],from),b=spot(p.link[1],from);
                p.x=p.x*.5f+(a[0]+b[0])*.25f;p.y=p.y*.5f+(a[1]+b[1])*.25f;
            }
        }
        for(size_t p=0;p<points.size();p++){
            const uint8_t own=shape[spots[p]];
            int to[8];const int many=links(spots[p]%w,spots[p]/w,to);
            const float ax=points[p].x,ay=points[p].y;
            for(int k=0;k<many;k++)if(to[k]>spots[p]||where[to[k]]<0){
                const auto b=spot(to[k],points);
                const float dx=b[0]-ax,dy=b[1]-ay,all=std::max(1e-4f,dx*dx+dy*dy);
                const int x0=std::max(0,int((std::min(ax,b[0])-.6f)*FINE)),x1=std::min(w*FINE-1,int((std::max(ax,b[0])+.6f)*FINE));
                const int y0=std::max(0,int((std::min(ay,b[1])-.6f)*FINE)),y1=std::min(h*FINE-1,int((std::max(ay,b[1])+.6f)*FINE));
                for(int v=y0;v<=y1;v++)for(int u=x0;u<=x1;u++){
                    const float px=(u+.5f)/FINE-ax,py=(v+.5f)/FINE-ay,t=std::clamp((px*dx+py*dy)/all,0.f,1.f);
                    const float ex=px-t*dx,ey=py-t*dy;
                    if(ex*ex+ey*ey<.25f)fine[size_t(v)*w*FINE+u]=own;
                }
            }
        }
    }

    // The pattern in its own hard pixels.
    void load(const FieldFrame& f,int i){
        Pattern& p=pattern[i];
        std::vector<uint8_t> raw(N*N);
        const unsigned cnt=f.io.u16(0xc+2*i),map=(cnt>>8&31)*0x800,tiles=(cnt>>2&3)*0x4000;
        for(int ty=0;ty<32;ty++)for(int tx=0;tx<32;tx++){
            const unsigned e=f.video.u16(map+2*(ty*32+tx));
            for(int y=0;y<8;y++)for(int x=0;x<8;x++){
                const int sx=e&0x400?7-x:x,sy=e&0x800?7-y:y;
                const unsigned b=f.video.get(tiles+(e&1023)*32+sy*4+sx/2),n=sx&1?b>>4:b&15;
                raw[(ty*8+y)*N+tx*8+x]=uint8_t(n?(e>>12)*16+n:0);
            }
        }
        if(raw==p.raw)return;
        p.raw=std::move(raw);
        std::array<bool,256> used{};
        for(auto v:p.raw)used[v]=true;
        p.index.clear();
        for(int v=0;v<256;v++)if(used[v])p.label[v]=uint8_t(p.index.size()),p.index.push_back(uint8_t(v));
        p.shape.resize(N*N);
        for(int i2=0;i2<N*N;i2++)p.shape[i2]=p.label[p.raw[i2]];
        // Both layers often carry the same pattern.
        const Pattern& other=pattern[1-i];
        if(other.shape==p.shape&&!other.fine.empty())p.fine=other.fine;else outline(p.shape,N,N,true,int(p.index.size()),p.fine);
        p.height.clear();
    }
    // The same shapes with smooth outlines. Around every pixel the labels weigh in from near and far, and
    // the heaviest has the place. Where the wide view would lose a line or a dot, a narrower one decides.
    // What lies past the edge is the other side of a pattern, and for an effect the edge itself.
    static void outline(const std::vector<uint8_t>& shape,int wide,int high,bool wraps,int n,std::vector<uint8_t>& fine){
        constexpr int R=4,D=2*R+1;
        const int F=FINE*wide;
        if(!look::flowing()){
            fine.resize(size_t(F)*FINE*high);
            parallel::rows(high,[&](int from,int to){for(int y=from;y<to;y++){
                uint8_t* row=&fine[size_t(y)*FINE*F];
                for(int x=0;x<wide;x++)std::fill_n(row+x*FINE,FINE,shape[size_t(y)*wide+x]);
                for(int v=1;v<FINE;v++)std::copy_n(row,F,row+size_t(v)*F);
            }});
            return;
        }
        const auto col=[&](int x){return wraps?x&(wide-1):std::clamp(x,0,wide-1);};
        const auto line=[&](int y){return (wraps?y&(high-1):std::clamp(y,0,high-1))*wide;};
        static const auto weight=[]{
            std::array<std::array<std::array<float,D>,FINE+1>,3> w{};       // the last row is a pixel's middle
            for(int wide=0;wide<3;wide++)for(int i=0;i<=FINE;i++){
                const float at=i==FINE?0.f:(i+.5f)/FINE-.5f,s=wide==2?1.5f:wide?1.f:.62f;float sum=0;
                for(int j=0;j<D;j++)sum+=w[wide][i][j]=std::exp(-(j-R-at)*(j-R-at)/(2*s*s));
                for(float& v:w[wide][i])v/=sum;
            }
            return w;
        }();
        // The rarer color goes on where two of them only touch at a corner.
        std::vector<float> rare(n,0.f);
        for(const uint8_t v:shape)rare[v]+=1.f/(wide*high);
        for(float& v:rare)v=1+.10f*(1-v);
        fine.resize(size_t(F)*FINE*high);
        struct Near{int many=0;uint8_t label[8];uint8_t at[D*D];};
        const auto look=[&](int x,int y,Near& q){
            q.many=0;
            for(int j=0;j<D;j++)for(int i=0;i<D;i++){
                const uint8_t v=shape[line(y+j-R)+col(x+i-R)];
                int k=0;while(k<q.many&&q.label[k]!=v)k++;
                if(k==q.many){if(k==8){q.at[j*D+i]=255;continue;}q.label[q.many++]=v;}
                q.at[j*D+i]=uint8_t(k);
            }
        };
        // Neighbors in the palette are steps of one ramp. They hold their edge together, or each step
        // would be rounded off by itself. The heaviest group has the place, and in it the heaviest label.
        const auto heaviest=[&](const Near& q,const float* sum){
            const auto close=[&](int k,int l){return std::abs(int(q.label[k])-int(q.label[l]))<=1;};
            int group=0,best=-1;float most=-1;
            if(q.many>2)for(int k=0;k<q.many;k++){
                float all=0;for(int l=0;l<q.many;l++)if(close(k,l))all+=sum[l];
                if(all>most)most=all,group=k;
            }
            for(int k=0;k<q.many;k++)if((q.many<3||close(k,group))&&(best<0||sum[k]>sum[best]))best=k;
            return q.label[best];
        };
        const auto weigh=[&](const Near& q,int wide,int u,int v){      // the heaviest label at the middle of a pixel
            float sum[8]={};
            for(int j=0;j<D;j++)for(int i=0;i<D;i++)if(q.at[j*D+i]<8)sum[q.at[j*D+i]]+=weight[wide][v][j]*weight[wide][u][i];
            for(int k=0;k<q.many;k++)sum[k]*=rare[q.label[k]];
            return heaviest(q,sum);
        };
        // Most places have a single label all around them.
        std::vector<uint8_t> mixed(size_t(wide)*high),row(mixed.size());
        parallel::rows(high,[&](int from,int to){for(int y=from;y<to;y++){
            int last=-R-1;                        // the column of the last change, going right
            for(int x=-R;x<wide+R;x++){
                const uint8_t v=shape[line(y)+col(x)];
                if(v!=shape[line(y)+col(x-1)]||v!=shape[line(y+1)+col(x)]||shape[line(y)+col(x-1)]!=shape[line(y+1)+col(x-1)])last=x;
                if(x>=R&&last>=x-2*R)row[size_t(y)*wide+x-R]=1;
            }
        }});
        parallel::rows(high,[&](int from,int to){for(int y=from;y<to;y++)for(int j=-R;j<=R;j++){
            const uint8_t* q=&row[line(y+j)];
            for(int x=0;x<wide;x++)mixed[size_t(y)*wide+x]|=q[x];
        }});
        std::vector<uint8_t> frail(size_t(wide)*high);
        parallel::rows(high,[&](int from,int to){Near q;for(int y=from;y<to;y++)for(int x=0;x<wide;x++)if(mixed[size_t(y)*wide+x]){look(x,y,q);frail[y*wide+x]=q.many<2||weigh(q,2,FINE,FINE)==shape[y*wide+x]?0:weigh(q,1,FINE,FINE)==shape[y*wide+x]?1:2;}});
        parallel::rows(high,[&](int from,int to){Near q;for(int y=from;y<to;y++)for(int x=0;x<wide;x++){
            const uint8_t own=shape[y*wide+x];
            if(!mixed[size_t(y)*wide+x]){for(int v=0;v<FINE;v++)std::fill_n(&fine[size_t(y*FINE+v)*F+x*FINE],FINE,own);continue;}
            look(x,y,q);
            int lost=0;
            for(int j=-2;j<=2;j++)for(int i=-2;i<=2;i++)lost=std::max<int>(lost,frail[line(y+j)+col(x+i)]);
            const bool thin=lost==2;
            const auto& w=weight[2-lost];
            float side[8][D][FINE]={};
            const int skip=thin?R-2:0;                     // the narrow view ends sooner
            if(q.many>1)for(int j=skip;j<D-skip;j++)for(int i=skip;i<D-skip;i++)if(const int k=q.at[j*D+i];k<8)for(int u=0;u<FINE;u++)side[k][j][u]+=w[u][i];
            for(int v=0;v<FINE;v++){
                uint8_t* to8=&fine[size_t(y*FINE+v)*F+x*FINE];
                if(q.many==1){std::fill_n(to8,FINE,own);continue;}
                for(int u=0;u<FINE;u++){
                    float all[8]={};
                    const float a=(u+.5f)/FINE-.5f,b=(v+.5f)/FINE-.5f,middle=thin?.42f*std::max(0.f,1-(a*a+b*b)/.32f):0.f;
                    for(int k=0;k<q.many;k++){
                        float sum=0;for(int j=skip;j<D-skip;j++)sum+=side[k][j][u]*w[v][j];
                        sum*=rare[q.label[k]];if(q.label[k]==own)sum+=middle;
                        all[k]=sum;
                    }
                    to8[u]=heaviest(q,all);
                }
            }
        }});
    }
    // The surface follows the colors as they are now: what is bright stands out, and what looks the same
    // is one plane. So a ring that runs through the palette is a wave that runs over the stage.
    void rise(int i,const std::array<uint16_t,512>& palette){
        Pattern& p=pattern[i];
        const int n=int(p.index.size());
        std::vector<float> h(n);
        float low=1,high=0;
        for(int k=0;k<n;k++){
            const unsigned c=palette[p.index[k]];
            h[k]=((c&31)*.36f+(c>>5&31)*.50f+(c>>10&31)*.14f)/31;
            low=std::min(low,h[k]);high=std::max(high,h[k]);
        }
        const float range=high-low,scale=range>.004f?1/(range+.10f):0.f;
        for(float& v:h)v=(v-low)*scale;
        bool same=h.size()==p.height.size();
        for(int k=0;k<n&&same;k++)same=std::abs(h[k]-p.height[k])<.004f;
        if(same)return;
        p.height=h;
        const Pattern& other=pattern[1-i];
        if(i&&other.height==h&&other.shape==p.shape)p.relief=other.relief;else carve(p);
    }
    static void carve(Pattern& p){
        constexpr int F=CARVED*N,M=F-1,F8=FINE*N;
        if(!look::flowing()){p.relief.assign(size_t(F)*F,0);return;}
        static std::vector<float> a,b,wide,wide2;             // one fight at a time
        a.resize(size_t(F)*F);b.resize(size_t(F)*F);wide.assign(N*N,0);wide2.resize(N*N);
        const auto soften=[](std::vector<float>& from,std::vector<float>& to,int size,float s){
            const int r=int(std::ceil(2.4f*s)),m=size-1;
            std::vector<float> w(2*r+1);float sum=0;
            for(int k=-r;k<=r;k++)sum+=w[k+r]=std::exp(-k*k/(2*s*s));
            for(float& v:w)v/=sum;
            parallel::rows(size,[&](int f,int t){for(int y=f;y<t;y++){
                float* d=&to[size_t(y)*size];const float* c=&from[size_t(y)*size];
                std::fill_n(d,size,0.f);
                for(int k=-r;k<=r;k++){
                    const float g=w[k+r];
                    for(int x=r;x<size-r;x++)d[x]+=g*c[x+k];
                    for(int x=0;x<r;x++)d[x]+=g*c[(x+k)&m],d[size-1-x]+=g*c[(size-1-x+k)&m];
                }
            }});
            parallel::rows(size,[&](int f,int t){for(int y=f;y<t;y++){
                float* d=&from[size_t(y)*size];
                std::fill_n(d,size,0.f);
                for(int k=-r;k<=r;k++){const float g=w[k+r];const float* c=&to[size_t((y+k)&m)*size];for(int x=0;x<size;x++)d[x]+=g*c[x];}
            }});
        };
        parallel::rows(N,[&](int f,int t){for(int y=f*CARVED;y<t*CARVED;y++)for(int x=0;x<F;x++)
            wide[(y/CARVED)*N+x/CARVED]+=(a[size_t(y)*F+x]=p.height[p.fine[size_t(y)*(FINE/CARVED)*F8+x*(FINE/CARVED)]])/(CARVED*CARVED);});
        soften(a,b,F,.42f*CARVED);
        soften(wide,wide2,N,3.4f);
        p.relief.resize(size_t(F)*F);
        parallel::rows(F,[&](int f,int t){
            constexpr int steps=6;
            for(int y=f;y<t;y++){
                const float* own=&a[size_t(y)*F];
                const float *up=&a[size_t((y-1)&M)*F],*down=&a[size_t((y+1)&M)*F];
                const float* cast[steps];int shift[steps];
                for(int k=0;k<steps;k++){cast[k]=&a[size_t((y-int((k+1)*.85f*CARVED+.5f))&M)*F];shift[k]=int((k+1)*.55f*CARVED+.5f);}
                const float vy=(y+.5f)/CARVED-.5f;const int y0=int(std::floor(vy));const float ty=vy-y0;
                const float *w0=&wide[size_t(y0&(N-1))*N],*w1=&wide[size_t((y0+1)&(N-1))*N];
                const float *wu=&wide[size_t((y0-1)&(N-1))*N],*wd=&wide[size_t((y0+2)&(N-1))*N];
                for(int x=0;x<F;x++){
                    // A narrow lit or shaded edge, a wide soft slope behind it, and the shadow of what stands higher.
                    const float edge=(own[(x+1)&M]-own[(x-1)&M])*.55f+(down[x]-up[x])*.85f;
                    const float vx=(x+.5f)/CARVED-.5f;const int x0=int(std::floor(vx));const float tx=vx-x0;
                    const int l=(x0-1)&(N-1),c=x0&(N-1),r=(x0+1)&(N-1),e=(x0+2)&(N-1);
                    const float across=(w0[r]-w0[l])*(1-tx)+(w0[e]-w0[c])*tx,along=((w1[c]-wu[c])*(1-ty)+(wd[c]-w0[c])*ty)*(1-tx)+((w1[r]-wu[r])*(1-ty)+(wd[r]-w0[r])*ty)*tx;
                    const float slope=across*.55f+along*.85f,mean=(w0[c]*(1-tx)+w0[r]*tx)*(1-ty)+(w1[c]*(1-tx)+w1[r]*tx)*ty;
                    float shadow=0;
                    for(int k=0;k<steps;k++)shadow=std::max(shadow,(cast[k][(x-shift[k])&M]-own[x])*(1-(k+.5f)/steps));
                    const float light=std::clamp(edge*.45f,-.18f,.18f)+std::clamp(slope*1.5f,-.18f,.18f)-.34f*shadow+.10f*(own[x]-mean);
                    p.relief[size_t(y)*F+x]=int8_t(std::clamp(light,-.48f,.48f)*256);
                }
            }
        });
    }

    static void blur(std::vector<float>& a,int w,int h,int channels,int radius){
        std::vector<float> b(a.size());
        auto pass=[&](std::vector<float>& from,std::vector<float>& to,int lines,int count,int line,int step){
            for(int l=0;l<lines;l++)for(int c=0;c<channels;c++){
                float sum=0;
                auto at=[&](int i)->float{return i<0||i>=count?0.f:from[(l*line+i*step)*channels+c];};
                for(int i=-radius;i<radius;i++)sum+=at(i);
                for(int i=0;i<count;i++){sum+=at(i+radius);to[(l*line+i*step)*channels+c]=sum/(2*radius+1);sum-=at(i-radius);}
            }
        };
        for(int n=0;n<2;n++){pass(a,b,h,w,w,1);pass(b,a,w,h,1,w);}
    }

    // False when the frame is not a fight this can redraw; the native frame is shown then.
    bool draw(const FieldFrame& f,const std::array<Line,160>& lines,int scale,uint64_t frame=0,bool lazy=false,BattleEffect effect={}){
        const bool next=frame&&frame==drawn+1&&shot.scale==scale;
        drawn=0;follows=pending=false;
        last=shot.lines;
        // A critical hit plays the picture after the plain hit's own (1, 73, 75).
        if(frame&&effect.count!=plays&&(effect.number==2||effect.number==74||effect.number==76))smash=frame;
        calm=next;
        // Another fight, or a saved position: whatever effect was asked for before is over.
        if(frame&&(frame<met||frame>met+30))plays=effect.count,lifted=Lifted::off,held.fill(false),ember.clear();
        met=frame;
        if(!measure(f,lines,scale,effect,frame))return false;
        drawn=frame;follows=next;
        since=smash&&frame>=smash?int(std::min<uint64_t>(1000,frame-smash)):1000;
        pending=lazy&&follows;
        if(!pending)paint(f,out,1);
        return true;
    }
    // The moment t between the last two frames: the pattern on its way, everything else as it is now.
    bool between(const FieldFrame& f,std::vector<Color>& to,float t){
        if(!follows)return false;
        paint(f,to,t);
        return true;
    }
    // The light of an effect falls on the foes and the party, and catches the edges that face it.
    bool bright=true;                             // effects give off light
    void shine(){
        const auto at=[&](int x,int y,int n){return glow[(std::clamp(y+oy,0,H-1)/4*(W/4)+std::clamp(x+ox,0,W-1)/4)*3+n];};
        const auto all=[&](int x,int y){return at(x,y,0)+at(x,y,1)+at(x,y,2);};
        for(int y=0;y<160;y++)for(int x=0;x<240;x++){
            const int n=foeAt(x,y);
            if(n<0||(!shot.foes[n].foot&&!shot.foes[n].ally))continue;
            const float gx=all(x+8,y)-all(x-8,y),gy=all(x,y+8)-all(x,y-8),steep=std::hypot(gx,gy);
            float edge=0;
            if(steep>6)for(int k=1;k<=2;k++)if(foeAt(x+int(std::lround(gx/steep*k)),y+int(std::lround(gy/steep*k)))!=n){edge=k==1?.55f:.25f;break;}
            Color& c=shot.front[y*240+x];
            Color now=c&0xff000000u;
            for(int k=0;k<3;k++){
                const float g=at(x,y,k),v=float(c>>(16-8*k)&255);
                now|=Color(std::min(255.f,v*(1+g/150)+g*(.10f+edge)))<<(16-8*k);
            }
            c=now;
        }
    }
    bool measure(const FieldFrame& f,const std::array<Line,160>& lines,int scale,const BattleEffect& effect,uint64_t frame){
        why="";
        shot.lines=lines;shot.scale=scale;
        std::array<uint16_t,512> palette{};
        for(int i=0;i<512;i++)palette[i]=uint16_t(f.pal.u16(2*i));
        // Only a consecutive sample has the palette of the completed frame.
        // On entry or after a restore, seed the relief from the current colors.
        const auto before=paletteFrame&&frame==paletteFrame+1?shown:palette;
        shown=palette;
        paletteFrame=frame;
        if(!layout(f)||f.tags.size()!=240*160)return why="layout",false;
        if(flowing!=look::flowing()){flowing=!flowing;for(auto& p:pattern)p={};for(auto& e:smooth)e={};}
        figures.read(f);
        lift(f,effect,before);
        uncover(f,before);
        if(bare)strip(f,palette);
        const bool over=!shot.effect[0].empty();
        for(int n=0;n<2;n++)if(!shot.effect[n].empty())round(n);
        auto pattern_px=[&](int i){const unsigned t=shot.tags[i];return t<0xfffe&&(t&255)>=130;};
        int top=160,bottom=0;
        for(int i=0;i<240*160;i++)if(pattern_px(i))top=std::min(top,i/240),bottom=std::max(bottom,i/240+1);
        if(over)top=rows[0],bottom=rows[1];
        if(bottom-top<100)return why="hidden",false;
        rows[0]=top;rows[1]=bottom;
        for(int i=0;i<2;i++)load(f,i),rise(i,before);
        const auto &a=pattern[0],&b=pattern[1];
        const int na=int(a.index.size()),nb=int(b.index.size());

        // Every pair of pattern colors takes the blended color the PPU gave it,
        // so fades, flashes and palette cycling need no model of their own.
        auto& mix=shot.mix;mix.assign(na*nb,0);
        int wrong=0,total=0;
        for(int y=top;y<bottom;y++)for(int x=0;x<240;x++)if(pattern_px(y*240+x)){
            Color& m=mix[pairAt(x,y)];
            const Color c=shot.pixel[y*240+x];
            if(!m)m=c;
            wrong+=m!=c;total++;
        }
        if(wrong*50>total)return why="colors",false;
        // Pairs that only show outside the native view: the hardware's formula,
        // shifted by what it misses on the pairs that do show.
        const unsigned control=f.io.u16(0x50),alpha=f.io.u16(0x52);
        const int eva=std::min(16u,alpha&31),evb=std::min(16u,alpha>>8&31);
        auto formula=[&](int p,int c){
            const int ia=a.index[p/nb],ib=b.index[p%nb],ca=before[ia]>>5*c&31,cb=before[ib]>>5*c&31;
            return (!ia?cb:!ib?ca:std::min(31,(ca*eva+cb*evb)>>4))*255/31;
        };
        float shift[3]={};
        int seen=0;
        for(int p=0;p<na*nb;p++)if(mix[p]){seen++;for(int c=0;c<3;c++)shift[c]+=int(mix[p]>>(16-8*c)&255)-formula(p,c);}
        for(int p=0;p<na*nb;p++)if(!mix[p]){
            mix[p]=0xff000000u;
            for(int c=0;c<3;c++)mix[p]|=Color(std::clamp(int(formula(p,c)+shift[c]/std::max(1,seen)),0,255))<<(16-8*c);
        }

        // Foes are the large objects behind the text. Pieces of one foe share a
        // palette and touch, and stand on the lowest one's feet.
        auto& foes=shot.foes;foes.clear();
        auto& owner=shot.owner;owner.fill(-1);
        static const int size[3][4][2]={{{8,8},{16,16},{32,32},{64,64}},{{16,8},{32,8},{32,16},{64,32}},{{8,16},{8,32},{16,32},{32,64}}};
        for(int i=0;i<128;i++){
            const unsigned o0=f.objects.u16(8*i),o1=f.objects.u16(8*i+2),o2=f.objects.u16(8*i+4);
            if((o0>>8&3)==2||(o0>>14)==3||(o0>>10&3)||shot.ours[i])continue;
            const bool ally=(o2>>10&3)<2;              // the party, in front of the text; never on the stage
            int w=size[o0>>14][o1>>14][0],h=size[o0>>14][o1>>14][1];
            if(w*h<=256)continue;
            if((o0>>8&3)==3)w*=2,h*=2;
            int x=o1&511,y=o0&255;
            if(x>=240)x-=512;
            if(y>=160)y-=256;
            const int pal=o2>>12;
            int into=-1;
            for(size_t n=0;n<foes.size()&&into<0;n++){
                const Foe& q=foes[n];
                if(q.pal==pal&&q.ally==ally&&x<=q.x1&&x+w>=q.x0&&y<=q.y1&&y+h>=q.y0)into=int(n);
            }
            if(into<0)into=int(foes.size()),foes.push_back({x,y,x+w,y+h,pal,ally});
            Foe& q=foes[into];
            q.x0=std::min(q.x0,x);q.y0=std::min(q.y0,y);q.x1=std::max(q.x1,x+w);q.y1=std::max(q.y1,y+h);
            owner[i]=into;
            // A piece in the middle can join what lay apart until now, one above the other.
            for(size_t n=foes.size();n-->size_t(into)+1;){
                const Foe r=foes[n];Foe& k=foes[into];
                if(r.pal!=pal||r.ally!=ally||r.y0>k.y1||r.y1<k.y0||2*(std::min(k.x1,r.x1)-std::max(k.x0,r.x0))<std::min(k.x1-k.x0,r.x1-r.x0))continue;
                k.x0=std::min(k.x0,r.x0);k.y0=std::min(k.y0,r.y0);k.x1=std::max(k.x1,r.x1);k.y1=std::max(k.y1,r.y1);
                foes.erase(foes.begin()+long(n));
                for(auto& o:owner)if(o==int(n))o=into;else if(o>int(n))--o;
            }
        }
        for(int y=0;y<160;y++)for(int x=0;x<240;x++)if(int n=foeAt(x,y);n>=0){
            Foe& q=foes[n];
            q.foot=y+1;q.head=std::min(q.head,y);q.left=std::min(q.left,x);q.right=std::max(q.right,x+1);
        }
        // Feet up on the wall belong to an icon, and a long flat shape is a beam.
        for(auto& q:foes)if(q.base=q.foot;q.ally||q.foot+oy<seam-6||q.right-q.left>4*(q.foot-q.head))q.foot=0;

        // Foes in full color (sprite32.hpp); everything else keeps the frame's own.
        auto& front=shot.front;front=shot.pixel;
        for(size_t n=0;n<foes.size();n++)if(const Foe& q=foes[n];q.foot||(q.ally&&q.base>q.head)){
            Image cut(q.right-q.left,q.base-q.head);
            int filled=0;
            for(int y=0;y<cut.h;y++)for(int x=0;x<cut.w;x++)if(foeAt(q.left+x,q.head+y)==int(n))cut.put(x,y,front[(q.head+y)*240+q.left+x]),++filled;
            if(q.ally){                                    // lettering and number boxes stay as drawn
                for(int y=0;y<cut.h;y++){                  // whoever peeks over a box ends where the box begins
                    int run=0;for(int x=0;x<cut.w;x++)run+=cut.get(x,y)!=0;
                    if(cut.w<40||run*10<cut.w*8)continue;
                    std::fill(cut.pixel.begin()+size_t(y)*cut.w,cut.pixel.end(),Color(0));
                    break;
                }
                std::vector<Color> tones;
                for(const Color c:cut.pixel)if(c&&std::find(tones.begin(),tones.end(),c)==tones.end())tones.push_back(c);
                if(tones.size()<7)continue;
            }
            const Image& full=sprites32.get(cut);
            for(int y=0;y<cut.h;y++)for(int x=0;x<cut.w;x++)if(const Color c=full.pixel[y*cut.w+x])front[(q.head+y)*240+q.left+x]=c;
        }

        // Many foes have their shadow drawn below them, black, and need no second one. While a foe
        // flashes nothing about it is black: then what was seen before holds.
        for(size_t n=0;n<foes.size();n++)if(Foe& q=foes[n];q.foot&&!q.ally){
            // A shadow has the floor below it and, beside or between the feet, above it too.
            bool ink=false;int under=0,open=0;
            const auto black=[&](int x,int y){const Color c=shot.pixel[y*240+x];return foeAt(x,y)==int(n)&&(c>>16&255)<=40&&(c>>8&255)<=40&&(c&255)<=40;};
            for(int x=q.left;x<q.right;x++){
                for(int y=q.head;y<q.foot&&!ink;y++)ink=black(x,y);
                int y=q.foot-1;
                while(y>q.foot-12&&y>q.head&&foeAt(x,y)!=int(n))y--;
                int run=0;while(y-run>q.head&&black(x,y-run))run++;
                under+=run>1;open+=run>1&&run<12&&foeAt(x,y-run)!=int(n);
            }
            const int mid=(q.left+q.right)/2;
            // A blow shakes the whole picture by up to 16 lines.
            auto seen=shaded.end();int best=24;
            for(auto h=shaded.begin();h!=shaded.end();++h)if(const int d=std::abs((*h)[1]-q.foot);std::abs((*h)[0]-mid)<12&&d<best)best=d,seen=h;
            const int wide=q.right-q.left;
            const bool own=under>=8&&((open>=3&&open*12>=wide)||under*10>=wide*6);
            if(seen==shaded.end()){
                if(!ink)continue;
                if(shaded.size()>31)shaded.erase(shaded.begin());
                seen=shaded.insert(shaded.end(),{mid,q.foot,own,0});
            }
            // A pose or a flash of a few frames changes nothing.
            if(!ink||own==bool((*seen)[2]))(*seen)[3]=0;
            else if(++(*seen)[3]>=12)(*seen)[2]=own,(*seen)[3]=0;
            q.hovers=(*seen)[2];
        }

        // Shadows lie on the floor away from the light; bright effects light the stage.
        dark.assign(W*H,0);glow.assign(W/4*(H/4)*3,0);
        for(int y=int(seam)-4;y<H;y++)for(int x=0;x<W;x++)for(size_t n=0;n<foes.size();n++){
            const int foot=foes[n].foot,back=foot+oy-1-y;
            if(!foot||foes[n].hovers||back<0)continue;
            if(foeAt(int(x-ox-back*.95f),foot-1-back*3)==int(n))dark[y*W+x]=1;
        }
        bool lit=false;
        // Beams and flames are drawn on the text layer, so an open window there means no light from it.
        int window=0;
        for(int i=34*240;i<118*240;i++)window+=shot.tags[i]<0xfffe&&(shot.tags[i]&255)==129&&isPaper(shot.pixel[i]);
        const auto light=[&](Color c,int x,int y,float amount){        // from a native pixel at x,y of the stage
            const int r=c>>16&255,g=c>>8&255,l=c&255;
            if(x<0||y<0||x>=W||y>=H||std::max({r,g,l})<176)return;
            float* cell=&glow[(y/4*(W/4)+x/4)*3];
            cell[0]+=r*amount;cell[1]+=g*amount;cell[2]+=l*amount;
            lit=true;
        };
        for(int n=0;n<2;n++)for(int i=0;i<int(shot.effect[n].size());i++)if(const Color c=shot.effect[n][i]){
            if(wide&&!n)light(c,W/2+(i%240-120)*4/3,oy+80+(i/240-80)*4/3,1/9.f);
            else light(c,i%240+ox,i/240+oy,1/8.f);
        }
        for(int y=34;y<118;y++)for(int x=0;x<240;x++){
            const unsigned t=shot.tags[y*240+x];
            const bool layer=(t&255)==129&&window<200;
            if(t>=0xfffe||((t&255)>=128&&!layer)||(!layer&&owner[t&127]>=0&&foes[owner[t&127]].foot))continue;
            light(shot.pixel[y*240+x],x+ox,y+oy,1/16.f);
        }
        if(lit){
            for(int n=0;n<2;n++)blur(glow,W/4,H/4,3,4);
            for(auto& v:glow)v=130*(1-std::exp(-v*.02f));
        }
        // It dies down softly after a flash.
        if(bright&&ember.size()==glow.size()&&calm)for(size_t i=0;i<glow.size();i++){
            glow[i]=std::max(glow[i],ember[i]*.84f);
            lit|=glow[i]>2;
        }
        if(look::style()==look::original)lit=false,std::fill(glow.begin(),glow.end(),0.f);
        ember=glow;
        if(lit&&bright)shine();
        // A hit shakes the stage and bares a few lines past its edge, where the pattern lies elsewhere.
        // The pattern goes on from the last line that belongs to the rest.
        const auto torn=[&](int y){              // between this line and the one above
            const auto apart=[](int p,int q){return std::abs(((p-q+128)&255)-128)>4;};
            bool any=false;
            for(int i=0;i<2;i++)any|=apart(lines[y].hofs[i],lines[y-1].hofs[i])||apart(lines[y].vofs[i],lines[y-1].vofs[i]);
            return any;
        };
        for(int y=top+24,edge=top;y>edge;y--)if(torn(y)&&!torn(y+1)&&!torn(y+2)){top=y;break;}
        for(int y=bottom-24,edge=bottom;y<edge;y++)if(torn(y)&&!torn(y-1)&&!torn(y-2)){bottom=y;break;}
        panels.update(f,shot.tags,shot.pixel,scale);
        shot.top=top;shot.bottom=bottom;shot.control=control;shot.eva=eva;shot.evb=evb;shot.lit=lit;
        width=W*scale;height=H*scale;
        return true;
    }

    void paint(const FieldFrame& f,std::vector<Color>& out,float moment){
        const auto& [lines,top,bottom,scale,control,eva,evb,lit,mix,front,tags,pixel,effect,foes,owner,ours]=shot;
        const auto &a=pattern[0],&b=pattern[1];
        const int nb=int(b.index.size());

        // The stage. Along a row the pattern is a straight line, so each row
        // needs one position and one step per layer.
        out.resize(size_t(width)*height);
        // How far each row still is from its place, in native pixels, on whole output pixels.
        // A layer that jumps is cut, not dragged across the stage.
        float slip[2][2][160]={};
        if(moment<1)for(int v=0;v<2;v++)for(int i=0;i<2;i++){
            bool jumps=false;
            for(int y=top;y<bottom;y++){
                const int to=v?lines[y].vofs[i]:lines[y].hofs[i],from=v?last[y].vofs[i]:last[y].hofs[i];
                const int d=((to-from+128)&255)-128;
                jumps|=std::abs(d)>8;
                slip[v][i][y]=std::round(d*(moment-1)*scale)/scale;
            }
            if(jumps)std::fill_n(slip[v][i],160,0.f);
        }
        // The wave of the rows. The game keeps it in whole pixels, which would leave steps in a smooth outline,
        // so neighbors are averaged. Rows that jump stay apart, and so does a wave that alternates row by row.
        float curve[2][2][160]={};
        bool cut[2][2][160]={};
        for(int v=0;v<2;v++)for(int i=0;i<2;i++){
            float flat[160];
            int turns=0;
            for(int y=top;y<bottom;y++){
                const float at=(v?lines[y].vofs[i]:lines[y].hofs[i])+slip[v][i][y];
                if(y==top){flat[y]=at;continue;}
                const float d=std::fmod(at-flat[y-1]+128+256*8,256.f)-128;
                flat[y]=flat[y-1]+d;
                cut[v][i][y]=std::abs(d)>8;
                turns+=y>top+1&&d*(flat[y-1]-flat[y-2])<-2;
            }
            for(int y=top;y<bottom;y++){
                float sum=flat[y],all=1;
                // Both sides or neither, so a slope keeps its place beside a cut.
                if(flowing&&turns<12)for(int n=1;n<=5&&y-n>=top&&y+n<bottom&&!cut[v][i][y-n+1]&&!cut[v][i][y+n];n++){
                    const float w=std::exp(-n*n/9.f);
                    sum+=w*(flat[y-n]+flat[y+n]);all+=2*w;
                }
                curve[v][i][y]=sum/all;
            }
        }
        auto bend=[&](float row,bool vertical,int i){   // the raster wave between two native rows
            const int y=std::clamp(int(std::floor(row)),top,bottom-2);
            const float* c=curve[vertical][i];
            if(!flowing)return c[std::clamp(int(std::floor(row)),top,bottom-1)];
            const float t=std::clamp(row-y,0.f,1.f);
            if(cut[vertical][i][y+1])return c[y+(t>=.5f)];
            return c[y]+(c[y+1]-c[y])*t;
        };
        // On a SMAAAASH the stage jumps nearer with the first flash and settles back. What stands on it keeps its pixels.
        const float t=since-1+moment,scaled=1-.09f*(t<=2?0.f:t<7?(t-2)/5:t<37?(37-t)*(37-t)/900:0.f);
        const float span=float(bottom-1-top);
        std::vector<float> side(width);
        const float lean=look::own()?look::ease():1.f;            // how strong the light on the stage is
        for(int x=0;x<width;x++){const float e=std::max(0.f,(std::abs(x+.5f-width/2)/scale-90)/70);side[x]=1-lean*(.16f+.16f*sprite32::bold())*e*e;}
        const int taps=scale>=12?1:2;
        // Each layer's surface shows as far as the layer itself does.
        // In a white flash the stage is white to its edges, without light, shade or grain.
        float pale=0;
        for(const Color c:mix)pale+=std::min({c>>16&255,c>>8&255,c&255});
        const float white=std::clamp((pale/std::max<size_t>(1,mix.size())-205)/45,0.f,1.f);
        const float share=std::max(1.f,float(eva+evb)),wa=eva/share/256*(1-white),wb=evb/share/256*(1-white);
        // Light falls where the foes stand.
        float middle=0;int standing=0;
        for(const auto& q:foes)if(q.foot)middle+=(q.left+q.right)*.5f+ox,standing++;
        middle=standing?middle/standing:W*.5f;
        std::vector<float> across(width);
        for(int x=0;x<width;x++){const float px=((x+.5f)/scale-middle)/118;across[x]=px*px;}
        std::vector<std::array<float,4>> tint(mix.size());
        for(size_t i=0;i<mix.size();i++)tint[i]={float(mix[i]&255),float(mix[i]>>8&255),float(mix[i]>>16&255),0};
        parallel::rows(height,[&](int from,int to){
            // Blue, green, red and nothing for every pixel, so one step handles all of a pixel.
            std::vector<float> sum(size_t(4)*width),k(width),gleam(size_t(4)*width);
            std::vector<int> ia(width),ib(width);
            for(int Y=from;Y<to;Y++){
                const float cy=(Y+.5f)/scale;
                float shade=cy<seam?1-lean*(.20f+.18f*sprite32::bold())*std::pow((seam-cy)/seam,1.3f):1-lean*.10f*(cy-seam)*(cy-seam)/((H-seam)*(H-seam));
                const auto turned=[](float v){return v-N*std::floor(v/N)+4*N;};
                struct Run{const uint8_t *a,*b;const int8_t *ra,*rb;float ua,ub,step;}run[2];
                constexpr int FN=FINE*N,CN=CARVED*N;
                for(int s=0;s<taps;s++){
                    const float y=(Y+(s+.5f)/taps)/scale;
                    const float row=seam-oy+(y-seam)*scaled,step=scaled;
                    // Past the last row the raster wave is known for the pattern goes on, and the wave turns back.
                    float m=std::fmod(row-top,2*span);
                    if(m<0)m+=2*span;
                    const float wave=top+(m>span?2*span-m:m);
                    const float x0=120-W*.5f*step;
                    auto fine=[&](int i){return &pattern[i].fine[size_t(int(std::floor(FINE*(row+bend(wave,true,i)+64*N)))&(FN-1))*FN];};
                    auto carved=[&](int i){return &pattern[i].relief[size_t(int(std::floor(CARVED*(row+bend(wave,true,i)+64*N)))&(CN-1))*CN];};
                    run[s]={fine(0),fine(1),carved(0),carved(1),x0+turned(bend(wave,false,0)),x0+turned(bend(wave,false,1)),step/scale};
                }
                Color* d=&out[size_t(Y)*width];
                const float gy=std::clamp(cy/4-.5f,0.f,H/4-1.001f);
                const int gy0=int(gy);
                const auto cells=glow.begin()+gy0*(W/4)*3;
                const bool glows=lit&&std::any_of(cells,cells+W/4*3*2,[](float v){return v>.5f;});
                // One pass per step, over whole rows, so the compiler can take many pixels at a time.
                for(int s=0;s<taps;s++)for(int t=0;t<taps;t++){
                    const Run& r=run[s];
                    const float at=(t+.5f)/taps;
                    for(int X=0;X<width;X++){
                        const float x=X+at;
                        ia[X]=int(FINE*(r.ua+x*r.step))&(FN-1);
                        ib[X]=int(FINE*(r.ub+x*r.step))&(FN-1);
                    }
                    int ha=-1,hb=-1;                  // neighbors often share a step of both layers
                    const bool first=!s&&!t;
                    __m128 c=_mm_setzero_ps();
                    for(int X=0;X<width;X++){
                        if(ia[X]!=ha||ib[X]!=hb){
                            ha=ia[X];hb=ib[X];
                            const float t=r.ra[ha/(FINE/CARVED)]*wa+r.rb[hb/(FINE/CARVED)]*wb;
                            c=_mm_add_ps(_mm_mul_ps(_mm_loadu_ps(tint[r.a[ha]*nb+r.b[hb]].data()),_mm_set1_ps(1+t)),_mm_set1_ps(std::max(0.f,t)*70));
                        }
                        float* v=&sum[size_t(4)*X];
                        _mm_storeu_ps(v,first?c:_mm_add_ps(_mm_loadu_ps(v),c));
                    }
                }
                for(int X=0;X<width;X++)k[X]=shade*side[X]/(taps*taps);
                if(cy>seam-5)for(int x=0;x<W;x++){
                    const float less=1-std::min(1.f,2*lean)*(.40f+.12f*sprite32::bold())*dark[int(cy)*W+x];
                    for(int X=x*scale;X<(x+1)*scale;X++)k[X]*=less;
                }
                const float py=(cy-seam-34)/(cy<seam+34?74.f:52.f),pyy=py*py;
                if(pyy<1)for(int X=0;X<width;X++){const float e=std::max(0.f,1-(across[X]+pyy));k[X]*=1+lean*(.20f+.14f*sprite32::bold())*e*e;}
                if(white>0)for(int X=0;X<width;X++)k[X]+=(1.f/(taps*taps)-k[X])*white;
                if(glows){
                    std::array<__m128,W/4> cell;      // the row of cells at this height
                    const float w=gy-gy0;
                    for(int x=0;x<W/4;x++){
                        const float *q=&glow[(gy0*(W/4)+x)*3],*p=q+W/4*3;
                        cell[x]=_mm_set_ps(0,q[0]*(1-w)+p[0]*w,q[1]*(1-w)+p[1]*w,q[2]*(1-w)+p[2]*w);
                    }
                    for(int X=0;X<width;X++){
                        const float gx=std::clamp((X+.5f)/scale/4-.5f,0.f,W/4-1.001f);
                        const int gx0=int(gx);
                        _mm_storeu_ps(&gleam[size_t(4)*X],_mm_add_ps(cell[gx0],_mm_mul_ps(_mm_sub_ps(cell[gx0+1],cell[gx0]),_mm_set1_ps(gx-gx0))));
                    }
                }
                const __m128 one=_mm_set1_ps(1),full=_mm_set1_ps(255),part=_mm_set1_ps(1/255.f);
                for(int X=0;X<width;X++){
                    __m128 v=_mm_mul_ps(_mm_loadu_ps(&sum[size_t(4)*X]),_mm_set1_ps(k[X]));
                    if(glows)v=_mm_add_ps(v,_mm_mul_ps(_mm_loadu_ps(&gleam[size_t(4)*X]),_mm_sub_ps(one,_mm_mul_ps(v,part))));
                    // The grain keeps the soft light from banding.
                    v=_mm_min_ps(full,_mm_add_ps(v,_mm_set1_ps(((X*7+Y*13)&15)/16.f)));
                    __m128i i=_mm_cvttps_epi32(v);
                    i=_mm_packs_epi32(i,i);
                    d[X]=0xff000000u|uint32_t(_mm_cvtsi128_si32(_mm_packus_epi16(i,i)));
                }
            }
        });

        auto plot=[&](int x,int y,Color c){   // one native pixel on the canvas
            if(x<0||y<0||x>=W||y>=H)return;
            for(int j=y*scale;j<(y+1)*scale;j++){
                std::fill_n(&out[size_t(j)*width+x*scale],scale,c|0xff000000u);
            }
        };
        // The first letter comes a frame before its box: black on the native picture's black edge, so nobody saw it.
        const auto blank=[&](int from,int to){return std::all_of(pixel.begin()+from*240,pixel.begin()+to*240,[](Color c){return !(c&0xffffff);});};
        const int start=blank(0,top)?top:0,stop=blank(bottom,160)?bottom:160;
        parallel::rows(160,[&](int first,int end){for(int y=std::max(first,start);y<std::min(end,stop);y++)for(int x=0;x<240;x++){
            const int i=y*240+x;
            const unsigned t=tags[i];
            if(t>=0xfffe||(t&255)>=130)continue;
            if(panels.put(x,y,&out[size_t(y+oy)*scale*width+(x+ox)*scale],size_t(width)))continue;
            const Color c=pixel[i];
            // A see-through object holds some of the native pattern behind it;
            // trade that part for the stage.
            const int p=pairAt(x,y),under=a.index[p/nb]?2:3;
            if((t&255)<128&&(f.objects.u16(8*(t&127))>>10&3)==1&&control>>(8+under)&1&&y>=top&&y<bottom){
                for(int j=(y+oy)*scale;j<(y+oy+1)*scale;j++){
                    Color* d=&out[size_t(j)*width+(x+ox)*scale];
                    for(int s=0;s<scale;s++,d++){
                        Color all=0xff000000u;
                        for(int k=0;k<24;k+=8)all|=Color(std::clamp(int(c>>k&255)+(int(*d>>k&255)-int(mix[p]>>k&255))*evb/16,0,255))<<k;
                        *d=all;
                    }
                }
            }else plot(x+ox,y+oy,front[i]);
        }});
        parallel::rows(stop-start,[&](int first,int end){for(int y=start+first;y<start+end;y++)for(int x=0;x<240;x++)
            panels.put(x,y,&out[size_t(y+oy)*scale*width+(x+ox)*scale],size_t(width),true);});
        if(!bare)panels.beside(out.data(),size_t(width),ox,oy);

        // The effect, with smooth outlines. One for the whole screen is 4:3 as large around the native
        // view's middle: the stage is as much wider. Text and panels that were in front of it still are.
        for(int which=0;which<2;which++){
        if(effect[which].empty())continue;
        const auto& smooth=this->smooth[which];
        const bool wide=this->wide&&!which;
        const unsigned self=(f.io.u16(0xa)&3)*256+129;
        const float size=wide?4/3.f:1.f,left=wide?W/2-120*size:float(ox),above=wide?oy+80-80*size:float(oy);
        // Two steps of the fine picture each way make the edge soft.
        const auto place=[&](int at,float from,int most){
            const float v=((at+.5f)/scale-from)/size*FINE;
            const int a=int(std::floor(flowing?v-.5f:v)),b=int(std::floor(flowing?v+.5f:v));
            if(b<0||a>=most)return std::array<int,2>{-1,-1};
            return std::array<int,2>{std::clamp(a,0,most-1),std::clamp(b,0,most-1)};
        };
        std::vector<std::array<int,2>> across2(width);
        for(int X=0;X<width;X++)across2[X]=place(X,left,240*FINE);
        // On an HDR display the brightest of it shines past white.
        std::vector<float> beam(smooth.tone.size());
        for(size_t n=2;n<beam.size();n++){
            const Color c=smooth.tone[n];
            beam[n]=(bright?wide?60:100:0)*std::clamp((std::max({c>>16&255,c>>8&255,c&255})-150)/105.f,0.f,1.f);
        }
        parallel::rows(height,[&](int from,int to){for(int Y=from;Y<to;Y++){
            const auto down=place(Y,above,160*FINE);
            if(down[0]<0)continue;
            const uint8_t *p=&smooth.fine[size_t(down[0])*240*FINE],*q=&smooth.fine[size_t(down[1])*240*FINE];
            const int y=Y/scale-oy;
            Color* d=&out[size_t(Y)*width];
            for(int X=0;X<width;X++){
                const auto [a,b]=across2[X];
                if(a<0)continue;
                const uint8_t four[4]={p[a],p[b],q[a],q[b]};
                if(!(four[0]|four[1]|four[2]|four[3]))continue;
                const int x=X/scale-ox;
                if(x>=0&&x<240&&y>=0&&tags[y*240+x]<self&&(tags[y*240+x]&255)!=129)continue;
                float sum[3]={},more=0;
                for(const uint8_t n:four){
                    const Color c=n?smooth.tone[n]:d[X];
                    for(int k=0;k<3;k++)sum[k]+=c>>8*k&255;
                    more+=beam[n];
                }
                d[X]=Color(255-int(more/4))<<24|Color(sum[2]/4)<<16|Color(sum[1]/4)<<8|Color(sum[0]/4);
            }
        }});
        }
        if(!bare&&look::clean())figures.draw(out,width,height,scale,ox,oy);
    }
};
