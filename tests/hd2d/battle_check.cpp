// The battle stage must copy text and panels exactly, shade foes in whole
// pixels without smoothing or holes, only darken or
// light the pattern, and refuse a screen that is not a fight. Half-way through a
// scroll of two pixels it must show what a scroll of one pixel shows. An effect for
// the whole native screen must reach the edges of the wide one, and a message must not grow.
#include <cstdio>
#include <vector>
#include "battle.hpp"

int main(){
    // The native tags decide which panel is nearest, including its rounded rim.
    FightPanels panels;
    panels.open=panels.there=true;
    panels.window.k=panels.card.k=1;
    panels.window.px={0xff00ff00u};
    panels.card.px={0xffff0000u};
    for(uint8_t owner:{1,2,5,6}){
        panels.flat={owner};
        Color got=0;
        const bool window=owner==1||owner==5;
        if(panels.put(0,0,&got,1,owner<=4)||!panels.put(0,0,&got,1,owner>4)||
           got!=(window?0xff00ff00u:0xffff0000u)){
            std::printf("wrong battle panel order for tag %d\n",owner);return 1;
        }
    }
    std::vector<uint8_t> io(0x400),pal(0x400),video(0x18000),objects(0x400);
    auto put=[](std::vector<uint8_t>& b,int at,unsigned v){b[at]=uint8_t(v);b[at+1]=uint8_t(v>>8);};
    put(io,0,0x3f40);put(io,8,0x1f00);put(io,10,0x1e04);put(io,12,0x1d07);put(io,14,0x1c0b);
    put(io,0x50,0x844);put(io,0x52,0x808);
    // Pattern: BG2 has 8-pixel squares of colors 1 and 2, BG3 is solid color 17.
    for(int i=0;i<32;i++){video[0x4000+32+i]=0x11;video[0x4000+64+i]=0x22;video[0x8000+32+i]=0x11;}
    for(int i=0;i<1024;i++){put(video,29*0x800+2*i,1+((i+i/32)&1));put(video,28*0x800+2*i,1|1<<12);}
    put(pal,2,31);put(pal,4,31<<5);put(pal,34,31<<10);
    for(int i=0;i<128;i++)put(objects,8*i,0x200);
    put(objects,0,40);put(objects,2,3<<14|90);put(objects,4,2<<10|2<<12);   // one 64x64 foe
    FieldFrame f;
    f.io={io.data(),io.size()};f.pal={pal.data(),pal.size()};f.video={video.data(),video.size()};f.objects={objects.data(),objects.size()};
    f.tags.assign(240*160,0xffff);
    // Two touching 60-pixel panels in reverse screen order. Four unused
    // columns of the left object's 64-pixel tile must leave its neighbor intact.
    {
        std::vector<uint8_t> obj(0x400),art(0x18000);
        for(int i=0;i<128;i++)put(obj,8*i,0x200);
        for(int i=0;i<2;i++){put(obj,8*i,0);put(obj,8*i+2,(3<<14)|(i?0:60));}
        auto dot=[&](int x,int y,int q){art[0x10000+32*((y/8)*8+x/8)+4*(y&7)+(x&7)/2]|=uint8_t(q<<(4*(x&1)));};
        for(int x=1;x<58;x++)dot(x,0,1),dot(x,32,15);
        for(int x=2;x<57;x++)dot(x,1,15);
        for(int y:{12,20,22,30})for(int x=28;x<53;x++)dot(x,y,1);
        // The labels HP and PP, by which a card is known.
        const int letters[2][5]={{27,27,31,27,27},{31,27,31,24,24}};
        for(int n=0;n<4;n++)for(int y=0;y<5;y++)for(int x=0;x<5;x++)
            if(letters[n?1:0][y]&16>>x)dot(8+n%2*8+x,14+n/2*10+y,7);
        FieldFrame pair=f;
        pair.video={art.data(),art.size()};pair.objects={obj.data(),obj.size()};
        FightPanels cards;
        cards.flat.resize(240*160);
        cards.cards(pair,pair.tags,pair.screen.pixel,1);
        if(!cards.there||!cards.card.px[16*240+60]){
            std::printf("neighboring party card was clipped\n");return 1;
        }
    }
    auto pattern=[](int x,int y){return ((x/8+y/8)&1)?0xff007b7bu:0xff7b007bu;};
    for(int y=0;y<160;y++)for(int x=0;x<240;x++){
        Color c=0xff000000u;unsigned tag=0xffff;
        if(y>=23&&y<140)c=pattern(x,y),tag=3*256+130;
        if(x>=90&&x<154&&y>=50&&y<104)c=0xff102030u+unsigned(x*y&127),tag=2*256;
        if(y<28&&x>8&&x<230)c=0xffe7d6ceu,tag=129;
        f.screen.pixel[y*240+x]=c;f.tags[y*240+x]=uint16_t(tag);
    }
    BattleStage stage;
    std::array<BattleStage::Line,160> lines{};
    if(!stage.draw(f,lines,3)){std::printf("refused a fight: %s\n",stage.why);return 1;}
    int wrong=0,dull=0,uneven=0;
    for(int y=0;y<160;y++)for(int x=0;x<240;x++)if(const unsigned t=f.tags[y*240+x];t<0xfffe&&(t&255)<130)
        for(int j=0;j<3;j++)for(int i=0;i<3;i++){
            const Color p=stage.out[size_t((y+20)*3+j)*stage.width+(x+40)*3+i];
            const Color c=f.screen.pixel[y*240+x];
            if(t==2*256){                   // a foe has colors of its own, but every pixel stays one flat square
                const Color q=stage.out[size_t((y+20)*3)*stage.width+(x+40)*3];
                uneven+=p!=q;
                continue;
            }
            wrong+=p!=(c|0xff000000u);
        }
    for(size_t i=0;i<stage.out.size();i+=997)dull+=!(stage.out[i]&0xffffff);
    // The same fight with both layers scrolled by n pixels.
    auto scrolled=[&](int n){
        for(auto& l:lines)l={{n,n},{n,n}};
        for(int y=0;y<160;y++)for(int x=0;x<240;x++)if(f.tags[y*240+x]==3*256+130)f.screen.pixel[y*240+x]=pattern(x+n,y+n);
    };
    BattleStage one,two;
    std::vector<Color> half;
    scrolled(1);
    bool smooth=one.draw(f,lines,3,5);
    scrolled(0);smooth&=two.draw(f,lines,3,5)&&!two.between(f,half,.5f);
    scrolled(2);smooth&=two.draw(f,lines,3,6,true)&&two.pending&&two.between(f,half,.5f);
    int moved=0;
    // The wall only: the floor has its own scale, and the last known row turns back.
    for(size_t i=0;smooth&&i<size_t(two.width)*60*3;i++)moved+=half[i]!=one.out[i];
    if(!smooth||moved){std::printf("in-between scroll: ready=%d wrong bytes=%d\n",smooth,moved);return 1;}
    // A bar down the left side of the native screen, on the text layer.
    FieldFrame bar=f;
    for(int y=0;y<160;y++)for(int x=0;x<240;x++){
        const int i=y*240+x;
        if((f.tags[i]&255)==129&&f.tags[i]<0xfffe)bar.tags[i]=0xffff;
        if(x<9)bar.tags[i]=129,bar.screen.pixel[i]=0xff00ff00u;
    }
    auto green=[&](int x,int y){return (stage.out[size_t(y)*stage.width+x]&0xffffff)==0xff00;};
    int short_of=0;
    if(!stage.draw(bar,lines,3,0,false,{5,1}))short_of=-1;
    else for(int y=0;y<stage.height;y++)for(int x=0;x<60;x++)short_of+=green(x,y)!=(x<36);
    std::fill_n(f.tags.begin(),240,uint16_t(0xffff));       // a message starts below the first row
    if(!stage.draw(f,lines,3,0,false,{5,1})||!stage.shot.effect[0].empty()||short_of){std::printf("wide effect: wrong pixels=%d\n",short_of);return 1;}
    // An object that comes with an effect, in colors the party has none of, is lifted and lights the foe.
    // One small object in front of everything is a number and stays.
    FieldFrame hit=f;
    std::vector<uint8_t> shown=objects;
    put(shown,8,60);put(shown,10,100);put(shown,12,1<<10|5<<12);
    put(shown,16,60);put(shown,18,140);put(shown,20,6<<12);
    hit.objects={shown.data(),shown.size()};
    for(int y=60;y<68;y++)for(int x=100;x<108;x++)hit.screen.pixel[y*240+x]=0xffffffffu,hit.tags[y*240+x]=1*256+1;
    for(int y=60;y<68;y++)for(int x=140;x<148;x++)hit.screen.pixel[y*240+x]=0xffff0000u,hit.tags[y*240+x]=2;
    BattleStage spark;
    const bool before=spark.draw(f,lines,3,10,false,{36,1});
    const Color dim=spark.shot.front[70*240+104];
    const bool after=spark.draw(hit,lines,3,11,false,{36,2});
    const auto& effect=spark.shot.effect[1];
    const auto level=[](Color c){return int(c>>16&255)+int(c>>8&255)+int(c&255);};
    if(!before||!after||effect.size()!=240*160||!effect[64*240+104]||effect[64*240+144]||(spark.out[size_t(84*3+1)*960+(144+40)*3+1]&0xffffff)!=0xff0000||
       (spark.out[size_t(84*3+1)*960+(104+40)*3+1]&0xffffff)!=0xffffff||level(spark.shot.front[70*240+104])<=level(dim)){
        std::printf("object effect: drawn=%d,%d lifted=%d lit %06x from %06x\n",before,after,int(effect.size()),spark.shot.front[70*240+104]&0xffffff,dim&0xffffff);return 1;
    }
    put(io,12,0x0e42);
    const bool field=stage.draw(f,lines,3);
    std::printf("size=%dx%d changed foreground pixels=%d uneven foe pixels=%d black stage samples=%d field accepted=%d\n",stage.width,stage.height,wrong,uneven,dull,field);
    return wrong||uneven||dull||field||stage.width!=960;
}
