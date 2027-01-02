#pragma once
// Pictures for the making-of gallery.
#include "plate.hpp"
#include "sprite32.hpp"
#include "../m3_making.h"
#include "../m3_backdrop.h"
#include <map>
#include <set>
#include <tuple>

struct Making {
    static constexpr int W=320,H=180;
    Image out;
    // The original comes from the left, in whole pixels, with the same spot in the middle.
    bool place(Plate& plate,m3making::View& v,const Cartridge& cart,int res,float time,const std::function<bool(Scene&,float)>& paint){
        const int k=3*res;
        size(k);
        plate.prepare(cart,k);plate.last=Plate::none;
        v.ready=plate.view(2,res,paint,v.map,&cart,0);
        if(!v.ready){std::fill(out.pixel.begin(),out.pixel.end(),0xff18141cu);return false;}
        Scene& s=plate.home;
        s.actors.clear();s.tint={};s.viewScale=1;s.drift={0,0};
        s.left=v.left+s.stage.margin;s.top=v.top;s.exact=true;s.clay=v.clay?1.f:0.f;
        s.drawField(time);
        s.clay=0;
        const auto before=[&](int x,int y)->Color{return x<0||y<0||x>=s.stage.original.w||y>=s.stage.original.h?0:s.stage.original.get(x,y);};
        const int edge=int(std::lround(v.split*W*k)),line=std::max(1,k/2);
        parallel::rows(out.h,[&](int from,int to){for(int Y=from;Y<to;Y++){
            Color* d=&out.pixel[size_t(Y)*out.w];
            const Color* now=&s.frame.pixel[size_t(Y)*out.w];
            const int y=s.top-10+Y/k;
            for(int X=0;X<out.w;X++){
                if(X>=edge+line){d[X]=now[X]|0xff000000u;continue;}
                if(X>=edge-line&&v.split>0&&v.split<1){d[X]=0xffffffffu;continue;}
                d[X]=before(s.left-40+X/k,y)|0xff000000u;
            }
        }});
        return true;
    }
    // A place behind a page, with who is there. False until it is built.
    bool ground(Plate& plate,m3page::Backdrop& b,const Cartridge& cart,int res,float time,const std::function<bool(Scene&,float)>& paint){
        size(3*res);
        plate.prepare(cart,3*res);plate.last=Plate::none;
        b.ready=plate.view(2,res,paint,b.map,&cart,0);
        if(!b.ready){std::fill(out.pixel.begin(),out.pixel.end(),0xff18141cu);return false;}
        Scene& s=plate.home;
        s.actors.clear();s.tint={};s.viewScale=b.near_by/3.f;s.drift={0,0};
        s.left=b.left+s.stage.margin;s.top=b.top;s.exact=true;s.clay=0;
        for(const auto& who:b.folk){
            const auto [known,fresh]=drawn.try_emplace({who.foe,who.id,who.pose});
            Image& art=known->second;
            // The band has the colors all figures share; that is not in its own record.
            if(fresh)try{art=who.foe?cart.foe(unsigned(who.id)):cart.pose(unsigned(who.id),who.pose,0);}catch(const std::exception&){}
            int l=art.w,t=art.h,r=0,e=0;
            for(int y=0;y<art.h;y++)for(int x=0;x<art.w;x++)if(art.pixel[size_t(y)*art.w+x])l=std::min(l,x),t=std::min(t,y),r=std::max(r,x+1),e=std::max(e,y+1);
            if(r<=l)continue;
            Image cut(r-l,e-t);
            for(int y=t;y<e;y++)std::copy_n(&art.pixel[size_t(y)*art.w+l],cut.w,&cut.pixel[size_t(y-t)*cut.w]);
            // Somebody's soles are always at the same height of the picture.
            const int x=s.stage.margin+who.x-(who.foe?(r-l)/2:32-l),y=who.foot-(who.foe?e-t:48-t);
            s.actors.push_back(Surface{x,y,y+e-t,0,1.f,std::move(cut),true});

        }
        s.drawField(time);
        s.viewScale=1;
        parallel::rows(out.h,[&](int from,int to){for(size_t i=size_t(from)*out.w;i<size_t(to)*out.w;i++)out.pixel[i]=s.frame.pixel[i]|0xff000000u;});
        return true;
    }
    // The game's picture on the cinema's screen, each of its pixels with its full share.
    void screen(const Image& hall,const Color* from,int w,int h){
        out.pixel.resize(hall.pixel.size());out.w=hall.w;out.h=hall.h;
        const auto at=m3page::screen();
        const float k=hall.w/320.f;
        const int x0=int(std::lround(at[0]*k)),y0=int(std::lround(at[1]*k)),x1=int(std::lround((at[0]+at[2])*k)),y1=int(std::lround((at[1]+at[3])*k));
        // The screen is a little less wide than the picture, which loses that much on both sides.
        const float step=h/float(y1-y0),side=(w-step*(x1-x0))/2;
        struct Share{int first,count;float part[8];};
        const auto shares=[&](int n,float start,int limit){
            std::vector<Share> all(size_t(std::max(n,0)));
            for(int i=0;i<n;i++){
                const float a=start+i*step,b=a+step;
                Share& q=all[i];q.first=std::clamp(int(a),0,limit-1);q.count=0;
                float sum=0;
                for(int p=q.first;p<std::min(limit,int(std::ceil(b)))&&q.count<8;p++)sum+=q.part[q.count++]=std::max(.0001f,std::min(b,p+1.f)-std::max(a,float(p)));
                for(int j=0;j<q.count;j++)q.part[j]/=sum;
            }
            return all;
        };
        const auto across=shares(x1-x0,side,w),down=shares(y1-y0,0,h);
        parallel::rows(out.h,[&](int a,int b){for(int Y=a;Y<b;Y++){
            std::copy_n(&hall.pixel[size_t(Y)*hall.w],hall.w,&out.pixel[size_t(Y)*hall.w]);
            if(Y<y0||Y>=y1)continue;
            const Share& v=down[Y-y0];
            for(int X=std::max(0,x0);X<std::min(out.w,x1);X++){
                const Share& u=across[X-x0];
                float c[3]{};
                for(int j=0;j<v.count;j++)for(int i=0;i<u.count;i++){
                    const Color q=from[size_t(v.first+j)*w+u.first+i];
                    const float part=v.part[j]*u.part[i];
                    for(int n=0;n<3;n++)c[n]+=part*(q>>8*n&255);
                }
                out.pixel[size_t(Y)*out.w+X]=0xff000000u|Color(c[2]+.5f)<<16|Color(c[1]+.5f)<<8|Color(c[0]+.5f);
            }
        }});
    }
    // Somebody as drawn for the original, as nothing but form in the light, and in full color.
    void person(m3making::View& v,const Cartridge& cart,int res){
        const int k=3*res;
        size(k);
        Image art;
        try{art=cart.character(unsigned(v.who),v.facing,v.step);}catch(const std::exception&){art=Image(64,64);}
        std::vector<float> turn;
        const Image now=sprite32::shade(art,&turn,true);
        Image clay(art.w,art.h);
        for(size_t i=0;i<turn.size();i++)if(art.pixel[i])clay.pixel[i]=turn[i]<-9?0xff4a4248u:sprite32::ramp(0xffcfc2b8u,turn[i]);
        const auto count=[](const Image& a){std::set<Color> seen;for(Color c:a.pixel)if(c)seen.insert(c);return int(seen.size());};
        v.before=count(art);v.now=count(now);v.counted=v.who;v.ready=true;
        parallel::rows(out.h,[&](int from,int to){for(int Y=from;Y<to;Y++){
            // A blueprint, a little lighter where the figures stand, with a line every ten pixels of the original.
            const float y=(Y+.5f)/k,g=1-.16f*std::abs(y-96)/96;
            for(int X=0;X<out.w;X++){
                const int across=X/k,down=Y/k,thin=std::max(1,k/3);
                const bool line=(across%10==0&&X%k<thin)||(down%10==0&&Y%k<thin),bold=(across%50==0&&X%k<thin)||(down%50==0&&Y%k<thin);
                const float more=bold?34.f:line?15.f:0.f;
                out.pixel[size_t(Y)*out.w+X]=0xff000000u|Color((30+more)*g)<<16|Color((72+more)*g)<<8|Color((132+more)*g);
            }
        }});
        // As large as there is room for.
        int wide=0;
        for(int y=0;y<art.h;y++)for(int x=0;x<art.w;x++)if(art.pixel[size_t(y)*art.w+x])wide=std::max(wide,std::max(32-x,x-31));
        const int zoom=(wide>16?2:3)*k;
        const Image* row[3]={&art,&clay,&now};
        for(int n=0;n<3;n++){
            const int x0=(60+100*n)*k-32*zoom,y0=126*k-48*zoom;
            // A soft shadow under the soles.
            for(int Y=0;Y<10*k;Y++)for(int X=-26*k;X<26*k;X++){
                const float a=float(X)/(26*k),b=(Y+.5f-5*k)/(5.f*k),q=a*a+b*b;
                if(q>=1)continue;
                Color& c=out.pixel[size_t(121*k+Y)*out.w+(60+100*n)*k+X];
                Color to=0xff000000u;
                for(int s:{0,8,16})to|=Color((c>>s&255)*(1-.28f*std::min(1.f,3*(1-q))))<<s;
                c=to;
            }
            for(int y=0;y<row[n]->h;y++)for(int x=0;x<row[n]->w;x++)if(const Color c=row[n]->pixel[size_t(y)*row[n]->w+x])
                for(int Y=std::max(0,y0+y*zoom);Y<std::min(out.h,y0+(y+1)*zoom);Y++)
                    std::fill_n(&out.pixel[size_t(Y)*out.w+x0+x*zoom],zoom,c|0xff000000u);
        }
    }
private:
    std::map<std::tuple<bool,int,int>,Image> drawn;
    void size(int k){if(out.w!=W*k||out.h!=H*k)out=Image(W*k,H*k);}
};
