#pragma once
// Every screen that is not a field or a fight: logos, title, naming, chapter
// cards. They fill the display instead of a 3:2 window, in finer pixels. The
// title stands before a moonlit view of the coast; the naming screen before the
// real place its little drawing shows, with whoever is named in front of it.
#include "scene.hpp"
#include "battle.hpp"
#include "fine.hpp"
#include "opening.hpp"
#include "sheet.hpp"
#include "names.hpp"
#include "roll.hpp"
#include <future>

struct Plate {
    static constexpr int W=320,H=180,ox=40,oy=10;
    int width=0,height=0;
    std::vector<uint8_t> out;
    Scene home;                       // the live view behind title and naming
    std::array<Stage,3> stages;       // the coast by day and by night, and where someone else is named
    std::future<std::array<Stage,3>> building;
    std::future<Stage> placing;
    int shown=-1;                     // which of them home holds
    bool late=false;                  // the naming screen came up before its place was built
    Fine fine;
    NamePanels names,notice;           // notice: a message over it
    Roll roll;
    Image photo;                      // a picture of the credits as the game has it
    int photoOf=-1;                   // which one its view was colored for
    bool plainPhoto=false;            // it opened before its place was built
    opening::Pages pages;             // what comes before the title, and its lettering
    float since=0;                    // when the title came up
    std::vector<uint16_t> veil;       // see drawTitle
    std::uint64_t veilKey=0;
    enum Kind{none,plain,title,naming,files,card,credits} last=none;

    static bool sprite(unsigned t){return t<0xfffe&&(t&255)<128;}

    // The lettering of the title, in cells of 4x4 pixels, at any stage of its fade.
    static bool isTitle(const Image& s){
        static constexpr uint64_t logo[13]={0x0000000000001c0ull,0x0001c00000007f0ull,0x0847f3e81f7aff8ull,0x184ffbecdf7ce78ull,0x1cfff88cd864630ull,0x1dfffc8fd8641f0ull,0x1ffffd8fde7c1f0ull,0x1b77fd88d878078ull,0x1a63f98cd878e38ull,0x186ff98cdf6ce38ull,0x1867f08c5f64f70ull,0x0001c00000007f0ull,0x000000000000380ull};
        // It comes out of white by way of gray, between black bars.
        const Color bare=s.pixel[82*240];
        auto lit=[&](Color c){return opening::apart(c,bare);};
        int most=0;
        for(int y=24;y<76;y+=3)for(int x=0;x<240;x+=3)most=std::max(most,lit(s.pixel[y*240+x]));
        if(most<24)return false;
        for(int x=0;x<240;x+=7)for(int y:{0,159})if(lit(s.pixel[y*240+x])>8&&(s.pixel[y*240+x]&0xffffff))return false;
        int wrong=0;
        for(int j=0;j<13;j++)for(int i=0;i<60;i++){
            int n=0;
            for(int y=0;y<4;y++)for(int x=0;x<4;x++)n+=lit(s.pixel[(24+4*j+y)*240+4*i+x])*255>70*most;
            wrong+=(n>=8)!=bool(logo[j]>>(59-i)&1);
        }
        return wrong<50;
    }
    // Before the title black bars close over a blank page. A wide display is filled instead.
    static Image unbarred(const Image& s){
        const Color bare=s.pixel[82*240];
        if(!(bare&0xffffff))return s;
        Image open=s;
        const auto black=[&](int y){return std::all_of(&s.pixel[y*240],&s.pixel[y*240]+240,[](Color c){return !(c&0xffffff);});};
        int top=0,end=160;
        while(top<60&&(black(top)||(top<59&&black(top+1))))top++;     // the first line may be a frame late
        while(end>100&&black(end-1))end--;
        if(top==0&&end==160)return s;
        for(int x=0;x<240;x+=9)for(int y:{std::min(top+1,59),std::max(end-2,100)})if(opening::apart(s.pixel[y*240+x],bare)>8)return s;
        std::fill_n(open.pixel.begin(),size_t(top)*240,bare);
        std::fill(open.pixel.begin()+size_t(end)*240,open.pixel.end(),bare);
        return open;
    }
    // The title on its way out, too dark to be known by its picture.
    bool leaves(const FieldFrame& f)const{return last==title&&(f.io.u16(0)&0xff00)==0x1800&&f.io.u16(14)==0x1fcb;}
    // A chapter's title: a little neutral lettering in the middle of a black screen, drawn
    // by a map layer although a map with its palette blacked out still counts as shown.
    static bool isCard(const FieldFrame& f){
        if(f.tags.size()!=240*160)return false;
        int lit=0;
        for(int y=0;y<160;y++)for(int x=0;x<240;x++){
            const Color c=f.screen.pixel[y*240+x];
            const int r=int(c>>16&255),g=int(c>>8&255),b=int(c&255);
            if(std::max({r,g,b})<=8)continue;
            const unsigned t=f.tags[y*240+x];
            if(y<40||y>=112||x<16||x>=224||std::max({r,g,b})-std::min({r,g,b})>10||t>=0xfffe||(t&255)<128)return false;
            ++lit;
        }
        return lit>60&&lit<4000;         // the name of a place takes no more than 170
    }
    // Everybody is beaten: one of them lies in a beam of light in the dark, and the game asks
    // whether to go on. It is built like a menu page but is a place of its own.
    static bool isBeaten(const FieldFrame& f){
        if(f.io.u16(0)!=0x1e40||f.io.u16(0x50)!=0x1844)return false;
        for(int y=0;y<100;y++)for(int x=0;x<60;x++)
            if((f.screen.pixel[y*240+x]|f.screen.pixel[y*240+239-x])&0xffffff)return false;
        return true;
    }
    // Panels on layer 2 around the picture of the house on layer 3, and no gap.
    static bool isNaming(const FieldFrame& f){
        const unsigned d=f.io.u16(0);
        if((d&7)||(d&0xc00)!=0xc00)return false;
        int house=0,front=0,box=0,keys=0,lost=0;
        for(int y=0;y<160;y++)for(int x=0;x<240;x++){
            const unsigned t=f.tags[y*240+x];
            // The German version has lost a little of the sky behind the fence.
            if(t>=0xfffe&&(y<8||y>=32||x<80||++lost>300))return false;
            const bool scenery=(t&255)==131||t>=0xfffe;
            if(y>=8&&y<50&&x<108)house+=scenery,front+=sprite(t);
            // The panels, whatever letter or cursor lies on them just now.
            if((t&255)==130){box+=y>=24&&y<44&&x>=130&&x<226;keys+=y>=60&&y<150&&x>=16&&x<226;}
            if((t&255)==130&&y>=8&&y<44&&x>=4&&x<108)return false;
        }
        return house>1200&&house+front>3500&&box>900&&keys>9000;
    }

    // The player for the music, behind the title.
    static bool isSounds(const FieldFrame& f){
        return (f.io.u16(0)&0xf7f)==0x740&&f.io.u16(8)==0x1f00&&f.io.u16(10)==0x1e06&&f.io.u16(12)==0x1d07;
    }

    // Where whoever is named stands: the map, and the point under their feet.
    struct Place{int map,x,y;};
    // Six drawings lie on the cartridge one behind the other; two cells of the first row tell them apart.
    static Place place(const FieldFrame& f){
        const unsigned c=f.io.u16(14),at=(c>>8&31)*0x800;
        const auto cell=[&](int x){return int(f.video.u16(at+2*x)&1023)-0x80;};
        struct Drawing{int first,fifth;Place place;};
        static constexpr Drawing drawings[]={{0x07,0x0b,{110,380,150}},   // the bed of the son of Wess
            {0x28,0x28,{28,508,182}},{0x20,0x20,{643,285,150}},           // the desert, the castle
            {0x21,0x25,{130,248,162}},{0x83,0x87,{550,262,158}}};         // the old temple, an engine room
        for(const auto& d:drawings)if(cell(0)==d.first&&cell(4)==d.fifth)return d.place;
        return {1,219,546};                                               // the family's house
    }

    void size(int scale){width=W*scale;height=H*scale;out.resize(size_t(3)*width*height);}
    void put(int X,int Y,float r,float g,float b){
        uint8_t* d=&out[size_t(3)*(size_t(Y)*width+X)];
        d[0]=uint8_t(std::clamp(r,0.f,255.f));d[1]=uint8_t(std::clamp(g,0.f,255.f));d[2]=uint8_t(std::clamp(b,0.f,255.f));
    }

    // The picture, and its own edge colors carried on to the border of the display.
    void draw(const Image& picture,int scale,const FieldFrame* beaten=nullptr,const FieldFrame* dark=nullptr){
        const bool goesOn=beaten!=nullptr;
        size(scale);last=plain;
        Image rest;
        const bool words=(beaten&&names.bare(*beaten,scale,rest=picture))||(!beaten&&dark&&names.spoken(*dark,scale,rest=picture));
        // When the bars close over the white, the first line is one frame late.
        const auto even=[&](int y){return std::all_of(&picture.pixel[y*240],&picture.pixel[y*240]+240,[&](Color c){return c==picture.pixel[y*240];});};
        const bool late=!words&&!beaten&&(picture.pixel[0]&0xffffff)&&!(picture.pixel[240]&0xffffff)&&even(0)&&even(1);
        if(late)rest=picture,std::fill_n(rest.pixel.begin(),240,picture.pixel[240]);
        const Image& s=words||late?rest:picture;
        if(!goesOn&&pages.draw(s,scale,out))return;
        fine.update(s);
        std::vector<Color> kinds;
        auto note=[&](Color c){if(kinds.size()<5&&std::find(kinds.begin(),kinds.end(),c)==kinds.end())kinds.push_back(c);};
        for(int x=0;x<240;x++)note(s.pixel[x]),note(s.pixel[159*240+x]);
        for(int y=0;y<160;y++)note(s.pixel[y*240]),note(s.pixel[y*240+239]);
        const bool flat=goesOn||kinds.size()<4;
        // A painted edge fades out softly instead of ending.
        std::vector<float> edge((W*H)*3);
        for(int y=0;y<H;y++)for(int x=0;x<W;x++){
            const Color c=s.pixel[std::clamp(y-oy,0,159)*240+std::clamp(x-ox,0,239)];
            for(int n=0;n<3;n++)edge[(y*W+x)*3+n]=float(c>>(16-8*n)&255);
        }
        if(!flat)BattleStage::blur(edge,W,H,3,5);
        parallel::rows(height,[&](int from,int to){for(int Y=from;Y<to;Y++)for(int X=0;X<width;X++){
            const int x=X-ox*scale,y=Y-oy*scale;
            if(unsigned(x)<unsigned(240*scale)&&unsigned(y)<unsigned(160*scale)){
                const Color c=fine.at(x,y,scale);
                const Color over=words?names.board.px[size_t(y)*240*scale+x]:0;
                const float k=1-float(over>>24)/255;
                put(X,Y,(c>>16&255)*k+(over>>16&255),(c>>8&255)*k+(over>>8&255),(c&255)*k+(over&255));
                continue;
            }
            // Beyond the credits it is dark: a line that leaves them has no edge to go on.
            if(dark&&Roll::is(*dark)){put(X,Y,0,0,0);continue;}
            const float* e=&edge[size_t(Y/scale*W+X/scale)*3];
            const float away=std::max({-x,x-240*scale+1,-y,y-160*scale+1})/float(scale),k=flat?1.f:std::max(.25f,.8f-away*.016f);
            put(X,Y,e[0]*k,e[1]*k,e[2]*k);
        }});
    }

    // Start early: the coast takes a moment to build.
    void prepare(const Cartridge& cart,int scale){
        names.learn(cart);notice.learn(cart);
        pages.prepare(cart,scale,isTitle);
        if(shown>=0||building.valid()||stages[0].id>=0)return;
        building=std::async(std::launch::async,[&cart]{
            std::array<Stage,3> made;
            for(int i=0;i<2;i++)made[i].build(1,cart.field(1),2*i);
            return made;
        });
    }
    // Another look: the places are built again.
    void restyle(){
        building={};placing={};
        stages={};home.stage={};shown=-1;
    }
    bool view(int which,int res,const std::function<bool(Scene&,float)>& paint,int map=-1,const Cartridge* cart=nullptr,int light=0){
        if(building.valid()){
            if(building.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
            stages=building.get();
        }
        if(stages[0].id<0&&shown<0)return false;
        if(which==2){
            const auto here=[&]{const Stage& is=shown==2?home.stage:stages[2];return is.id==map&&is.lighting==light;};
            if(!here()&&placing.valid()&&placing.wait_for(std::chrono::seconds(0))==std::future_status::ready){
                if(shown==2)std::swap(stages[2],home.stage),shown=-1,std::swap(stages[0],home.stage),shown=0;
                stages[2]=placing.get();
            }
            if(!here()){if(cart)place(map,*cart,light);return false;}
        }
        if(shown!=which){
            if(shown>=0)std::swap(stages[shown],home.stage);
            std::swap(stages[which],home.stage);
            shown=which;
        }
        home.light=which==1?2:which==2?light:0;home.still=which==2;home.exact=false;home.paint3d=paint;home.res=res;
        if(home.width!=960*res){home.width=960*res;home.height=540*res;home.frame=Image(home.width,home.height);}
        return true;
    }

    // Build a place that is wanted soon.
    void place(int map,const Cartridge& cart,int light=0){
        if((shown==2?home.stage:stages[2]).id!=map&&!placing.valid())placing=std::async(std::launch::async,[&cart,map,light]{Stage made;made.build(map,cart.field(map),light);return made;});
    }

    // A chapter's title before a place the chapter goes to, far off and dim, as the game's own title
    // stands before the coast. Until the place is built there is only black, and it fades in.
    struct Backdrop{int map,x,y,light;};
    static const Backdrop& backdrop(int chapter){
        static constexpr Backdrop all[8]={{9,380,330,2},{10,384,225,2},{29,128,300,0},{48,285,225,0},{56,350,330,0},{69,500,150,0},{188,400,270,0},{255,256,130,0}};
        return all[chapter-1];
    }
    // A place by itself, from x, y on. Only after view(2, ...) has it.
    const Image& from(int x,int y,float time){
        home.actors.clear();home.tint={};
        home.viewScale=1;home.drift={0,0};
        home.left=x+home.stage.margin;home.top=y;
        if(sideOn(home.stage.id))home.loopMix={},home.loopAt={{{0,home.top},{home.left,home.top},{home.left*3/2,home.top}}};
        home.drawField(time);
        return home.frame;
    }
    void drawCard(const FieldFrame& f,int chapter,int scale,float time,bool ready){
        size(scale);
        if(std::exchange(last,card)!=card||!ready||time<since)since=time;
        int bright=0;
        for(Color c:f.screen.pixel)bright=std::max(bright,int(c>>8&255));
        const float level=ready?.5f*bright/255*std::clamp((time-since)/1.2f,0.f,1.f):0;
        if(level>0){
            const auto& at=backdrop(Roll::number(chapter));
            home.actors.clear();home.tint={};
            home.viewScale=1;
            const float way=(time-since)*5;
            home.left=at.x-120+int(way)+home.stage.margin;home.top=at.y-80;home.drift={way-int(way),0};
            if(sideOn(home.stage.id))home.loopMix={},home.loopAt={{{0,home.top},{home.left,home.top},{home.left*3/2,home.top}}};
            home.drawField(time);
        }
        parallel::rows(height,[&](int from,int to){for(int Y=from;Y<to;Y++)for(int X=0;X<width;X++){
            const float px=float(X)/width-.5f,py=float(Y)/height-.5f,k=level*std::max(0.f,1-1.9f*(px*px+py*py));
            const Color q=level>0?home.frame.pixel[size_t(Y)*width+X]:0;
            put(X,Y,(q>>16&255)*k,(q>>8&255)*k,(q&255)*k);
        }});
        if(!look::clean()){                          // the cartridge's own lettering
            parallel::rows(160*scale,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<240*scale;x++)if(const Color c=f.screen.pixel[size_t(y/scale)*240+x/scale]&0xffffff){
                uint8_t* d=&out[size_t(3)*(size_t(y+oy*scale)*width+x+ox*scale)];
                const float rest=1-float(c>>8&255)/float(std::max(bright,1));
                for(int n=0;n<3;n++)d[n]=uint8_t(std::min(255.f,d[n]*std::max(0.f,rest)+float(c>>(16-8*n)&255)));
            }});
            return;
        }
        Roll::stamp(out,width,height,roll.card(chapter,scale),0,0,Color(bright)<<16|Color(bright)<<8|Color(bright),[](int){return 1.f;});
    }

    // The staff credits. Their pictures are places of the game with the people the game puts there:
    // looks finds the place built, or false.
    void drawCredits(const FieldFrame& f,int scale,double frame,const std::function<bool(int)>& looks,const Cartridge& cart){
        size(scale);last=credits;
        std::fill(out.begin(),out.end(),uint8_t(0));
        const int n=Roll::photo(f);
        const auto w=Roll::window(f);
        const bool open=w[0]<w[2];
        // The next one is built while this one can still be seen.
        const int next=std::min(n+1,int(std::size(Roll::photos))-1),want=n<0?0:open||roll.open!=n?n:next;
        const bool ready=looks(Roll::photos[want].map);
        if(ready&&want==n&&Roll::photos[next].map!=Roll::photos[n].map)place(Roll::photos[next].map,cart);
        if(open){
            const auto snap=gba_scene::Snapshot::capture({f.io.p,f.io.n},{f.pal.p,f.pal.n},{f.video.p,f.video.n},{f.objects.p,f.objects.n},{100,100,64,64});
            photo=Image(240,160);
            for(int y=0;y<160;y++)for(int x=0;x<240;x++)if(const int q=int(Sheet::at(f,3,x+f.hofs[3],y+f.vofs[3])))photo.pixel[size_t(y)*240+x]=Sheet::shade(f,q)|0xff000000u;
            if(std::exchange(roll.open,n)!=n)plainPhoto=!ready,photoOf=-1;
            if(n>=0&&!plainPhoto&&ready){
                const auto& at=Roll::photos[n];
                home.actors.clear();home.viewScale=1;home.drift={0,0};
                home.left=at.left+home.stage.margin;home.top=at.top;home.exact=true;
                if(photoOf!=n)photoOf=n,colorPhoto();
                for(auto& p:people(snap)){home.actors.push_back(Surface{home.left+p.x,home.top+p.y,home.top+p.foot,0,1.f,std::move(p.art),true});home.actors.back().fore=p.fore;}
                home.actors.insert(home.actors.end(),painted.begin(),painted.end());
                home.colorBy(photoLive);
                home.drawField(float(frame/59.7275));
                home.tint={};
                for(int Y=(w[1]+oy)*scale;Y<(w[3]+oy)*scale;Y++)for(int X=(w[0]+ox)*scale;X<(w[2]+ox)*scale;X++){
                    const Color c=home.frame.pixel[size_t(Y)*width+X];
                    put(X,Y,float(c>>16&255),float(c>>8&255),float(c&255));
                }
            }else{
                for(const auto& p:people(snap))for(int y=0;y<p.art.h;y++)for(int x=0;x<p.art.w;x++)if(const Color c=p.art.pixel[size_t(y)*p.art.w+x])
                    photo.put(p.x+x,p.y+y,c);
                for(int Y=w[1]*scale;Y<w[3]*scale;Y++)for(int X=w[0]*scale;X<w[2]*scale;X++){
                    const Color c=photo.pixel[size_t(Y/scale)*240+X/scale];
                    put(X+ox*scale,Y+oy*scale,float(c>>16&255),float(c>>8&255),float(c&255));
                }
            }
        }
        roll.draw(f,out,scale,frame);
    }
    // Everyone the sprites show, each as one picture, the farthest first.
    struct Person{Image art;int x,y,foot,rank,fore;};
    std::vector<Person> people(const gba_scene::Snapshot& snap){
        std::vector<Person> all;
        for(size_t n=0,m;n<snap.sprites.size();n=m){
            std::vector<const gba_scene::Sprite*> parts;
            int l=1<<20,t=1<<20,r=-(1<<20),b=-(1<<20);
            for(m=n;m<snap.sprites.size()&&(m==n||Leavers::joined(*parts.back(),snap.sprites[m]));m++){
                const auto& p=snap.sprites[m];
                parts.push_back(&p);
                l=std::min(l,p.x);t=std::min(t,p.y);r=std::max(r,p.x+p.boxWidth);b=std::max(b,p.y+p.boxHeight);
            }
            if(l>=240||t>=160||r<=0||b<=0||home.isGbaShadow(snap,*parts[0]))continue;
            auto pose=Leavers::pose(snap,parts,l,t,r,b);
            if(pose.art.h<4)continue;
            const int foot=b-pose.up,rank=parts[0]->priority*128+parts[0]->oamIndex;
            all.push_back({std::move(pose.art),l+(r-l)/2+pose.dx,0,foot,rank,0});
            all.back().y=foot-all.back().art.h;
        }
        std::sort(all.begin(),all.end(),[](const Person& a,const Person& b){return a.rank>b.rank;});
        // Who stands on something, a carpet, is drawn over it, though it reaches farther down.
        for(size_t i=0;i<all.size();i++)for(size_t j=i+1;j<all.size();j++){
            const auto& under=all[i];auto& on=all[j];
            if(under.foot>on.foot&&on.x+on.art.w/2>under.x&&on.x+on.art.w/2<under.x+under.art.w&&on.foot>under.y+4&&on.foot+6<under.foot)on.fore=std::max(on.fore,under.foot+1-on.foot);
        }
        std::stable_sort(all.begin(),all.end(),[](const Person& a,const Person& b){return a.foot+a.fore<b.foot+b.fore;});
        return all;
    }
    bool ends(const Image& s,int scale){size(scale);if(!roll.drawEnd(s,out,scale))return false;last=plain;return true;}
    // The hour the picture shows, told by the colors it has where the map has its own.
    void colorPhoto(){
        std::unordered_map<Color,std::unordered_map<Color,int>> votes;
        const Image& map=home.stage.original;
        for(int y=32;y<128;y++)for(int x=48;x<192;x++)if(const Color c=map.get(home.left+x,home.top+y)&0xffffff,d=photo.pixel[size_t(y)*240+x]&0xffffff;c&&d)votes[c][d]++;
        std::array<Color,256> live{};
        for(int i=1;i<256;i++)if(const auto v=votes.find(home.stage.tones[i]&0xffffff);home.stage.usage[i]&&v!=votes.end()){
            int most=0,all=0;
            for(const auto& [d,n]:v->second){all+=n;if(n>most)most=n,live[i]=d|0xff000000u;}
            if(most*2<all)live[i]=0;
        }
        photoLive=live;
        home.tint={};painted.clear();
        if(sideOn(home.stage.id)){placeLoops();return;}
        if(!Roll::photos[photoOf].painted)return;
        // Some figures and things are painted into the picture itself: what has no color the place has there.
        std::vector<uint8_t> odd(240*160),done(240*160);
        for(int y=32;y<128;y++)for(int x=48;x<192;x++){
            const Color c=map.get(home.left+x,home.top+y)&0xffffff,d=photo.pixel[size_t(y)*240+x]&0xffffff;
            int all=0;
            const auto& v=votes[c];
            for(const auto& [e,n]:v)all+=n;
            const auto q=v.find(d);
            odd[size_t(y)*240+x]=!c||q==v.end()||q->second*4<all;
        }
        for(int s=0;s<240*160;s++)if(odd[size_t(s)]&&!done[size_t(s)]){
            std::vector<int> part{s};
            done[size_t(s)]=1;
            int l=240,t=160,r=0,b=0;
            for(size_t i=0;i<part.size();i++){
                const int x=part[i]%240,y=part[i]/240;
                l=std::min(l,x);t=std::min(t,y);r=std::max(r,x+1);b=std::max(b,y+1);
                for(int v=std::max(0,y-2);v<=std::min(159,y+2);v++)for(int u=std::max(0,x-2);u<=std::min(239,x+2);u++)
                    if(const size_t n=size_t(v)*240+u;odd[n]&&!done[n])done[n]=1,part.push_back(int(n));
            }
            if(part.size()<40)continue;
            // What it encloses is part of it: here and there it has a color of the ground.
            Image art(r-l,b-t);
            std::vector<uint8_t> in(size_t(art.w)*art.h),out(in.size());
            for(int p:part)in[size_t(p/240-t)*art.w+p%240-l]=1;
            std::vector<int> edge;
            const auto go=[&](int x,int y){if(unsigned(x)<unsigned(art.w)&&unsigned(y)<unsigned(art.h))if(const size_t n=size_t(y)*art.w+x;!in[n]&&!out[n])out[n]=1,edge.push_back(int(n));};
            for(int x=0;x<art.w;x++)go(x,0),go(x,art.h-1);
            for(int y=0;y<art.h;y++)go(0,y),go(art.w-1,y);
            for(size_t i=0;i<edge.size();i++){const int x=edge[i]%art.w,y=edge[i]/art.w;go(x-1,y);go(x+1,y);go(x,y-1);go(x,y+1);}
            for(int y=0;y<art.h;y++)for(int x=0;x<art.w;x++)if(!out[size_t(y)*art.w+x])art.pixel[size_t(y)*art.w+x]=photo.pixel[size_t(y+t)*240+x+l]|0xff000000u;
            painted.push_back(Surface{home.left+l,home.top+t,home.top+b,0,1.f,std::move(art),true});
        }
    }
    std::vector<Surface> painted;
    std::array<Color,256> photoLive{};
    // Where layers glide past each other, each has a place of its own: the one that fits the picture.
    void placeLoops(){
        home.loopMix={};
        home.loopAt[1]={home.left,home.top};
        const auto at=[&](int i,int x,int y){const Image& a=home.stage.loopArt[i];return a.w?a.pixel[size_t(std::clamp(home.top+y,0,a.h-1))*a.w+size_t(((x%a.w)+a.w)%a.w)]:Color{};};
        for(int i:{0,2}){
            const Image& art=home.stage.loopArt[i];
            int best=0,where=0;
            for(int u=0;u<art.w;u++){
                int fits=0;
                for(int y=32;y<128;y+=2)for(int x=48;x<192;x+=3){
                    const Color c=at(i,u+x,y);
                    if(!c||(!i&&at(1,home.left+x,y)))continue;
                    const Color d=photo.pixel[size_t(y)*240+x];
                    // The sky is told by its clouds: its blue may be another one.
                    const auto blue=[](Color q){return int(q&255)-int(q>>16&255)>60;};
                    fits+=(i?!Scene::differs(c,d):blue(c)==blue(d))?1:-1;
                }
                if(fits>best)best=fits,where=u;
            }
            home.loopAt[i]={!i?(where+128)%256-128:where,home.top};
            if(!best)home.loopMix[i]={true,0,16};
        }
    }

    // ready: the coast is built and can stand behind it.
    void drawTitle(const Image& s,int scale,float time,bool ready){
        size(scale);
        const Color bare=s.pixel[82*240];
        const bool fading=(bare&0xffffff)!=0;
        if(std::exchange(last,title)!=title||fading||!ready)since=time;
        if(time<since)since=time-2.5f;  // back from a page to the moment it was opened: the coast was there
        if(!fading&&ready){
            home.actors.clear();
            home.viewScale=.67f;
            const float turn=(time-since)*.03f;
            home.left=int(300-100*std::cos(turn));home.top=int(260+110*std::sin(turn*.7f+.6f));
            // Whole texels would make so slow a drift jerk.
            home.drift={300-100*std::cos(turn)-home.left,260+110*std::sin(turn*.7f+.6f)-home.top};
            home.drawField(time);
        }
        const auto logo=pages.logo&&pages.logo->scale==scale?pages.logo:nullptr;
        const int lift=logo?opening::Logo::lift:0;
        Image face=s;
        std::vector<float> dark(W*H,0.f);
        int bright=0;
        for(int i=0;i<240*160;i++){
            const int lit=opening::apart(s.pixel[i],bare);
            if(lit)dark[(i/240+oy-(i/240<79?lift:0))*W+i%240+ox]=1;
            else face.pixel[i]=0;
            bright=std::max(bright,lit);
        }
        if(logo||fading)std::fill_n(face.pixel.begin(),79*240,0);
        const auto words=pages.menu(face,scale);
        const auto shade=[&](const std::vector<opening::Shape>& shapes){
            for(const auto& q:shapes)for(int y=0;y<q.h;y++)for(int x=0;x<q.w;x++)
                if(const int X=q.x+x,Y=q.y+y;q.cover[size_t(y)*q.w+x]>.5f&&unsigned(X)<unsigned(width)&&unsigned(Y)<unsigned(height))dark[size_t(Y/scale)*W+X/scale]=1;
        };
        for(const auto& [shapes,ink]:words)if(shapes==&pages.maker26.shapes)shade(*shapes);
        if(logo)shade(pages.remastered(scale));
        // How much of the coast shows at every pixel: less around the lettering and towards the rim.
        std::uint64_t key=Sheet::hash(Sheet::seed,std::uint64_t(scale));
        for(size_t i=0;i<dark.size();i+=1)if(dark[i]>0)key=Sheet::hash(key,i);
        if(key!=veilKey||veil.size()!=size_t(width)*height){
            veilKey=key;veil.resize(size_t(width)*height);
            BattleStage::blur(dark,W,H,1,5);
            parallel::rows(height,[&](int from,int to){for(int Y=from;Y<to;Y++){
                const float v=std::clamp((Y+.5f)/scale-.5f,0.f,H-1.01f),e=v-int(v),py=float(Y)/height-.5f;
                for(int X=0;X<width;X++){
                    const float u=std::clamp((X+.5f)/scale-.5f,0.f,W-1.01f),a=u-int(u),px=float(X)/width-.5f;
                    const float* d=&dark[size_t(int(v))*W+int(u)];
                    const float near4=(d[0]*(1-a)+d[1]*a)*(1-e)+(d[W]*(1-a)+d[W+1]*a)*e;
                    veil[size_t(Y)*width+X]=uint16_t(65535*(1-.72f*std::min(1.f,1.3f*near4))*(1-1.1f*(px*px+py*py)));
                }
            }});
        }
        fine.update(face);
        const float level=.85f*bright/255*std::clamp((time-since)/2.5f,0.f,1.f),strong=!logo?0.f:fading?1-(bare>>8&255)/255.f:bright/logo->most;  // out of white all colors come alike
        using opening::Logo;
        parallel::rows(height,[&](int from,int to){for(int Y=from;Y<to;Y++){
            const int y=Y-oy*scale;
            // Outside the original picture its rim goes on.
            const opening::Tone rim=opening::tone(s.pixel[std::clamp(y<0?0:y/scale,0,159)*240]);
            const bool lettering=y>=(Logo::top-lift)*scale&&y<160*scale;
            const unsigned part=unsigned(level*256+.5f);
            uint8_t* to3=&out[size_t(3)*Y*width];
            for(int X=0;X<width;X++){
                const int x=X-ox*scale;
                if(!fading&&level>0&&!(rim.r+rim.g+rim.b)&&(!lettering||unsigned(x)>=unsigned(240*scale))){
                    const Color c=home.frame.pixel[size_t(Y)*width+X];
                    const unsigned k=unsigned(veil[size_t(Y)*width+X])*part>>8;
                    to3[3*X]=uint8_t((c>>16&255)*k>>16);to3[3*X+1]=uint8_t((c>>8&255)*k>>16);to3[3*X+2]=uint8_t((c&255)*k>>16);
                    continue;
                }
                float r=rim.r,g=rim.g,b=rim.b;
                if(level>0){
                    const float k=level*veil[size_t(Y)*width+X]/65535.f;
                    const Color c=home.frame.pixel[size_t(Y)*width+X];
                    r+=(c>>16&255)*k;g+=(c>>8&255)*k;b+=(c&255)*k;
                }
                if(logo){
                    const int lx=x-Logo::left*scale,ly=y-(Logo::top-lift)*scale;
                    if(unsigned(lx)<unsigned(Logo::W*scale)&&unsigned(ly)<unsigned(Logo::H*scale)){
                        const size_t i=size_t(ly)*Logo::W*scale+lx;
                        if(const float c=logo->cover[i];c>0){
                            r+=(rim.r-r)*c+logo->art.at[0][i]*strong;g+=(rim.g-g)*c+logo->art.at[1][i]*strong;b+=(rim.b-b)*c+logo->art.at[2][i]*strong;
                        }
                    }
                }
                if(unsigned(x)<unsigned(240*scale)&&unsigned(y)<unsigned(160*scale))if(const Color c=fine.at(x,y,scale))
                    r=float(c>>16&255),g=float(c>>8&255),b=float(c&255);
                put(X,Y,r,g,b);
            }
        }});
        for(const auto& [shapes,ink]:words)opening::Pages::stamp(out,width,height,*shapes,[&](int){return ink;});
        // The name of this version, of the logo's metal: the sky above, a dark horizon, and light from the ground.
        if(logo)for(const auto& q:pages.remastered(scale)){
            const opening::Tone rim=opening::tone(bare);
            for(int y=0;y<q.h;y++){
                const float t=std::clamp((y+q.y-(66.6f+oy)*scale)/(6.4f*scale),0.f,1.f),u=t<.52f?t/.52f:(t-.52f)/.48f;
                const auto metal=[&](float a,float b,float c,float d){return (t<.52f?a+(b-a)*u:c+(d-c)*u)*strong;};
                const float r=metal(250,202,146,214),g=metal(251,208,154,217),b=metal(255,226,186,232);
                for(int x=0;x<q.w;x++)if(const float a=q.cover[size_t(y)*q.w+x];a>0){
                    uint8_t* d=&out[size_t(3)*(size_t(y+q.y)*width+x+q.x)];
                    d[0]=uint8_t(std::min(255.f,d[0]+(rim.r+r-d[0])*a+.5f));d[1]=uint8_t(std::min(255.f,d[1]+(rim.g+g-d[1])*a+.5f));d[2]=uint8_t(std::min(255.f,d[2]+(rim.b+b-d[2])*a+.5f));
                }
            }
        }
    }

    // The saved games: their windows before the same coast, darker.
    void drawFiles(const Sheet& sheet,int scale,float time,bool ready){
        size(scale);
        // What stood here before had a place behind it as well: nothing has to come out of the dark.
        if(const Kind was=std::exchange(last,files);was!=files&&ready)since=was==naming||was==title?time-1:time;
        if(!ready)since=time;
        if(time<since)since=time-2.5f;
        if(ready){
            home.actors.clear();
            home.viewScale=.67f;
            const float turn=(time-since)*.03f;
            home.left=int(300-100*std::cos(turn));home.top=int(260+110*std::sin(turn*.7f+.6f));
            home.drift={300-100*std::cos(turn)-home.left,260+110*std::sin(turn*.7f+.6f)-home.top};
            home.drawField(time);
        }
        const float level=ready?.6f*sheet.bright/255*std::clamp((time-since)*2,0.f,1.f):0;
        sheet.lay(out,W,H,ox,oy,[&](int X,int Y,float* c){
            const float px=float(X)/width-.5f,py=float(Y)/height-.5f,k=level*(1-1.1f*(px*px+py*py));
            const Color q=level>0?home.frame.pixel[size_t(Y)*width+X]:0;
            c[0]=(q>>16&255)*k;c[1]=(q>>8&255)*k;c[2]=(q&255)*k;
        });
    }

    // ready: its place is built. Until then the panels stand on black, and it fades in.
    void drawNaming(const FieldFrame& f,int scale,float time,const Place& place,bool ready){
        size(scale);
        if(std::exchange(last,naming)!=naming)late=!ready,since=time;
        else if(!ready)late=true,since=time;
        if(time<since)late=false;
        if(time<since)since=time-2.5f;
        const float shine=!ready?0.f:late?std::clamp((time-since)*3.f,0.f,1.f):1.f;
        constexpr int down=20;             // the panels rest on the lower edge
        const Image& s=f.screen;
        Image panel(240,160);
        int bright=0;
        for(int i=0;i<240*160;i++){
            const unsigned t=f.tags[i];
            const int x=i%240,y=i/240;
            if((t&255)==131||t>=0xfffe)continue;
            if(sprite(t)&&x<112&&y<56)continue;
            panel.pixel[i]=s.pixel[i];
            bright=std::max(bright,int(s.pixel[i]>>16&255));
        }
        // Each of the family by themselves, whole: they come in from beyond the original screen,
        // and the scene gives everyone a shadow of their own.
        home.actors.clear();
        const auto snap=gba_scene::Snapshot::capture({f.io.p,f.io.n},{f.pal.p,f.pal.n},{f.video.p,f.video.n},{f.objects.p,f.objects.n},{100,100,64,64});
        for(size_t n=0,m;n<snap.sprites.size();n=m){
            std::vector<const gba_scene::Sprite*> parts;
            int l=1<<20,t=1<<20,r=-(1<<20),b=-(1<<20);
            for(m=n;m<snap.sprites.size()&&(m==n||Leavers::joined(*parts.back(),snap.sprites[m]));m++){
                const auto& p=snap.sprites[m];
                parts.push_back(&p);
                l=std::min(l,p.x);t=std::min(t,p.y);r=std::max(r,p.x+p.boxWidth);b=std::max(b,p.y+p.boxHeight);
            }
            if(l>=112||t>=44||b<=0||home.isGbaShadow(snap,*parts[0]))continue;
            auto pose=Leavers::pose(snap,parts,l,t,r,b);
            if(pose.art.h<4)continue;
            // They wait just off the original screen, which the wide one still shows: from there on
            // they stride a little wider, so that they wait out of sight here too.
            const int middle=l+(r-l)/2,in=std::max(0,60-middle),early=-in*in/90,foot=place.y-53+b-pose.up;
            home.actors.push_back(Surface{place.x-60+middle+early+pose.dx,foot-pose.art.h,foot,0,1.f,std::move(pose.art),true});
        }
        // They stand left of the panel with the name, whatever the scale of the place.
        home.viewScale=1;home.drift={0,0};
        home.left=place.x+(home.still&&home.stage.room?61:73)-120;home.top=place.y+(home.still&&home.stage.room?17:20)-80;
        if(ready)home.drawField(time);
        std::vector<float> dark(W*H,0.f);
        for(int i=0;i<240*160;i++)if(panel.pixel[i]&&i/240+down+3<H)dark[(i/240+down+3)*W+i%240+ox+2]=1;
        BattleStage::blur(dark,W,H,1,3);
        fine.update(panel);
        const bool drawn=names.update(f,scale),told=notice.notice(f,scale);
        const float level=shine*bright/float(std::max(bright,200));
        parallel::rows(height,[&](int from,int to){for(int Y=from;Y<to;Y++)for(int X=0;X<width;X++){
            const int x=X-ox*scale,y=Y-down*scale;
            Color over=0;
            if(unsigned(x)<unsigned(240*scale)&&unsigned(y)<unsigned(160*scale)){
                if(drawn)over=names.board.px[size_t(y)*240*scale+x];
                if(const Color c=(drawn&&names.mine[size_t(y/scale*240+x/scale)])||(told&&notice.mine[size_t(y/scale*240+x/scale)])?0:fine.at(x,y,scale))over=c|0xff000000u;
                if(const Color c=told?notice.board.px[size_t(y)*240*scale+x]:0){
                    const unsigned rest=255-(c>>24);Color mix=0;
                    for(int s:{0,8,16,24})mix|=std::min(255u,(c>>s&255)+(over>>s&255)*rest/255)<<s;
                    over=mix;
                }
            }
            const float r=float(over>>16&255),g=float(over>>8&255),b=float(over&255),rest=1-float(over>>24)/255;
            if(rest<=0||!ready){put(X,Y,r,g,b);continue;}
            const float k=level*(1-.45f*dark[Y/scale*W+X/scale]);
            const Color c=home.frame.pixel[size_t(Y)*width+X];
            put(X,Y,r+(c>>16&255)*k*rest,g+(c>>8&255)*k*rest,b+(c&255)*k*rest);
        }});
    }
};
