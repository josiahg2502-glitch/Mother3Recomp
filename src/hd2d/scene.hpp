#pragma once
#include <climits>
#include "staging.hpp"
#include "rom.hpp"
#include "stage.hpp"
#include "leavers.hpp"
#include "gba_scene.hpp"
#include "frame.hpp"
#include "sheet.hpp"
#include "lighting.hpp"
#include "hd2d.hpp"
#include "assets3d.hpp"
#include "sprite32.hpp"
#include "fine.hpp"
#include "rain.hpp"
#include "life.hpp"
#include <cstring>
#include <array>
#include <unordered_map>
#include <functional>
#include <map>
#include <mutex>
#include <utility>


struct Scene {
    // Output pixels per 540-line pixel. Everything measured in screen
    // pixels below follows it, so 1080p keeps the 540p composition.
    int res=1;
    int width=960,height=540;
    Image frame{width,height};
    Stage stage;
    staging::Set set;   // how the scene is lit and looked at, set by hand
    bool keyed=true,timed=true;int chapter=0;
    int light=0;    // 0 keeps the game's own colors; 1 and 2 grade them warm or moonlit
    float lean=0,cx=0,cy=0,zoom=2.6f,viewScale=1.f;
    struct Shot{bool on=false,words=true;float x=0,y=0,near_by=1;void (*soften)(Image&)=nullptr;} shot;  // photo mode's camera
    float clay=0;                   // 1: without colors, for the making-of gallery
    bool still=false;               // the camera stays exactly where it is told, in a room too
    bool exact=false;               // and shows as much as the original screen does, past every edge
    int left=0,top=0;
    int roomGroup=0;    // see rooms3d::Groups
    bool enabled=true,dialog=false;
    unsigned fadeFloor=0;
    struct ShadowSpot { float cx, cy; int w, h; bool used = false; };
    std::vector<Surface> actors;
    sprite32::Cache sprites32;
    // Live palette effects (night, alarms, fades) as one color transform. It
    // comes from whole palettes, so it does not shimmer as the camera moves.
    struct Tint {
        bool on=false;
        bool even=false;    // no mood, but entries that share a color still have to be brought together
        tone::Matrix m{{{1,0,0,0},{0,1,0,0},{0,0,1,0}}};    // the change as a whole
        std::vector<Color> table;                           // and for every color
        float gray=0;       // how far the land has lost its color, as when a fight begins: gray stays gray in any light
        float flat=0;       // how far the picture has gone towards plain white: no light or shade there
        float level=1;      // and how much of a fade from or to black is left
        float rich=0;       // how far the game itself has made the colors fuller, as it dims a scene by the same step for red, green and blue
        Color operator()(Color c)const{return !on||!c?c:tone::look(table,c);}
    };
    Tint tint;
    tone::Matrix mood=Tint{}.m;     // the change without a fade that is running: what time of day it is
    bool mooded=false;
    std::vector<int> sway;          // FieldFrame::sway of the frame
    std::array<Color,256> tinted{};
    int tintedId=-1;
    // A drifting see-through layer (clouds, smoke), redrawn over the HD view.
    struct Haze {bool on=false;int x=0,y=0,over=0,under=16;float dx=0,dy=0;};
    Haze haze;
    int cloudRel=0,cloudDown=0;float cloudDx=0,cloudDy=0;     // where the drifting clouds stand, against the map
    std::vector<ShadowSpot> gbaShadows;
    // The characters' own buffer: the LCD, mx columns left of it and my rows above, as large as the view needs.
    int mx=0,my=0,mw=0,mh=0;
    Image overlay;
    // What the picture shows beyond the game's screen, a little ahead of a moving camera.
    gba_scene::Reach reach{96,96,30,10};
    std::vector<uint8_t> mask;
    std::vector<uint8_t> shadowMask;
    std::vector<int> queue;
    std::vector<Color> dofScratch;
    hd2d::BloomBuffers bloomBuf;
    hd2d::SkyLayer skyLayer;
    lighting::AutoCache autoLights;

    // Whole characters fit where they stand half outside the view. In steps, so that it seldom changes.
    void makeRoom(){
        const auto wide=[](int n){return (n+48+31)/32*32;};
        const int l=wide(reach.left),t=wide(reach.up),w=240+l+wide(reach.right),h=160+t+wide(reach.down);
        if(l==mx&&t==my&&w==mw&&h==mh)return;
        mx=l;my=t;mw=w;mh=h;
        overlay=Image(w,h);
        for(auto* m:{&mask,&shadowMask,&owner})m->assign(size_t(w)*h,0);
    }

    // Why the last frame stayed native, for the M3_HD2D_TRACE log.
    const char* why="";int whyValue=0;
    bool reject(const char* reason,int value){why=reason;whyValue=value;return false;}
    static bool differs(Color a,Color b){
        for(int shift:{0,8,16})
            if(std::abs(int(a>>shift&255)-int(b>>shift&255))>6)return true;
        return false;
    }
    // Preserve the complete 3:2 composition for text, battles and effects.
    void native(const Image& screen){
        const int w=720,h=480,x0=(width-w)/2,y0=(height-h)/2;
        std::fill(frame.pixel.begin(),frame.pixel.end(),0xff080b13);
        for(int y=0;y<h;++y)for(int x=0;x<w;++x)
            frame.pixel[(y+y0)*width+x+x0]=screen.get(x/3,y/3);
    }
    bool storyBox(const Image& screen)const{
        // Only detach the familiar black text strip. Keep menus and
        // nonstandard text layouts completely inside the native frame.
        for(int y:{1,14,124,125})
            for(int x=0;x<240;x++)if(screen.get(x,y)!=0xff000000)return false;
        // The same bars also frame silent camera pans.
        return std::any_of(screen.pixel.begin()+126*240,screen.pixel.end(),
                           [](Color c){return c!=0xff000000;});
    }
    Fine fineText,fineWindow;
    std::array<float,2> drift{};    // part of a texel, for slow camera moves
    // The tab with the speaker's name is made of sprites and as wide as the name.
    int tabW=57;
    std::array<uint8_t,13*240> tabbed{};
    void readTab(const FieldFrame& host,const gba_scene::Snapshot& snap){
        tabW=57;tabbed.fill(1);
        if(!dialog||host.tags.size()!=240*160)return;
        std::array<int,128> bank;bank.fill(-1);
        for(const auto& s:snap.sprites)if(s.priority<2)bank[s.oamIndex]=s.palette;
        auto of=[&](int x,int y){const unsigned t=host.tags[y*240+x];return t<0xfffe&&(t&255)<128?bank[t&255]:-1;};
        const int paper=of(1,121);
        if(paper<0)return;
        int end=0;
        for(bool on=true;on&&end<240;end+=on){on=false;for(int y=111;y<123;y++)on|=of(end,y)==paper;}
        if(end<24)return;
        tabW=end;
        // Its cut corner shows the field behind it.
        for(int y=0;y<13;y++)for(int x=0;x<240;x++)tabbed[y*240+x]=x<end&&(of(x,y+111)>=0||y>10||x<end-14);
    }
    Sheet sheet;                               // the letters of panels and windows in fine lines
    int textSize=0;                           // how large the player wants it: 0 to 2
    void textPanel(const FieldFrame& host){
        const Image& screen=host.screen;
        const int k=textSize==2?res*7/2:textSize?3*res:2*res,panelX=(width-240*k)/2,panelY=height-36*k-(textSize==2?10:20)*res;
        // An empty tab is only a dark corner of the field.
        bool named=screen.get(6,111)==0xff000000&&screen.get(0,123)==0xff000000,label=false;
        for(int y=112;y<123;y++)for(int x=1;x<tabW-1;x++)label|=screen.get(x,y)!=0xff000000;
        named&=label;
        // One line around the panel and the tab on it, whose upper right corner is cut.
        const Color rim=screen.get(1,118),paper=screen.get(2,118);
        const float wide=240.f*k,high=36.f*k,tall=named?13.f*k:0.f,tab=float(tabW*k),cut=4.5f*k,edge=4.f*res;
        const auto away=[](float x,float y){return std::hypot(std::max(x,0.f),std::max(y,0.f))+std::min(std::max(x,y),0.f);};
        const auto corner=[&](float x,float y){return (x-(tab-cut)-(y+tall))*.7071f;};     // beyond the cut
        parallel::rows(int(tall+high+2*edge),[&](int from,int to){for(int j=from;j<to;j++)for(int i=0;i<int(wide+2*edge);i++){
            const float x=i+.5f-edge,y=j+.5f-edge-tall;
            float d=away(std::max(-x,x-wide),std::max(-y,y-high));
            const float label=named?std::max(away(std::max(-x,x-tab),std::max(-y-tall,y)),corner(x,y)):1e9f;
            d=std::min(d,label);
            const int X=panelX+int(i-edge),Y=panelY+int(j-edge-tall);
            if(unsigned(X)>=unsigned(width)||unsigned(Y)>=unsigned(height))continue;
            Color& to4=frame.pixel[size_t(Y)*width+X];
            const auto put=[&](Color c,float a){if(a>0)to4=hd2d::mixRgb(to4,c,int(std::min(a,1.f)*256));};
            put(0xff201829,edge-d+.5f);
            put(0xffe3b589,std::min(d-2*res,3*res-d)+.5f);
            if(label<1e8f&&y<0){
                // The tab: a dark line, a light one, the paper.
                put(0xff000000u,.5f-label);put(rim|0xff000000u,.5f-label-k);put(paper|0xff000000u,.5f-label-2*k);
            }
        }});
        // Keep the label and all glyphs on one integer pixel grid.
        Image text(240,49);
        for(int y=named?0:13;y<49;y++)for(int x=0;x<(y<13?tabW:240);x++)text.pixel[y*240+x]=y<13&&!tabbed[y*240+x]?0xff201829u:screen.get(x,y+111);
        // The words are set anew; what is no letter stays as it is.
        std::vector<Sheet::Line> words=sheet.speech(host);
        const auto name=named?sheet.name(host,text):std::nullopt;
        if(name&&look::clean())words.push_back(*name);
        for(const auto& w:words)for(const int i:w.pixels)if(i>=111*240)if(Color& c=text.pixel[i-111*240];c)c=w.paper?w.paper:0xff000000u;
        // Small arrows ask for a button or point at an answer.
        std::vector<uint8_t> arrow(240*49);
        for(int i=0;i<128&&look::clean();i++){
            const unsigned a=host.objects.u16(8*size_t(i)),b=host.objects.u16(8*size_t(i)+2),c=host.objects.u16(8*size_t(i)+4);
            const int x0=int(b&511),y0=int(a&255)-111;
            if(a>>8&3||a>>14||b>>14||y0<13||y0>45||(c>>10&3)||c>>12!=12||x0>240)continue;
            for(int y=0;y<8&&y0+y<49;y++)for(int x=0;x<8&&x0+x<240;x++){Color& to=text.pixel[(y0+y)*240+x0+x];if(to&0xffffff)arrow[(y0+y)*240+x0+x]=to==(0xff000000u|(to&0xffffff));}
        }
        // Hearts and the like keep their distance from the words before them.
        std::vector<std::pair<int,Color>> signs;
        for(const auto& w:words)for(const int i:w.signs)if(i>=124*240&&text.pixel[i-111*240]&0xffffff){
            int by=0,near=-1;
            for(const auto& v:words)if(v.y==w.y&&!v.paper&&v.run.x<i%240&&v.run.x>near&&v.run.words.size())near=v.run.x,by=Sheet::excess(v.run);
            Color& from=text.pixel[i-111*240];
            signs.push_back({i-111*240+std::min(by,239-i%240),from});from=0xff000000u;
        }
        for(const auto& [i,c]:signs)text.pixel[i]=c,arrow[i]=(c&0xffffff)==0xffffff?1:2;     // a button to press, in its color, is of thin lines
        fineText.update(text);
        for(int y=named?0:13*k;y<49*k;y++)for(int x=0;x<(y<13*k?tabW*k:240*k);x++)
            if(const Color c=y<13*k||arrow[y/k*240+x/k]?(y<13*k?0:0xff000000u):fineText.at(x,y,k))frame.put(panelX+x,panelY-13*k+y,c);
        if(name&&!look::clean())for(const int i:name->pixels)if(const int y=i/240-111;unsigned(y)<13)
            for(int v=0;v<k;v++)for(int u=0;u<k;u++)frame.put(panelX+i%240*k+u,panelY+(y-13)*k+v,text.pixel[i-111*240]|0xff000000u);
        // Rounded where its pixels make steps.
        int l=240,r=-1,t=49,b=-1;
        for(int i=0;i<240*49;i++)if(arrow[i])l=std::min(l,i%240),r=std::max(r,i%240),t=std::min(t,i/240),b=std::max(b,i/240);
        std::vector<uint8_t> near(240*49);
        for(int i=0;i<240*49;i++)if(arrow[i])for(int y=std::max(0,i/240-2);y<=std::min(48,i/240+2);y++)for(int x=std::max(0,i%240-2);x<=std::min(239,i%240+2);x++)near[y*240+x]=1;
        std::vector<std::array<float,5>> weight;
        for(int i=0;r>=0&&i<k;i++){
            auto& w=weight.emplace_back();
            for(int n=0;n<5;n++)w[n]=std::exp(-(n-1.5f-(i+.5f)/k)*(n-1.5f-(i+.5f)/k));
        }
        for(int y=std::max(13,t-1)*k;y<std::min(49,b+2)*k;y++)for(int x=std::max(0,l-1)*k;x<std::min(240,r+2)*k;x++){
            if(!near[y/k*240+x/k]){x=(x/k+1)*k-1;continue;}
            float on=0,all=0,half=.5f;
            Color ink=0;
            for(int j=0;j<5;j++)for(int i=0;i<5;i++){
                const int cx=x/k+i-2,cy=y/k+j-2;
                const float w=weight[x%k][i]*weight[y%k][j];
                all+=w;
                if(unsigned(cx)<240&&unsigned(cy)<49&&arrow[cy*240+cx]){on+=w;ink=text.pixel[cy*240+cx];if(arrow[cy*240+cx]==2)half=.27f;}
            }
            if(const float a=std::clamp(.5f+2*(on/all-half)*k*.45f,0.f,1.f);ink&&a>0)
                frame.put(panelX+x,panelY-13*k+y,hd2d::mixRgb(frame.get(panelX+x,panelY-13*k+y),ink,int(a*256)));
        }
        for(const auto& w:words)sheet.set(w.run,0,float(w.y-111),k,true,[&](int x,int y,float a){
            if(unsigned(x)<unsigned(240*k)&&y>=(w.paper?0:13*k)&&y<49*k)frame.put(panelX+x,panelY-13*k+y,hd2d::mixRgb(frame.get(panelX+x,panelY-13*k+y),w.ink,int(a*256)));
        });
    }
    // Windows the game opens over the field (the pause menu's strip, choices,
    // money): which native pixels belong to them. Empty when none is open.
    std::vector<uint8_t> window;
    bool risen=false;                          // a box came up from the lower edge and belongs there
    // A slow scroll in steps of whole pixels, told as a steady glide that is one step behind.
    struct Creep {
        int at=0,way=0;float since=99,every=0;
        void frame(int v){
            const int d=((v-at+256)&511)-256;
            at=v;since++;
            if(!d)return;
            if(std::abs(d)==1&&d==way&&since<12)every=every>0&&every<12?every*.6f+since*.4f:since;
            else every=0;
            way=std::abs(d)==1?d:0;since=0;
        }
        // By how much the words are still short of their place, `back` of a frame ago.
        float aside(float back)const{return every>1?way*std::min(0.f,(since-back)/every-1):0;}
    } creep;
    void windows(const FieldFrame& host){
        const Image& screen=host.screen;
        const int k=height/180;
        int low=0;
        std::array<bool,160> band{},any{};
        for(int y=0;y<160;y++){
            const auto row=window.begin()+y*240;
            band[y]=std::all_of(row,row+240,[](uint8_t w){return w!=0;});
            any[y]=std::any_of(row,row+240,[](uint8_t w){return w!=0;});
            if(any[y])low=y;
        }
        Image art(240,160);
        for(int y=0;y<160;y++)for(int x=0;x<240;x++){
            const Color c=screen.pixel[y*240+x];
            if(window[y*240+x]&&!(band[y]&&c==0xff000000u))art.pixel[y*240+x]=c;
        }
        fineWindow.update(art);
        std::vector<uint8_t> bare(240*160);
        for(int i=0;i<240*160;i++)bare[i]=window[i]&&!art.pixel[i];
        const bool set=sheet.over(host,bare,window,k);
        // Over the picture at a place of the display.
        const auto lay=[&](int X,int Y,int x,int y){
            if(!set){if(const Color c=fineWindow.at(x,y,k))frame.put(X,Y,c);return;}
            const Color c=sheet.px[size_t(y)*240*k+x];
            if(!(c>>24)||unsigned(X)>=unsigned(width)||unsigned(Y)>=unsigned(height))return;
            Color& to=frame.pixel[size_t(Y)*width+X];
            const unsigned rest=255-(c>>24);
            Color sum=to&0xff000000u;
            for(int n:{0,8,16})sum|=std::min(255u,(c>>n&255)+(to>>n&255)*rest/255)<<n;
            to=rest?sum:c;
        };
        const int x0=(width-240*k)/2;
        // Writing without a box around it, a letter read over the picture, is one sheet. Its lines come
        // in and go out at the edges of the original screen, which lie inside this one: there they fade.
        bool loose=true;
        for(int a=0,b;a<160&&loose;a=b){
            int l=240,r=0,n=0;
            for(b=a;b<160&&any[b];b++)for(int x=0;x<240;x++)if(window[b*240+x])l=std::min(l,x),r=std::max(r,x+1),n++;
            loose=b==a||n*10<(r-l)*(b-a)*6;
            if(b==a)b++;
        }
        if(loose){
            const int y0=(height-160*k)/2;
            // They rise by one pixel of the original every few frames; here they glide over the time between.
            const int slid=int(std::lround(creep.aside(1-moment)*k));
            parallel::rows(160*k,[&](int from,int to){for(int y=from;y<to;y++){
                const int part=std::clamp(std::min(y/k*2+1,319-y/k*2)*256/24,0,256);
                if(set){
                    // The words by themselves, as in the original: nothing behind them.
                    if(unsigned(y+slid)>=unsigned(160*k))continue;
                    const Color* row=&sheet.px[size_t(y+slid)*240*k];
                    for(int x=0;x<240*k;x++){
                        const Color c=row[x];
                        if(!(c>>24))continue;
                        Color& p=frame.pixel[size_t(y0+y)*width+x0+x];
                        const int rest=256-int(c>>24)*part/255;
                        Color sum=0xff000000u;
                        for(int n:{0,8,16})sum|=Color(std::min(255,(int(c>>n&255)*part+int(p>>n&255)*rest)>>8))<<n;
                        p=sum;
                    }
                    continue;
                }
                for(int x=0;x<240*k;x++)if(const Color c=fineWindow.at(x,y,k)){
                    Color& p=frame.pixel[size_t(y0+y)*width+x0+x];
                    p=part>=256?c:hd2d::mixRgb(p,c,part);
                }
            }});
            risen=false;
            return;
        }
        bool below=false;
        for(int a=0,b;a<160;a=b){
            for(b=a+1;b<160&&any[b]==any[a];)b++;
            if(!any[a])continue;
            // What hangs from the top or stands on the bottom edge does so here; anything else keeps its place.
            const bool bottom=a>0&&(b==160||(risen&&a>=80&&b>140));
            const int y0=bottom?height-160*k:!a||low<100?0:(height-160*k)/2;
            below|=bottom;
            for(int y=a;y<b;y++)if(band[y])
                for(int j=std::max(0,y0+y*k);j<std::min(height,y0+(y+1)*k);j++)for(int x=0;x<width;x++){
                    Color& c=frame.pixel[size_t(j)*width+x];
                    c=hd2d::mixRgb(c,0xff000000u,200);
                }
            parallel::rows((b-a)*k,[&](int from,int to){for(int y=from+a*k;y<to+a*k;y++)for(int x=0;x<240*k;x++)
                lay(x0+x,y0+y,x,y);
            });
        }
        risen=below;
    }
    // Resolve visible sprites after the GBA has applied priority, clipping
    // and palette effects. Use the original composited colors, including
    // event-specific poses, outfits, NPCs, pets and object animations.
    // Share of the field's texels whose palette entry now has another color.
    float repainted(const std::array<Color,256>& live)const{
        // Near-black void and ink say nothing about the mood.
        auto dark=[](Color c){return (c>>16&255)<52&&(c>>8&255)<52&&(c&255)<52;};
        double total=1,moved=0;
        for(int i=0;i<256;i++){
            if(!stage.palette[i]||!live[i]||(dark(stage.palette[i])&&dark(live[i])))continue;
            total+=stage.usage[i];
            if(differs(stage.palette[i],live[i]))moved+=stage.usage[i];
        }
        return float(moved/total);
    }
    // Ink stays dark at every hour. Where it does not, a flash is on, and the colors tell nothing of the map.
    bool washed(const std::array<Color,256>& live)const{
        auto top=[](Color c){return double(std::max({c>>16&255,c>>8&255,c&255}));};
        double n=0,rise=0,all=1,white=0;
        for(int i=1;i<256;i++)if(i%16&&stage.usage[i]&&stage.daytime[i]&&live[i]){
            const double w=stage.usage[i];
            all+=w;if(std::min({live[i]>>16&255,live[i]>>8&255,live[i]&255})>220)white+=w;
            if(top(stage.daytime[i])<=60)n+=w,rise+=w*(top(live[i])-top(stage.daytime[i]));
        }
        return rise>24*n||white>.9*all;
    }
    // Fits live = m * cartridge over the field palette, weighted by use.
    void fitTint(const FieldFrame& host,const gba_scene::Snapshot& snap){
        tint.on=tint.even=false;tint.flat=tint.gray=tint.rich=0;tint.level=1;sway=host.sway;
        std::array<Color,256> live=snap.bgPal;
        if(snap.bldEffect>=2&&(snap.bldCnt&12))for(auto& c:live)
            c=hd2d::mixRgb(c,snap.bldEffect==2?0xffffffffu:0xff000000u,snap.bldY*16);
        // Layer 0 is no part of the map when it holds a panel or the sweep into a fight. The banks
        // it borrows from the map say nothing about the map's colors.
        if((!sideOn(stage.id)||page(stage.id))&&(host.io.u16(0)&0x100)&&host.video.n>=0x10000){
            const unsigned control=host.io.u16(8),base=(control>>8&31)*0x800,blocks=std::array{1,2,2,4}[control>>14&3];
            std::array<int,16> used{};
            for(unsigned at=base;at<base+blocks*0x800&&at+1<0x10000;at+=2)if(const unsigned cell=host.video.u16(at);cell&1023)used[cell>>12]++;
            for(int b=0;b<16;b++)if(used[b]>8)for(int i=0;i<16;i++)live[b*16+i]=0;
        }
        // Cycling water or lava entries are not a mood change.
        const std::array<Color,256> goal=target(host,live);
        const bool same=goal==live;
        mooded=repainted(goal)>=.2f&&fit(goal,mood);
        daylight(goal);
        // The title is a small thing on a large white sheet.
        if(repainted(live)<(stage.id==268?.004f:.2f)||!(same&&mooded?(tint.m=mood,true):fit(live,tint.m))){
            if(stage.tones==stage.palette)return;
            tint.even=true;
            if(tintedId!=stage.id||tinted!=stage.palette||tint.table.empty()){
                tone::fill(tint.table,stage.near_,Tint{}.m,stage.tones,stage.palette);
                tinted=stage.palette;tintedId=stage.id;
            }
            return;
        }
        tint.on=true;
        // Where hardly a color differs from the next, as in a white nowhere, there is nothing to light,
        // and what the palette does not tell is like the rest.
        const float even=nowhere(live);
        for(int o=0;o<3&&even>0;o++){
            double sum=0,n=0;
            for(int i=1;i<256;i++)if(stage.near_.asked[i]&&live[i])n+=stage.usage[i],sum+=double(stage.usage[i])*(live[i]>>(16-8*o)&255);
            for(int k=0;k<4;k++)tint.m[o][k]+=((k==3&&n>0?float(sum/n):0.f)-tint.m[o][k])*even;
        }
        if(tintedId!=stage.id||tinted!=live||tint.table.empty()){
            tone::fill(tint.table,stage.near_,tint.m,stage.tones,live);
            tinted=live;tintedId=stage.id;
        }
        // Ink stays dark in every mood. Only a flash or a fade to white lifts it.
        double ink=0,was=0,n=0,now=0,end=0,all=0;
        for(int i=1;i<256;i++)if(stage.near_.asked[i]&&goal[i]){
            const Color c=stage.palette[i],d=live[i],e=goal[i];
            const double w=stage.usage[i];
            all+=w;now+=w*((d>>16&255)+2*(d>>8&255)+(d&255));end+=w*((e>>16&255)+2*(e>>8&255)+(e&255));
            if(std::max({c>>16&255,c>>8&255,c&255})>60)continue;
            n+=w;ink+=w*std::min({d>>16&255,d>>8&255,d&255});was+=w*std::max({c>>16&255,c>>8&255,c&255});
        }
        if(n>0)tint.flat=float(std::clamp((ink-was)/(255*n-was),0.,1.));
        // A fade may start from plain gray as well. What still sets the colors apart tells how much of them is
        // there, and whatever is brighter than that is the gray.
        if(!same&&all>0){
            const double left=std::min(1.,variety(live)/std::max(1.,variety(goal))),lift=std::max(0.,(now-left*end)/(4*all)-2);
            tint.flat=std::max(tint.flat,float(lift/std::max(1.,lift+255*left)));
        }
        tint.flat=std::max(tint.flat,even);
        if(end>0)tint.level=float(std::clamp(now/end,0.,1.));
        const double fuller=vivid(live)/std::max(.02,vivid(stage.palette));
        tint.gray=float(std::clamp(1.-2*fuller,0.,1.));
        tint.rich=float(std::clamp((fuller-1.15)/.35,0.,1.));
    }
    // The same for a view of its own, whose colors are told one by one: 0 where nothing is known.
    void colorBy(const std::array<Color,256>& live){
        tint={};
        if(repainted(live)<.02f||!fit(live,tint.m))return;
        tint.on=true;
        if(tintedId!=stage.id||tinted!=live||tintTable.empty()){tone::fill(tintTable,stage.near_,tint.m,stage.tones,live);tinted=live;tintedId=stage.id;}
        tint.table=tintTable;
    }
    std::vector<Color> tintTable;
    // How much color there is to the light of a palette.
    double vivid(const std::array<Color,256>& of)const{
        double color=0,light=1;
        for(int i=1;i<256;i++)if(stage.near_.asked[i]&&of[i]){
            const int r=of[i]>>16&255,g=of[i]>>8&255,b=of[i]&255;const double w=stage.usage[i];
            color+=w*(std::max({r,g,b})-std::min({r,g,b}));light+=w*std::max({r,g,b});
        }
        return color/light;
    }
    // How far apart the field's colors are.
    double variety(const std::array<Color,256>& of)const{
        double n=0,sum[3]{},square[3]{};
        for(int i=1;i<256;i++)if(stage.near_.asked[i]&&of[i]){
            const double w=stage.usage[i];n+=w;
            for(int k=0;k<3;k++){const double v=of[i]>>8*k&255;sum[k]+=w*v;square[k]+=w*v*v;}
        }
        double all=0;
        for(int k=0;k<3&&n>0;k++)all+=std::max(0.,square[k]/n-sum[k]*sum[k]/n/n);
        return std::sqrt(all);
    }
    // 1 where all of the field has one color, 0 where a seventh of its own variety is there.
    float nowhere(const std::array<Color,256>& live)const{
        double now=0,own=0,n=0;
        for(int i=1;i<256;i++)if(stage.near_.asked[i]&&live[i]){
            auto bright=[](Color c){return double((c>>16&255)+2*(c>>8&255)+(c&255));};
            const double w=stage.usage[i];n+=w;now+=w*bright(live[i]);own+=w*bright(stage.palette[i]);
        }
        if(n<=0||now<32*n)return 0;
        return float(std::clamp(1.4-7*variety(live)/now*own/std::max(1.,variety(stage.palette)),0.,1.));
    }
    // How much of its daytime brightness a room has: no sun falls through a window at night.
    // A flash passes over it: only colors that stay for a moment, or a new place, count.
    float sunshine=1;
    std::array<Color,256> sunBy{};
    int sunIn=-1,sunHeld=0;
    void daylight(const std::array<Color,256>& goal){
        const bool there=std::exchange(sunIn,stage.id)==stage.id;
        sunHeld=there&&std::exchange(sunBy,goal)==goal?std::min(sunHeld+1,9):0;
        if(!there)sunBy=goal;
        if(there&&(sunHeld!=6||washed(goal)))return;
        double day=1,now=1;
        auto bright=[](Color c){return (c>>16&255)+2*(c>>8&255)+(c&255);};
        for(int i=1;i<256;i++)if(i%16&&stage.daytime[i]&&goal[i])
            day+=double(stage.usage[i])*bright(stage.daytime[i]),now+=double(stage.usage[i])*bright(goal[i]);
        sunshine=float(std::clamp((now/day-.75)/.2,0.,1.));
    }
    // While the game fades, it keeps the palette it fades to or came from at hand.
    std::array<Color,256> target(const FieldFrame& host,const std::array<Color,256>& live)const{
        constexpr int kPalette=0xf088;
        if(!host.ram.u16(0x1a)&&!host.ram.u16(0x24)&&!host.ram.u16(0x1a246))return live;
        auto goal=live;
        double total=1,above=0,below=0;
        for(int i=16;i<256;i++){
            goal[i]=gba_scene::expandBgr555(std::uint16_t(host.ram.u16(kPalette+2*i)));
            if(!stage.near_.asked[i])continue;
            bool up=false,down=false;
            for(int s:{0,8,16}){const int d=int(live[i]>>s&255)-int(goal[i]>>s&255);up|=d>8;down|=d<-8;}
            total+=stage.usage[i];if(up)above+=stage.usage[i];if(down)below+=stage.usage[i];
        }
        // A fade only ever darkens or only brightens. Anything else is an old palette.
        // And a flash is a light of its own.
        if(above>.05*total)return live;
        for(int i=1;i<16;i++)if(stage.near_.asked[i])goal[i]=0;      // the game reuses this bank there
        return goal;
    }
    // The least squares fit; entries without a color are left out. False if there is none.
    bool fit(const std::array<Color,256>& live,tone::Matrix& out)const{
        double total=0,a[4][7]={};
        for(int i=0;i<256;i++){
            double w=stage.usage[i];
            if(!w||!stage.palette[i]||!live[i])continue;
            total+=w;
            Color c=stage.palette[i],d=live[i];
            double u[7]={double(c>>16&255),double(c>>8&255),double(c&255),1,
                         double(d>>16&255),double(d>>8&255),double(d&255)};
            for(int r=0;r<4;r++)for(int k=0;k<7;k++)a[r][k]+=w*u[r]*u[k];
        }
        // Few distinct colors leave the system loose: pull it towards a scale.
        double same=1,sum=1;
        for(int r=0;r<3;r++){same+=a[r][4+r];sum+=a[r][r];}
        for(int r=0;r<3;r++){double pull=total*24;a[r][r]+=pull;a[r][4+r]+=pull*same/sum;}
        for(int c=0;c<4;c++){
            int p=c;
            for(int r=c+1;r<4;r++)if(std::abs(a[r][c])>std::abs(a[p][c]))p=r;
            if(std::abs(a[p][c])<1e-6)return false;
            for(int k=0;k<7;k++)std::swap(a[c][k],a[p][k]);
            for(int r=0;r<4;r++)if(r!=c){
                double f=a[r][c]/a[c][c];
                for(int k=c;k<7;k++)a[r][k]-=f*a[c][k];
            }
        }
        for(int o=0;o<3;o++)for(int c=0;c<4;c++)out[o][c]=float(a[c][4+o]/a[c][c]);
        return true;
    }
    // Darkness, smoke and light live on layer 0, blended over the scene and
    // scrolled on their own. Draw the whole layer, not just the LCD's part.
    // Where the game has put each of the three layers of the map, the front one first.
    static std::array<int,2> layerAt(const FieldFrame& host,int layer){
        const size_t at=0xb4b4+0x38*layer;
        return {int16_t(host.ram.u16(at))>>4,int16_t(host.ram.u16(at+2))>>4};
    }
    void readClouds(const FieldFrame& host){
        const Image& art=stage.clouds;
        cloudDown=0;
        if(!art.w)return;
        if(horizon::ledge(stage.id)){
            const auto last=layerAt(host,2);
            cloudRel=settle(last[0],host.hofs[3])-left;cloudDown=settle(last[1],host.vofs[3])-top;
            return;
        }
        // Its scroll is known but for whole blocks of 16. The one that agrees with the picture is right,
        // and where only blue shows, the one nearest to the last.
        const int y=settle(top,host.vofs[3]),last=left+cloudRel;
        std::vector<std::array<int,3>> seen;
        for(int v=2;v<160;v+=5)for(int u=2;u<240;u+=5){
            const unsigned tag=host.tags[v*240+u];
            if(tag<0xfffe&&(tag&255)==131)seen.push_back({u,((v+y)%art.h+art.h)%art.h,v});
        }
        int best=-1,far=0,at=settle(last,host.hofs[3]);
        for(int x=host.hofs[3]&15;x<art.w;x+=16){
            int agree=0;
            for(const auto& s:seen)agree+=!differs(host.screen.pixel[s[2]*240+s[0]],tint(art.pixel[size_t(s[1])*art.w+(x+s[0])%art.w]));
            int d=((x-last)%art.w+art.w)%art.w;if(d>art.w/2)d-=art.w;
            if(agree>best||(agree==best&&std::abs(d)<std::abs(far)))best=agree,far=d,at=last+d;
        }
        cloudRel=at-left;
    }
    Image downpour;                     // the rain as it is this moment, in the colors of the hour
    bool pouring=false;
    const Image& vapor()const{return pouring?downpour:stage.veil;}
    void readHaze(const FieldFrame& host,const gba_scene::Snapshot& snap){
        pouring=false;
        // In a room it is the glass of a mirror, there even when the original screen misses it.
        const bool seenBefore=haze.on&&before.id==stage.id,inSight=std::any_of(host.tags.begin(),host.tags.end(),[](unsigned t){return t<0xfffe&&(t&255)==129;});
        haze.on=stage.veil.w&&snap.bg[1].enabled&&(stage.room||(veiled(host)&&(inSight||seenBefore)));
        if(!haze.on)return;
        // A fade borrows the blending registers; the glass stays as it is.
        if(veiled(host))haze.over=snap.bldEva,haze.under=snap.bldEvb;
        else if(!haze.over)haze.over=haze.under=8;
        // Glass hangs on the wall. The registers run a step ahead of the map while the camera moves.
        if(stage.hung){haze.x=left;haze.y=top;return;}
        // Every streak of rain comes and goes in a time of its own: the game redraws them in video
        // memory, where the whole sheet lies. It hangs before the lens, not over the map.
        if(rain::falls(stage.id)&&stage.veil.w==256&&stage.veil.h==256&&snap.bg[1].widthPx()==256&&snap.bg[1].heightPx()==256){
            if(downpour.w!=256)downpour=Image(256,256);
            for(int y=0;y<256;y++)for(int x=0;x<256;x++)downpour.pixel[size_t(y)*256+x]=snap.sampleBgPixel(1,x,y);
            pouring=true;
            const auto on=[](int was,int now){return was+((now-was)%256+384)%256-128;};
            haze.x=on(haze.x,host.hofs[1]);haze.y=on(haze.y,host.vofs[1]);
            return;
        }
        // Over the islands the game lays the rows out anew every sixteen lines, each a little further along:
        // no place of the stored sheet agrees with all of them.
        if(stage.id==233&&snap.bg[1].widthPx()==256&&snap.bg[1].heightPx()==256){
            if(downpour.w!=256)downpour=Image(256,256);
            const int by=top-host.vofs[1];
            for(int y=0;y<256;y++)for(int x=0;x<256;x++)downpour.pixel[size_t(((y+by)%256+256)%256)*256+x]=snap.sampleBgPixel(1,x,y);
            pouring=true;
            haze.x+=((host.hofs[1]-haze.x)%256+384)%256-128;haze.y=top;
            return;
        }
        // The layer drifts on its own, moves with the map, or fits one screen
        // block. The place that agrees with the PPU's record is the right one.
        const int drift[2]={settle(16*host.ram.u16(0x58b0)+(host.ram.u16(0x58b8)&15),host.hofs[1]),
                            settle(16*host.ram.u16(0x58b2)+(host.ram.u16(0x58ba)&15),host.vofs[1])};
        auto wrap=[](int v,int n){v%=n;return v<0?v+n:v;};
        struct Spot {int u,v;bool there;};
        std::vector<Spot> seen;
        for(int v=1;v<160;v+=3)for(int u=1;u<240;u+=3){
            const unsigned tag=host.tags[v*240+u];
            if(tag<0xfffe&&(tag&255)<=128)continue;          // under a panel, a bar or somebody
            seen.push_back({u,v,tag<0xfffe&&(tag&255)==129});
        }
        const int w=stage.veil.w,h=stage.veil.h,last[2]={haze.x,haze.y};
        int best=-1;
        auto fits=[&](int x,int y,int skip=1){
            int agree=0;
            for(size_t i=0;i<seen.size();i+=skip){const auto& s=seen[i];agree+=s.there==(stage.veil.pixel[size_t(wrap(y+s.v,h))*w+wrap(x+s.u,w)]!=0);}
            if(agree>best){best=agree;haze.x=x;haze.y=y;}
        };
        // Where it was a frame ago comes first: often little of it shows.
        const std::array<int,4> xs{settle(last[0],host.hofs[1]),drift[0],left,host.hofs[1]},ys{settle(last[1],host.vofs[1]),drift[1],top,host.vofs[1]};
        for(int x:xs)for(int y:ys)fits(x,y);
        // Some smoke keeps its place elsewhere. Only whole blocks of 16 are unknown, so try them all.
        if(best*50<int(seen.size())*49){
            const int y=haze.y;
            for(int x=host.hofs[1]&15;x<w;x+=16)fits(x,y);
        }
        if(best*50<int(seen.size())*49){
            const int was=best,x0=haze.x,y0=haze.y;
            best=-1;
            for(int y=host.vofs[1]&15;y<h;y+=16)for(int x=host.hofs[1]&15;x<w;x+=16)fits(x,y,7);
            const int x=haze.x,y=haze.y;
            best=was;haze.x=x0;haze.y=y0;fits(x,y);
        }
        // The layer repeats: count on from the last place, so that a step stays a step.
        if(!stage.room&&!inSight&&best*50<int(seen.size())*49)haze.on=false;   // it has gone, not drifted past the edge
        haze.x=last[0]+wrap(haze.x-last[0]+w/2,w)-w/2;haze.y=last[1]+wrap(haze.y-last[1]+h/2,h)-h/2;
    }
    // A scene that opens or closes in a circle: the game cuts it out with a window, row by row.
    // Here the circle is measured and drawn anew over the wide picture.
    bool irisBars=false;
    struct Iris {bool on=false;float x=120,y=80,r=0,grow=0;int seen=0;} iris;
    static bool circled(const FieldFrame& host){
        return (host.io.u16(0)&0xe000)==0x2000&&!(host.io.u16(0x4a)&63)&&(host.io.u16(0x48)&63)==63;
    }
    // Or a curtain draws across it: a window that lets only the bars show, from top to bottom.
    // As a scene closes it is the other way round: past the window only the bars show.
    static bool parted(const FieldFrame& host){return (host.io.u16(0x48)&63)==63&&(host.io.u16(0x4a)&31)==1;}
    static bool curtained(const FieldFrame& host){
        return (host.io.u16(0)&0xe000)==0x2000&&(parted(host)||((host.io.u16(0x4a)&63)==63&&!(host.io.u16(0x48)&30)))&&
            host.io.u16(0x44)>>8==0&&(host.io.u16(0x44)&255)>=160;
    }
    // The columns it covers, or leaves open, and how they move.
    struct Curtain {bool on=false,open=false;float from=0,to=0,df=0,dt=0;} curtain;
    void readCurtain(const FieldFrame& host){
        if(!curtained(host)){curtain={};return;}
        const float from=float(std::min(240u,host.io.u16(0x40)>>8)),to=float(std::min(240u,host.io.u16(0x40)&255));
        const bool open=parted(host);
        auto step=[&](float now,float was){return curtain.on&&curtain.open==open&&std::abs(now-was)<16?now-was:0.f;};
        curtain={true,open,from,to,step(from,curtain.from),step(to,curtain.to)};
    }
    void drawCurtain(float back=0){
        if(!curtain.on)return;
        // It crosses the wide picture in the time it takes for the original one.
        auto at=[&](float v){return std::clamp(int(std::lround(v*width/240)),0,width);};
        const int from=at(curtain.from-back*curtain.df),to=at(curtain.to-back*curtain.dt);
        const auto cover=[&](int from,int to){
            if(from<to)parallel::rows(height,[&](int a,int b){for(int y=a;y<b;y++)std::fill_n(frame.pixel.begin()+size_t(y)*width+from,to-from,0xff000000u);});
        };
        if(curtain.open)cover(0,from),cover(std::max(from,to),width);
        else cover(from,to);
    }
    // A field on the display, whole or in such a circle.
    static bool showsField(const FieldFrame& host){
        return (host.io.u16(0)&0x9887)==0x1800&&(!(host.io.u16(0)&0x6000)||circled(host)||curtained(host));
    }
    void readIris(const FieldFrame& host){
        if(!circled(host)||host.tags.size()!=240*160){iris=Iris{};return;}
        const bool first=!std::exchange(iris.on,true);
        double n=0,sy=0,sq=0,syy=0,syq=0,sx=0;int inside=0,widest=0;
        for(int y=0;y<160;y++){
            int a=0,b=239;
            while(a<240&&host.tags[y*240+a]==0xffff)a++;
            while(b>a&&host.tags[y*240+b]==0xffff)b--;
            if(a>b)continue;
            inside+=b-a+1;widest=std::max(widest,b-a+1);
            if(a==0||b==239)continue;             // cut off by the screen
            // Half the width h at row y: h*h+y*y = 2*cy*y + (r*r-cy*cy), a straight line in y.
            const double h=(b-a+1)*.5,q=h*h+y*y;
            n++;sx+=(a+b+1)*.5;sy+=y;sq+=q;syy+=double(y)*y;syq+=y*q;
        }
        const float was=iris.r;
        const double bend=n*syy-sy*sy;
        if(n>=5&&bend>0){
            const double k=(n*syq-sy*sq)/bend,c=(sq-k*sy)/n;
            iris.x=float(sx/n);iris.y=float(k*.5);
            iris.r=float(std::sqrt(std::max(0.,c+k*k*.25)));
            if(iris.seen++)iris.grow=std::clamp(iris.r-was,-8.f,8.f);
        }else if(!inside)iris.r=0;
        else if(widest<240)iris.r=widest*.5f;
        else if(iris.seen)iris.r+=std::max(.5f,iris.grow);  // past the original screen it keeps growing
        else{                                               // and it closes in from beyond it
            iris.r=first?250.f:std::max(143.f,iris.r-4.8f);
            iris.y=97;iris.grow=-4.8f;
        }
    }
    void drawIris(float back=0){
        if(!iris.on)return;
        const float r=std::max(0.f,iris.r-back*iris.grow),k=std::max(1.f,zoom);
        const float mx=iris.x+left-cx,my=iris.y+top-cy;
        parallel::rows(height,[&](int from,int to){for(int py=from;py<to;py++){
            const float y=std::floor((py+.5f-height*.5f)/k)+.5f-my;
            for(int px=0;px<width;px++){
                const float x=std::floor((px+.5f-width*.5f)/k)+.5f-mx;
                if(x*x+y*y>=r*r)frame.pixel[size_t(py)*width+px]=0xff000000u;
            }
        }});
    }
    // The colored layer that sweeps over the field into a fight, see-through and one flat color.
    struct Sweep {bool on=false;Color color=0;std::vector<uint8_t> over;} sweep;
    // Over the whole wide picture, not just the original screen's part of it: as large as that takes,
    // and no wider than high, so circles stay circles. It goes out from whoever is met, and at the
    // border of a map they are not in the middle of either picture.
    struct Spread {
        bool found=false;
        float x=120,y=80;               // on the original screen
        float px=.5f,py=.5f;            // the same place in the wide picture, as a part of it
        void look(const std::vector<uint16_t>& tags){
            if(found||tags.size()!=240*160)return;
            int x0=240,x1=0,y0=160,y1=0;
            for(int i=0;i<240*160;i++)if(tags[i]<0xfffe&&(tags[i]&255)==128){
                x0=std::min(x0,i%240);x1=std::max(x1,i%240+1);y0=std::min(y0,i/240);y1=std::max(y1,i/240+1);
            }
            if(x0<x1)found=true,x=(x0+x1)*.5f,y=(y0+y1)*.5f;
        }
        // Where on the original screen a place in the wide picture lies.
        struct Way {
            float x,y,X,Y,k;
            int operator()(int u,int v)const{
                return std::clamp(int(std::floor(y+(v+.5f-Y)*k)),0,159)*240+std::clamp(int(std::floor(x+(u+.5f-X)*k)),0,239);
            }
        };
        Way way(int width,int height)const{
            const float X=std::clamp(px,.1f,.9f)*width,Y=std::clamp(py,.1f,.9f)*height;
            return {x,y,X,Y,std::max(.6f*240/width,std::min({x/X,(240-x)/(width-X),y/Y,(160-y)/(height-Y)}))};
        }
    } spread;
    void readSweep(const FieldFrame& host,const gba_scene::Snapshot& snap){
        sweep.on=false;
        if((host.io.u16(0)&0xfd87)!=0x1d00||(host.io.u16(0x50)&0xdf)!=0x41||host.io.u16(0x50)>>8!=0x1e||(host.io.u16(0x52)&0x1f1f)!=0x070c){spread=Spread{};return;}
        spread.look(host.tags);
        // Whoever stands behind the pane shows through it, not the map.
        std::vector<Color> behind(240*160);
        for(auto it=snap.sprites.rbegin();it!=snap.sprites.rend();++it)
            for(int j=0;j<it->boxHeight;j++)for(int i=0;i<it->boxWidth;i++){
                const int x=it->x+i,y=it->y+j;
                if(unsigned(x)<240&&unsigned(y)<160)if(const Color c=snap.sampleSpritePixel(*it,i,j))behind[y*240+x]=c;
            }
        std::array<std::vector<uint8_t>,3> of;
        sweep.over.assign(240*160,0);
        for(int i=0;i<240*160;i++){
            const unsigned tag=host.tags[i];
            if(tag>=0xfffe||(tag&255)!=128)continue;
            sweep.over[i]=1;
            const Color was=behind[i]?behind[i]:tint(stage.original.get(left+i%240,top+i/240)),c=host.screen.pixel[i];
            for(int k=0;k<3;k++)of[k].push_back(uint8_t(std::clamp((int(c>>8*k&255)*16-int(was>>8*k&255)*7)/12,0,255)));
        }
        if(of[0].size()<=40)return;
        sweep.color=0xff000000u;
        for(int k=0;k<3;k++){
            auto mid=of[k].begin()+of[k].size()/2;
            std::nth_element(of[k].begin(),mid,of[k].end());
            sweep.color|=Color(*mid)<<8*k;
            size_t near=0;
            for(int v:of[k])near+=std::abs(v-*mid)<40;
            if(near*4<of[k].size()*3)return;       // a panel with writing on it
        }
        sweep.on=true;
    }
    std::shared_ptr<Image> clean;                  // the picture without the panes
    void drawSweep(){
        if(!sweep.on)return;
        clean=std::make_shared<Image>(frame);
        spread.px=.5f+(left+spread.x-cx)*zoom/width;spread.py=.5f+(top+spread.y-cy)*zoom/height;
        const auto way=spread.way(width,height);
        parallel::rows(height,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<width;x++){
            if(!sweep.over[way(x,y)])continue;
            Color& p=frame.pixel[size_t(y)*width+x];
            auto ch=[&](int s){return int((sweep.color>>s&255)*12+(p>>s&255)*7)/16;};
            p=hd2d::clampRgb(ch(16),ch(8),ch(0));
        }});
    }
    // The tower through field glasses: the dark around the two circles is a layer of its own.
    // What the original screen has shown of it is kept, so the circles stay whole as they slide away.
    struct Glasses {bool on=false;Color color=0;int x=0,y=0;std::vector<uint8_t> over;} glasses;
    static constexpr int kGlass=512;
    // What layer 0 shows on the original screen that is not in the map: the flames around somebody
    // who steps into a fire. The game draws them there itself, so they come from its own picture.
    struct Flare {bool on=false;int left=0,top=0,over=8,under=8;std::vector<Color> art;} flare;
    void readFlare(const FieldFrame& host,const gba_scene::Snapshot& snap){
        flare.on=false;
        if(stage.room||stage.hung||stage.illustrated||glasses.on||noise.on||!snap.bg[1].enabled||!veiled(host))return;
        auto wrap=[](int v,int n){v%=n;return v<0?v+n:v;};
        int n=0;
        flare.art.assign(240*160,0);
        for(int y=0;y<160;y++)for(int x=0;x<240;x++){
            const unsigned tag=host.tags[y*240+x];
            if(tag>=0xfffe||(tag&255)!=129)continue;
            if(haze.on&&vapor().pixel[size_t(wrap(haze.y+y,stage.veil.h))*stage.veil.w+wrap(haze.x+x,stage.veil.w)])continue;
            if(const Color c=snap.sampleBgPixel(1,x+host.hofs[1],y+host.vofs[1]))flare.art[y*240+x]=c,++n;
        }
        // Smoke a step out of place leaves a thin edge everywhere, and is no flame.
        flare.on=n>8&&n<6000&&(!haze.on||!std::any_of(stage.veil.pixel.begin(),stage.veil.pixel.end(),[](Color c){return c!=0;}));
        flare.left=left;flare.top=top;flare.over=snap.bldEva;flare.under=snap.bldEvb;
    }
    void drawFlare(){
        if(!flare.on)return;
        const float x0=cx-width*.5f/zoom,y0=cy-height*.5f/zoom;
        for(int y=0;y<height;y++){
            const int v=int(std::floor(y0+(y+.5f)/zoom))-flare.top;
            if(unsigned(v)>=160)continue;
            for(int x=0;x<width;x++){
                const int u=int(std::floor(x0+(x+.5f)/zoom))-flare.left;
                const Color c=unsigned(u)<240?flare.art[size_t(v)*240+u]:0;
                if(!c)continue;
                Color& p=frame.pixel[size_t(y)*width+x];
                auto ch=[&](int s){return int((c>>s&255)*flare.over+(p>>s&255)*flare.under)/16;};
                p=hd2d::clampRgb(ch(16),ch(8),ch(0));
            }
        }
    }
    void readGlasses(const FieldFrame& host){
        glasses.on=false;
        if(stage.id!=236&&stage.id!=237){glasses.over.clear();return;}
        if(!(host.io.u16(0)&0x200))return;
        // Its place is known but for whole blocks of 16: the one where it fits what was seen before.
        const int h=host.hofs[1]&15,v=host.vofs[1]&15;
        auto open=[&](int x,int y){const unsigned t=host.tags[y*240+x];return t>=0xfffe||(t&255)!=129;};
        if(glasses.over.empty()){glasses.over.assign(kGlass*kGlass,0);glasses.x=128+h;glasses.y=128+v;}
        else{
            int least=1<<30,bx=0,by=0;
            auto near=[](int last,int low){return last+((low-last)%16+24)%16-8;};
            const int x0=near(glasses.x,h),y0=near(glasses.y,v);
            for(int n=0;n<49;n++){
                const int x1=x0+16*((n%7+3)%7-(((n%7+3)%7)>3?7:0)),y1=y0+16*((n/7+3)%7-(((n/7+3)%7)>3?7:0));
                int cost=std::abs(x1-glasses.x)+std::abs(y1-glasses.y);
                for(int y=2;y<160;y+=5)for(int x=2;x<240;x+=5){
                    const int a=x+x1,b=y+y1;
                    const int was=unsigned(a)<kGlass&&unsigned(b)<kGlass?glasses.over[size_t(b)*kGlass+a]:0;
                    if(was)cost+=10*((was==1)!=open(x,y));
                }
                if(cost<least)least=cost,bx=x1,by=y1;
            }
            glasses.x=bx;glasses.y=by;
        }
        int n=0;
        for(int y=0;y<160;y++)for(int x=0;x<240;x++){
            const unsigned tag=host.tags[y*240+x];
            const bool dark=tag<0xfffe&&(tag&255)==129;
            if(dark)glasses.color=host.screen.pixel[y*240+x],++n;
            const int u=x+glasses.x,v=y+glasses.y;
            if(unsigned(u)<kGlass&&unsigned(v)<kGlass&&(tag>=0xfffe||(tag&255)!=128))glasses.over[size_t(v)*kGlass+u]=dark?2:1;
        }
        glasses.on=n>1000;
    }
    void drawGlasses(int u,int v,int k){
        if(!glasses.on)return;
        parallel::rows(height,[&](int from,int to){for(int y=from;y<to;y++){
            const int row=v+y/k-top+glasses.y;
            for(int x=0;x<width;x++){
                const int at=u+x/k-left+glasses.x;
                if(unsigned(at)>=kGlass||unsigned(row)>=kGlass||glasses.over[size_t(row)*kGlass+at]!=1)frame.pixel[size_t(y)*width+x]=glasses.color;
            }
        }});
    }
    // A picture that flickers in over noise: the noise is the game's own, over the whole display.
    struct Static {bool on=false;Image art;int over=8,under=8;} noise;
    void readStatic(const FieldFrame& host,const gba_scene::Snapshot& snap){
        noise.on=stage.id>=245&&stage.id<=247&&snap.bg[1].enabled&&(host.io.u16(0x50)&0xc2)==0x42;
        if(!noise.on)return;
        haze.on=false;
        noise.over=snap.bldEva;noise.under=snap.bldEvb;
        if(noise.art.w!=240)noise.art=Image(240,96);
        for(int y=0;y<96;y++)for(int x=0;x<240;x++)noise.art.put(x,y,snap.sampleBgPixel(1,host.hofs[1]+x,host.vofs[1]+20+y));
        noise.on=std::count(noise.art.pixel.begin(),noise.art.pixel.end(),0u)*8<std::ptrdiff_t(noise.art.pixel.size());
        // Behind it the camera jumps before the picture does. Then the mixture on the screen says it all.
        int far=0,seen=0;
        for(int y=20;y<116;y+=5)for(int x=2;x<240;x+=5){
            const Color c=noise.art.get(x,y-20),p=tint(stage.original.get(left+x,top+y)),is=host.screen.get(x,y);
            for(int s:{0,8,16})far+=int((c>>s&255)*noise.over+(p>>s&255)*noise.under)/16-int(is>>s&255);
            seen+=3;
        }
        if(noise.on&&std::abs(far)>18*seen){
            noise.over=16;noise.under=0;
            for(int y=0;y<96;y++)for(int x=0;x<240;x++)noise.art.put(x,y,host.screen.get(x,y+20));
        }
    }
    void drawStatic(){
        const int k=std::max(1,int(zoom));
        parallel::rows(height,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<width;x++){
            const Color c=noise.art.pixel[size_t(y/k%96)*240+x/k%240];
            if(!c)continue;
            Color& p=frame.pixel[size_t(y)*width+x];
            auto ch=[&](int s){return int((c>>s&255)*noise.over+(p>>s&255)*noise.under)/16;};
            p=hd2d::clampRgb(ch(16),ch(8),ch(0));
        }});
    }
    // Who the game draws over layer 0 is not dimmed by its smoke.
    struct Above {bool on=false;int left=0,top=0;std::vector<uint8_t> at;} above;
    void readAbove(const gba_scene::Snapshot& snap){
        above.on=false;
        if(!haze.on||stage.hung)return;
        std::array<bool,128> over{};
        for(const auto& s:snap.sprites)above.on|=over[s.oamIndex]=s.priority<=snap.bg[1].priority;
        if(!above.on)return;
        above.at.assign(owner.size(),0);above.left=left-mx;above.top=top-my;
        for(size_t i=0;i<owner.size();i++)above.at[i]=owner[i]<128&&over[owner[i]];
    }
    void drawHaze(){
        if(noise.on)drawStatic();
        if(!haze.on)return;
        const auto clear=[&](int px,int py){
            const int x=int(std::floor(cx+(px+.5f-width*.5f)/zoom))-above.left,y=int(std::floor(cy+(py+.5f-height*.5f)/zoom))-above.top;
            return unsigned(x)<unsigned(mw)&&unsigned(y)<unsigned(mh)&&above.at[size_t(y)*mw+x];
        };
        if(rainStands&&!stage.room&&rain::falls(stage.id))return;      // the game's own sheet of it, fixed to the screen
        const Image& art=vapor();
        auto wrap=[](int v,int n){v%=n;return v<0?v+n:v;};
        // The dark around a lamp fills one screen: past that it goes on, without a second lamp.
        const bool lamp=stage.room&&!stage.hung&&stage.covered;
        auto at=[&](float v,int n){const int i=int(std::floor(v));return lamp?std::clamp(i,(n-256)/2,(n+256)/2-1):i;};
        // Clouds cut in half by the upper edge of their picture go on mirrored above it, unless the game shows that edge itself.
        int seam=0;
        for(int x=0;x<art.w;x++)seam+=(art.pixel[x]!=0)!=(art.pixel[size_t(art.h-1)*art.w+x]!=0);
        int high=wrap(haze.y,art.h);
        if(high>art.h-16&&!pouring)high-=art.h;                  // a jolt goes a little past it and back
        const bool mirror=!lamp&&!pouring&&seam*16>art.w&&high+160<=art.h;
        parallel::rows(height,[&](int from,int to){for(int py=from;py<to;py++){
            int v=high+at(haze.dy+cy-top+(py-height*.5f)/zoom,160);
            if(mirror)v=v<0?-1-v:v>=art.h?2*art.h-1-v:v;
            const Color* row=&art.pixel[size_t(wrap(v,art.h))*art.w];
            for(int px=0;px<width;px++){
                Color c=row[wrap(haze.x+at(haze.dx+cx-left+(px-width*.5f)/zoom,240),art.w)];
                if(!c||(above.on&&clear(px,py)))continue;
                if(!pouring)c=tint(c);
                auto& p=frame.pixel[py*width+px];
                auto ch=[&](int s){return int((c>>s&255)*haze.over+(p>>s&255)*haze.under)/16;};
                p=hd2d::clampRgb(ch(16),ch(8),ch(0));
            }
        }});
    }
    // How far the rain has taken the sun away: 0 to 1. It clouds over within a second.
    float wet=0;
    float damp=0;bool dampNight=false;int dampTime=0;  // how wet the ground still is
    bool airy=true;                     // puddles, fog and dust in the light
    float puddled()const{return airy&&look::style()!=look::original&&!stage.room&&!stage.illustrated&&rain::falls(stage.id)?damp:0.f;}
    // Low fog, thinner where the game has a veil of its own.
    float misty()const{
        if(!airy||stage.room||stage.illustrated)return 0;
        const auto m=staging::mist(stage.id);
        return (m.day+(m.night-m.day)*std::clamp(gloom,0.f,1.f))*(haze.on?.4f:1.f)*(1-tint.flat)*(look::own()?look::ease()*.6f:1.f);
    }
    struct Soaked {int id=-1;float at=0;} soaked;
    void soak(){
        const float want=haze.on&&rain::falls(stage.id)?1.f:0.f,step=now-soaked.at;
        if(soaked.id!=stage.id||step<0||step>1)wet=want;
        else wet+=std::clamp(want-wet,-step,step);
        // The ground stays wet for a minute or two. A night of rain is over by morning.
        const bool dark=gloom>.3f;
        if(dampTime!=chapter)damp=0,dampTime=chapter;
        if(want>0)damp=soaked.id!=stage.id?1.f:std::min(1.f,damp+std::clamp(step,0.f,1.f)/8),dampNight=dark;
        else if(step<0||step>60||dark!=dampNight)damp=0;
        else damp=std::max(0.f,damp-step/100);
        soaked={stage.id,now};
    }
    // Small life around the party, unless the player wants the bare original.
    bool lively=true;
    bool watery=true;                   // water shows what stands by it, and rings
    float gloom=0;                      // how much of a night it is, as the 3D view found
    life::World world;
    // Not on the sea floor (326 to 331), nor on the pale floor of 252.
    bool wettable()const{return watery&&!stage.illustrated&&!(stage.id>=326&&stage.id<=331)&&stage.id!=252;}
    void stir(){
        auto& r=world.rings;
        if(!wettable()){r.clear();return;}
        if(world.id!=stage.id||world.key!=stage.key||now<world.seen)world.settle(stage),world.seen=now;
        r.erase(std::remove_if(r.begin(),r.end(),[&](const auto& q){return now-q.at>=life::ringTime||now<q.at;}),r.end());
        // Steam has no dark outline, and leaves no rings.
        const auto body=[](const Image& art){
            int dim=765,bright=0;
            for(Color c:art.pixel)if(c){const int v=(c>>16&255)+(c>>8&255)+(c&255);dim=std::min(dim,v);bright=std::max(bright,v);}
            return dim*2<=bright;
        };
        for(const auto& a:actors)if(!a.noShadow&&a.art.w>=8&&a.art.h>=8&&airborne(a)<1&&body(a.art))
            life::wade(world,stage,a.left+a.art.w*.5f+a.dx,a.foot-1.f+a.dy,a.art.w*.4f,a.vx||a.vy,now);
    }
    void drawLife(float time){
        if(!lively||look::style()==look::original||stage.room||(stage.relief.w&&stage.id!=21)||stage.illustrated||sideOn(stage.id))return;
        if(world.id!=stage.id||world.key!=stage.key||now<world.seen)world.settle(stage);
        if(now>world.seen)for(const auto& a:actors)
            if(!a.noShadow&&a.art.h>=14&&a.art.h<=44&&a.art.w<=34&&airborne(a)<1)
                life::step(world,stage,a.left+a.art.w*.5f,a.foot-1.f,float(a.vx),float(a.vy),now);
        world.seen=now;
        if(tint.flat<.9f)life::draw(frame,world,{cx,cy,zoom},time,{gloom,wet},tint,[&](int x,int y){
            for(const auto& a:actors)if(a.art.get(x-a.left,y-a.top))return false;
            const size_t i=size_t(y)*stage.original.w+x;
            return x>=0&&y>=0&&x<stage.original.w&&y<stage.original.h&&(stage.owner.empty()||stage.owner[i]<0);
        });
    }
    // In the cold everybody's breath shows, a small cloud now and then before the mouth.
    bool windy=true;                    // grass, cloth and breath
    struct Mouth {float x,y,side,low,seen;};   // which way it blows, and whether to the front
    std::vector<Mouth> mouths;
    void drawBreath(float time){
        if(!windy||!staging::snowy(stage.id)||tint.flat>.5f){mouths.clear();return;}
        std::erase_if(mouths,[&](const Mouth& m){return time-m.seen>1||time<m.seen;});
        const float halfW=width*.5f/zoom,halfH=height*.5f/zoom;const int u=std::max(1,int(std::lround(zoom/2)));
        for(const auto& a:actors){
            if(a.noShadow||a.art.h<20||a.art.h>40||a.art.w<10||a.art.w>28||airborne(a)>=1)continue;
            const float x=a.left+a.art.w*.5f+a.dx,y=a.top+a.art.h*.46f+a.dy;
            Mouth* mine=nullptr;
            for(auto& m:mouths)if(std::abs(m.x-x)<7&&std::abs(m.y-y)<7){mine=&m;break;}
            if(!mine)mine=&mouths.emplace_back(Mouth{x,y,0,0,time});
            *mine={x,y,a.vx?a.vx<0?-1.f:1.f:a.vy<0?0.f:mine->side,a.vx?0.f:a.vy>0?1.f:mine->low,time};
            const float run=time/2.9f+.37f*float(int(a.art.h*7+a.art.w)%10),t=(run-std::floor(run))*2.4f;
            if(t>1||!mine->side)continue;            // until somebody has turned a cheek, who knows where
            const float px=x+mine->side*(5+7*t)*(mine->low?.6f:1.f),py=y+mine->low*3-3*t;const int r=2+int(t*5.f),alpha=int(256*std::min(1.f,t*5)*std::min(1.f,(1-t)*1.6f)*tint.level);
            const int X=int(std::floor((std::floor(px*2)*.5f-cx+halfW)*zoom)),Y=int(std::floor((std::floor(py*2)*.5f-cy+halfH)*zoom));
            for(int j=-r;j<=r;j++){const int half=int(std::sqrt(float(r*r+r-j*j)));rain::block(frame,X-half*u,Y+j*u,2*half*u,u,tint(0xffa4bce0u),alpha);}
            // White where the light falls on it.
            for(int j=-r;j<r-1;j++){const int half=int(std::sqrt(float(r*r+r-j*j)));rain::block(frame,X-half*u,Y+j*u,std::max(1,2*half-2)*u,u,tint(0xffffffffu),alpha);}
        }
    }
    // Specks of dust where the sun falls in through a window.
    void drawDust(float time){
        const auto& lit=stage.look.light;
        if(!airy||look::style()==look::original||!stage.room||sunshine<.2f||gloom>.3f||lit.size()<size_t(4)*stage.original.w*stage.original.h)return;
        const float halfW=width*.5f/zoom,halfH=height*.5f/zoom;const int u=std::max(1,int(std::lround(zoom/2)));
        for(const auto& b:rooms3d::kWindows){
            if(b.id!=stage.id)continue;
            const int wide=b.x1-b.x0,tall=b.y1-b.y0,count=12+wide*tall/28;
            for(int i=0;i<count;i++){
                const auto h=rain::seed(b.x0+i*7,b.y0,21);
                const float life=9+6*rain::part(h,0),run=time/life+rain::part(h,8),t=run-std::floor(run);
                const auto k=rain::seed(i,b.x0+b.y0,int(std::floor(run)));
                // Slowly down along the light, swaying.
                const float down=(.1f+.8f*rain::part(k,0))*(tall*2.2f+30)+t*9;
                const float x=b.x0+wide*rain::part(k,8)+down*.42f+std::sin(time*.5f+i*1.9f)*2.5f,y=b.y1+down;
                const int X=int(x),Y=int(y);
                if(X<0||Y<0||X>=stage.original.w||Y>=stage.original.h)continue;
                const int sun=lit[4*(size_t(Y)*stage.original.w+X)+3];if(sun<15)continue;
                const float glint=.55f+.45f*std::sin(time*1.7f+i*2.3f);
                const int alpha=int(250*std::sin(t*3.14159f)*glint*sunshine*tint.level*(1-tint.flat));
                rain::block(frame,int(std::floor((std::floor(x*2)*.5f-cx+halfW)*zoom)),int(std::floor((std::floor(y*2)*.5f-cy+halfH)*zoom)),u,u,tint(0xfffff2ccu),alpha);
            }
        }
    }
    bool rainStands=false;              // the 3D view has the rain in it
    struct Shower {Color tone=0;float amount=0;} shower;
    // Whether it rains, in which color and how strongly.
    bool raining(){
        if(stage.room||!rain::falls(stage.id))return false;
        if(!haze.on)return wet>0&&shower.amount>0;      // the last drops
        // The drops keep the color the game gave them, a little brighter where they splash.
        unsigned long long sum[3]={},n=0;
        for(Color c:vapor().pixel)if(c){if(!pouring)c=tint(c);for(int i=0;i<3;i++)sum[i]+=c>>(16-8*i)&255;++n;}
        if(!n)return false;
        // When the picture fades out, they go dark with it.
        const float seen=tint.level*std::min(1.f,float(std::max({sum[0],sum[1],sum[2]})/n)/96.f);
        const Color white=0xff000000u|Color(255*seen)*0x010101u;
        shower={hd2d::mixRgb(0xff000000u|Color(sum[0]/n)<<16|Color(sum[1]/n)<<8|Color(sum[2]/n),white,128),std::min(1.f,haze.over/9.f)};
        return true;
    }
    // Over the flat picture, for a computer that cannot draw the 3D view.
    void drawRain(float time){
        if(rainStands||!haze.on||!raining())return;
        const auto [tone,amount]=shower;
        const rain::Lens at{cx,cy,zoom};
        rain::streaks(frame,rain::behind,at,time,tone,amount);
        rain::splashes(frame,at,time,tone,amount,[&](int x,int y){
            for(const auto& a:actors)if(a.art.get(x-a.left,y-a.top))return rain::none;
            // Past its edge the ground goes on mirrored.
            const int w=stage.original.w,h=stage.original.h;
            if(!w||!h||(stage.relief.w&&(x<0||y<0||x>=w||y>=h)))return rain::none;
            x=wrap(x,2*w),y=wrap(y,2*h);x=std::min(x,2*w-1-x),y=std::min(y,2*h-1-y);
            const size_t i=size_t(y)*w+x;
            if(!stage.owner.empty()&&stage.owner[i]>=0)return rain::none;
            if(4*i<stage.cliffs.map.size()&&stage.cliffs.map[4*i]>96)return rain::none;
            return hd2d::isWaterColor(stage.original.pixel[i])?rain::water:rain::land_;
        });
        rain::streaks(frame,rain::before,at,time,tone,amount);
    }
    // Whether the game currently blends layer 0 over the scene (or hides it).
    static bool veiled(const FieldFrame& host){
        const unsigned blend=host.io.u16(0x50);
        return !(host.io.u16(0)&0x200)||((blend&0xc0)==0x40&&(blend&2)&&(host.io.u16(0x52)&31)<16);
    }
    // Registers hold a position's low 4 bits as presented, memory the rest.
    static int settle(int position,int scroll){
        int low=scroll&15,d=position-low;
        return low+16*((d>=0?d+8:d-8)/16);
    }
    // The three map layers in RAM, or nothing while the game is loading them.
    static bool readMap(const FieldFrame::RegionView& ram,std::array<Bytes,3>& cells){
        for(int i=0;i<3;i++){
            cells[i].clear();
            const unsigned at=ram.u32(0x5c5c+4*i),control=ram.get(0x5c1c+4*i);
            if(!at&&i==0)continue;
            const size_t from=at-0x02000000u,size=size_t(512)*((control&7)+1)*(((control>>3)&7)+1);
            if(at<0x02000000u||from+size>ram.n)return false;
            cells[i].assign(ram.p+from,ram.p+from+size);
        }
        return true;
    }
    // One layer the size of the LCD with its margin, split into upright pieces.
    // big: what to do with a piece larger than any single character.
    enum class Big{reject,split,drop};
    bool collect(Big big,const gba_scene::Snapshot* snap=nullptr){
        for(size_t i=0;i<mask.size();++i)mask[i]=overlay.pixel[i]!=0;
        for(int start=0;start<int(mask.size());start++){
            // Most of the layer is empty: eight at a time.
            if(!(start&7))while(start+8<=int(mask.size())){
                std::uint64_t eight;std::memcpy(&eight,&mask[start],8);
                if(eight)break;
                start+=8;
            }
            if(start>=int(mask.size()))break;
            if(!mask[start])continue;
            int x0=mw,y0=mh,x1=0,y1=0;
            queue.clear();
            queue.push_back(start);
            mask[start]=0;
            for(size_t j=0;j<queue.size();j++){
                int u=queue[j]%mw,v=queue[j]/mw;
                x0=std::min(x0,u);x1=std::max(x1,u+1);
                y0=std::min(y0,v);y1=std::max(y1,v+1);
                for(int y=std::max(0,v-1);y<=std::min(mh-1,v+1);y++)
                    for(int x=std::max(0,u-1);x<=std::min(mw-1,u+1);x++){
                        if(mask[mw*y+x]){queue.push_back(mw*y+x);mask[mw*y+x]=0;}
                    }
            }
            // During play-fighting the Drago, its tail and the twins can
            // touch, forming one long connected silhouette.
            const bool drago=stage.id==14;
            if(x1-x0>(drago?176:72)||y1-y0>(drago?112:72)){
                if(big==Big::reject)return reject("shape",(x1-x0)*1000+y1-y0);
                if(big==Big::drop)continue;
                if(!splitStanding(*snap))splitCrowd(*snap);
                continue;
            }
            if(queue.size()<2||(snap&&splitStanding(*snap)))continue;
            addActor(x0,y0,x1,y1,big==Big::drop);
        }
        return true;
    }
    static int figures(const gba_scene::Snapshot& snap,std::array<int,128>& group){
        group.fill(-1);
        std::vector<const gba_scene::Sprite*> whole;
        int groups=0;
        for(const auto& s:snap.sprites){
            // Someone tall is a stack of pieces, and legs may lie on another layer than the head.
            bool on=!whole.empty()&&Leavers::joined(*whole.back(),s);
            if(!on&&!whole.empty()&&s.oamIndex==whole.back()->oamIndex+1&&s.palette==whole.back()->palette)
                for(const auto* p:whole)on|=s.x==p->x&&s.boxWidth==p->boxWidth&&(s.y==p->y+p->boxHeight||p->y==s.y+s.boxHeight);
            if(!on)whole.clear(),groups++;
            group[s.oamIndex]=groups-1;
            whole.push_back(&s);
        }
        return groups;
    }
    // Those who touch are still several if the game gave each a shadow of their own.
    // What has none, a sign over a head or a thing in the hand, goes with the nearest of them.
    bool splitStanding(const gba_scene::Snapshot& snap){
        if(gbaShadows.size()<2)return false;
        std::array<int,128> group;
        const int groups=figures(snap,group);
        struct Box {int x0=INT_MAX,y0=INT_MAX,x1=0,y1=0,n=0;bool stands=false;
            void add(int x,int y){x0=std::min(x0,x);x1=std::max(x1,x+1);y0=std::min(y0,y);y1=std::max(y1,y+1);n++;}};
        std::vector<Box> box(groups);
        for(int i:queue){
            const int o=owner[i];
            if(o>=128||group[o]<0)return false;
            box[group[o]].add(i%mw,i/mw);
        }
        int standing=0;
        for(const auto& sh:gbaShadows){
            const float x=sh.cx-left+mx,y=sh.cy-top+my;
            Box* best=nullptr;float least=1e9f;
            for(auto& b:box){
                const float dx=std::abs(x-(b.x0+b.x1)*.5f),dy=y-b.y1;
                if(b.n<40||dy<-10||dy>36||dx>std::max(8.f,(b.x1-b.x0)*.4f)||dx+std::abs(dy)>=least)continue;
                best=&b;least=dx+std::abs(dy);
            }
            if(best&&!best->stands)best->stands=true,standing++;
        }
        if(standing<2)return false;
        std::vector<int> goes(groups);
        for(int g=0;g<groups;g++){
            goes[g]=g;
            if(!box[g].n||box[g].stands)continue;
            float least=1e9f;
            for(int k=0;k<groups;k++)if(box[k].stands){
                const Box &a=box[g],&b=box[k];
                const float dx=float(std::max({0,a.x0-b.x1,b.x0-a.x1})),dy=float(std::max({0,a.y0-b.y1,b.y0-a.y1}));
                const float far=(dx+dy)*8+std::abs(a.x0+a.x1-b.x0-b.x1)*.5f;
                if(far<least)least=far,goes[g]=k;
            }
            // But what the game draws behind them, with its feet farther up, stands there by itself, like a frog.
            if(goes[g]>=g)continue;
            Box all;
            for(const auto& s:snap.sprites)if(group[s.oamIndex]==g&&!oval[s.oamIndex])
                for(int j=0;j<s.boxHeight;j++)for(int i=0;i<s.boxWidth;i++)if(snap.sampleSpritePixel(s,i,j))all.add(s.x+i+mx,s.y+j+my);
            const int up=box[goes[g]].y1-all.y1;
            if(all.x1-all.x0>=8&&all.y1-all.y0>=8&&up>=6&&up<=40)goes[g]=g;
        }
        std::vector<std::vector<int>> pieces(groups);
        for(int i:queue)pieces[goes[group[owner[i]]]].push_back(i);
        // What another of them hides is there too, for the lens does not cover it as exactly.
        std::vector<std::vector<std::pair<int,Color>>> behind(groups);
        for(auto it=snap.sprites.rbegin();it!=snap.sprites.rend();++it){
            const int g=group[it->oamIndex];
            if(g<0||!box[g].n||oval[it->oamIndex])continue;
            for(int j=0;j<it->boxHeight;j++)for(int i=0;i<it->boxWidth;i++){
                const int u=it->x+i+mx,v=it->y+j+my;
                if(unsigned(u)>=unsigned(mw)||unsigned(v)>=unsigned(mh))continue;
                const int o=owner[v*mw+u];
                if(o>=128||group[o]<0||!box[group[o]].n||goes[group[o]]==goes[g])continue;
                if(const Color c=snap.sampleSpritePixel(*it,i,j))behind[goes[g]].push_back({v*mw+u,c});
            }
        }
        for(int g=0;g<groups;g++)if(pieces[g].size()>1){
            int x0=mw,y0=mh,x1=0,y1=0;
            auto grow=[&](int i){x0=std::min(x0,i%mw);x1=std::max(x1,i%mw+1);y0=std::min(y0,i/mw);y1=std::max(y1,i/mw+1);};
            for(int i:pieces[g])grow(i);
            for(auto [i,c]:behind[g])grow(i);
            queue.swap(pieces[g]);
            addActor(x0,y0,x1,y1,false);
            for(auto [i,c]:behind[g])actors.back().art.put(i%mw-x0,i/mw-y0,c);
        }
        return true;
    }
    // Several characters touch: give each run of joined sprites its own feet.
    void splitCrowd(const gba_scene::Snapshot& snap){
        std::array<int,128> group;
        std::vector<std::vector<int>> pieces(figures(snap,group));
        for(int i:queue)if(int o=owner[i];o<128&&group[o]>=0)pieces[group[o]].push_back(i);
        for(auto& piece:pieces){
            if(piece.size()<2)continue;
            int x0=mw,y0=mh,x1=0,y1=0;
            for(int i:piece){
                x0=std::min(x0,i%mw);x1=std::max(x1,i%mw+1);
                y0=std::min(y0,i/mw);y1=std::max(y1,i/mw+1);
            }
            queue.swap(piece);
            addActor(x0,y0,x1,y1,false);
        }
    }
    std::array<bool,128> oval{};               // which entries are the game's own shadows
    std::array<bool,128> ahead{};              // which entries are drawn over the map's front layer
    Leavers leavers;
    std::vector<uint8_t> owner;   // OAM entry per overlay pixel, 255 none
    // The PPU's own record of the frame says exactly which pixels are sprites.
    // Where each layer of a side-on scene stands, measured on the game's picture:
    // the game only keeps the last sixteenth of a scroll in its registers.
    std::array<std::array<int,2>,3> loopAt{};
    std::array<std::array<int,3>,3> loopMix{}; // how a layer blends: on, its part, the part behind it
    static int wrap(int v,int n){v%=n;return v<0?v+n:v;}
    std::vector<std::array<int,4>> waves;
    std::array<Image,2> pages;                 // the sheets of a page as the game has them now: their colors go round
    void readLoops(const FieldFrame& host,const gba_scene::Snapshot& snap){
        const bool night=stage.id==204;
        const unsigned blend=host.io.u16(0x50),parts=host.io.u16(0x52);
        for(int i=0;i<3;i++)loopMix[i]={(blend>>6&3)==1&&(blend>>(3-i)&1),std::min(16,int(parts&31)),std::min(16,int(parts>>8&31))};
        if(page(stage.id)){
            for(int i:{0,1}){
                loopAt[i]={int(int16_t(host.hofs[3-i])),int(int16_t(host.vofs[3-i]))};
                if(stage.id==219)continue;
                waves=host.waves;
                pages[i]=Image(256,256);
                for(int y=0;y<256;y++)for(int x=0;x<256;x++)pages[i].put(x,y,snap.sampleBgPixel(3-i,x,y));
            }
            return;
        }
        // Rain repeats every sixteen texels, so its registers say it all.
        loopAt[1]=night?std::array{host.hofs[2]&15,host.vofs[2]&15}:std::array{left,top};
        for(int i:{0,2}){
            const Image& art=stage.loopArt[i];
            auto& at=loopAt[i];
            const unsigned tag=131-i;
            const int about=i&&!night?left*3/2:at[0],span=std::min(art.w,512);
            int best=1<<30,x=about;
            for(int d=0;d<span;d++){
                const int u0=about+(d&1?-(d+1)/2:d/2);   // the nearest first: a tie moves nothing
                int cost=0;
                for(int y=17;y<111&&cost<best;y+=6)for(int s=1;s<240;s+=5){
                    const unsigned by=host.tags[y*240+s]&255;
                    if(by<129)continue;
                    const Color c=art.get(wrap(u0+s,art.w),std::clamp(top+y,0,art.h-1));
                    if(i)cost+=(by==tag)!=(c!=0);
                    else if(by==tag)cost+=differs(host.screen.get(s,y),tint(c));
                }
                if(cost<best){best=cost;x=u0;}
            }
            at={i?x:wrap(x+128,256)-128,top};
            if(night&&!i)at[0]=wrap(x,art.w);
        }
    }
    void drawLoop(int i,int k,int x0,int y0){
        const bool live=page(stage.id)&&stage.id!=219&&i<2;
        const Image& art=live?pages[i]:stage.loops[i];
        if(!art.w)return;
        const auto mix=loopMix[i];
        const bool falls=i==1&&stage.id==204,round=page(stage.id);
        const int dy=y0;
        // A few drops are missing on the cartridge, here and there. Repeating the first row would
        // turn one into a gap from top to bottom, so repeat a whole drop.
        int drop=0;
        if(falls)for(int x=0,most=0;x+16<=art.w;x+=16){
            int n=0;
            for(int y=0;y<16;y++)for(int u=0;u<16;u++)n+=art.get(x+u,y)!=0;
            if(n>most)most=n,drop=x;
        }
        parallel::rows(height,[&](int from,int to){for(int y=from;y<to;y++){
            // A page can sway, every line by itself.
            auto at=loopAt[i];
            if(live&&waves.size()==160){const auto& l=waves[std::clamp(y/k+dy,0,159)];at={l[i?0:2],l[i?1:3]};}
            const int row=falls||round?wrap(y/k+dy+at[1],falls?16:art.h):std::clamp(y/k+dy+at[1],0,art.h-1);
            const Color* in=art.pixel.data()+size_t(row)*art.w;
            Color* out=frame.pixel.data()+size_t(y)*width;
            for(int x=0,u=0;x<width;x+=k,u++){
                int s=u+x0+at[0];
                // The sky is no wider than the original screen; past its ends it is mirrored,
                // or the great cloud would be cut in half.
                if(!i&&stage.id!=204&&!round)s=wrap(s,496),s=std::min(s,495-s);
                Color c=in[falls?drop+wrap(s,16):wrap(s,art.w)];
                if(!c)continue;
                if(tint.on&&!live)c=tint(c);
                for(int e=std::min(width,x+k),p=x;p<e;p++){
                    if(!mix[0]){out[p]=c;continue;}
                    Color sum=0xff000000u;
                    for(int s:{0,8,16})sum|=Color(std::min(255,int((c>>s&255)*mix[1]+(out[p]>>s&255)*mix[2])/16))<<s;
                    out[p]=sum;
                }
            }
        }});
    }
    void drawLoops(){
        // The woods are painted no higher than the original screen, with darkness above and below.
        const bool low=stage.id==204;
        zoom=low?3.f*res:std::min(3.f*res,zoom);
        const int k=int(zoom),w=width/k,h=height/k;
        // Off the original screen by this much, but never past the painting.
        const int x0=(240-w)/2,y0=page(stage.id)||low?(160-h)/2:std::clamp((160-h)/2,-top,std::max(-top,stage.loops[0].h-h-top));
        cx=float(left+x0)+width/(2.f*k);cy=float(top+y0)+height/(2.f*k);
        drawLoop(0,k,x0,y0);drawLoop(1,k,x0,y0);
        for(const auto& a:actors)paint(a);
        drawLoop(2,k,x0,y0);
        if(stage.id!=204&&!page(stage.id))hd2d::applyBloom(frame,light,bloomBuf,res);
    }
    // Names, numbers and arrows of the panels, which have the last four palettes to themselves.
    // The rest that is drawn over the map belongs to the field: a tall flame, for one.
    static bool lettering(const gba_scene::Snapshot& snap,const gba_scene::Sprite& s){
        return s.priority<=snap.bg[0].priority||(s.priority<2&&s.palette>=12);
    }
    int followed=0,followedOn=-1;                 // the layer that goes with the camera, and where
    std::array<int,2> cameraNow{},cameraWas{};   // the camera now and before its last step
    // The camera of a scene moves by sixteenths of a texel. The original can only show whole ones: a slow
    // move goes by jerks there. Memory can be some frames ahead of the picture, always by as many.
    std::array<std::array<int,4>,4> told{};      // across and down of the two layers in sixteenths, the newest first
    int early=0;
    std::array<float,2> fine{},cloudFine{};      // the part of a texel beyond left and top
    void readFine(const FieldFrame& host,int bg){
        std::rotate(told.rbegin(),told.rbegin()+1,told.rend());
        for(int n=0;n<2;n++){
            const size_t at=0xb4b4+0x38*size_t(n+1);
            told[0][2*n]=int16_t(host.ram.u16(at))+16*stage.margin;told[0][2*n+1]=int16_t(host.ram.u16(at+2));
        }
        const int n=2*(bg-2);
        const auto fits=[&](int k){return told[k][n]>>4==left&&told[k][n+1]>>4==top;};
        if(!fits(early))for(int k=0;k<4;k++)if(fits(k)){early=k;break;}
        fine=cloudFine={0,0};
        if(!fits(early))return;
        fine={(told[early][n]&15)/16.f,(told[early][n+1]&15)/16.f};
        cloudFine={(told[early][2-n]&15)/16.f,(told[early][3-n]&15)/16.f};
    }
    bool separateTagged(const FieldFrame& host){
        makeRoom();
        auto snap=gba_scene::Snapshot::capture({host.io.p,host.io.n},{host.pal.p,host.pal.n},
            {host.video.p,host.video.n},{host.objects.p,host.objects.n},reach);
        // A looping ground scrolls alone and a far view slides at its own pace, passing near the camera now
        // and then. The game knows to a sixteenth of a texel which of the two goes with it, though on
        // the run its layers can be a frame behind.
        auto drift=[&](int bg){return std::abs(settle(left,host.hofs[bg])-left)+std::abs(settle(top,host.vofs[bg])-top);};
        auto apartBy=[&](int bg){
            const size_t at=0xb4b4+0x38*(bg-1);
            const int x=int16_t(host.ram.u16(at))+16*stage.margin,y=int16_t(host.ram.u16(at+2));
            return std::min(std::abs(x-16*left)+std::abs(y-16*top),std::abs(x-16*cameraWas[0])+std::abs(y-16*cameraWas[1]));
        };
        if(followedOn!=stage.id)followed=0,followedOn=stage.id,cameraWas=cameraNow={left,top};
        if(cameraNow!=std::array{left,top})cameraWas=cameraNow,cameraNow={left,top};
        const int a2=apartBy(2),a3=apartBy(3);
        if(a2!=a3&&std::min(a2,a3)<8)followed=a2<a3?2:3;
        const int bg=!snap.bg[2].enabled?3:!snap.bg[3].enabled?2:followed&&drift(followed)<8?followed:drift(3)<=drift(2)?3:2;
        flare.on=false;fine=cloudFine={0,0};
        if(sideOn(stage.id)){fitTint(host,snap);readLoops(host,snap);}
        else{
            if(horizon::ledge(stage.id)){
                const auto land=layerAt(host,1);
                left=settle(land[0],host.hofs[2]);top=settle(land[1],host.vofs[2]);
            }
            else{left=settle(left,host.hofs[bg]);top=settle(top,host.vofs[bg]);readFine(host,bg);}
            fitTint(host,snap);
            readHaze(host,snap);readClouds(host);
            readGlasses(host);readStatic(host,snap);readFlare(host,snap);
        }
        oval.fill(false);
        for(const auto& s:snap.sprites)oval[s.oamIndex]=isGbaShadow(snap,s);
        std::array<bool,128> shade{};
        bool shaded=false;
        if(!tint.flat)for(const auto& s:snap.sprites)if(!oval[s.oamIndex]&&isShade(snap,s))oval[s.oamIndex]=shade[s.oamIndex]=shaded=true;
        ahead.fill(false);
        for(const auto& s:snap.sprites)ahead[s.oamIndex]=s.priority<3;
        const float half=.5f*width/std::max(1.f,zoom),tall=.5f*height/std::max(1.f,zoom);
        findRepeats(snap);findBacked(snap);
        auto still=oval;
        for(int i=0;i<128;i++)still[i]=still[i]||repeats[i];
        leavers.update(snap,still,stage,left,top,dialog,{cx-half,cy-tall,cx+half,cy+tall});
        if(sideOn(stage.id)||stage.illustrated)reach={96,96,30,10};
        else reach={std::clamp(int(left-cx+half)+16,8,496),std::clamp(int(cx+half-left-240)+16,8,496),
            std::clamp(int(top-cy+tall)+8,8,256),std::clamp(int(cy+tall-top-160)+8,8,256)};
        readTab(host,snap);
        gbaShadows.clear();
        std::fill(overlay.pixel.begin(),overlay.pixel.end(),0u);
        std::fill(owner.begin(),owner.end(),255);
        // Parts beyond the LCD, or behind a conversation's bars, still have tile
        // and palette data in object RAM.
        // The bars close in from the edges before the conversation counts as one.
        std::array<bool,160> closed{};
        bool closing=false;
        if(!dialog)for(int y=0;y<160;y++){
            if(y>=16&&y<100)continue;
            int n=0;
            for(int x=0;x<240;x++)n+=host.tags[y*240+x]<0xfffe&&(host.tags[y*240+x]&255)==128&&!(host.screen.pixel[y*240+x]&0xf0f0f0);
            closing|=closed[y]=n>200;
        }
        const auto barred=[&](int x,int y){return closed[y]||(dialog&&(y<16||y>=124||(y>=111&&x<tabW)));};
        for(auto it=snap.sprites.rbegin();it!=snap.sprites.rend();++it){
            auto& part=*it;
            if(leavers.hidden[part.oamIndex])continue;
            if(shade[part.oamIndex])continue;
            if(oval[part.oamIndex]){
                // Behind a wall it is the shadow of somebody who is not to be seen.
                bool seen=false,hidden=false;
                for(int j=0;j<part.boxHeight&&!seen;j++)for(int i=0;i<part.boxWidth;i++){
                    const int x=part.x+i,y=part.y+j;
                    if(!snap.sampleSpritePixel(part,i,j))continue;
                    if(unsigned(x)<240&&unsigned(y)<160){
                        const unsigned tag=host.tags[y*240+x];
                        if(barred(x,y)?host.behindWall(snap,part,x,y):(tag<0xfffe&&(tag&255)==130)){
                            hidden=true;continue;
                        }
                    }
                    seen=true;break;
                }
                if(hidden&&!seen)continue;
                gbaShadows.push_back({left+part.x+part.boxWidth*.5f,top+part.y+part.boxHeight*.5f,
                                      part.boxWidth,part.boxHeight,false});
                continue;
            }
            // Lettering of a panel that slides in or out waits past the edge too; it is not of the field.
            if(!part.priority&&(host.io.u16(0)&0x100))continue;
            if(dialog&&lettering(snap,part))continue;
            for(int j=0;j<part.boxHeight;j++)for(int i=0;i<part.boxWidth;i++){
                int x=part.x+i,y=part.y+j;
                if(unsigned(x)<240&&unsigned(y)<160&&(!barred(x,y)||host.behindWall(snap,part,x,y)))continue;
                int u=x+mx,v=y+my;
                if(unsigned(u)>=unsigned(mw)||unsigned(v)>=unsigned(mh))continue;
                if(Color c=snap.sampleSpritePixel(part,i,j)){
                    const bool wall=repeats[part.oamIndex];     // hides what is behind it and shows as the map
                    overlay.pixel[v*mw+u]=wall?0:c;owner[v*mw+u]=wall?255:uint8_t(part.oamIndex);
                }
            }
        }
        // Static scenery may differ from the live layers: animated tiles, opened
        // doors. Most of it must still agree or this is another scene entirely.
        const int close=tint.on?48:12;
        auto off=[&](Color a,Color b){
            for(int s:{0,8,16})if(std::abs(int(a>>s&255)-int(b>>s&255))>close)return true;
            return false;
        };
        int text=0,known=0,agree=0;
        window.clear();
        readSweep(host,snap);
        if(!dialog&&!sweep.on){
            for(unsigned tag:host.tags)text+=tag<0xfffe&&(tag&255)==128;
            if(text>30000)return reject("menu",text);
            if(closing){text=0;for(int y=0;y<160;y++)if(!closed[y])for(int x=0;x<240;x++)text+=host.tags[y*240+x]<0xfffe&&(host.tags[y*240+x]&255)==128;}
            if(text>40)window.assign(240*160,0);
        }
        std::array<bool,128> front{};
        for(const auto& s:snap.sprites)front[s.oamIndex]=lettering(snap,s);
        std::fill(shadowMask.begin(),shadowMask.end(),0u);
        std::vector<Color> underGlass,mirrored;
        if(stage.hung&&haze.on){
            underGlass.assign(240*160,0);mirrored.assign(overlay.pixel.size(),0);
            for(auto it=snap.sprites.rbegin();it!=snap.sprites.rend();++it)if(!oval[it->oamIndex]&&it->priority>=snap.bg[1].priority)
                for(int j=0;j<it->boxHeight;j++)for(int i=0;i<it->boxWidth;i++){
                    const int x=it->x+i,y=it->y+j;
                    if(unsigned(x)<240&&unsigned(y)<160)if(const Color c=snap.sampleSpritePixel(*it,i,j))underGlass[y*240+x]=c;
                }
        }
        // Whoever stands under a pane of the sweep, in a passing shadow or in smoke is still all there.
        std::vector<std::array<unsigned,2>> underPane;
        const bool smoke=(haze.on||flare.on)&&!stage.hung;
        if(sweep.on||shaded||smoke){
            const auto over=[&](int i){const unsigned t=host.tags[i];return (smoke&&t<0xfffe&&(t&255)==129)||(sweep.on&&sweep.over[i])||(t<0xfffe&&(t&255)<128&&shade[t&255]);};
            underPane.assign(240*160,{0u,255u});
            for(auto it=snap.sprites.rbegin();it!=snap.sprites.rend();++it)if(!oval[it->oamIndex]&&!leavers.hidden[it->oamIndex])
                for(int j=0;j<it->boxHeight;j++)for(int i=0;i<it->boxWidth;i++){
                    const int x=it->x+i,y=it->y+j;
                    if(unsigned(x)<240&&unsigned(y)<160&&over(y*240+x))if(const Color c=snap.sampleSpritePixel(*it,i,j))
                        if(!smoke||!host.behindWall(snap,*it,x,y))underPane[y*240+x]={c,unsigned(it->oamIndex)};
                }
        }
        std::unordered_map<int,Color> beneath;     // what changed on the map under smoke
        // A far view that slides by itself is not where the map has it, and has not changed for that.
        const bool apart=stage.clouds.w||(horizon::find(stage.id).kind&&snap.bg[2].enabled&&snap.bg[3].enabled&&
            (((host.hofs[2]^host.hofs[3])|(host.vofs[2]^host.vofs[3]))&15));
        // A jolt shows lines past the part of the map the game has loaded: nothing at all, up to an edge.
        std::array<bool,160> bareRow{};std::array<bool,240> bareColumn{};
        const auto bare=[&](int x,int y){const unsigned t=host.tags[y*240+x];return t>=0xfffe||(t&255)<=128;};
        const auto dark=[&](unsigned from,int x,int y){     // painted around a stone, see findBacked
            if(!snap.backing[from])return false;
            for(const auto& s:snap.sprites)if(s.oamIndex==int(from))
                return snap.spritePixel(s,x-s.x,y-s.y)&&!snap.sampleSpritePixel(s,x-s.x,y-s.y);
            return false;
        };
        const auto strip=[&](auto& of,int lines,int along,bool upright){
            for(int side=0;side<2;side++)for(int i=0;i<16;i++){
                const int at=side?lines-1-i:i;
                int j=0;while(j<along&&(upright?bare(at,j):bare(j,at)))j++;
                if(j<along)break;
                of[at]=true;
            }
        };
        strip(bareRow,160,240,false);strip(bareColumn,240,160,true);
        for(int y=0;y<160;y++)for(int x=0;x<240;x++){
            if(barred(x,y))continue;
            const unsigned tag=host.tags[y*240+x],from=tag&255;
            if(tag>=0xfffe&&(bareRow[y]||bareColumn[x]))continue;
            const Color c=host.screen.pixel[y*240+x];
            const int o=(y+my)*mw+x+mx;
            if(!window.empty()&&tag<0xfffe&&(from==128||(from<128&&front[from]))){window[y*240+x]=1;continue;}
            if(tag<0xfffe&&from<128&&!shade[from]&&!repeats[from]){
                if(!oval[from]&&!dark(from,x,y)){overlay.pixel[o]=c;owner[o]=uint8_t(from);}
                continue;
            }
            if(from<=128&&tag<0xfffe&&!(from<128&&repeats[from])){
                if(!underPane.empty()&&underPane[y*240+x][0])overlay.pixel[o]=underPane[y*240+x][0],owner[o]=uint8_t(underPane[y*240+x][1]);
                continue;
            }
            if((iris.on||curtain.on)&&tag==0xffff)continue;          // outside the circle
            if((haze.on||flare.on)&&from==129){
                if(smoke&&underPane[y*240+x][0])overlay.pixel[o]=underPane[y*240+x][0],owner[o]=uint8_t(underPane[y*240+x][1]);
                // Who stands before the mirror shows in it, under the glass.
                if(stage.hung&&underGlass[y*240+x])mirrored[o]=underGlass[y*240+x],shadowMask[o]=1;
                // Sparks go out under the smoke too: the layers below it tell.
                if(smoke&&!apart){
                    Color below=0;
                    for(int bg:{2,3})if(!below&&snap.bg[bg].enabled)below=snap.sampleBgPixel(bg,x+host.hofs[bg],y+host.vofs[bg]);
                    if(below&&off(below,tint(stage.original.get(left+x,top+y))))shadowMask[o]=1,beneath[o]=below;
                }
                continue;
            }
            if(sideOn(stage.id)||((glasses.on||noise.on)&&from==129))continue;
            ++known;
            if((from==131&&apart)||!sway.empty()){++agree;continue;}
            const Color plain=stage.original.get(left+x,top+y);
            // Two entries of one color may part at night: either will do.
            auto twin=[&]{
                for(int i=1;i<256&&tint.on;i++)if(stage.usage[i]&&stage.tones[i]==plain&&!off(c,tinted[i]))return true;
                return false;
            };
            if(off(c,tint(plain))&&!twin())shadowMask[o]=1;
            else ++agree;
        }
        readAbove(snap);
        if(known>400&&agree*2<known)return reject("scene",agree*100/known);
        std::vector<Surface> previous;
        if(stage.id==21&&!dialog)actors.swap(previous);
        else actors.clear();
        collect(Big::split,&snap);
        // Large animated areas (water, waterfalls) keep their HD version.
        patch.assign(240*160,0);
        // The map is kept in its own colors and takes on the mood when it is lit. What changes on it does too.
        if(plainBy!=tinted||plainId!=stage.id)plainOf.clear(),plainBy=tinted,plainId=stage.id;
        int searches=12;                        // for one picture: a fade must not stutter
        const auto plainly=[&](Color c){
            if(!tint.on)return c;
            auto [it,fresh]=plainOf.try_emplace(c,c);
            if(!fresh)return it->second;
            int best=25;unsigned used=0;
            for(int i=1;i<256;i++)if(i%16&&stage.tones[i]&&tinted[i]){
                int d=0;for(int s:{0,8,16})d+=std::abs(int(c>>s&255)-int(tinted[i]>>s&255));
                if(d<best||(d==best&&best<25&&stage.usage[i]>used))best=d,used=stage.usage[i],it->second=stage.tones[i];
            }
            // What only such a change wears, the splash of a drop, the mood was not told of. Then it is
            // whatever color turns into this one.
            const auto miss=[&](Color a){int d=0;for(int s:{0,8,16})d+=std::abs(int(c>>s&255)-int(a>>s&255));return d;};
            int least=miss(tint(it->second));
            if(least>24&&tint.table.size()==size_t(tone::cells)&&searches-->0){
                int at=-1;
                for(int i=0;i<tone::cells;i++)if(const int d=miss(tint.table[i]);d<least)least=d,at=i;
                auto wide=[](int v){return Color(v<<3|v>>2);};
                if(at>=0)it->second=0xff000000u|wide(at/tone::side/tone::side)<<16|wide(at/tone::side%tone::side)<<8|wide(at%tone::side);
            }
            return it->second;
        };
        std::fill(overlay.pixel.begin(),overlay.pixel.end(),0u);
        for(int y=0;y<160;y++)for(int x=0;x<240;x++){
            const int i=(y+my)*mw+x+mx;
            Color c=shadowMask[i]?host.screen.pixel[y*240+x]:0;
            if(!c)continue;
            if(const auto it=beneath.find(i);it!=beneath.end())c=it->second;
            const bool glass=c&&!mirrored.empty()&&mirrored[i];
            if(glass)c=mirrored[i];
            overlay.pixel[i]=c&&(glass||!hd2d::isWaterColor(c))?c:0;
            if(overlay.pixel[i])patch[size_t(y)*240+x]=glass?c:plainly(c);
        }
        // As it scrolls, the game can show a wrong sliver along a side for a frame. That is no change of the map.
        for(int side=0;side<2;side++){
            std::array<int,160> run{};int slivers=0;
            for(int y=0;y<160;y++){
                while(run[y]<8&&patch[size_t(y)*240+(side?239-run[y]:run[y])])run[y]++;
                slivers+=run[y]&&run[y]<8;
            }
            if(slivers<24)continue;
            for(int y=0;y<160;y++)if(run[y]<8)for(int i=0;i<run[y];i++)patch[size_t(y)*240+(side?239-i:i)]=0;
        }
        // One more texel all around, as the map has it: the edge of a change lets a thin line of what
        // it covers through, and there both are alike.
        {
            const std::vector<Color> inner=patch;
            for(int y=0;y<160;y++)for(int x=0;x<240;x++){
                if(inner[y*240+x]||barred(x,y))continue;
                bool beside=false;
                for(int v=std::max(0,y-1);v<=std::min(159,y+1)&&!beside;v++)for(int u=std::max(0,x-1);u<=std::min(239,x+1);u++)beside|=inner[v*240+u]!=0;
                if(!beside)continue;
                const Color plain=stage.original.get(left+x,top+y);
                if(plain&&!hd2d::isWaterColor(plain))patch[y*240+x]=plain;
            }
        }
        // The same changes beyond the original's view, told by the palette.
        turned.clear();
        if(!apart&&sway.empty()&&!stage.illustrated){
            std::array<Color,256> live{};
            std::array<bool,256> moved{};
            double all=1,part=0;
            for(int i=1;i<256;i++)if(i%16&&stage.usage[i]&&stage.tones[i]){
                live[i]=gba_scene::expandBgr555(std::uint16_t(host.pal.u16(2*i)));
                moved[i]=off(live[i],tint(stage.tones[i]));
                all+=stage.usage[i];if(moved[i])part+=stage.usage[i];
            }
            if(part<.3*all)for(int i=1;i<256;i++)if(moved[i]&&!hd2d::isWaterColor(live[i])){
                bool twin=false;
                for(int j=1;j<256;j++)twin|=j!=i&&live[j]&&stage.tones[j]==stage.tones[i]&&(!moved[j]||j<i);
                if(!twin)turned.push_back({stage.tones[i],plainly(live[i])});
            }
        }
        // A painted vista slides apart in sheets, so nothing of the flat picture fits it. And the
        // game parks its unused sprites just outside the original screen.
        if(!stage.illustrated)collect(Big::drop);
        else std::erase_if(actors,[&](const Surface& a){
            for(int y=std::max(0,a.top-top);y<std::min(160,a.foot+1-top);y++)
                for(int x=std::max(0,a.left-left);x<std::min(240,a.left+a.art.w-left);x++){
                    const unsigned tag=host.tags[y*240+x];
                    if(tag<0xfffe&&(tag&255)<128&&!barred(x,y))return false;
                }
            return true;
        });
        // Whoever is wholly above the original screen and not on the floor of the room is
        // there for a mirror: the wall hides them.
        if(stage.room)std::erase_if(actors,[&](const Surface& a){
            const int x=a.left+a.art.w/2;
            if(a.foot<=top&&!stage.look.foot.empty())
                return x<0||x>=int(stage.look.foot.size())||a.foot<stage.look.foot[x]+1;
            // A parked sprite can straddle the LCD edge. Keep the whole actor if any of it overlaps the room.
            const auto& h=stage.heights;
            if(!h.w||(a.left<left+240&&a.left+a.art.w>left))return false;
            for(int v=std::max(0,a.top);v<std::min(h.h,a.top+a.art.h);v++)
                for(int u=std::max(0,a.left);u<std::min(h.w,a.left+a.art.w);u++)
                    if(h.solid[size_t(v)*h.w+u]!=2)return false;
            return true;
        });
        for(auto& a:leavers.shown)actors.push_back(std::move(a));
        // Whoever goes out at the front of a room is gone past its last boards. The original screen
        // ended before that; what it does show of them stays.
        if(const auto& h=stage.heights;stage.room&&!stage.illustrated&&h.w&&h.solid.size()==size_t(h.w)*h.h){
            for(auto& a:actors)for(int i=0;i<a.art.w;i++){
                const int x=a.left+i;
                if(x<0||x>=h.w)continue;
                int end=h.h;
                while(end>0&&h.solid[size_t(end-1)*h.w+x]==2)end--;
                for(int j=std::max(0,end-a.top);end&&j<a.art.h;j++){
                    const int u=x-left,v=a.top+j-top;
                    if(unsigned(u)>=240||unsigned(v)>=160||barred(u,v))a.art.put(i,j,0);
                }
            }
            std::erase_if(actors,[](const Surface& a){return std::none_of(a.art.pixel.begin(),a.art.pixel.end(),[](Color c){return c!=0;});});
        }
        if(!tint.flat)readPassing();
        keepVisible(previous);
        return true;
    }
    bool isGbaShadow(const gba_scene::Snapshot& snap,const gba_scene::Sprite& part)const{
        // MOTHER 3's flat gray OAM shadow ovals (pal=0, 4bpp, one neutral dark
        // gray such as #414141). The scene casts its own shadows. Whoever stands
        // in front of some scenery has the shadow in front of it too.
        if(!part.priority||part.palette!=0||part.is8bpp||part.objMode==2)return false;
        if(part.boxHeight>16||part.boxWidth<8||part.boxWidth>64)return false;
        // They brighten with the picture as it fades, and are black long before the land is.
        const int low=tint.level<.98f?0:44,high=108+int(147*tint.flat);
        int opaque=0,r0=-1,g0=-1,b0=-1;
        for(int j=0;j<part.boxHeight;j++)for(int i=0;i<part.boxWidth;i++){
            auto c=snap.sampleSpritePixel(part,i,j);
            if(!c)continue;
            int r=int((c>>16)&255),g=int((c>>8)&255),b=int(c&255);
            if(std::abs(r-g)>6||std::abs(g-b)>6||r<low||r>high)return false;
            if(r0<0){r0=r;g0=g;b0=b;}
            else if(std::abs(r-r0)>4||std::abs(g-g0)>4||std::abs(b-b0)>4)return false;
            ++opaque;
        }
        return opaque>=24&&opaque*4>=part.boxWidth*part.boxHeight;
    }
    bool separate(const FieldFrame& host){
        tint.on=tint.even=mooded=false;tint.flat=tint.gray=0;sway.clear();tint.level=1;haze.on=flare.on=above.on=false;patch.clear();
        if(host.tags.size()==240*160)return separateTagged(host);
        const Image& screen=host.screen;
        // The cabin reveal lifts the minimum of every palette channel in
        // steps. Compare in that palette, then apply the same minimum to
        // the finished landscape. The cartridge artwork stays unchanged.
        fadeFloor=0;
        if(stage.id==21&&!dialog&&left==144&&top==312){
            unsigned low=255;
            for(Color c:screen.pixel){
                low=std::min({low,c&255,(c>>8)&255,(c>>16)&255});
                if(low<=16)break;
            }
            if(low>16)fadeFloor=low;
        }
        auto background=[&](int x,int y){
            Color c=stage.original.get(x,y);
            if(!fadeFloor)return c;
            return 0xff000000u|(std::max(fadeFloor,(c>>16)&255)<<16)|
                   (std::max(fadeFloor,(c>>8)&255)<<8)|std::max(fadeFloor,c&255);
        };
        // The game advances its camera before the port presents the latched frame.
        // Register the background against the presented scanout on moves.
        auto error=[&](int x,int y){
            int cost=0;
            for(int j=dialog?17:3;j<(dialog?111:160);j+=7)for(int i=4;i<240;i+=7)
                cost+=differs(screen.get(i,j),background(x+i,y+j));
            return cost;
        };
        int best=error(left,top),bx=left,by=top;
        if(best>24){
            auto search=[&](int inner,int outer){
                for(int j=-outer;j<=outer;j++)for(int i=-outer;i<=outer;i++){
                    if(std::max(std::abs(i),std::abs(j))<=inner)continue;
                    int score=error(left+i,top+j);
                    if(score<best){best=score;bx=left+i;by=top+j;}
                }
            };
            search(0,3);
            // In fast scripted pans the latched background can trail game
            // memory by 4–5 pixels. Keep the rejection threshold for menus.
            if(std::abs(bx-left)==3||std::abs(by-top)==3||best>100)search(3,6);
            if(best>135)return reject("background",best);
            left=bx;top=by;
        }
        std::fill(overlay.pixel.begin(),overlay.pixel.end(),0u);
        std::fill(shadowMask.begin(),shadowMask.end(),0u);
        gbaShadows.clear();
        makeRoom();
        auto snap=gba_scene::Snapshot::capture({host.io.p,host.io.n},{host.pal.p,host.pal.n},
            {host.video.p,host.video.n},{host.objects.p,host.objects.n},reach);
        // Preserve complete shapes for actors straddling an edge. Parts
        // beyond the LCD still have tile and palette data in object RAM.
        for(auto it=snap.sprites.rbegin();it!=snap.sprites.rend();++it){
            auto& part=*it;
            if(dialog&&part.priority<2)continue;
            if(isGbaShadow(snap,part)){
                bool any=false;
                for(int j=0;j<part.boxHeight;j++)for(int i=0;i<part.boxWidth;i++){
                    if(!snap.sampleSpritePixel(part,i,j))continue;
                    int px=part.x+i+mx,py=part.y+j+my;
                    if(unsigned(px)<unsigned(mw)&&unsigned(py)<unsigned(mh)){
                        shadowMask[py*mw+px]=1;
                        any=true;
                    }
                }
                if(any)gbaShadows.push_back({left+part.x+part.boxWidth*.5f,
                                             top+part.y+part.boxHeight*.5f,
                                             part.boxWidth,part.boxHeight,false});
                continue;
            }
            for(int j=0;j<part.boxHeight;j++)for(int i=0;i<part.boxWidth;i++){
                int x=part.x+i,y=part.y+j;
                auto c=snap.sampleSpritePixel(part,i,j);
                if(c)overlay.put(x+mx,y+my,c);
            }
        }
        int n=0,unowned=0;
        const bool textLayer=!dialog&&(host.io.u16(0)&0x100);
        for(int y=0;y<160;y++)for(int x=0;x<240;x++){
            int i=y*240+x;
            int oi=(y+my)*mw+x+mx;
            auto& c=overlay.pixel[oi];
            if(dialog&&(y<16||y>=124||(y>=111&&x<tabW)))continue;
            // Pure GBA shadow oval pixel not covered by any character pixel: omit it.
            if(shadowMask[oi]&&!c)continue;
            bool changed=differs(screen.pixel[i],background(left+x,top+y));
            if(changed)++n;
            // BG0 turns on a frame before letterboxing. Anything visible on
            // it that no sprite owns is a menu, which stays native.
            if(textLayer&&changed&&!c&&++unowned>40)return reject("menu",unowned);
            c=changed||(c&&!differs(c,screen.pixel[i]))?screen.pixel[i]:0;
            if(n>5600)return reject("changes",n);
        }
        std::vector<Surface> previous;
        if(stage.id==21&&!dialog)actors.swap(previous);
        else actors.clear();
        if(!collect(Big::reject))return false;
        keepVisible(previous);
        return true;
    }
    // Characters keep the game's own pixels and colors. Flat pieces are scenery.
    void addActor(int x0,int y0,int x1,int y1,bool flat){
        Surface s{left+x0-mx,top+y0-my,top+y1-my,top+y0-my,1.f,Image(x1-x0,y1-y0),true};
        for(int i:queue)s.art.put(i%mw-x0,i/mw-y0,flat?atmosphere::grade(overlay.pixel[i],light):overlay.pixel[i]);
        s.noShadow=flat;
        size_t over=0;
        for(int i:queue)over+=owner[i]<128&&ahead[owner[i]];
        s.ahead=over*2>queue.size();
        actors.push_back(std::move(s));
    }
    // Pieces of the map the game lays over it once more as sprites: the wall around a mirror, for one,
    // so that a reflection ends at its frame. They are the wall, not somebody standing there.
    std::array<bool,128> repeats{};
    std::map<std::array<int,3>,bool> repeated;  // by tile and place, for a fade tells nothing
    int repeatsOf=-1;
    void findRepeats(const gba_scene::Snapshot& snap){
        repeats.fill(false);
        if(std::exchange(repeatsOf,stage.id)!=stage.id)repeated.clear();
        if(stage.illustrated||sideOn(stage.id))return;
        for(const auto& s:snap.sprites){
            if(oval[s.oamIndex]||s.objMode==2||s.boxWidth*s.boxHeight<256)continue;
            const std::array<int,3> key{s.tileIndex,left+s.x,top+s.y};
            if(tint.flat>0||tint.level<.98f){
                const auto it=repeated.find(key);
                repeats[s.oamIndex]=it!=repeated.end()&&it->second;
                continue;
            }
            int all=0,other=0;
            const int most=s.boxWidth*s.boxHeight/12;
            for(int j=0;j<s.boxHeight&&other<=most;j++)for(int i=0;i<s.boxWidth;i++){
                const Color c=snap.sampleSpritePixel(s,i,j);
                if(!c)continue;
                const Color d=tint(stage.original.get(left+s.x+i,top+s.y+j));
                ++all;
                for(int b:{0,8,16})if(std::abs(int(c>>b&255)-int(d>>b&255))>32){++other;break;}
            }
            const bool same=all>=128&&other*12<=all;
            repeats[s.oamIndex]=same;
            if(same)repeated[key]=true;else repeated.erase(key);
        }
    }
    // A stone falling into the dark is a square with the dark painted around it. Here the dark
    // is lit and has a rim, so of the square only the stone is drawn.
    std::map<std::array<int,2>,bool> backed;    // by tile and palette, for in a fade the colors tell nothing
    int backedOf=-1;
    void findBacked(gba_scene::Snapshot& snap){
        snap.backing.fill(0);
        if(std::exchange(backedOf,stage.id)!=stage.id)backed.clear();
        if(stage.illustrated||sideOn(stage.id))return;
        const auto same=[](Color a,Color b){
            for(int c:{0,8,16})if(std::abs(int(a>>c&255)-int(b>>c&255))>8)return false;
            return true;
        };
        for(const auto& s:snap.sprites){
            if(oval[s.oamIndex]||repeats[s.oamIndex]||s.objMode||s.affine||s.boxWidth<16||s.boxHeight<16)continue;
            const Color edge=snap.spritePixel(s,0,s.boxHeight-1);
            if(!edge||snap.spritePixel(s,s.boxWidth-1,s.boxHeight-1)!=edge||(edge>>16&255)>48||(edge>>8&255)>48||(edge&255)>48)continue;
            const std::array<int,2> key{s.tileIndex,s.palette};
            const auto known=backed.find(key);
            if(known!=backed.end()){if(known->second)snap.backing[s.oamIndex]=edge;continue;}
            if(tint.flat>0||tint.level<.98f)continue;
            // Nobody's feet fill the lowest row from side to side.
            bool full=true;
            int on=0;
            for(int i=0;i<s.boxWidth&&full;i++)full=snap.spritePixel(s,i,s.boxHeight-1)==edge;
            for(int j=s.boxHeight*3/4;j<s.boxHeight&&full;j++)full=snap.spritePixel(s,0,j)==edge&&snap.spritePixel(s,s.boxWidth-1,j)==edge;
            for(int i=0;i<s.boxWidth&&full;i++)on+=same(edge,tint(stage.original.get(left+s.x+i,top+s.y+s.boxHeight-1)));
            if(full&&on*2>s.boxWidth)backed[key]=true,snap.backing[s.oamIndex]=edge;
        }
    }
    // The shadow of something large passing overhead: one flat dark gray oval. The game blinks it
    // to make it see-through; here it is a shadow on the ground.
    struct Shade {float x=0,y=0,w=0,h=0;int missing=99;} passing;
    bool isShade(const gba_scene::Snapshot& snap,const gba_scene::Sprite& s){
        if(s.boxWidth<32||s.is8bpp||s.objMode==2)return false;
        int all=0,x0=999,y0=999,x1=-1,y1=-1;
        Color one=0;
        for(int j=0;j<s.boxHeight;j++)for(int i=0;i<s.boxWidth;i++){
            const Color c=snap.sampleSpritePixel(s,i,j);
            if(!c)continue;
            const int r=c>>16&255,g=c>>8&255,b=c&255;
            if((one&&c!=one)||std::abs(r-g)>8||std::abs(g-b)>8||r<44||r>108)return false;
            one=c;++all;
            x0=std::min(x0,i);y0=std::min(y0,j);x1=std::max(x1,i+1);y1=std::max(y1,j+1);
        }
        const int w=x1-x0,h=y1-y0;
        if(w<24||h<8||w<h||all*10<w*h*7||all*20>w*h*17)return false;        // round, not a slab
        passing={left+s.x+(x0+x1)*.5f,top+s.y+(y0+y1)*.5f,w*.5f,h*.5f,-1};
        return true;
    }
    void readPassing(){
        ++passing.missing;
        std::erase_if(actors,[&](const Surface& a){
            if(a.art.w<24||a.art.h<8||a.art.w<a.art.h||a.art.w>80)return false;
            int all=0;
            for(Color c:a.art.pixel){
                if(!c)continue;
                const int r=c>>16&255,g=c>>8&255,b=c&255;
                if(std::abs(r-g)>8||std::abs(g-b)>8||r<44||r>108)return false;
                ++all;
            }
            if(all*2<int(a.art.pixel.size()))return false;
            passing={a.left+a.art.w*.5f,a.top+a.art.h*.5f,a.art.w*.5f,a.art.h*.5f,0};
            return true;
        });
        if(passing.missing>3)passing.w=0;
    }
    void keepVisible(std::vector<Surface>& previous){
        // The GBA culls farm animals and Alec at the 240x160 LCD edge.
        // Hold their last visible pose only until the game draws them again.
        for(auto& old:previous){
            int x=old.left+old.art.w/2;
            if(old.foot<415||old.foot>510||x<120||x>410)continue;
            if(old.foot>top+2&&old.foot<top+160&&x>=left&&x<left+240)continue;
            bool seen=std::any_of(actors.begin(),actors.end(),[&](const Surface& a){
                // Touching sprites can merge into one larger component.
                int dx=std::min(a.left+a.art.w,old.left+old.art.w)-std::max(a.left,old.left);
                int dy=std::min(a.foot,old.foot)-std::max(a.top,old.top);
                return dx*2>=std::min(a.art.w,old.art.w)&&dy*2>=std::min(a.art.h,old.art.h);
            });
            if(!seen)actors.push_back(std::move(old));
        }
        std::sort(actors.begin(),actors.end(),[](const auto& a,const auto& b){return a.foot<b.foot;});
    }
    // The camera projects anchors, never the interior pixels of artwork.
    // Terrain recedes in depth. All sprites use a single integral scale.
    float tilt=.81f,focal=1380.f;
    int unit()const{return int(zoom)/res;}
    struct SkySlot {
        bool ready=false;
        Image panorama,valleyImg;
        std::vector<int> shore;
    };
    std::array<SkySlot,3> skySlots;
    Image panorama,valleyImg;
    std::vector<int> shore;
    int skyLight=-1;
    float skyTime=0.f;
    struct Line {float x,y,scale;};
    int fieldLeft()const{
        int x=int(std::round((cx-lean*74.f)*zoom))-width/2;
        return std::clamp(x,0,std::max(0,stage.ground.w*int(zoom)-width));
    }
    int fieldTop()const{
        int y=int(std::round(cy*ridge::Relief::tilt*zoom))-height/2;
        if(stage.id==14)y=std::max(0,y-int(std::round(96*(1.f-ridge::Relief::tilt)*zoom)));
        float last=stage.ground.h*ridge::Relief::tilt-96*(1.f-ridge::Relief::tilt);
        return std::min(y,int(last*zoom)-height);
    }
    struct Scanline {float left,z,step;};
    Scanline groundLine(int py)const{
        const bool flatRoom=stage.room&&(stage.id==141||stage.id==103);
        const float effTilt=stage.room?(flatRoom?1.f:.89f):tilt;
        const float effFocal=stage.room?(flatRoom?1380.f:1950.f):focal;
        float dy=py+.5f-height*.5f;
        float dz=flatRoom?dy/zoom:dy/(zoom*effTilt+.72f*dy/effFocal);
        float step=flatRoom?1.f/zoom:(1-.72f*dz/effFocal)/zoom;
        return {cx-(stage.room?0:lean*dz)+(.5f-width*.5f)*step,cy+dz,step};
    }
    // At wide zoom a far corner can cross the map boundary even when the
    // centre is well inside. Keep the whole visible trapezoid over the field.
    void fitField(){
        auto topRow=groundLine(0),bottomRow=groundLine(height-1);
        float lo=std::min(topRow.left,bottomRow.left);
        float hi=std::max(topRow.left+(width-1)*topRow.step,bottomRow.left+(width-1)*bottomRow.step);
        if(hi-lo<stage.ground.w-1)cx+=std::clamp(0.f,-lo,stage.ground.w-1-hi);
        if(bottomRow.z-topRow.z<stage.ground.h-1)cy+=std::clamp(0.f,-topRow.z,stage.ground.h-1-bottomRow.z);
    }
    Line project(float x,float z)const{
        float dz=z-cy;
        if(stage.illustrated)return {width*.5f+(x-cx)*zoom,height*.5f+dz*zoom,zoom};
        if(stage.room){
            if(stage.id==141||stage.id==103)return {width*.5f+(x-cx)*zoom,height*.5f+dz*zoom,zoom};
            constexpr float roomTilt=.89f,roomFocal=1950.f;
            float k=zoom/(1.f-.72f*dz/roomFocal);
            return {width*.5f+(x-cx)*k,height*.5f+roomTilt*dz*k,k};
        }
        if(stage.relief.w){
            float y=stage.relief.level(int(x),int(z));
            return {x*zoom-fieldLeft(),std::round(y*zoom)-fieldTop(),zoom};
        }
        float k=zoom/(1.f-.72f*dz/focal);
        return {width*.5f+(x-cx+lean*dz)*k,height*.5f+tilt*dz*k,k};
    }
    void prepareSky(){
        if(skyLight==light)return;
        const int slot=std::clamp(light,0,2);
        auto& s=skySlots[slot];
        if(!s.ready){
            s.panorama=ridge::landscape(slot);
            s.valleyImg=ridge::valley(slot);
            s.shore.resize(s.panorama.w);
            for(int u=0;u<s.panorama.w;u++)
                s.shore[u]=int(14*std::sin(.018f*u)+7*std::sin(.036f*u));
            s.ready=true;
        }
        panorama=s.panorama;
        valleyImg=s.valleyImg;
        shore=s.shore;
        skyLight=light;
    }
    Color blendSeam(Color c,int x,int y,float sx,float z,float step,Color wall)const{
        auto mix=[&](Color a,int u,int v,float edge,float size){
            // edge: signed distance to the nearest seam, size: pixel footprint
            float t=.5f-std::abs(edge)/size;
            if(t<=0)return a;
            Color b=stage.ground.get(u,v);
            return b&&!(stage.room&&b==wall)?hd2d::mixRgb(a,b,int(t*256)):a;
        };
        float fx=sx-x,fy=z-y;
        c=mix(c,fx<.5f?x-1:x+1,y,fx<.5f?fx:1-fx,step);
        return mix(c,x,fy<.5f?y-1:y+1,fy<.5f?fy:1-fy,step/(stage.room?.89f:tilt));
    }
    void floor(){
        int horizon=0,skyOffset=0,valleyOffset=0;
        const bool highland=stage.relief.w!=0;
        const int ox=fieldLeft(),oy=fieldTop();
        if(highland){
            prepareSky();
            stage.relief.prepare(int(zoom));
            horizon=int((stage.id==14?project(520,132):project(264,324)).y);
            skyOffset=(panorama.w-width/res)/2+int((cx-264)*.35f-lean*26);
            valleyOffset=(valleyImg.w-width/res)/2+int((cx-264)*.45f-lean*52);
        }
        const Color wall=tint(atmosphere::grade(0xff202020,light));
        const Color bare=atmosphere::grade(0xff202020,light);
        Color haze=light==1?0xffffd69cu:(light==2?0xff283e68u:0xffceeaf6u);
        int hazeMax=light==2?46:(light==1?35:30);
        std::once_flag skyPrepared;
        auto sampleSky=[&](int px,int py){
            std::call_once(skyPrepared,[&]{skyLayer.prepare(width,height,light,skyTime,cx);});
            return skyLayer.sample(px,py);
        };
        parallel::rows(height,[&](int from,int to){for(int py=from;py<to;py++){
            auto [sx,z,step]=groundLine(py);
            int sy=int(std::floor(z));
            if(stage.id==21 && py<=horizon-64*zoom && skyOffset>=0 && skyOffset+width/res<=panorama.w){
                int row=std::clamp(352+(py-horizon)/res,0,panorama.h-1);
                const Color* src=&panorama.pixel[row*panorama.w+skyOffset];
                for(int px=0;px<width;px++)frame.pixel[py*width+px]=src[px/res];
                continue;
            }
            int sun=stage.room?0:std::max(0,int(hazeMax-py/res*.21f));
            if(highland){step=1.f/zoom;sx=(ox+.5f)*step;}
            for(int px=0;px<width;px++,sx+=step){
                int x=int(std::floor(sx));
                if(highland)sy=stage.relief.source(x,py+oy);
                Color c=stage.ground.get(x,sy);
                // Blend across texel seams by the exact share of this output
                // pixel on each side. Texels stay flat, edges stop crawling.
                if(c&&!highland&&stage.id!=103&&stage.id!=141&&!(stage.room&&c==bare))c=blendSeam(c,x,sy,sx,z,step,bare);
                if(c)c=tint(c);
                if(!c||(stage.room&&c==wall)){
                    if(highland&&!valleyImg.pixel.empty()){
                        int vx=std::clamp(px/res+valleyOffset,0,valleyImg.w-1);
                        int vy=std::clamp(int((py-horizon)/res+48+(cy-385.f)*.12f),0,valleyImg.h-1);
                        c=valleyImg.get(vx,vy);
                        if(py<horizon+22*res){
                            int u=std::clamp(px/res+skyOffset,0,panorama.w-1);
                            Color mountain=panorama.get(u,std::clamp(352+(py-horizon)/res,0,panorama.h-1));
                            int bank=shore[u];
                            c=ridge::blend(mountain,c,std::clamp((float(py-horizon)/res+32-bank)/36.f,0.f,1.f));
                        }
                    }else if(!stage.room){
                        // Keep sky out of the southern border of short fields.
                        if(sy>=stage.ground.h)c=stage.ground.get(std::clamp(x,0,stage.ground.w-1),stage.ground.h-1);
                        else if(stage.id==873&&(x<0||x>=stage.ground.w))c=0xff41c5f6u;
                        else if(sy>=0&&(x<0||x>=stage.ground.w)&&
                            (stage.ground.w<=256||stage.id==893)){
                            const int ex=x<0?0:stage.ground.w-1;
                            c=stage.ground.get(ex,sy);
                            if(!c)c=sampleSky(px,py);
                            else if(sun)c=Stage::mix(c,haze,sun);
                        }else c=sampleSky(px,py);
                    }else{
                        int dx=(px-width/2)/res,v=(py-height/2)/res;
                        c=surround(dx,v);
                        int edge=stage.id==141?192:((x>=240&&x<288)?224:192);
                        if((stage.id==103||stage.id==141)&&x>=160&&x<368&&sy>=edge&&sy<edge+10){
                            auto grain=material::seed(x/9,sy/4)%7;
                            int band=sy-edge;
                            c=atmosphere::grade(material::add(0xff482331,grain-band*3,5-band*2,2-band*2),light);
                            if(band==0)c=atmosphere::grade(0xffc5814c,light);
                            if(band==1||band==6||band==9)c=atmosphere::grade(0xff231827,light);
                        }
                    }
                }else if(sun)c=Stage::mix(c,haze,sun);
                frame.pixel[py*width+px]=c;
            }
        }});
    }
    Line cabinPoint(float x,float y)const{
        auto p=project(280,450);
        return {p.x+(x-280)*zoom,p.y+(y-450)*zoom,zoom};
    }
    Line anchor(const Surface& s)const{
        float x=s.left+.5f*s.art.w;
        if(stage.id==14&&s.actor&&s.foot>=214&&s.foot<=313&&x>=222&&x<=434){
            // Keep touching and separated poses on one pixel grid, including
            // the frame where the two actors first make contact.
            auto p=project(328,268);
            auto ground=project(x,s.foot);
            float t=std::clamp((s.foot-296)/17.f,0.f,1.f);
            return {ground.x,(p.y+(s.foot-268)*zoom)*(1-t)+ground.y*t,zoom};
        }
        // The entire porch and its steps form one mesh. Objects standing
        // on it share its local origin until they step onto the lawn.
        if(stage.id==21&&s.actor&&s.foot>=392&&s.foot<450&&x>=211&&x<349){
            auto origin=cabinPoint(x,s.foot);
            float blend=std::clamp((s.foot-440)/10.f,0.f,1.f);
            auto ground=project(x,s.foot);
            return {origin.x*(1-blend)+ground.x*blend,origin.y*(1-blend)+ground.y*blend,zoom};
        }
        return project(x,s.foot);
    }
    void paint(const Surface& s){
        auto pos=anchor(s);
        int k=int(zoom);
        int x0=int(std::lround(pos.x-s.art.w*k*.5f));
        int y0=int(std::lround(pos.y))-s.art.h*k;
        if(x0+s.art.w*k<=0||y0+s.art.h*k<=0||x0>=width||y0>=height)return;
        const Image& art=s.actor?sprites32.get(s.art):s.art;
        for(int j=0;j<s.art.h;j++)for(int i=0;i<s.art.w;i++){
            auto c=art.pixel[j*art.w+i];
            if(!c)continue;
            int x=x0+i*k,y=y0+j*k;
            int lo=std::max(0,x),hi=std::min(width,x+k);
            if(lo>=hi)continue;
            for(int row=std::max(0,y);row<std::min(height,y+k);row++)
                std::fill_n(&frame.pixel[row*width+lo],hi-lo,c);
        }
    }
    bool canShadeScreen(int px,int py)const{
        if(unsigned(px)>=unsigned(width)||unsigned(py)>=unsigned(height))return false;
        if(stage.relief.w){
            int x=int(std::floor((fieldLeft()+px+.5f)/zoom));
            int y=stage.relief.source(x,py+fieldTop());
            return stage.ground.get(x,y)!=0u;
        }
        if(!stage.room){
            auto line=groundLine(py);
            int sx=int(std::floor(line.left+px*line.step));
            int sy=int(std::floor(line.z));
            if(stage.id==65&&sy<304)return false;
            Color g=stage.ground.get(sx,sy);
            if(stage.id==49&&g){
                int r=(g>>16)&255,gg=(g>>8)&255,b=g&255;
                if((b>=220&&gg>=215&&r>=120&&b>=r+40)||(sy<410&&r>=220&&gg>=230&&b>=235))return false;
            }
            return g!=0u;
        }
        return true;
    }
    void footSpan(const Image& art,float& minX,float& maxX)const{
        int lo=art.w,hi=-1;
        for(int j=std::max(0,art.h-3);j<art.h;j++)for(int i=0;i<art.w;i++){
            if(art.pixel[j*art.w+i]){lo=std::min(lo,i);hi=std::max(hi,i);}
        }
        if(hi<lo){minX=-art.w*.25f;maxX=art.w*.25f;return;}
        minX=lo-art.w*.5f;
        maxX=hi+1-art.w*.5f;
    }
    void contact(const Surface& actor){
        if(actor.noShadow||actor.art.h<14||actor.art.w<8)return;
        if(stage.id==141&&actor.foot<95)return;
        // Match airborne actors (e.g. leaping Drago) to their true GBA shadow spot
        // beneath them so the silhouette shadow lands cleanly on the ground.
        float liftPx=0.f;
        float shadowWorldY=float(actor.foot);
        const float actorCX=actor.left+actor.art.w*.5f;
        int bestIdx=-1;
        float bestDist=1e9f;
        for(size_t i=0;i<gbaShadows.size();++i){
            const auto& sh=gbaShadows[i];
            if(sh.used)continue;
            float dy=sh.cy-actor.foot;
            float dx=std::abs(sh.cx-actorCX);
            if(dy>-4.f&&dy<=36.f&&dx<=std::max(14.f,actor.art.w*.45f)){
                float d=dx+std::abs(dy)*.6f;
                if(d<bestDist){bestDist=d;bestIdx=int(i);}
            }
        }
        if(bestIdx>=0){
            gbaShadows[bestIdx].used=true;
            float dy=gbaShadows[bestIdx].cy-actor.foot;
            if(dy>3.5f){
                liftPx=dy;
                shadowWorldY=gbaShadows[bestIdx].cy;
            }
        }
        Surface groundRef{actor.left,actor.top,int(std::lround(shadowWorldY)),actor.eave,actor.pitch,Image{},true};
        auto center=anchor(groundRef);
        center.x=anchor(actor).x;
        center.y-=zoom;
        if(!stage.room){
            assets3d::castShadowMasked(frame,actor.art,center.x,center.y,int(zoom),light,false,false,liftPx,
                                       [&](int px,int py){return canShadeScreen(px,py);});
            // Tight sole contact crease only when grounded (no giant double oval!).
            if(liftPx<2.f){
                float loX=0,hiX=0;
                footSpan(actor.art,loX,hiX);
                float cxFoot=center.x+(loX+hiX)*.5f*center.scale;
                int w=std::max(3,int(std::ceil((hiX-loX)*.55f*center.scale)));
                int h=std::max(1,int(std::round(center.scale*.65f)));
                for(int y=-h;y<=h;y++)for(int x=-w;x<=w;x++){
                    int px=x+int(std::lround(cxFoot)),py=y+int(std::lround(center.y));
                    float d=float(x*x)/(w*w)+float(y*y)/(h*h);
                    if(d<1.f&&canShadeScreen(px,py))
                        frame.put(px,py,Stage::tint(frame.get(px,py),256-int(42*(1-d))));
                }
            }
            return;
        }
        // Indoors: one crisp soft contact oval fitted to actual foot width.
        float loX=0,hiX=0;
        footSpan(actor.art,loX,hiX);
        float cxFoot=center.x+(loX+hiX)*.5f*center.scale;
        int w=std::max(4,int(std::ceil((hiX-loX)*.65f*center.scale)));
        int h=std::max(2,int(std::round(w*.34f)));
        for(int y=-h;y<=h;y++)for(int x=-w;x<=w;x++){
            int px=x+int(std::lround(cxFoot)),py=y+int(std::lround(center.y));
            float d=float(x*x)/(w*w)+float(y*y)/(h*h);
            if(d<1.f)frame.put(px,py,Stage::tint(frame.get(px,py),256-int(68*(1-d))));
        }
    }
    void restoreCliff(){
        // The eastern ledge is in front of one cactus. Restore the exact
        // boundary from the original foreground after projecting the plant.
        auto p=project(496,718);
        if(p.y<0||p.y>height+zoom*32)return;
        const int ox=fieldLeft(),oy=fieldTop();
        for(int y=std::max(0,int(p.y)-32*int(zoom)-1);y<std::min(height,int(p.y)+1);y++){
            for(int x=std::max(0,int(p.x)-18*int(zoom));x<std::min(width,int(p.x)+18*int(zoom));x++){
                int u=(x+ox)/int(zoom),v=stage.relief.source(u,y+oy);
                if(v>=662&&v<742&&u>=stage.cliffEdge[v-662])frame.put(x,y,stage.ground.get(u,v));
            }
        }
    }
    void interiorDetails(const Image& lcd){
        // These objects contain animation or parts of an actor composited
        // between furniture layers. Preserve the game's final priority.
        auto copy=[&](int x0,int y0,int x1,int y1){
            for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++){
                int u=x-left,v=y-top;
                if(u<0||u>=240||v<0||v>=160)continue;
                if(dialog&&(v<16||v>=124||(v>=111&&u<tabW)))continue;
                auto c=atmosphere::grade(lcd.get(u,v),light);
                auto point=project(x,y);
                for(int j=0;j<int(zoom);j++)for(int i=0;i<int(zoom);i++)
                    frame.put(int(std::lround(point.x))+i,int(std::lround(point.y))+j,c);
            }
        };
        if(stage.id==141)copy(264,56,280,82);
        if(stage.id==103){
            copy(177,131,193,157);
            copy(255,131,271,157);
        }
    }
    void sun(float time){
        if(!(stage.id==141||stage.id==103||stage.id==21))return;
        auto origin=stage.room?project(stage.id==141?204:205,50):project(150,275);
        if(light||stage.room){
            float sway=std::sin(time*.38f)*2.f;
            const bool moon=light==2;
            const Color beamColor=moon?0xffa8ccf4u:0xffffe3a0u;
            const int baseAlpha=!light?23:moon?(stage.room?22:13):(stage.room?38:27);
            for(int y=0;y<height;y++){
                int v=int((y-origin.y)/zoom);
                if(v<0||v>200||(stage.room&&v>=142))continue;
                float center=origin.x+(.48f*v+sway)*zoom;
                int spread=int(zoom*(stage.room?36:72));
                for(int x=std::max(0,int(center)-spread);x<std::min(width,int(center)+spread);x++){
                    auto &c=frame.pixel[y*width+x];
                    float u=(x-center)/spread;
                    float strength=(1.f-u*u)*(1.f-u*u)*(1.f-v*(stage.room?1.f/142:.0046f));
                    if(u>-.27f&&u<-.19f)strength*=.45f;
                    if(u>.1f&&u<.44f)strength*=.72f;
                    int a=int(baseAlpha*strength);
                    if(a>0)c=Stage::mix(c,beamColor,a);
                }
            }
        }
        if(stage.room)lighting::beamDust(frame,light,time,origin.x,origin.y,zoom,res);
    }
    void finish(float time){
        if(!stage.room){
            atmosphere::motes(width/res,height/res,time,cx*zoom/res,cy*zoom*tilt/res,light,
                [&](int x,int y,unsigned c){
                    for(int j=y*res;j<(y+1)*res;j++)for(int i=x*res;i<(x+1)*res;i++)
                        frame.put(i,j,Stage::mix(frame.get(i,j),tint(0xff000000u|c),158));
                });
            hd2d::bokehOrbs(frame,light,time,cx,cy,res);
        }
        hd2d::applyBloom(frame,light,bloomBuf,res);
        const float invW=960.f/float(std::max(1,width));
        const float invH=540.f/float(std::max(1,height));
        parallel::rows(height,[&](int from,int to){for(int y=from;y<to;y++){
            const float dy=(y-height/2)*invH;
            for(int x=0;x<width;x++){
                const float dx=(x-width/2)*invW;
                const int shade=std::clamp(int((dx*dx+dy*dy*2.f-132000.f)/7300.f),0,80);
                auto &p=frame.pixel[y*width+x];
                if(shade)p=Stage::tint(p,256-shade);
            }
        }});
        if(fadeFloor){
            for(auto &p:frame.pixel){
                p=0xff000000u|(std::max(fadeFloor,(p>>16)&255)<<16)|
                              (std::max(fadeFloor,(p>>8)&255)<<8)|
                              std::max(fadeFloor,p&255);
            }
        }
    }
    bool render(const Cartridge& cart,const FieldFrame& host,float time){
        const auto& mem=host.ram;
        why="";whyValue=0;
        int id=mem.u16(0xc3ac);
        if(!enabled||!id||id>1000||!host.io.p||mem.u32(0x9c88)!=0x2009c8c)return false;
        unsigned display=host.io.u16(0);
        if(!showsField(host))return reject("display",display);
        if(id==232)return reject("page",0);  // letters on black, not a place
        const bool circle=circled(host);
        const bool layer=host.tags.size()==240*160;
        bool hasPanel=!circle&&storyBox(host.screen);
        // Between two messages it stands empty for a moment.
        const bool spoken=hasPanel;
        if(!hasPanel&&!circle&&layer&&spokeIn==id&&time>=spokeAt&&time-spokeAt<3.5f/60)
            hasPanel=std::all_of(host.screen.pixel.begin()+124*240,host.screen.pixel.end(),[](Color c){return c==0xff000000;});
        // A picture that has almost faded to black has no panel.
        if(hasPanel&&layer)for(int x=0;x<240;x+=3)for(int y:{1,125}){
            const unsigned t=host.tags[y*240+x];
            if(t>=0xfffe||(t&255)!=128)hasPanel=false;
        }
        if(spoken&&hasPanel)spokeAt=time,spokeIn=id;
        // A flash brightens the bars as well, so then they are told by their layer.
        const Color edge=host.screen.get(0,0),low=host.screen.get(0,159);   // it can change halfway down
        bool bars=true;
        for(int x=0;x<240;x+=3)for(int y:{0,159})
            if(host.screen.get(x,y)!=(y?low:edge)||(((edge|low)!=0xff000000)&&(!layer||host.tags[y*240+x]>=0xfffe||(host.tags[y*240+x]&255)!=128)))bars=false;
        // Letterboxing slides for several frames on either side of a
        // conversation. Keep the same 3D room while the panel opens.
        // Outside a circle everything is black: only the bars' own layer tells of them.
        if(circle&&layer){
            int bar=0,open=0;
            // The rows they cover, for a small circle does not reach the edge of the screen.
            for(int x=0;x<240;x+=3)for(int y=0;y<160;y+=y==15?109:1){const unsigned t=host.tags[y*240+x];bar+=t<0xfffe&&(t&255)==128;open+=t!=0xffff;}
            // As a scene opens there is nothing to tell by, and no conversation yet.
            if(open)irisBars=bar*2>open;
            else if(!iris.on)irisBars=dialog&&std::count_if(host.tags.begin(),host.tags.end(),[](unsigned t){return t!=0xffff;})>9000;
            bars=irisBars;
        }
        dialog=bars||hasPanel;
        // A finished fade also has black edges. It must stay black.
        if(dialog&&std::all_of(host.screen.pixel.begin()+16*240,host.screen.pixel.begin()+111*240,
                               [](Color c){return c==0xff000000;}))return reject("black",0);
        unsigned control=mem.get(0x5c24),middle=mem.u32(0x5c60)?mem.get(0x5c20):0;
        int columns=16*(std::max(control&7,middle&7)+1),rows=16*(std::max(control>>3&7,middle>>3&7)+1);
        left=int16_t(mem.u16(0x1004));top=int16_t(mem.u16(0x1006));
        if(!sideOn(id)&&(left<0||top<0||left+240>columns*16||top+160>rows*16))return reject("camera",left);
        if(stage.id!=id||stage.lighting!=light){
            actors.clear();
            try{
                auto map=cart.field(id);
                if(map.rows!=rows||map.columns!=columns)return false;
                stage.build(id,std::move(map),light);
            }catch(const std::logic_error&){stage=Stage{};return false;}
             catch(const std::runtime_error&){stage=Stage{};return false;}
        }
        if(stage.original.w!=columns*16+2*stage.margin||stage.original.h!=rows*16)return false;
        left+=stage.margin;
        readIris(host);readCurtain(host);
        if(const int g=stage.room?stage.look.groups.at(left,top):0;g||!stage.room||stage.look.groups.box.empty())roomGroup=g;
        if(!separate(host))return false;
        panel=hasPanel;now=time;turn++;
        creep.frame(host.vofs[0]);
        track();
        pending=lazy&&solid&&follows&&!stage.illustrated;
        if(!pending)draw(host);
        return true;
    }
    unsigned turn=0;                    // counts the frames; whatever is drawn in between belongs to the same one
    bool lazy=false,pending=false;      // above 60 Hz the full frame itself is seldom shown: draw() it then
    float now=0;                        // the time of the frame, whatever moment is drawn
    // Where the camera and everybody is, `back` of a frame before this one, in whole output pixels: the art
    // stays as hard as ever. Who keeps pace with the camera keeps the place on the screen.
    void pose(float back){
        const float k=std::max(1.f,zoom);
        const auto whole=[&](float v){return std::round(v*k)/k;};
        for(int n=0;n<2;n++)drift[n]=whole(fine[n]-back*(pan[n]+finePan[n]));
        const std::array<float,2> mist{whole(-back*hazePan[0]),whole(-back*hazePan[1])};
        if(!stage.hung)haze.dx=hazeKept[0]?0:mist[0]-drift[0],haze.dy=hazeKept[1]?0:mist[1]-drift[1];
        cloudDx=whole(cloudFine[0]-back*(cloudPan[0]+pan[0]+cloudStep[0]))-drift[0];
        cloudDy=whole(cloudFine[1]-back*(cloudPan[1]+pan[1]+cloudStep[1]))-drift[1];
        for(auto& a:actors)a.dx=a.kept[0]?drift[0]:whole(-back*a.vx),a.dy=a.kept[1]?drift[1]:whole(-back*a.vy);
    }
    void rest(){
        drift={0,0};haze.dx=haze.dy=cloudDx=cloudDy=0;
        for(auto& a:actors)a.dx=a.dy=0;
    }
    void draw(const FieldFrame& host){
        pending=false;
        const bool slid=follows||fine[0]>0||fine[1]>0;
        if(slid)pose(0);
        drawField(now);
        if(slid)rest();
        if(stage.room&&!solid)interiorDetails(host.screen);
        drawSweep();
        drawIris();drawCurtain();
        if(shot.soften)shot.soften(frame);
        if(dialog&&panel&&shot.words)textPanel(host);
        if(!window.empty()&&shot.words)windows(host);else risen=false;
    }
    // Smooth motion: where everything stood one frame earlier.
    struct Moment {int id=-1,left=0,top=0,hazeX=0,hazeY=0,clouds=0,fall=0;double time=0;struct Who{int left,foot,w,h;std::array<bool,2> kept;};std::vector<Who> who;std::array<float,2> fine{},cloudFine{};};
    Moment before;
    std::array<int,2> cloudPan{};
    std::array<int,2> pan{},hazePan{};  // the camera's and the haze's last step
    std::array<float,2> finePan{},cloudStep{};   // and the part of a texel in it
    std::array<bool,2> hazeKept{};      // the haze lies on the land and goes with it
    float moment=1;                     // the part of the way from the last frame to this one
    float spokeAt=-9;int spokeIn=-1;    // when somebody last said something, and where
    bool panel=false,follows=false;     // follows: this frame came right after the one before
    // A long talk under a still camera is a story scene: the view creeps nearer after a
    // while, and lets go at once when the talk ends or the game moves its own camera.
    struct Near {float was=0,now=0,since=0,heard=-9;} nearness;
    void listen(){
        auto& n=nearness;n.was=n.now;
        if(!follows){
            // Between pages the picture may skip a frame; another place starts afresh.
            if(before.id!=stage.id||now<before.time||now-before.time>.5)n={0,0,now,-9};
            return;
        }
        if(shot.on)return;
        const float dt=float(now-before.time);
        if(dialog)n.heard=now;
        const bool still=!pan[0]&&!pan[1]&&!finePan[0]&&!finePan[1];
        if(now-n.heard>.6f||!still)n.since=now;
        n.now=std::clamp(n.now+(lively&&now-n.since>7?dt/9:-dt/.9f),0.f,1.f);
    }
    void track(){
        // More than this in one frame is a cut, not a movement.
        auto step=[](int now,int was){const int d=now-was;return std::abs(d)<=8?d:0;};
        follows=before.id==stage.id&&now>before.time&&now-before.time<.025;
        pan=hazePan={0,0};cloudPan={0,0};finePan=cloudStep={0,0};
        if(follows)pan={step(left,before.left),step(top,before.top)},hazePan={step(haze.x,before.hazeX),step(haze.y,before.hazeY)},
            cloudPan={step(cloudRel,before.clouds),step(cloudDown,before.fall)};
        else hazeKept={false,false};
        // A cut is none of the parts either.
        const bool jumps=!follows||std::abs(left-before.left)>8||std::abs(top-before.top)>8;
        for(int n=0;n<2;n++){
            if(!jumps)finePan[n]=fine[n]-before.fine[n],cloudStep[n]=cloudFine[n]-before.cloudFine[n];
            if(pan[n])hazeKept[n]=hazePan[n]==pan[n];
        }
        for(auto& a:actors){
            a.vx=a.vy=0;a.kept={false,false};
            const Moment::Who* best=nullptr;int cost=20;
            if(follows)for(const auto& b:before.who){
                const int dx=2*a.left+a.art.w-2*b.left-b.w,dy=a.foot-b.foot,c=std::abs(dx)/2+std::abs(dy)+(std::abs(a.art.w-b.w)+std::abs(a.art.h-b.h))/2;
                if(std::abs(dx)<=16&&std::abs(dy)<=8&&c<cost)cost=c,best=&b;
            }
            if(!best)continue;
            // A new pose changes the outline. Whoever keeps pace with the camera or
            // stands still by either edge does just that.
            const int l=a.left-best->left,r=l+a.art.w-best->w;
            a.vx=l==pan[0]||r==pan[0]?pan[0]:!l||!r?0:std::abs(l)<std::abs(r)?l:r;
            a.vy=a.foot-best->foot;
            // Between two whole steps of the camera nobody can tell: it is as it was at the last one.
            for(int n:{0,1}){const int v=n?a.vy:a.vx;a.kept[n]=pan[n]?v==pan[n]:!v&&best->kept[n];}
        }
        listen();
        before={stage.id,left,top,haze.x,haze.y,cloudRel,cloudDown,now,{},fine,cloudFine};
        for(const auto& a:actors)before.who.push_back({a.left,a.foot,a.art.w,a.art.h,a.kept});
    }
    // The same scene a part t of the way from the last frame to this one. All steps
    // are whole output pixels, so the art stays as hard as in a full frame.
    // Sends the moment t to the graphics card and leaves the rest to between(t), which need not wait for it then.
    bool begin(float t){
        begun=-1;
        if(!solid||!follows||stage.illustrated||!fetch3d)return false;
        const float back=1-std::clamp(t,0.f,1.f);
        pose(back);
        moment=t;sendOnly=true;
        drawField(now-back/59.7275f);
        sendOnly=false;moment=1;
        rest();
        if(solid)begun=t,aim={cx,cy,zoom};
        return solid;
    }
    float begun=-1;                     // the moment the card is at
    std::array<float,3> aim{};          // and the camera it was sent with
    float next=-1;                      // the one to send as soon as it is done with that, while this one is completed
    bool sendOnly=false;                // only send it there
    std::function<bool(Scene&)> fetch3d;// brings it back
    bool between(const FieldFrame& host,float t){
        if(!solid||!follows||stage.illustrated)return false;
        const float back=1-std::clamp(t,0.f,1.f);
        const bool sent=std::exchange(begun,-1.f)==t&&fetch3d(*this);
        const auto seen=aim;
        if(const float after=std::exchange(next,-1.f);sent&&after>=0){
            begin(after);
            if(!solid)begun=-1,solid=true;      // this one is there all the same
        }
        if(sent)cx=seen[0],cy=seen[1],zoom=seen[2];
        pose(back);
        moment=t;
        if(sent)overField(now-back/59.7275f);else drawField(now-back/59.7275f);
        rest();
        if(solid){
            drawSweep();
            drawIris(back);drawCurtain(back);
            if(dialog&&panel&&shot.words)textPanel(host);
            if(!window.empty()&&shot.words)windows(host);else risen=false;
        }
        moment=1;
        return solid;
    }
    Fine vista;
    void drawVista(float time){
        // Frame the complete island and the title. Keep vertical pans
        // inside the painted area, above the lava map's unused last rows.
        // Over the islands the camera rises from the southern ones to the peaks, as near as in the original.
        const bool islands=stage.id==233;
        zoom=std::min((islands?4.f:3.f)*res,islands?zoom*4/3:zoom);
        int k=int(zoom),half=height/(2*k);
        if(stage.id==268){cx=120;cy=64;}
        else if(vistas::moonlit(stage.id))cy=unit()==2?89:std::clamp(int(cy),90,134);
        else cy=std::clamp(int(cy),half,(stage.id==445?472:stage.id==226?256:stage.ground.h)-half);
        int u=int(cx)+vistas::pad-width/(2*k),v=int(cy)-half;
        vista.update(stage.ground);
        const int wide=stage.ground.w*k;
        parallel::rows(height,[&](int from,int to){for(int y=from;y<to;y++){
            const int row=std::clamp(y/k+v,0,stage.ground.h-1)*k+y%k;
            Color* out=frame.pixel.data()+size_t(y)*width;
            for(int x=0;x<width;x++)out[x]=vista.at(std::clamp(u*k+x,0,wide-1),row,k);
        }});
        // The same picture again in sheets that slide apart as the camera moves.
        const float across=cx-128,down=float(int(cy))-vistas::home(stage.id);
        for(const auto& s:stage.sheets){
            const int dx=int(std::round(k*(s.sway*std::sin(time*.35f)-across*s.pace))),dy=int(std::round(-k*down*s.pace));
            const bool back=&s==&stage.sheets.front();
            auto whole=[&](int v){return v>=0?v/k:-((k-1-v)/k);};
            parallel::rows(height,[&](int from,int to){for(int y=from;y<to;y++){
                int row=whole(y+v*k-dy);
                if(back)row=std::clamp(row,0,s.art.h-1);
                if(row<0||row>=s.art.h)continue;
                Color* out=frame.pixel.data()+size_t(y)*width;
                const Color* in=s.art.pixel.data()+size_t(row)*s.art.w;
                const int start=u*k-dx;
                for(int x=0,i=whole(start);x<width;i++){
                    const int end=std::min(width,(i+1)*k-start);
                    const Color c=in[std::clamp(i,0,s.art.w-1)];
                    if(c)std::fill(out+x,out+end,c);
                    x=end;
                }
            }});
        }
        if(stage.id==447){
            lighting::addGlow(frame,(130+vistas::pad-u)*k,(201-v)*k,80*k,24*k,0xffff995fu,
                              47+int(7*std::sin(time*1.5f)));
            hd2d::waterSparkles(frame,light,time,res,[&](int px,int py){
                return v+py/k>=208&&hd2d::isWaterColor(stage.ground.get(u+px/k,v+py/k));
            });
        }else if(islands){
            hd2d::waterSparkles(frame,light,time,res,[&](int px,int py){
                return vistas::sea(stage.original,u-vistas::pad+px/k,v+py/k);
            });
        }else if(stage.id==445)vistas::firelight(frame,u-vistas::pad,v,k,time);
        else if(stage.id!=268&&stage.id!=226&&stage.id!=711&&!vistas::moonlit(stage.id))vistas::clouds(frame,stage.original,stage.id,light,k,u-vistas::pad,v,time,lean);
        if(stage.id!=268&&stage.id!=711)hd2d::applyBloom(frame,light,bloomBuf,res);
        // The game fades and flashes the picture as a whole.
        if(tint.on)parallel::rows(height,[&](int from,int to){
            Color was=0,is=0;
            for(size_t i=size_t(from)*width;i<size_t(to)*width;i++){Color& c=frame.pixel[i];if(c!=was)was=c,is=tint(c);c=is;}
        });
        for(const auto& a:actors)paint(a);
        if(stage.id==233)drawHaze();
        drawGlasses(u-vistas::pad,v,k);
    }
    // The 3D view, when there is one. False means it could not draw.
    std::function<bool(Scene&,float)> paint3d;
    bool solid=false;
    // Animated or edited tiles on the LCD that differ from the prepared ground.
    std::vector<Color> patch;
    std::unordered_map<Color,Color> plainOf;   // a color of the hour, as the map would have it by day
    std::array<Color,256> plainBy{};
    int plainId=-1;
    // Cells the game keeps flipping, as they are now. The patch only covers what the LCD shows.
    struct Flip {int x,y;Image art;bool operator==(const Flip& o)const{return x==o.x&&y==o.y&&art.pixel==o.art.pixel;}};
    std::vector<Flip> flips;
    // Colors of the map that the game turns, like the wash of the surf: as it was built, and as it is now.
    std::vector<std::array<Color,2>> turned;
    // Height of the floor under a point, looking past the wall it may cover.
    float stand(int x,int y)const{return stage.stand(x,y);}
    // How far a leaping actor is above its shadow.
    float airborne(const Surface& a)const{
        auto reach=[](const ShadowSpot& sh,const Surface& b){
            const float dy=sh.cy-b.foot,dx=std::abs(sh.cx-(b.left+b.art.w*.5f));
            return dy>-10&&dy<=36&&dx<=std::max(14.f,b.art.w*.45f)?dx+std::abs(dy):1e9f;
        };
        for(const auto& sh:gbaShadows){
            const float dy=sh.cy-a.foot,own=reach(sh,a);
            // A leap goes straight up: the shadow stays right below.
            if(dy<=3.5f||own>=1e9f||std::abs(sh.cx-(a.left+a.art.w*.5f))>std::max(8.f,a.art.w*.2f))continue;
            // It is the shadow of whoever is nearest to it, not of a big one standing behind.
            if(std::none_of(actors.begin(),actors.end(),[&](const Surface& b){return &b!=&a&&!b.noShadow&&reach(sh,b)<own;}))return dy;
        }
        return 0;
    }
    // Whether the game shows somebody over a piece of scenery that stands nearer than their feet.
    // What the original screen shows of a figure is all there is of its picture, so any of it on
    // the piece counts; past the screen only the sprite's rank tells.
    // Far in front of them stands only a large building, and then most of the figure has to be on it.
    bool shownOver(const Surface& a,const Surface& c)const{
        int over=0,need=6;
        if(c.foot>a.foot+90)need+=int(a.art.pixel.size()-std::count(a.art.pixel.begin(),a.art.pixel.end(),0u))/2;
        for(int y=std::max(a.top,c.top);y<std::min(a.top+a.art.h,c.top+c.art.h);y++)
            for(int x=std::max(a.left,c.left);x<std::min(a.left+a.art.w,c.left+c.art.w);x++){
                const int u=x-left,v=y-top;
                const bool lcd=unsigned(u)<240&&unsigned(v)<160&&!(dialog&&(v<16||v>=124||(v>=111&&u<tabW)));
                over+=(lcd||a.ahead)&&a.art.get(x-a.left,y-a.top)&&c.art.get(x-c.left,y-c.top);
            }
        return over>=need;
    }
    // Whether the game itself drew a shadow at somebody's feet.
    bool grounded(const Surface& a)const{
        return std::any_of(gbaShadows.begin(),gbaShadows.end(),[&](const ShadowSpot& sh){
            return std::abs(sh.cy-a.foot)<=8&&std::abs(sh.cx-(a.left+a.art.w*.5f))<=std::max(6.f,a.art.w*.3f);});
    }
    // Around a room, the dark falls off softly instead of ending flat.
    Color surround(int dx,int dy)const{
        const Color e=stage.empty;
        if(stage.room&&!stage.look.blank){
            // The room's own color, dimmed, dies away in steps.
            const float d=std::sqrt(float(dx*dx+dy*dy*2))/620.f+((dx/2+dy/2)&1?.012f:-.012f);
            const float k=std::floor(std::max(0.f,1-d)*14.f)/14.f;
            return tint(rooms3d::scaled(stage.look.hue,.10f+.34f*k*k));
        }
        const int lo=std::min({e>>16&255,e>>8&255,e&255}),hi=std::max({e>>16&255,e>>8&255,e&255});
        return tint(stage.outside&&hi-lo<9&&hi>20?lighting::roomBackdrop(1,dx,dy):e);
    }
    Image backdrop{960,540};
    // What lies behind the 3D field: the room's dark, open sky or the valley.
    void drawBackdrop(float horizonLine){
        const bool highland=stage.relief.w!=0;
        if(highland)prepareSky();
        const int horizon=int(horizonLine);
        const int sky=(panorama.w-960)/2+int((cx-264)*.35f),low=(valleyImg.w-960)/2+int((cx-264)*.45f);
        parallel::rows(540,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<960;x++){
            Color c;
            if(!highland){
                c=surround(x-480,y-270);
            }
            else{
                int u=std::clamp(x+sky,0,panorama.w-1);
                c=panorama.get(u,std::clamp(352+y-horizon,0,panorama.h-1));
                float t=std::clamp((y-horizon+32-shore[u])/36.f,0.f,1.f);
                if(t>0)c=ridge::blend(c,valleyImg.get(std::clamp(x+low,0,valleyImg.w-1),std::clamp(int(y-horizon+48),0,valleyImg.h-1)),t);
            }
            backdrop.pixel[size_t(y)*960+x]=c;
        }});
    }
    struct RoomView {int id=-1;bool talk=false;float since=-9,seen=-9;} room_;
    // The part of a room map the party is in: other rooms may share the map.
    bool splitRoom()const{return stage.room&&roomGroup>0&&roomGroup<=int(stage.look.groups.box.size());}
    rooms3d::Box shownRoom()const{
        if(splitRoom())return stage.look.groups.box[roomGroup-1];
        return {stage.look.x0,stage.look.y0,stage.look.x1,stage.look.y1,0};
    }
    void frameCabinRoom(){
        // Fit the complete wooden shell, down to the entry rug's front
        // edge. Following the native camera here crops the stair landing
        // at one end and the exit at the other. Keep text in its own band.
        const int back=stage.id==141?40:32,front=stage.id==141?202:234;
        const float most=zoom;
        const auto fitted=[&](bool talk){
            const int usable=height-(talk?124*res:0);
            const int scale=std::clamp((usable-8*res)/(front-back),1,int(most));
            const int y0=(usable-(front-back)*scale)/2;
            // Place the origin on an output pixel even for a 675-line view.
            return std::array<float,2>{float(scale),back+(height*.5f-y0)/scale};
        };
        // Make room for a conversation within a third of a second, not from one frame to the next.
        if(room_.id!=stage.id||std::abs(now-room_.seen)>.5f)room_={stage.id,dialog,-9,now};
        if(room_.talk!=dialog)room_.talk=dialog,room_.since=now;
        if(moment==1)room_.seen=now;
        const float t=std::clamp((now-(1-moment)/59.7275f-room_.since)*3,0.f,1.f),s=t*t*(3-2*t);
        const auto to=fitted(dialog),from=t<1?fitted(!dialog):to;
        zoom=from[0]+(to[0]-from[0])*s;
        cx=264.f;cy=from[1]+(to[1]-from[1])*s;
    }
    void frameHighland(){
        // The GPU looks slightly farther out at the top of the image.
        // Keep the cut edges of the plateau outside the frustum. Leave
        // the northern edge open to the mountains behind the cabin.
        if(stage.id!=14&&stage.id!=21)return;
        // Allow for the far corners at the longer highland lens.
        const float edge=.5035f*width/zoom,half=.5f*height/zoom;
        if(stage.id==14){
            // Anticipate the pan to the Dragos at the west entrance.
            // Fade the extra headroom out as the game pans up or away.
            const float approach=std::clamp((320.f-cx)/100.f,0.f,1.f);
            const float pan=std::clamp(1.f-std::abs(cy-332.f)/70.f,0.f,1.f);
            cy-=approach*pan*std::clamp(140.f-half,0.f,32.f);
        }
        if(stage.ground.w>2*edge)cx=std::clamp(cx,edge,stage.ground.w-edge);
        // The path continues off the south of the map. Seeing the sky
        // texture underneath it makes the exit look like a drop into water.
        cy=std::min(cy,stage.ground.h-half);
    }
    // What goes over the 3D view.
    void overField(float time){
        drawLife(time);
        drawDust(time);
        drawBreath(time);
        drawHaze();
        drawFlare();
        drawRain(time);
        if(fadeFloor)for(auto& p:frame.pixel)
            p=0xff000000u|(std::max(fadeFloor,(p>>16)&255)<<16)|(std::max(fadeFloor,(p>>8)&255)<<8)|std::max(fadeFloor,p&255);
    }
    void drawField(float time){
        solid=false;
        set=staging::of(stage.id,chapter,keyed,timed);
        cx=left+120.f+drift[0];cy=top+80.f+drift[1];
        zoom=res*std::clamp(std::round(3.f*viewScale),2.f,7.f);
        if(sideOn(stage.id)){drawLoops();return;}
        if(stage.illustrated){drawVista(time);return;}
        skyTime=time;
        const float flat=zoom;
        // Whole output pixels per texel at 1080p, so pixel art stays even.
        if(!exact)zoom*=stage.id==21?4/6.f:stage.room?1.f:5/6.f;
        const float midX=cx,midY=cy;
        if(!exact&&!stage.room&&!stage.relief.w){
            // Like the game's own camera, stop where the map ends. The far rows
            // show a little more than the near ones.
            const float x=.57f*width/zoom,far=.62f*height/zoom,near=.54f*height/zoom,w=float(stage.ground.w),h=float(stage.ground.h);
            // Never so far that the edge of the original screen leaves the view.
            const float side=.5f*width/zoom-126,down=.5f*height/zoom-84,up=.5f*height/zoom-78;
            if(w>2*x)cx=std::clamp(std::clamp(cx,x,w-x),midX-side,midX+side);
            if(h>far+near)cy=std::clamp(std::clamp(cy,far,h-near),midY-up,midY+down);
        }
        const bool cabinRoom=stage.id==103||stage.id==141;
        if(cabinRoom&&paint3d&&!exact)frameCabinRoom();
        else if(stage.room&&paint3d&&!still){
            // Small rooms come nearer and stand in the middle of the picture.
            const auto k=shownRoom();
            zoom=rooms3d::zoom(k,width,height,res,zoom);
            const float x=.5f*width/zoom-7,y=.5f*height/zoom-7;
            cx=k.x1-k.x0<2*x?(k.x0+k.x1)*.5f:std::clamp(cx,k.x0+x,k.x1-x);
            cy=k.y1-k.y0<2*y?(k.y0+k.y1)*.5f:std::clamp(cy,k.y0+y,k.y1-y);
            // The party, near the middle of the original screen, stays in sight.
            cx=std::clamp(cx,midX-x+30,midX+x-30);cy=std::clamp(cy,midY+30-y,midY+y-34);
        }
        // Leave headroom over the chimney. Ease back onto the engine
        // camera as the party leaves the clearing.
        if(stage.id==21&&paint3d&&!exact){
            const float t=std::clamp((525.f-cy)/125.f,0.f,1.f);
            cy-=t*t*(3.f-2.f*t)*19.f;
        }
        if(paint3d&&!exact)frameHighland();
        // Only ever nearer, so nothing beyond the frame comes into view.
        const float lookIn=nearness.was+(nearness.now-nearness.was)*moment;
        zoom*=1+.05f*lookIn*lookIn*(3-2*lookIn);
        // Look ahead, as long as there is something to see.
        if(paint3d&&set.up>0&&!exact)cy-=std::clamp(cy-.5f*height/zoom-(stage.room?stage.look.y0:0),0.f,set.up);
        // Photo mode: nearer, and around within what the view shows, so that nobody is missing at its edge.
        if(shot.on){
            const float x=.5f*width/zoom*(1-1/shot.near_by),y=.5f*height/zoom*(1-1/shot.near_by);
            shot.x=std::clamp(shot.x,-x,x);shot.y=std::clamp(shot.y,-y,y);
            zoom*=shot.near_by;cx+=shot.x;cy+=shot.y;
        }
        soak();
        stir();
        solid=paint3d&&stage.heights.w&&paint3d(*this,time);
        if(!solid){zoom=flat;cx=midX;cy=midY;}
        if(solid){
            if(!sendOnly)overField(time);
            return;
        }
        tilt=.81f;focal=1380.f;
        if(stage.id==14){
            tilt=ridge::Relief::tilt;
            if(dialog)zoom=std::min(3.f*res,zoom);
        }
        if(stage.id==21){
            zoom=res*std::clamp(std::round(3.f*viewScale)-1.f,2.f,6.f);
            tilt=ridge::Relief::tilt;
            float t=std::clamp((565.f-cy)/165.f,0.f,1.f);
            cy-=t*t*(3.f-2.f*t)*74.f*res/zoom;
        }
        if(cabinRoom)frameCabinRoom();
        else if(dialog&&(stage.id==14||stage.id==21)){
            cy+=std::round(42.f*res/zoom);
        }
        if(!stage.room&&!stage.relief.w)fitField();
        skyTime=time;
        floor();
        if(!stage.room){
            hd2d::applyTiltShift(frame,dofScratch,res);
            const int horizonY=(stage.id==21)?int(project(264,324).y):0;
            hd2d::waterSparkles(frame,light,time,res,[&](int px,int py){
                if(stage.id==21&&py<horizonY)return false;
                if(stage.relief.w){
                    int x=int(std::floor((fieldLeft()+px+.5f)/zoom));
                    int y=stage.relief.source(x,py+fieldTop());
                    return !stage.ground.get(x,y)&&hd2d::isWaterColor(frame.get(px,py));
                }
                const auto line=groundLine(py);
                int sx=int(std::floor(line.left+px*line.step));
                const int sy=int(std::floor(line.z));
                if(stage.id==65&&sy<304)return false;
                if(stage.id==68||stage.id==69)return false;
                return hd2d::isWaterColor(stage.original.get(sx,sy));
            });
        }else if(stage.id==411||stage.id==416||stage.id==418||stage.id==467||
                 stage.id==833||(stage.id>=834&&stage.id<=839)||stage.id==881){
            hd2d::waterSparkles(frame,light,time,res,[&](int px,int py){
                const auto line=groundLine(py);
                int sx=int(std::floor(line.left+px*line.step));
                int sy=int(std::floor(line.z));
                if(stage.id==467&&sy<118)return false;
                if(stage.id==833&&sy<218)return false;
                if(stage.id==881&&sy<224)return false;
                return hd2d::isWaterColor(stage.original.get(sx,sy));
            });
        }
        // Directional cast silhouette shadows for lifted scenery assets (clipped off sky/void;
        // flat flower patches stay shadow-free).
        if(!stage.room){
            for(const auto& s:stage.scenery){
                if(s.noShadow||s.art.w<10||s.art.h<10)continue;
                auto pos=anchor(s);
                assets3d::castShadowMasked(frame,s.art,pos.x,pos.y,int(zoom),light,false,s.foliage,0.f,
                                           [&](int px,int py){return canShadeScreen(px,py);});
            }
        }
        composeSurfaces();
        drawHaze();
        sun(time);
        lighting::applyPracticals(frame,stage.id,light,time,zoom,[&](float x,float y){
            return stage.id==21?cabinPoint(x,y):project(x,y);
        });
        lighting::applyAutoEmissives(frame,stage.id,stage.original,stage.room,light,time,zoom,autoLights,[&](float x,float y){
            return stage.id==21?cabinPoint(x,y):project(x,y);
        });
        finish(time);
    }
    void composeSurfaces(){
        auto draw=[&](const Surface& s){
            auto pos=anchor(s);
            int k=int(zoom);
            int x0=int(std::lround(pos.x-s.art.w*k*.5f));
            int y0=int(std::lround(pos.y))-s.art.h*k;
            // Actors come from the screen and already carry the live palette.
            Surface toned;
            const Surface* piece=&s;
            if(tint.on&&!s.actor){
                if(x0+s.art.w*k<=-16*res||y0+s.art.h*k<=-16*res||x0>=width+16*res||y0>=height+16*res)return;
                toned=s;
                for(auto& c:toned.art.pixel)c=tint(c);
                piece=&toned;
            }
            float screenOff=(pos.x-width*.5f)/(width*.5f)-lean*1.6f;
            int depth=s.actor?0:assets3d::extrusionDepth(s.art,false,stage.room,stage.id);
            // The cartridge art contains the complete pitched roof, flanks and chimney.
            if(s.actor||!(stage.id==21&&s.left==211&&s.top==265))
                assets3d::paintExtrusion(frame,piece->art,x0,y0,k,depth,screenOff,light,res);
            paint(*piece);
        };
        for(const auto& s:stage.scenery)if(!s.penRail)draw(s);
        if(stage.id==21)restoreCliff();
        // Projecting the lawn shortens the gap between livestock and the
        // rails. Composite each pen's occupants and shadows behind its posts.
        // The porch stays underneath the player, including on the steps.
        auto next=actors.begin();
        auto drawUntil=[&](auto end){
            for(auto a=next;a!=end;++a)contact(*a);
            for(;next!=end;++next)draw(*next);
        };
        if(stage.id==21)for(const auto& s:stage.scenery)if(s.penRail){
            drawUntil(std::find_if(next,actors.end(),[&](const Surface& a){return a.foot>=s.foot;}));
            draw(s);
        }
        drawUntil(actors.end());
    }
};
