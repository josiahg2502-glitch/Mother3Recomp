#pragma once
// Surface detail for everything that stands on the ground (uKind 1). The art is cut into its
// painted patches once: every plank, tile, brick or leaf clump gets a material, a direction and a
// seed. The shader then draws grain, leaves, chips, sheen and lit edges into it, as crisp marks
// half a map pixel wide.
#include "hd2d.hpp"
#include <cmath>
#include <vector>

namespace things {

enum Material {None,Leaf,Bark,Wood,Tile,Stone,Plaster,Metal,Paint};

// r: seed of the patch, g: direction (0..pi), b: material*16 + how wide the patch is
inline std::vector<uint32_t> patches(const Image& art,int kind,int eave){
    const int w=art.w,h=art.h,n=w*h;
    struct Patch {int area=0,rim=0;double x=0,y=0,xx=0,yy=0,xy=0;Color c=0;int material=None;float ax=0,ay=0,thin=0;bool net=false;};
    std::vector<int> id(n,-1);std::vector<Patch> all;std::vector<int> stack;
    auto close=[](Color a,Color b){
        int d=0;for(int s:{0,8,16})d=std::max(d,std::abs(int(a>>s&255)-int(b>>s&255)));return d<14;
    };
    for(int i=0;i<n;i++){
        if(id[i]>=0||!art.pixel[i])continue;
        Patch p;p.c=art.pixel[i];const int me=int(all.size());
        id[i]=me;stack.assign(1,i);
        while(!stack.empty()){
            const int j=stack.back(),x=j%w,y=j/w;stack.pop_back();
            p.area++;p.x+=x;p.y+=y;p.xx+=double(x)*x;p.yy+=double(y)*y;p.xy+=double(x)*y;
            auto go=[&](int k){
                if(!art.pixel[k]||!close(art.pixel[k],p.c))p.rim++;
                else if(id[k]<0){id[k]=me;stack.push_back(k);}
            };
            if(x)go(j-1);
            if(x<w-1)go(j+1);
            if(y)go(j-w);
            if(y<h-1)go(j+w);
        }
        all.push_back(p);
    }
    for(auto& p:all){
        const double a=p.area,my=p.y/a,mx=p.x/a,xx=p.xx/a-mx*mx+.08,yy=p.yy/a-my*my+.08,xy=p.xy/a-mx*my;
        const double t=xx+yy,d=std::sqrt((xx-yy)*(xx-yy)+4*xy*xy),big=(t+d)/2,small=std::max(.05,(t-d)/2);
        const double lean=std::atan2(2*xy,xx-yy),sure=1-std::sqrt(small/big);
        // Twice the angle, so that opposite directions add up. Longer patches know better.
        p.ax=float(std::cos(lean)*sure);p.ay=float(std::sin(lean)*sure);p.thin=float(std::sqrt(small)*3.5);
        // A net of strips is wide as a whole, but not a wide surface.
        const float strip=3.2f*p.area/std::max(1,p.rim);p.net=strip<p.thin*.5f&&p.area>40;p.thin=std::min(p.thin,strip);
        const float r=(p.c>>16&255)/255.f,g=(p.c>>8&255)/255.f,b=(p.c&255)/255.f;
        const float v=std::max({r,g,b}),low=std::min({r,g,b}),s=v>0?(v-low)/v:0;
        float hue=0;
        if(v>low)hue=60*(v==r?std::fmod((g-b)/(v-low)+6,6.f):v==g?(b-r)/(v-low)+2:(r-g)/(v-low)+4);
        const bool warm=hue>8&&hue<48&&s>.16f,green=hue>70&&hue<190&&s>.15f;
        const bool longish=sure>.45,roof=kind==2&&my<eave;
        if(v<.21f||(v<.28f&&s<.35f))p.material=None;
        else if(kind==1)p.material=warm&&my>h*.5f?Bark:Leaf;
        else if(green&&p.area<150&&(hue>95&&s<.8f))p.material=Leaf;
        else if((roof&&p.net&&hue>70)||(!roof&&warm&&s>.66f&&v>.8f))p.material=Paint; // signs, lacquer
        else if(roof&&!(s<.14f&&v>.8f))p.material=s<.12f?Metal:Tile;
        else if(warm&&s<.85f&&(longish||p.area>90))p.material=v>.9f&&s<.24f?Plaster:Wood;
        else if(warm&&s<.7f)p.material=kind==0&&p.area>60?Stone:Wood;
        else if(s<.22f)p.material=v>.8f?Plaster:longish&&p.thin<7?Metal:Stone;
        else p.material=s>.45f||v>.6f?Paint:Stone;
    }
    // Compact patches lie the way their surroundings do; green is leaves only where it is busy.
    auto tone=[&](int x,int y){const Color c=art.get(x,y);return float((c>>16&255)*3+(c>>8&255)*5+(c&255))/9;};
    std::vector<float> sum[6];for(auto& t:sum)t.assign(size_t(w+1)*(h+1),0);
    for(int y=0;y<h;y++){float row[6]={};for(int x=0;x<w;x++){
        const int k=id[y*w+x];
        if(k>=0&&all[k].material){
            row[0]+=all[k].ax;row[1]+=all[k].ay;
            if(all[k].material==Leaf){row[2]++;if(x&&id[y*w+x-1]!=k)row[3]++;if(y&&id[(y-1)*w+x]!=k)row[3]++;}
        }
        const float gx=tone(x+1,y)-tone(x-1,y),gy=tone(x,y+1)-tone(x,y-1);
        if(k>=0){row[4]+=gy*gy-gx*gx;row[5]-=2*gx*gy;}
        for(int t=0;t<6;t++)sum[t][size_t(y+1)*(w+1)+x+1]=sum[t][size_t(y)*(w+1)+x+1]+row[t];
    }}
    auto box=[&](int t,int mx,int my,int rx,int ry){
        const int x0=std::max(0,mx-rx),x1=std::min(w,mx+rx+1),y0=std::max(0,my-ry),y1=std::min(h,my+ry+1);const auto& s=sum[t];
        return s[size_t(y1)*(w+1)+x1]-s[size_t(y0)*(w+1)+x1]-s[size_t(y1)*(w+1)+x0]+s[size_t(y0)*(w+1)+x0];
    };
    auto around=[&](const Patch& p,int t){return box(t,int(p.x/p.area),int(p.y/p.area),14,10);};
    auto way=[](float ax,float ay){
        float turn=std::atan2(ay,ax)/2;if(turn<0)turn+=3.14159265f;
        // Nearly level and nearly upright grain runs along the pixels.
        for(float straight:{0.f,1.5707963f,3.14159265f})if(std::abs(turn-straight)<.13f)turn=straight;
        return uint32_t(turn/3.14159265f*256+.5f)&255;
    };
    std::vector<uint32_t> code(all.size()),out(n);
    for(size_t k=0;k<all.size();k++){
        Patch& p=all[k];
        if(p.material==Leaf&&kind!=1&&(around(p,2)<90||around(p,3)<around(p,2)*.35f))p.material=Paint;
        float ax=p.ax,ay=p.ay;
        if(ax*ax+ay*ay<.2f)ax=around(p,0),ay=around(p,1);
        const uint32_t seed=uint32_t(k*157+61)&255,wide=uint32_t(std::clamp(p.thin,0.f,60.f)/4);
        code[k]=0xff000000u|seed<<16|way(ax,ay)<<8|(uint32_t(p.material)*16+wide);
    }
    for(int i=0;i<n;i++)if(id[i]>=0){
        out[i]=code[id[i]];
        // Along the strips of a net the grain turns with them, in a few fixed directions.
        if(all[id[i]].net)out[i]=(out[i]&~0xff00u)|((way(box(4,i%w,i/w,6,6),box(5,i%w,i/w,6,6))+8)&0xf0u)<<8;
    }
    return out;
}

inline const char* const kDetail=R"(
uniform sampler2D uPatch; uniform float uSort; uniform vec4 uFold; uniform vec4 uOrigin;
float thRand(vec2 p){ vec3 q=fract(vec3(p.xyx)*.1031); q+=dot(q,q.yzx+33.33); return fract((q.x+q.y)*q.z); }
float thNoise(vec2 p){ vec2 i=floor(p),f=fract(p); f=f*f*(3.-2.*f);
    return mix(mix(thRand(i),thRand(i+vec2(1,0)),f.x),mix(thRand(i+vec2(0,1)),thRand(i+vec2(1,1)),f.x),f.y); }
float thTone(sampler2D art,vec2 uv,float lod){ vec4 c=textureLod(art,uv/uFold.wx,lod); return dot(c.rgb,vec3(.35,.5,.15)); }
float thBody(sampler2D art,vec2 uv,float lod){ vec2 e=min(uv,uFold.wx-uv); return textureLod(art,uv/uFold.wx,lod).a*clamp(min(e.x,e.y)*.2+.5,0.,1.); }
// Leaves lie over each other like scales, each one lit at its upper left and dark below its tip.
float leaves(vec2 p){
    vec2 g=floor(p); float o=-1.,top=-1.;
    for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++){
        vec2 c=g+vec2(i,j); float r=thRand(c),k=thRand(c+47.);
        vec2 d=p-c-.5-(vec2(r,k)-.5)*.8; float t=(k-.5)*2.4-.49; d=mat2(cos(t),sin(t),-sin(t),cos(t))*d;
        float y=d.y+.1, wide=.46*(1.-smoothstep(-.1,.75,y))*smoothstep(-.62,-.3,y);
        if(wide>abs(d.x)&&r+float(j)*.3>top){ top=r+float(j)*.3; o=r>.35&&d.x+d.y*1.2<-.18?1.:d.y>.24?-.45:0.; }
    }
    return o;
}
// One streak of a row: long dashes, most of them plain.
float streak(float x,float row,float len){
    x=x/len+thRand(vec2(row,3.))*37.; float i=floor(x),h=thRand(vec2(i,row)),e=fract(x),n=.45+.5*thRand(vec2(row,i+9.));
    return e>n?0.:h<.30?-1.:h<.46?-.5:h>.86?.75:0.;
}
// The marks at one fine pixel.
float thingMark(vec2 uv){
    vec4 m=floor(texelFetch(uPatch,ivec2(clamp(uv,vec2(0),uFold.wx-1.)),0)*255.+.5);
    float kind=floor(m.b/16.),size=mod(m.b,16.)*4.; vec2 far=floor(uOrigin.xz*.5);
    if(kind<.5) return 0.;
    float seed=m.r+floor(thRand(far)*64.),tone=thRand(vec2(seed,7.))-.5;
    float a=m.g/256.*3.14159265; vec2 q=m.g<1.?uv:m.g==128.?uv.yx:mat2(cos(a),-sin(a),sin(a),cos(a))*uv;   // x along, y across
    vec2 cell=floor(uv*2.);
    if(kind==1.) return leaves(mat2(.88,.47,-.47,.88)*uv/vec2(3.6,3.3)+far)*.12+(floor(thNoise(uv*.17+far)*3.)-1.)*.06-.07;
    if(kind==2.){ float r=floor(uv.x*2.+sin(uv.y*.35)*1.2); return streak(uv.y+seed,r+seed,6.)*.17; }
    if(kind==3.||(kind==4.&&size<12.)){
        float row=floor(q.y*2.),d=streak(q.x+seed*3.1,row+seed*17.,kind==3.?15.:8.)*(kind==3.?.15:.11)+tone*.12;
        return d;
    }
    if(kind==4.){
        // A bare roof stays bare: only its grain, no joints the art does not have.
        return streak(q.x+seed*3.1,floor(q.y*2.)+seed*17.,17.)*.07;
    }
    if(kind==5.){
        vec2 p=uv+seed*vec2(3.7,1.9),c=floor(p*2.)*.5;
        float d=(floor(thNoise(c*.33)*4.)-1.5)*.055+tone*.08;
        return d;
    }
    if(kind==6.){
        float d=thNoise(uv*vec2(.07,.13)+far)>.56?-.035:.012; vec2 c=vec2(floor(uv.x/2.5+thRand(vec2(cell.y,1.))*9.),cell.y); float r=thRand(c+far);
        return r>.965?d-.09:r<.03?d+.05:d;
    }
    if(kind==7.) return streak(q.x+seed,floor(q.y*2.)+seed,9.)*.08;
    return 0.;   // painted boards and lettering stay plain
}
// The flat paint of a thing with its material, lit edges and body. w: map pixels per screen pixel.
vec3 thingDetail(sampler2D art,vec2 uv,vec3 c,float w){
    float V=max(c.r,max(c.g,c.b)),solid=smoothstep(.20,.30,V),L=dot(c,vec3(.35,.5,.15)),d=0.;
    if(solid<=0.) return c;
    if(uTrue>.5) d=.7*uEase*thingMark(floor(uv)+.5);
    else for(int i=0;i<4;i++) d+=.25*thingMark((floor((uv+(vec2(i&1,i>>1)-.5)*w*.5)*2.)+.5)*.5);
    d*=.45*(1.-smoothstep(.4,1.,w));   // the paint leads, our marks only whisper
    float kind=floor(floor(texelFetch(uPatch,ivec2(clamp(uv,vec2(0),uFold.wx-1.)),0).b*255.+.5)/16.);
    bool tree=uSort>.5&&uSort<1.5;
    // Edges: what lies right below a line catches the sun, what ends at one is shaded.
    float r=max(1.,w*1.2);
    vec4 e=smoothstep(.10,.28,L-vec4(thTone(art,uv-vec2(r,0),0.),thTone(art,uv-vec2(0,r),0.),thTone(art,uv+vec2(r,0),0.),thTone(art,uv+vec2(0,r),0.)));
    float light=max(e.x*.7,e.y),dark=max(e.z*.8,e.w);
    d+=(light*(1.-dark)*.15-dark*(1.-light)*.16)*(kind==1.?.5:1.)*mix(1.,uEase,uTrue);
    // The body: round where the silhouette is round, darker at the foot.
    float s=tree?7.:min(6.,min(uFold.x,uFold.w)*.14),lod=clamp(log2(s*4.),2.,5.);
    vec2 n=vec2(thBody(art,uv+vec2(s,0),lod)-thBody(art,uv-vec2(s,0),lod),thBody(art,uv+vec2(0,s),lod)-thBody(art,uv-vec2(0,s),lod));
    float face=clamp(dot(n,vec2(.66,.75)),-1.,1.);
    float form=face*(uSort==2.?.08:tree?.16:.20);
    if(tree) form+=(.16-uv.y/uFold.x)*.20;
    form-=.10*(1.-smoothstep(0.,7.,uFold.x-uv.y)); form*=mix(1.,uEase,uTrue);
    if(uTrue>.5) return mix(c,min(c*(1.+d)*(1.+form),1.),solid);
    vec3 o=c*(1.+d)*(1.+form)*(1.+vec3(1.,.75,.35)*max(0.,face-.25)*.14);
    // Wood and leaves a little deeper than the cartridge's screen allowed.
    if(kind==3.||kind==2.) o*=vec3(1.,.955,.87);
    if(kind==1.) o=mix(vec3(dot(o,vec3(.35,.5,.15))),o,1.05);
    // Bright paint brightens only as far as its hue holds.
    return mix(c,o/max(1.,max(o.r,max(o.g,o.b))),solid);
}
)";
}
