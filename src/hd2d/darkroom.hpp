#pragma once
// What photo mode does to a finished picture: nearer without the 3D view, a soft background, a look and a frame.
#include "roll.hpp"

namespace darkroom {
enum Look{natural,vivid,warm,cool,faded,gray,looks};
enum Frame{none,border,postcard,wide,frames};

template<class F>void each(std::vector<Color>& p,int w,int h,F f){
    parallel::rows(h,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<w;x++)f(p[size_t(y)*w+x],x,y);});
}
// Cut out around a place, for pictures that have no camera of their own.
inline void nearer(std::vector<Color>& p,int w,int h,float& x,float& y,float near){
    const float sideX=.5f*w*(1-1/near),sideY=.5f*h*(1-1/near),u=w/320.f;
    x=std::clamp(x,-sideX/u,sideX/u);y=std::clamp(y,-sideY/u,sideY/u);
    if(near<=1)return;
    const auto from=p;
    each(p,w,h,[&](Color& c,int px,int py){
        const float sx=w*.5f+x*u+(px+.5f-w*.5f)/near-.5f,sy=h*.5f+y*u+(py+.5f-h*.5f)/near-.5f;
        const int ix=std::clamp(int(std::floor(sx)),0,w-2),iy=std::clamp(int(std::floor(sy)),0,h-2);
        const float ax=std::clamp(sx-ix,0.f,1.f),ay=std::clamp(sy-iy,0.f,1.f);
        const Color* q=&from[size_t(iy)*w+ix];
        Color out=0xff000000u;
        for(int s:{0,8,16}){
            const auto v=[&](Color k){return float(k>>s&255);};
            const float a=v(q[0])+(v(q[1])-v(q[0]))*ax,b=v(q[w])+(v(q[w+1])-v(q[w]))*ax;
            out|=Color(a+(b-a)*ay+.5f)<<s;
        }
        c=out;
    });
}
// Sharp across the middle, softer towards the top and the bottom.
inline void soften(std::vector<Color>& p,int w,int h,float most){
    const int k=std::max(1,w/480),W=(w+k-1)/k,H=(h+k-1)/k;
    using Small=std::vector<std::array<float,3>>;
    Small one(size_t(W)*H);
    parallel::rows(H,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<W;x++){
        std::array<float,3> sum{};int n=0;
        for(int v=y*k;v<std::min(h,(y+1)*k);v++)for(int u=x*k;u<std::min(w,(x+1)*k);u++,n++){
            const Color c=p[size_t(v)*w+u];
            for(int i=0;i<3;i++)sum[i]+=float(c>>(16-8*i)&255);
        }
        for(auto& s:sum)s/=float(std::max(n,1));
        one[size_t(y)*W+x]=sum;
    }});
    const auto box=[&](Small& a,int r){
        Small b(a.size());
        for(int turn=0;turn<2;turn++)for(const bool down:{false,true}){
            parallel::rows(H,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<W;x++){
                std::array<float,3> sum{};
                for(int i=-r;i<=r;i++){
                    const auto& s=a[down?size_t(std::clamp(y+i,0,H-1))*W+x:size_t(y)*W+std::clamp(x+i,0,W-1)];
                    for(int n=0;n<3;n++)sum[n]+=s[n];
                }
                for(auto& s:sum)s/=float(2*r+1);
                b[size_t(y)*W+x]=sum;
            }});
            a.swap(b);
        }
    };
    box(one,1);
    Small two=one;
    box(two,2);
    const auto at=[&](const Small& a,int x,int y){
        const float sx=std::clamp((x+.5f)/k-.5f,0.f,W-1.f),sy=std::clamp((y+.5f)/k-.5f,0.f,H-1.f);
        const int ix=std::min(int(sx),W-2),iy=std::min(int(sy),H-2);
        const float ax=sx-ix,ay=sy-iy;
        const auto* q=&a[size_t(iy)*W+ix];
        std::array<float,3> out;
        for(int n=0;n<3;n++)out[n]=(q[0][n]*(1-ax)+q[1][n]*ax)*(1-ay)+(q[W][n]*(1-ax)+q[W+1][n]*ax)*ay;
        return out;
    };
    each(p,w,h,[&](Color& c,int x,int y){
        float t=std::clamp((std::abs((y+.5f)/h-.5f)-.13f)/.30f,0.f,1.f);
        t=t*t*(3-2*t)*most;
        if(t<=0)return;
        std::array<float,3> v=at(one,x,y);
        if(t<1)for(int i=0;i<3;i++)v[i]=float(c>>(16-8*i)&255)*(1-t)+v[i]*t;
        else{const auto far=at(two,x,y);for(int i=0;i<3;i++)v[i]+=(far[i]-v[i])*(t-1);}
        c=0xff000000u|Color(v[0]+.5f)<<16|Color(v[1]+.5f)<<8|Color(v[2]+.5f);
    });
}
inline void tone(std::vector<Color>& p,int w,int h,int look){
    if(look==natural)return;
    each(p,w,h,[&](Color& c,int x,int y){
        std::array<float,3> v{float(c>>16&255)/255,float(c>>8&255)/255,float(c&255)/255};
        const float gray_=.3f*v[0]+.59f*v[1]+.11f*v[2];
        const auto rich=[&](float k){for(auto& a:v)a=gray_+(a-gray_)*k;};
        const auto firm=[&](float k){for(auto& a:v){a=std::clamp(a,0.f,1.f);a+=(a*a*(3-2*a)-a)*k;}};
        switch(look){
        case vivid:rich(1.22f);firm(.25f);break;
        case warm:v[0]*=1.07f;v[1]*=1.005f;v[2]*=.80f;firm(.12f);break;
        case cool:v[0]*=.80f;v[1]*=.93f;v[2]*=1.08f;firm(.12f);break;
        case faded:case gray:{
            float g=gray_;g+=(g*g*(3-2*g)-g)*.3f;
            // An old print: brown, never quite black, darker towards its corners.
            if(look==faded){
                const float dx=2*(x+.5f)/w-1,dy=2*(y+.5f)/h-1;
                g=(.09f+.89f*g)*(1-.16f*std::clamp(dx*dx+dy*dy-.5f,0.f,1.5f));
                v={g*1.05f,g*.91f,g*.72f};
            }else v={g,g,g};
            break;}
        }
        Color out=0xff000000u;
        for(int i=0;i<3;i++)out|=Color(std::clamp(v[i],0.f,1.f)*255+.5f)<<(16-8*i);
        c=out;
    });
}
inline void frame(std::vector<Color>& p,int w,int h,int which,const std::string& place){
    if(which==none)return;
    constexpr Color paper=0xfffbf8f1u;
    const int side=which==wide?0:int(std::lround(w*.022f)),
        top=which==wide?int(std::lround((h-w/2.39f)/2)):side,below=which==postcard?int(std::lround(h*.125f)):top;
    each(p,w,h,[&](Color& c,int x,int y){
        if(x>=side&&x<w-side&&y>=top&&y<h-below)return;
        c=which==wide?0xff000000u:paper;
    });
    if(which!=postcard||place.empty())return;
    // The place's name in the lettering of the credits.
    const float k=h/180.f;
    std::string known;
    for(char c:place)if(c>=32&&c<127)known+=c;
    const auto s=Roll::slab(Roll::set(known,w*.5f,h-below*.5f+3.4f*k,6.8f*k,.5f*k,false,true,1),std::max(1,int(k)),false);
    for(int y=0;y<s.h;y++)for(int x=0;x<s.w;x++){
        const int X=s.x+x,Y=s.y+y;
        if(X<0||Y<0||X>=w||Y>=h)continue;
        const float a=s.ink[size_t(y)*s.w+x]/255.f;
        Color& c=p[size_t(Y)*w+X],out=0xff000000u;
        for(int n:{0,8,16})out|=Color((c>>n&255)*(1-a)+(0x382f38u>>n&255)*a+.5f)<<n;
        c=out;
    }
}
}
