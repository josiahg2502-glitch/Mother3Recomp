#pragma once
// Characters and foes in full color. Every pixel stays where the artist put it, hard and
// of one size. What grows is the palette: each of a sprite's 15 colors becomes a ramp that
// runs from warm light to rich shade, and the black outline takes on the color it encloses.
#include "look.hpp"
#include "rom.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <unordered_map>
#include <vector>

namespace sprite32 {
// How strong light and shade are beyond the plain version, to compare the two.
inline float bold(){static const float k=[]{const char* e=std::getenv("M3_HD2D_BOLD");return e?float(std::atof(e)):1.f;}();return look::own()?0.f:k;}
struct Hsv{float h,s,v;};
inline Hsv hsv(Color c){
    const float r=(c>>16&255)/255.f,g=(c>>8&255)/255.f,b=(c&255)/255.f,v=std::max({r,g,b}),d=v-std::min({r,g,b});
    float h=0;
    if(d>0)h=v==r?(g-b)/d:v==g?2+(b-r)/d:4+(r-g)/d;
    return {h<0?h*60+360:h*60,v>0?d/v:0,v};
}
inline Color rgb(Hsv c){
    c.h=std::fmod(c.h+720,360.f);c.s=std::clamp(c.s,0.f,1.f);c.v=std::clamp(c.v,0.f,1.f);
    auto part=[&](float n){const float k=std::fmod(n+c.h/60,6.f);return Color(255*c.v*(1-c.s*std::clamp(std::min(k,4-k),0.f,1.f))+.5f);};
    return 0xff000000u|part(5)<<16|part(3)<<8|part(1);
}
// Rosy cheeks are skin as well.
inline bool isSkin(const Hsv& c){return ((c.h>=6&&c.h<44)||((c.h>=344||c.h<6)&&c.v>.9f&&c.s<.42f))&&c.v>.66f&&c.s>.1f&&c.s<.56f;}
// A color t steps down (to -4) or up (to 2) its ramp. Shade is richer than black: yellow
// goes to amber, skin to rose, green to teal and blue to indigo. Red and pink stay red and pink.
inline Color ramp(Color base,float t){
    Hsv c=hsv(base);const bool gray=c.s<.06f,pale=c.s<.2f;
    if(t<0){
        const float k=std::min(1.f,-t*.235f)*(.45f+.55f*c.v);   // dark colors have less room below them
        if(gray){c.h=235;c.s+=.12f*k;c.v*=1-.34f*k;return rgb(c);}
        // Bright metal and stone of a greenish gray turn cool in the shade, not green.
        if(pale&&c.h>=75&&c.h<200){c.h+=(225-c.h)*std::min(1.f,2*k);c.s+=.08f*k;c.v*=1-.33f*k;return rgb(c);}
        if(pale){if(c.h>42&&c.h<75)c.h-=(c.h-32)*k;c.s+=.20f*k;c.v*=1-.32f*k;return rgb(c);}
        const bool skin=isSkin(c);
        if(c.h<100)c.h-=(c.h>42?22.f:6.f)*k;
        else if(c.h<270)c.h+=std::min(18*k,270-c.h);
        else if(c.h>320)c.h+=std::min(6*k,360-c.h);
        c.s+=(1-c.s)*(skin?.32f:.48f)*k;c.v*=1-(skin?.32f:.44f)*k;
    }else if(t>0){
        const float k=std::min(1.f,t*.40f);
        if(!gray&&c.h<100)c.h+=(55-c.h)*.14f*k;
        // Light lifts a color, it does not bleach it: dark fur stays dark fur.
        c.s*=1-(c.h>320||c.h<15?.16f:.34f)*k*c.v;c.v+=std::min((1-c.v)*k*std::min(1.f,.25f+c.v*.8f),.34f*k*c.v);
    }
    return rgb(c);
}

// turned, if given, tells how every pixel stands to the light, in steps of ramp(); -10 where there is a line.
inline Image shade(const Image& art,std::vector<float>* turned=nullptr,bool always=false){
    const int w=art.w,h=art.h,size=w*h;
    Image out=art;
    if(turned)turned->assign(size_t(size),0.f);
    int peak=0,opaque=0,inked=0,top=h;
    for(int i=0;i<size;i++)if(const Color c=art.pixel[i]){
        ++opaque;top=std::min(top,i/w);
        peak=std::max({peak,int(c>>16&255),int(c>>8&255),int(c&255)});
    }
    if(opaque<40||peak<40||(!always&&!look::modeled()))return out;
    // The outline is told by darkness, measured by the sprite's own light (nights are dim).
    std::vector<uint8_t> ink(size);
    for(int i=0;i<size;i++)if(const Color c=art.pixel[i])inked+=ink[i]=std::max({c>>16&255,c>>8&255,c&255})*255<72u*unsigned(peak);
    // Text, smoke and sparks have no outline, and stay as they are.
    if(inked*12<opaque||inked*10>opaque*8)return out;
    auto in=[&](int x,int y){return unsigned(x)<unsigned(w)&&unsigned(y)<unsigned(h);};
    auto solid=[&](int x,int y){return in(x,y)&&art.pixel[y*w+x];};
    // Nor does fire, whatever coals lie in it: it gives light and has no shaded side.
    int rim=0,dark=0,hot=0;
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        const int i=y*w+x;
        if(!art.pixel[i])continue;
        if(!ink[i]){const Hsv c=hsv(art.pixel[i]);hot+=(c.h<65||c.h>335)&&c.s>.3f&&c.v*255>.7f*peak;}
        if(solid(x-1,y)&&solid(x+1,y)&&solid(x,y-1)&&solid(x,y+1))continue;
        ++rim;dark+=ink[i];
    }
    if(dark*4<rim&&hot*10>opaque*8)return out;

    // Eyes and mouths lie on a face; they are no gap in its form.
    std::vector<int> todo;std::vector<uint8_t> seen(size),mark(size);
    for(int i=0;i<size;i++)if(ink[i]&&!seen[i]){
        bool open=false;todo.assign(1,i);seen[i]=1;
        for(size_t n=0;n<todo.size();n++){
            const int x=todo[n]%w,y=todo[n]/w;
            for(int v=-1;v<2;v++)for(int u=-1;u<2;u++){
                if(!solid(x+u,y+v)){open=true;continue;}
                const int j=(y+v)*w+x+u;
                if(ink[j]&&!seen[j])seen[j]=1,todo.push_back(j);
            }
        }
        if(!open)for(int j:todo)mark[j]=1;
    }

    // Forms: what the outline encloses (a head, a torso). Patches: one color inside a form.
    struct Part{int x0,y0,x1,y1,area;};
    std::vector<int> form(size,-1),patch(size,-1);std::vector<Part> forms,patches;
    auto fill=[&](std::vector<int>& of,std::vector<Part>& parts,auto&& same){
        for(int i=0;i<size;i++){
            if(!art.pixel[i]||ink[i]||of[i]>=0)continue;
            Part p{w,h,0,0,0};todo.assign(1,i);of[i]=int(parts.size());
            for(size_t n=0;n<todo.size();n++){
                const int x=todo[n]%w,y=todo[n]/w;++p.area;
                p.x0=std::min(p.x0,x);p.x1=std::max(p.x1,x+1);p.y0=std::min(p.y0,y);p.y1=std::max(p.y1,y+1);
                for(auto [u,v]:{std::pair{x-1,y},{x+1,y},{x,y-1},{x,y+1}}){
                    const int j=v*w+u;
                    if(in(u,v)&&art.pixel[j]&&!ink[j]&&of[j]<0&&same(todo[n],j))of[j]=int(parts.size()),todo.push_back(j);
                }
            }
            parts.push_back(p);
        }
    };
    std::vector<Hsv> tone(size);for(int i=0;i<size;i++)tone[i]=hsv(art.pixel[i]);
    // Shades of one material count as one patch.
    auto kin=[&](int a,int b){
        const Hsv &p=tone[a],&q=tone[b];
        if((p.s<.13f)!=(q.s<.13f)||isSkin(p)!=isSkin(q))return false;
        const float d=std::abs(p.h-q.h);
        return p.s<.13f?std::abs(p.v-q.v)<.35f:std::min(d,360-d)<22;
    };
    fill(form,forms,[](int,int){return true;});fill(patch,patches,kin);
    // Fire that touches somebody makes one figure with them, but it borders the air without an outline.
    std::vector<std::array<int,3>> edges(patches.size());
    for(int y=0;y<h;y++)for(int x=0;x<w;x++)if(const int i=y*w+x;patch[i]>=0){
        bool air=false,end=false;
        for(auto [u,v]:{std::pair{x-1,y},{x+1,y},{x,y-1},{x,y+1}})air|=in(u,v)&&!art.pixel[v*w+u],end|=in(u,v)&&patch[v*w+u]!=patch[i];
        auto& e=edges[patch[i]];const Hsv& c=tone[i];
        e[0]+=air;e[1]+=end;e[2]+=(c.h<65||c.h>335)&&c.s>.3f&&c.v*255>.7f*peak;
    }
    const auto burns=[&](int n){return patches[n].area>=30&&edges[n][0]*2>edges[n][1]&&edges[n][2]*10>patches[n].area*8;};

    std::vector<uint8_t> outer(size);                        // the line around the whole figure
    for(int y=0;y<h;y++)for(int x=0;x<w;x++)if(ink[y*w+x])
        outer[y*w+x]=!solid(x-1,y)||!solid(x+1,y)||!solid(x,y-1)||!solid(x,y+1);
    // A door, a hatch or a lamp sits on a large smooth body. It is no gap in it: the body does not turn
    // away from it, and it lies flat itself.
    std::vector<int> bearer(forms.size(),-1),rests(size,-1);
    std::vector<std::unordered_map<int,int>> around(forms.size());std::vector<int> rimOf(forms.size());
    for(int y=0;y<h;y++)for(int x=0;x<w;x++)if(const int g=form[y*w+x];g>=0)
        for(auto [u,v]:{std::pair{-1,0},{1,0},{0,-1},{0,1}}){
            int k=1;while(k<4&&in(x+k*u,y+k*v)&&ink[(y+k*v)*w+x+k*u])k++;
            if(in(x+k*u,y+k*v)&&form[(y+k*v)*w+x+k*u]==g)continue;
            const int f=in(x+k*u,y+k*v)?form[(y+k*v)*w+x+k*u]:-1;
            if(f>=0&&forms[f].area<8)continue;                   // its own slots and rivets
            rimOf[g]++;
            if(f>=0)around[g][f]++;
        }
    for(size_t g=0;g<forms.size();g++)if(forms[g].area>=12)for(auto [f,n]:around[g])
        if(forms[f].area>=300&&forms[g].area*2<forms[f].area&&n*10>=rimOf[g]*6)bearer[g]=f;
    for(int y=0;y<h;y++)for(int x=0;x<w;x++)if(const int g=form[y*w+x];g>=0&&bearer[g]>=0)
        for(int v=-2;v<3;v++)for(int u=-2;u<3;u++)if(in(x+u,y+v))
            if(const int j=(y+v)*w+x+u;(!u&&!v)||(ink[j]&&!outer[j]))rests[j]=bearer[g];

    // How a part turns to the light at the upper left: -1 its shaded rim, 1 its lit one.
    auto turn=[&](const std::vector<int>& of,int id,int x,int y,int r){
        int lit=0,all=0;
        for(int j=-r;j<=r;j++)for(int i=-r;i<=r;i++){
            const int side=2*i+3*j;                          // below zero: toward the light
            if(!side||i*i+j*j>r*r+1)continue;
            all+=std::abs(side);
            if(!in(x+i,y+j)||(of[(y+j)*w+x+i]!=id&&!mark[(y+j)*w+x+i]&&rests[(y+j)*w+x+i]!=form[y*w+x]))lit+=side<0?-side:-side;
        }
        // Missing neighbors on the lit side raise it, on the other side lower it.
        return all?2.f*lit/all:0.f;
    };
    // Somebody small stands in the light as one body: the side and the head toward it are brighter than
    // the back and the legs, whatever they wear.
    int foot=0;for(int i=size;i--;)if(art.pixel[i]){foot=i/w;break;}
    const bool person=foot-top>=12&&foot-top<=44&&opaque<1000;
    std::vector<std::array<int,2>> span(h,{w,-1});
    if(person)for(int y=0;y<h;y++)for(int v=std::max(0,y-1);v<=std::min(h-1,y+1);v++)for(int x=0;x<w;x++)
        if(art.pixel[v*w+x])span[y][0]=std::min(span[y][0],x),span[y][1]=std::max(span[y][1],x);
    const auto body=[&](int x,int y){
        if(!person||span[y][1]<=span[y][0])return 0.f;
        const float u=(2.f*x-span[y][0]-span[y][1])/std::max(8,span[y][1]-span[y][0]),v=float(y-top)/(foot-top);
        return std::round(std::clamp(-.95f*u+1.1f*(.38f-v),-1.3f,.8f)*8)/8;
    };
    // A carpet, a sign or a card fills its box to the corners: it is a flat thing, and no head of hair.
    const auto slab=[](const Part& f){const int a=f.x1-f.x0,b=f.y1-f.y0;return a>=14&&b>=14&&f.area*100>=a*b*96;};
    auto rnd=[](int a){return ((a*7919+4)%17+17)%17/17.f;};
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        const int i=y*w+x;const Color c=art.pixel[i];
        if(!c)continue;
        if(ink[i]){
            if(turned)(*turned)[i]=-10;
            // The outer line only: eyes, mouths and creases stay dark.
            bool edge=false;std::array<float,3> sum{};int n=0,near=0;
            for(int v=-1;v<2;v++)for(int u=-1;u<2;u++){
                if(!solid(x+u,y+v)){edge=true;continue;}
                ++near;
                const Color k=art.pixel[(y+v)*w+x+u];
                if(!ink[(y+v)*w+x+u]){for(int q=0;q<3;q++)sum[q]+=k>>(16-8*q)&255;++n;}
            }
            // A stray pixel outside the line, or a second one along it, goes with the line.
            if(edge&&!n&&near<=6)for(int r=2;r<4&&!n;r++)for(int v=-r;v<=r;v++)for(int u=-r;u<=r;u++)
                if(solid(x+u,y+v)&&!ink[(y+v)*w+x+u]){const Color k=art.pixel[(y+v)*w+x+u];for(int q=0;q<3;q++)sum[q]+=k>>(16-8*q)&255;++n;}
            if(edge&&n){
                Color mean=0xff000000u;for(int q=0;q<3;q++)mean|=Color(sum[q]/n)<<(16-8*q);
                Hsv o=hsv(ramp(mean,-3.2f));
                const float side=std::clamp((w*.5f-x)/std::max(6.f,w*.5f)+(h*.4f-y)/std::max(8.f,h*.7f),-1.f,1.f);
                o.s=o.s<.3f?o.s:std::min(.92f,o.s+.08f);o.v=(.30f+.07f*side)*peak/255.f;
                out.pixel[i]=rgb(o);
            }
            continue;
        }
        const Part& f=forms[form[i]];const Part& p=patches[patch[i]];
        if(p.area<4||f.area<8||burns(patch[i]))continue;                      // buttons, teeth, whites of eyes
        const int fr=std::clamp(std::min(f.x1-f.x0,f.y1-f.y0)/3,2,9),pr=std::clamp(std::min(p.x1-p.x0,p.y1-p.y0)/3,1,7);
        const bool skin=isSkin(tone[i]),flat=slab(f),crown=!skin&&!flat&&p.y0<=top+4&&p.area>24&&p.x1-p.x0<30;
        float t=turn(form,form[i],x,y,fr)*1.9f+turn(patch,patch[i],x,y,pr)*(crown?.9f:skin?.35f:.7f);
        // A plain area is broad daylight, not a mirror.
        t=t>0?t*1.15f:t*2.1f;
        if(crown){
            // Hair, fur and hats: tufts run out from the crown and end in soft dark tips.
            const float mid=(p.x0+p.x1)*.5f,ax=x+.5f-mid,ay=y-p.y0+2.f,angle=std::atan2(ax,ay+.8f);
            const float far=std::hypot(ax,ay)/std::max(6.f,float(p.y1-p.y0)),g=angle*std::max(3.f,(p.x1-p.x0)*.2f)+.3f*std::sin(far*5);
            const int lane=int(std::floor(g));const float in=g-lane,own=rnd(lane);
            if(far>.55f+.25f*own)t-=in<.45f?1.2f:.2f;
            if(std::abs(far-.40f-.08f*own)<.09f&&in>.35f&&ax<(p.x1-p.x0)*.28f)t+=1.0f;
        }
        // A fringe shades the forehead, and a chin the collar.
        if(skin&&y&&art.pixel[i-w]&&!ink[i-w]&&!isSkin(tone[i-w]))t-=1.1f;
        if(!skin&&y>1&&ink[i-w]&&solid(x,y-2)&&isSkin(tone[i-2*w]))t-=1.2f;
        if(bearer[form[i]]>=0)t*=.3f;
        if(flat)t*=.2f;
        // A slim edge of light where the figure ends toward the sun, one of shade where it ends away from
        // it, and the shade of whatever lies over a part: an arm over the body, a brim over the face.
        const bool sky=y&&outer[i-w],side=x&&outer[i-1],low=y<h-1&&outer[i+w],far=x<w-1&&outer[i+1];
        if(p.area>=10&&(sky||side)&&!low&&!far)t=std::max(t,0.f)+(skin?.6f:sky?.9f:.6f);
        else if(p.area>=10&&(low||far)&&!sky&&!side)t-=skin?.5f:.7f;
        const auto crease=[&](int k){return y>k&&ink[i-k*w]&&!outer[i-k*w]&&!mark[i-k*w]&&art.pixel[i-(k+1)*w]&&!ink[i-(k+1)*w]&&form[i-(k+1)*w]!=form[i]&&bearer[form[i]]!=form[i-(k+1)*w];};
        if(crease(1))t-=rests[i-w]==form[i]?.5f:skin?1.3f:.9f;
        else if(y>1&&!ink[i-w]&&form[i-w]==form[i]&&crease(2)&&rests[i-2*w]!=form[i])t-=skin?.5f:.4f;
        if(skin)t=std::clamp(t*.62f,-1.7f,.7f);
        else if(crown)t=std::max(t,-2.8f);
        t*=1+(skin?.12f:.34f)*bold();
        if(look::own())t*=.5f;
        t=std::round(std::clamp(t,-3.5f,1.9f)*3)/3;
        if(turned)(*turned)[i]=t;
        out.pixel[i]=ramp(c,t);
    }
    if(person&&bold()>0)for(int y=0;y<h;y++)for(int x=0;x<w;x++)if(Color& c=out.pixel[y*w+x];c){
        const int i=y*w+x;
        const float b=body(x,y)*(!ink[i]&&isSkin(tone[i])?.55f:1.f)*bold();
        // Warm where the sun is, a little cool where it is not.
        const float dark=std::max(0.f,-b),light=std::max(0.f,b),up[3]={.20f,.17f,.09f},down[3]={.22f,.21f,.13f};
        Color to=0xff000000u;
        for(int n=0;n<3;n++){
            const float v=float(c>>(16-8*n)&255);
            to|=Color(std::min(255.f,v*(1-down[n]*dark)*(1+up[n]*light))+.5f)<<(16-8*n);
        }
        c=to;
    }
    // Light and shade give a part its form, but on the whole it stays as bright as it was drawn.
    std::vector<std::array<float,2>> sum(patches.size());
    const auto bright=[](Color c){return .30f*float(c>>16&255)+.59f*float(c>>8&255)+.11f*float(c&255);};
    for(int i=0;i<size;i++)if(patch[i]>=0)sum[patch[i]][0]+=bright(art.pixel[i]),sum[patch[i]][1]+=bright(out.pixel[i]);
    for(int i=0;i<size;i++)if(patch[i]>=0&&sum[patch[i]][1]>0){
        Color& c=out.pixel[i];
        const float most=float(std::max({c>>16&255,c>>8&255,c&255,Color(1)}));
        const float k=std::min(std::clamp(sum[patch[i]][0]/sum[patch[i]][1],.97f,1.3f),255/most);
        Color to=0xff000000u;
        for(int s:{0,8,16})to|=Color(float(c>>s&255)*k+.5f)<<s;
        c=to;
    }
    return out;
}

// The same few poses come back every frame.
class Cache {
    size_t limit;
    std::unordered_map<uint64_t,Image> done;
public:
    explicit Cache(size_t limit=512):limit(limit){}
    uint64_t last=0;                   // what get() was asked for, to know it again
    const Image& get(const Image& art){
        uint64_t key=1469598103934665603u^uint64_t(art.w)<<32^uint64_t(look::style()*2+look::modeled())<<56;
        for(Color c:art.pixel)key=(key^c)*1099511628211u;
        if(done.size()>limit)done.clear();
        last=key;
        const auto [at,fresh]=done.try_emplace(key);
        if(fresh)at->second=shade(art);
        return at->second;
    }
};
}
