#pragma once
// In a story scene people run off the original screen and stop just past its edge, where the
// wide picture still shows them. Here they go on, over open ground, until they are out of sight.
#include "stage.hpp"
#include "gba_scene.hpp"
#include <array>
#include <cmath>
#include <vector>

struct Leavers {
    struct Pose {Image art;int dx=0,up=0;std::array<Color,16> ink{};int palette=0;};       // from the middle of the sprites' box, and above its foot
    struct Walker {
        int palette=0,w=0,h=0,still=0,missing=0,away=0;
        float x=0,foot=0,moved=0,flow=0,pace=0,vx=0,vy=0;
        enum State {here,leaving,gone,back} state=here;
        float fromX=0,fromY=0;                    // where they set out
        float restX=0,restY=0;                    // where the game left them
        float gx=0,gy=0;                          // where the picture shows them
        std::vector<std::array<float,2>> path;size_t at=0;
        std::vector<Pose> steps;size_t step=0;
    };
    struct View {float x0,y0,x1,y1;};             // the wide picture, in texels of the map
    std::vector<Walker> all;
    std::array<bool,128> hidden{};
    std::vector<Surface> shown;
    int id=-1,left=0,top=0;

    // Entries that follow each other and touch are parts of one figure.
    static bool joined(const gba_scene::Sprite& last,const gba_scene::Sprite& s){
        return s.oamIndex==last.oamIndex+1&&s.palette==last.palette&&s.priority==last.priority&&
            s.x<=last.x+last.boxWidth&&last.x<=s.x+s.boxWidth&&s.y<=last.y+last.boxHeight&&last.y<=s.y+s.boxHeight;
    }
    static Pose pose(const gba_scene::Snapshot& snap,const std::vector<const gba_scene::Sprite*>& parts,int x0,int y0,int x1,int y1){
        Image all(x1-x0,y1-y0);
        for(auto p=parts.rbegin();p!=parts.rend();++p)for(int j=0;j<(*p)->boxHeight;j++)for(int i=0;i<(*p)->boxWidth;i++)
            if(const Color c=snap.sampleSpritePixel(**p,i,j))all.put((*p)->x+i-x0,(*p)->y+j-y0,c);
        int l=all.w,t=all.h,r=0,b=0;
        for(int y=0;y<all.h;y++)for(int x=0;x<all.w;x++)if(all.get(x,y))l=std::min(l,x),r=std::max(r,x+1),t=std::min(t,y),b=std::max(b,y+1);
        if(l>=r)return {};
        Pose out{Image(r-l,b-t),l-(x1-x0)/2,all.h-b};
        out.palette=parts[0]->palette;std::copy_n(&snap.objPal[size_t(out.palette)*16],16,out.ink.begin());
        for(int y=t;y<b;y++)for(int x=l;x<r;x++)out.art.put(x-l,y-t,all.get(x,y));
        return out;
    }
    // The shortest way out over open ground, never back across the original screen.
    static std::vector<std::array<float,2>> way(const Stage& st,const Walker& a,const View& view,const View& lcd){
        constexpr int cell=8;
        const int w=st.original.w/cell,h=st.original.h/cell;
        const float ax=std::abs(a.vx)>=std::abs(a.vy)?(a.vx<0?-1.f:1.f):0,ay=ax?0:(a.vy<0?-1.f:1.f);
        const float beyond=a.w*.5f+10;
        std::vector<std::array<float,2>> straight{{a.x+ax*600,a.foot+ay*600}};
        const int sx=int(a.x)/cell,sy=int(a.foot-2)/cell;
        if(st.heights.solid.size()!=st.original.pixel.size()||sx<0||sy<0||sx>=w||sy>=h)return straight;
        const auto out=[&](float x,float y){return x<view.x0-beyond||x>view.x1+beyond||y<view.y0-4||y>view.y1+a.h+8;};
        std::vector<int> from(size_t(w)*h,-1),queue{sy*w+sx};
        from[queue[0]]=queue[0];
        for(size_t n=0;n<queue.size();n++){
            const int q=queue[n],x=q%w,y=q/w;
            const float px=x*cell+cell*.5f,py=y*cell+cell*.5f;
            const bool edge=!x||!y||x==w-1||y==h-1;
            if((edge||out(px,py))&&(px-a.x)*ax+(py-a.foot)*ay>-24){
                std::vector<std::array<float,2>> path;
                if(edge)path.push_back({px+ax*200,py+ay*200});
                for(int p=q;p!=from[p];p=from[p])path.push_back({p%w*cell+cell*.5f,p/w*cell+cell*.5f});
                std::reverse(path.begin(),path.end());
                return path;
            }
            // Ahead first, so that open ground gives a straight line.
            const int fx=int(ax),fy=int(ay);
            const int next[8][2]={{fx,fy},{fx?fx:1,fy?fy:1},{fx?fx:-1,fy?fy:-1},{fy,fx},{-fy,-fx},{fx?-fx:1,fy?-fy:1},{fx?-fx:-1,fy?-fy:-1},{-fx,-fy}};
            for(const auto& d:next){
                const int u=x+d[0],v=y+d[1];
                if(u<0||v<0||u>=w||v>=h||from[v*w+u]>=0)continue;
                const int cx=u*cell+cell/2,cy=v*cell+cell/2;
                if(st.heights.solid[size_t(cy)*st.original.w+cx])continue;
                if(cx>lcd.x0-a.w*.5f&&cx<lcd.x1+a.w*.5f&&cy>lcd.y0&&cy<lcd.y1+a.h)continue;
                from[v*w+u]=q;queue.push_back(v*w+u);
            }
        }
        return straight;
    }
    std::array<Color,256> live{};                 // the game's colors now: a pose shown again fades with the rest
    void show(const Pose& p,float x,float foot){
        if(p.art.w<1)return;
        const int l=int(std::lround(x))+p.dx,f=int(std::lround(foot))-p.up;
        shown.push_back(Surface{l,f-p.art.h,f,f-p.art.h,1.f,p.art,true});
        if(!std::equal(p.ink.begin(),p.ink.end(),&live[size_t(p.palette)*16]))for(Color& c:shown.back().art.pixel)if(c)
            if(const auto at=std::find(p.ink.begin()+1,p.ink.end(),c);at!=p.ink.end())c=live[size_t(p.palette)*16+(at-p.ink.begin())];
    }
    // Before the sprites are read: who has left, and who is hidden for it.
    void update(const gba_scene::Snapshot& snap,const std::array<bool,128>& shadow,const Stage& st,int cameraX,int cameraY,bool story,const View& view){
        hidden.fill(false);shown.clear();live=snap.objPal;
        if(id!=st.id)all.clear();
        // After a cut whoever was on the way out is out, and nobody else has a past.
        if(std::abs(cameraX-left)>8||std::abs(cameraY-top)>8)for(auto& a:all){
            if(a.state!=Walker::here)a.state=Walker::gone;
            a.moved=0;a.fromX=a.x;a.fromY=a.foot;a.steps.clear();
        }
        id=st.id;left=cameraX;top=cameraY;
        if(st.illustrated||sideOn(st.id)){all.clear();return;}
        const View lcd{float(left),float(top+(story?16:0)),float(left+240),float(top+(story?124:160))};
        const auto outside=[&](float x,float foot,int w,int h){return x+w*.5f<=lcd.x0||x-w*.5f>=lcd.x1||foot<=lcd.y0||foot-h>=lcd.y1;};
        const auto unseen=[&](const Walker& a){const float r=a.w*.5f+8;return a.gx<view.x0-r||a.gx>view.x1+r||a.gy<view.y0-2||a.gy-a.h>view.y1+6;};
        const auto leave=[&](Walker& a){
            a.state=Walker::leaving;a.restX=a.x;a.restY=a.foot;a.gx=a.x;a.gy=a.foot;a.at=0;a.step=0;a.path=way(st,a,view,lcd);
        };
        // Really on their way: a panning camera makes everyone tremble by a pixel, back and forth.
        const auto walked=[](const Walker& a){
            return a.moved>24&&a.pace>.2f&&std::abs(a.x-a.fromX)+std::abs(a.foot-a.fromY)>24&&std::abs(a.vx)+std::abs(a.vy)>.2f;
        };
        const auto outward=[&](const Walker& a){
            return (a.x<=lcd.x0&&a.vx<0)||(a.x>=lcd.x1&&a.vx>0)||(a.foot-a.h*.5f<=lcd.y0&&a.vy<0)||(a.foot-a.h*.5f>=lcd.y1&&a.vy>0);
        };
        std::vector<uint8_t> taken(all.size(),0);
        std::vector<Walker> fresh;
        for(size_t i=0;i<snap.sprites.size();){
            std::vector<const gba_scene::Sprite*> parts{&snap.sprites[i]};
            size_t n=i+1;
            for(;n<snap.sprites.size();n++){
                const auto &s=snap.sprites[n],&last=*parts.back();
                if(!joined(last,s)||shadow[s.oamIndex]!=shadow[last.oamIndex])break;
                parts.push_back(&s);
            }
            i=n;
            if(shadow[parts[0]->oamIndex])continue;
            int x0=1<<20,y0=1<<20,x1=-(1<<20),y1=-(1<<20);
            for(auto* p:parts)x0=std::min(x0,p->x),y0=std::min(y0,p->y),x1=std::max(x1,p->x+p->boxWidth),y1=std::max(y1,p->y+p->boxHeight);
            const int w=x1-x0,h=y1-y0;
            if(w<12||h<16||w>72||h>72)continue;
            const float x=left+(x0+x1)*.5f,foot=float(top+y1);
            Walker* best=nullptr;float cost=48;
            for(size_t k=0;k<all.size();k++)if(!taken[k]&&all[k].palette==parts[0]->palette){
                const float d=std::abs(all[k].x-x)+std::abs(all[k].foot-foot);
                // The camera may come back to them much later, still waiting where they stopped.
                const bool waits=all[k].state==Walker::gone&&outside(x,foot,w,h);
                if(d<cost&&(d<12||(all[k].state!=Walker::here&&(all[k].missing<90||waits))))cost=d,best=&all[k];
            }
            if(!best){
                Walker a;a.palette=parts[0]->palette;a.x=a.fromX=x;a.foot=a.fromY=foot;a.w=w;a.h=h;fresh.push_back(std::move(a));
                continue;
            }
            taken[size_t(best-all.data())]=1;
            Walker& a=*best;
            if(a.missing>=90&&a.state==Walker::gone)a.x=a.restX=x,a.foot=a.restY=foot,a.away=0;
            const float dx=x-a.x,dy=foot-a.foot,d=std::sqrt(dx*dx+dy*dy);
            const bool moving=d>=.5f;
            a.missing=0;a.x=x;a.foot=foot;a.w=w;a.h=h;a.flow=a.flow*.9f+d*.1f;
            if(moving){
                a.still=0;a.moved+=d;a.pace=a.flow;a.vx=a.vx*.8f+dx*.2f;a.vy=a.vy*.8f+dy*.2f;
            }else if(++a.still>40)a.moved=0,a.fromX=x,a.fromY=foot;
            bool off=outside(x,foot,w,h);
            // The box may reach in where the figure does not.
            if(!off&&(x0<0||x1>240||top+y1>lcd.y1||top+y0<lcd.y0)){
                const Pose p=pose(snap,parts,x0,y0,x1,y1);
                const float l=std::floor(x)+p.dx;
                off=p.art.w>0&&(l+p.art.w<=lcd.x0||l>=lcd.x1||foot-p.up<=lcd.y0||foot-p.up-p.art.h>=lcd.y1);
            }
            if(a.state==Walker::here){
                if(story&&a.still<3&&a.moved>4){
                    a.steps.push_back(pose(snap,parts,x0,y0,x1,y1));
                    if(a.steps.size()>32)a.steps.erase(a.steps.begin());
                }
                if(story&&off&&a.still==3&&walked(a)&&!a.steps.empty()&&outward(a))leave(a);
            }else if(!off&&a.state!=Walker::back)a.state=Walker::here;
            else if(a.state!=Walker::back){
                // A shaking camera is not a step back.
                if(moving&&outward(a)&&std::abs(x-a.restX)+std::abs(foot-a.restY)>2)a.restX=x,a.restY=foot;
                a.away=std::abs(x-a.restX)+std::abs(foot-a.restY)>14?a.away+1:0;
                if(a.away>8)a.state=Walker::back,a.away=0;
            }
            if(a.state==Walker::here)continue;
            for(auto* p:parts)hidden[p->oamIndex]=true;
            // Their shadow goes with them.
            for(const auto& s:snap.sprites)if(shadow[s.oamIndex]&&std::abs(left+s.x+s.boxWidth*.5f-x)<=w*.5f&&std::abs(top+s.y+s.boxHeight*.5f-foot)<=10)hidden[s.oamIndex]=true;
            if(a.state!=Walker::back)continue;
            // Coming back: they catch up with their place while they walk.
            const float ox=a.gx-x,oy=a.gy-foot,o=std::sqrt(ox*ox+oy*oy),keep=o>3?(o-3)/o:0;
            a.gx=x+ox*keep;a.gy=foot+oy*keep;
            if(keep==0){a.state=Walker::here;a.moved=0;a.fromX=x;a.fromY=foot;a.steps.clear();for(auto* p:parts)hidden[p->oamIndex]=false;continue;}
            show(pose(snap,parts,x0,y0,x1,y1),a.gx,a.gy);
        }
        for(size_t k=0;k<all.size();k++){
            Walker& a=all[k];
            if(!taken[k]){
                // The game takes them away as they pass its edge.
                if(!a.missing++&&a.state==Walker::here&&story&&!a.still&&walked(a)&&!a.steps.empty()&&outside(a.x,a.foot,a.w,a.h)&&outward(a))leave(a);
            }
            if(a.state!=Walker::leaving)continue;
            float go=std::max(.5f,a.pace);
            while(go>0&&a.at<a.path.size()){
                const float dx=a.path[a.at][0]-a.gx,dy=a.path[a.at][1]-a.gy,d=std::sqrt(dx*dx+dy*dy);
                if(d<=go)a.gx=a.path[a.at][0],a.gy=a.path[a.at][1],go-=d,++a.at;
                else a.gx+=dx/d*go,a.gy+=dy/d*go,go=0;
            }
            if(unseen(a)||a.at>=a.path.size())a.state=Walker::gone;
            else show(a.steps[a.step++%a.steps.size()],a.gx,a.gy);
        }
        std::erase_if(all,[](const Walker& a){return a.missing>(a.state==Walker::gone?3600:2)&&a.state!=Walker::leaving;});
        for(auto& a:fresh)all.push_back(std::move(a));
    }
};
