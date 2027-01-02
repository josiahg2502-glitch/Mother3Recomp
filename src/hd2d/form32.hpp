#pragma once
// Houses, trees and things in full color, by the same rule as the characters (sprite32): every
// pixel stays where the artist put it, and each flat color becomes a ramp from warm light to rich
// shade. Which step a pixel takes comes from the drawing alone: a thing inside its outline turns
// from the light at the upper left, and what stands proud of a wall shades it.
#include "sprite32.hpp"
#include "parallel.hpp"
#include <cstdint>

namespace form32 {
constexpr int zero=128,each=16;         // a step of the ramp, as stored

// Indoors some walls are painted nearly as dark as the outlines. Told by eye; the grays of real
// outlines, screens and doorways are not among them.
inline bool gloomy(Color c){
    switch(c&0xffffff){
        case 0x204120:case 0x002939:case 0x413139:case 0x410808:case 0x411800:case 0x391831:case 0x003131:case 0x184141:case 0x414141:return true;
    }
    return false;
}

// Per pixel zero+each*step; 0 where there is nothing.
// Of a building the broad surfaces lie behind its beams, sills and door frames.
// kind: 0 a thing or a room, 1 a tree, 2 a building, as everywhere. Of the open ground only what a
// black line encloses gets a form, and none of the land: that is what `land` says of a pixel.
// There a hole is where something stands before it, and nothing is known.
// want: only the forms with such a pixel are asked for. level: a pane or a hole in the wall, which only its frame shades.
// past: the land goes on mirrored beyond the map, and the light does not. There it is lit as seen in that
// mirror: past[0] beyond the left and right edge, past[1] beyond the upper and lower one, "beyond" deep.
constexpr int beyond=200;
inline std::vector<uint8_t> steps(const Image& art,int kind,const std::vector<uint8_t>& land={},const std::vector<uint8_t>& want={},const std::vector<uint8_t>& level={},std::array<std::vector<uint8_t>,2>* past=nullptr){
    const int w=art.w,h=art.h,size=w*h;
    const bool open=!land.empty()||!want.empty();      // of the country, which goes on past the edge of the map
    std::vector<uint8_t> out(size),ink(size);
    for(int i=0;i<size;i++)if(const Color c=art.pixel[i])out[i]=zero,ink[i]=std::max({c>>16&255,c>>8&255,c&255})<72;
    // Where such a color is broad it is a wall. A thin stroke of it is still a line.
    if(!open&&!kind){
        std::vector<uint8_t> wall(size);
        for(int y=0;y+6<=h;y++)for(int x=0;x+6<=w;x++){
            const Color c=art.pixel[y*w+x];
            if(!gloomy(c))continue;
            bool all=true;
            for(int d=0;d<36&&all;d++)all=art.pixel[(y+d/6)*w+x+d%6]==c;
            if(all)for(int d=0;d<36;d++)wall[(y+d/6)*w+x+d%6]=1;
        }
        std::vector<int> edge;
        for(int i=0;i<size;i++)if(wall[i])ink[i]=0,edge.push_back(i);
        for(size_t n=0;n<edge.size();n++){
            const int i=edge[n],x=i%w,y=i/w;
            for(auto [u,v]:{std::pair{x-1,y},{x+1,y},{x,y-1},{x,y+1}})
                if(unsigned(u)<unsigned(w)&&unsigned(v)<unsigned(h)&&ink[v*w+u]&&art.pixel[v*w+u]==art.pixel[i])ink[v*w+u]=0,edge.push_back(v*w+u);
        }
    }
    struct Part{int x0,y0,x1,y1,area;std::vector<uint8_t> hole;};
    std::vector<int> form(size,-1),patch(size,-1),todo;std::vector<Part> forms,patches;
    auto fill=[&](std::vector<int>& of,std::vector<Part>& parts,auto&& same){
        for(int i=0;i<size;i++){
            if(!art.pixel[i]||ink[i]||of[i]>=0||(&of!=&form&&forms[form[i]].area<8))continue;
            Part p{w,h,0,0,0,{}};todo.assign(1,i);of[i]=int(parts.size());
            for(size_t n=0;n<todo.size();n++){
                const int j=todo[n],x=j%w,y=j/w;++p.area;
                p.x0=std::min(p.x0,x);p.x1=std::max(p.x1,x+1);p.y0=std::min(p.y0,y);p.y1=std::max(p.y1,y+1);
                auto go=[&](int k){if(art.pixel[k]&&!ink[k]&&of[k]<0&&same(j,k))of[k]=of[j],todo.push_back(k);};
                if(x)go(j-1);
                if(x<w-1)go(j+1);
                if(y)go(j-w);
                if(y<h-1)go(j+w);
            }
            parts.push_back(p);
        }
    };
    fill(form,forms,[](int,int){return true;});
    // A crown is one form, even where its outline cuts off a shoulder of it. That is no leaf of its own.
    if(kind==1&&!open&&!forms.empty()){
        std::vector<std::array<double,3>> mean(forms.size());
        for(int i=0;i<size;i++)if(form[i]>=0)for(int c=0;c<3;c++)mean[form[i]][c]+=double(art.pixel[i]>>(16-8*c)&255)/forms[form[i]].area;
        const auto tint=[&](size_t f){return sprite32::hsv(0xff000000u|Color(mean[f][0])<<16|Color(mean[f][1])<<8|Color(mean[f][2]));};
        size_t crown=0;
        for(size_t f=1;f<forms.size();f++)if(forms[f].area>forms[crown].area)crown=f;
        const auto leaf=tint(crown);
        std::vector<uint8_t> join(forms.size());
        for(size_t f=0;f<forms.size();f++)if(f!=crown&&forms[f].area>=40){
            const float d=std::abs(tint(f).h-leaf.h);join[f]=std::min(d,360-d)<24;
        }
        Part& all=forms[crown];
        for(size_t f=0;f<forms.size();f++)if(join[f]){
            all.x0=std::min(all.x0,forms[f].x0);all.x1=std::max(all.x1,forms[f].x1);all.y0=std::min(all.y0,forms[f].y0);all.y1=std::max(all.y1,forms[f].y1);
            all.area+=forms[f].area;forms[f].area=0;
        }
        for(int i=0;i<size;i++)if(form[i]>=0&&join[form[i]])form[i]=int(crown);
    }
    if(!land.empty()){
        std::vector<std::array<int,3>> rim(forms.size());
        for(int y=0;y<h;y++)for(int x=0;x<w;x++)if(const int i=y*w+x,f=form[i];f>=0){
            rim[f][2]+=land[i];
            for(auto [u,v]:{std::pair{x-1,y},{x+1,y},{x,y-1},{x,y+1}})
                if(unsigned(u)>=unsigned(w)||unsigned(v)>=unsigned(h)||(form[v*w+u]!=f&&art.pixel[v*w+u]))
                    rim[f][0]++,rim[f][1]+=unsigned(u)<unsigned(w)&&unsigned(v)<unsigned(h)&&ink[v*w+u];
        }
        for(size_t f=0;f<forms.size();f++)
            if(rim[f][1]*10<rim[f][0]*8||rim[f][2]*20>forms[f].area||forms[f].area>9000)forms[f].area=0;
    }
    if(!want.empty()){
        std::vector<uint8_t> asked(forms.size());
        for(int i=0;i<size;i++)if(want[i]&&form[i]>=0)asked[form[i]]=1;
        for(size_t f=0;f<forms.size();f++)if(!asked[f])forms[f].area=0;
    }
    // The rest is about those that are left.
    std::vector<sprite32::Hsv> tone(size);
    for(int i=0;i<size;i++)if(form[i]>=0&&forms[form[i]].area>=8)tone[i]=sprite32::hsv(art.pixel[i]);
    fill(patch,patches,[&](int a,int b){
        const auto &p=tone[a],&q=tone[b];
        if((p.s<.13f)!=(q.s<.13f))return false;
        const float d=std::abs(p.h-q.h);
        return p.s<.13f?std::abs(p.v-q.v)<.35f:std::min(d,360-d)<22&&std::abs(p.v-q.v)<.45f;
    });
    // How far it is to where a part ends. Most of a wall is far from any edge, and plain.
    auto reach=[&](const std::vector<int>& of){
        std::vector<uint8_t> d(size);
        auto at=[&](int x,int y,int id){
            if(unsigned(x)>=unsigned(w)||unsigned(y)>=unsigned(h))return open?30:0;
            return of[y*w+x]==id?int(d[y*w+x]):0;
        };
        for(int y=0;y<h;y++)for(int x=0;x<w;x++)if(const int id=of[y*w+x];id>=0)
            d[y*w+x]=uint8_t(std::min({at(x-1,y,id),at(x,y-1,id),at(x-1,y-1,id),at(x+1,y-1,id),30})+1);
        for(int y=h;y--;)for(int x=w;x--;)if(const int id=of[y*w+x];id>=0)
            d[y*w+x]=uint8_t(std::min(int(d[y*w+x]),std::min({at(x+1,y,id),at(x,y+1,id),at(x+1,y+1,id),at(x-1,y+1,id)})+1));
        return d;
    };
    const auto formReach=reach(form),patchReach=reach(patch);
    // What lies on a surface or reaches into it, like a plate on a table or a door in its wall, is no
    // end of it. Per part the places that are not its own though it goes on at both sides of them.
    auto holes=[&](const std::vector<int>& of,std::vector<Part>& parts){
        std::vector<int> x0,x1,y0,y1;
        for(size_t id=0;id<parts.size();id++){
            Part& p=parts[id];const int W=p.x1-p.x0,H=p.y1-p.y0;
            if(p.area<60||p.area==W*H)continue;
            x0.assign(H,W);x1.assign(H,-1);y0.assign(W,H);y1.assign(W,-1);
            auto own=[&](int x,int y){return of[(y+p.y0)*w+x+p.x0]==int(id);};
            for(int y=0;y<H;y++)for(int x=0;x<W;x++)if(own(x,y))
                x0[y]=std::min(x0[y],x),x1[y]=x,y0[x]=std::min(y0[x],y),y1[x]=y;
            p.hole.assign(size_t(W)*H,0);
            for(int y=0;y<H;y++)for(int x=0;x<W;x++)
                p.hole[size_t(y)*W+x]=!own(x,y)&&((x>x0[y]&&x<x1[y])||(y>y0[x]&&y<y1[x]));
        }
    };
    if(kind!=1)holes(form,forms),holes(patch,patches);     // the gaps of a crown are gaps
    auto on=[&](const Part& p,int x,int y){
        return !p.hole.empty()&&x>=p.x0&&x<p.x1&&y>=p.y0&&y<p.y1&&p.hole[size_t(y-p.y0)*(p.x1-p.x0)+x-p.x0];
    };
    // Whatever is broad somewhere is a surface, however much of it a door takes away.
    std::vector<uint8_t> broad(patches.size());
    for(int i=0;i<size;i++)if(patch[i]>=0)broad[patch[i]]=std::max(broad[patch[i]],patchReach[i]);
    // A slip of paint where two of them meet, like the worn edge between a floor and its wall, lies flat too.
    std::vector<uint8_t> lies(patches.size());
    if(!open&&!kind){
        std::vector<std::array<int,2>> beside(patches.size(),std::array<int,2>{-1,-1});
        std::vector<std::array<int,2>> rim(patches.size());     // all of it, and what of it has a line or a thing
        for(int y=0;y<h;y++)for(int x=0;x<w;x++)if(const int id=patch[y*w+x];id>=0&&broad[id]<9)
            for(auto [u,v]:{std::pair{x-1,y},{x+1,y},{x,y-1},{x,y+1}}){
                const int o=unsigned(u)<unsigned(w)&&unsigned(v)<unsigned(h)?patch[v*w+u]:-1;
                if(o==id)continue;
                rim[id][0]++;
                if(o<0||broad[o]<9)rim[id][1]++;
                else if(auto& b=beside[id];b[0]<0||b[0]==o)b[0]=o;
                else b[1]=o;
            }
        for(size_t id=0;id<patches.size();id++)lies[id]=rim[id][1]*4<rim[id][0]&&beside[id][1]>=0;
    }
    // Lettering on a sign is painted on: thin strokes with much black between them. It shades nothing,
    // unlike the sill, the beam or the window frame that stands proud of its wall.
    std::vector<uint8_t> flat(size);
    if(kind==2)for(size_t id=0;id<patches.size();id++){
        const Part& p=patches[id];
        if(p.hole.empty()||broad[id]<4||p.area<420)continue;
        const int W=p.x1-p.x0,H=p.y1-p.y0;
        std::vector<uint8_t> left=p.hole;
        for(int s=0;s<W*H;s++)if(left[s]){
            int y0=H,y1=0,x0=W,x1=0,black=0,thick=0;left[s]=0;todo.assign(1,s);
            for(size_t n=0;n<todo.size();n++){
                const int x=todo[n]%W,y=todo[n]/W,i=(y+p.y0)*w+x+p.x0;
                y0=std::min(y0,y);y1=std::max(y1,y);x0=std::min(x0,x);x1=std::max(x1,x);
                if(ink[i])black++;
                else thick=std::max(thick,patch[i]>=0?int(patchReach[i]):1);
                for(int v=std::max(y-1,0);v<=std::min(y+1,H-1);v++)for(int u=std::max(x-1,0);u<=std::min(x+1,W-1);u++)
                    if(left[v*W+u])left[v*W+u]=0,todo.push_back(v*W+u);
            }
            if(thick<=2&&black*3>int(todo.size())&&y1-y0>=5&&y1-y0<24&&x1-x0>=3)
                for(int k:todo)flat[(k/W+p.y0)*w+k%W+p.x0]=1;
        }
    }
    auto turn=[&](const std::vector<int>& of,const std::vector<Part>& parts,const std::vector<uint8_t>& far,int x,int y,int r,int sx,int sy){
        const int id=of[y*w+x];
        if(far[y*w+x]>r||(&of==&patch&&lies[id]))return 0.f;
        // Where two broad surfaces meet without a line, as the floor of a cave and its wall do, neither bulges.
        const bool meets=!open&&!kind&&&of==&patch&&broad[id]>=9;
        auto other=[&](int k){return of[k]!=id&&!(meets&&of[k]>=0&&(broad[of[k]]>=9||lies[of[k]]));};
        int lit=0,all=0;
        for(int j=-r;j<=r;j++)for(int i=-r;i<=r;i++){
            const int side=2*i*sx+3*j*sy;                    // below zero: toward the light
            if(!side||i*i+j*j>r*r+1)continue;
            all+=std::abs(side);
            if(open){
                const int k=std::clamp(y+j,0,h-1)*w+std::clamp(x+i,0,w-1);
                if(of[k]!=id&&(land.empty()||art.pixel[k])&&!on(parts[id],k%w,k/w))lit-=side;
            }else if(unsigned(x+i)>=unsigned(w)||unsigned(y+j)>=unsigned(h)||(other((y+j)*w+x+i)&&!on(parts[id],x+i,y+j)))lit-=side;
        }
        return all?2.f*lit/all:0.f;
    };
    // sx, sy: -1 where the picture is seen in a mirror.
    auto step=[&](int x,int y,int sx,int sy)->uint8_t{
        const int i=y*w+x;
        if(!art.pixel[i]||ink[i])return out[i];
        const Part& f=forms[form[i]];
        if(f.area<8||(!want.empty()&&!want[i]))return out[i];
        const Part& p=patches[patch[i]];
        if(p.area<4)return out[i];
        const int fw=std::min(f.x1-f.x0,f.y1-f.y0),pw=std::min(p.x1-p.x0,p.y1-p.y0);
        float t=0;
        const bool wide=broad[patch[i]]>=9;
        const bool pane=!level.empty()&&level[i];
        if(pane||(kind==2&&broad[patch[i]]>=4&&pw>=20&&p.area>=420)){
            int up=0,left=0;
            while(up<5&&y-up-1>=0&&patch[i-(up+1)*w]==patch[i])up++;
            while(left<3&&x-left-1>=0&&patch[i-left-1]==patch[i])left++;
            if(pane&&on(p,x,y-up-1))up=5;           // what hangs before it is far from it
            if(pane&&on(p,x-left-1,y))left=3;
            t=-std::max(up<5&&y-up>0&&ink[i-(up+1)*w]&&!flat[i-(up+1)*w]?(5-up)*.45f:0.f,left<3&&x-left>0&&ink[i-left-1]&&!flat[i-left-1]?(3-left)*.5f:0.f);
        }else{
            t=turn(form,forms,formReach,x,y,std::clamp(fw/3,1,wide?4:8),sx,sy)*1.7f+turn(patch,patches,patchReach,x,y,std::clamp(pw/3,1,wide?4:6),sx,sy)*.8f;
            t=t>0?t*1.15f:t*(wide?1.1f:1.7f);
            // What has an outline stands on it and casts a little shade; letters are only painted on.
            for(int k=1;k<4;k++)if(on(p,x,y-k*sy)){if(ink[i-k*sy*w])t-=(4-k)*.5f;break;}
            for(int k=1;k<3;k++)if(on(p,x-k*sx,y)){if(ink[i-k*sx])t-=(3-k)*.6f;break;}
        }
        // As on the characters, a slim edge of light where a thing ends toward the sun and one of shade
        // where it ends away from it. A room and the land have no such end.
        if(!open&&!pane&&p.area>=10){
            const auto ends=[&](int u,int v){                 // its line lies there, and nothing behind it
                return unsigned(x+2*u)<unsigned(w)&&unsigned(y+2*v)<unsigned(h)?ink[i+v*w+u]&&!art.pixel[i+2*v*w+2*u]:unsigned(x+u)<unsigned(w)&&unsigned(y+v)<unsigned(h)&&ink[i+v*w+u]&&w<240;
            };
            const bool sky=ends(0,-1),side=ends(-1,0),low=ends(0,1),far=ends(1,0);
            if((sky||side)&&!low&&!far)t=std::max(t,0.f)+(sky?.8f:.5f);
            else if((low||far)&&!sky&&!side)t-=.5f;
        }
        t=std::round(std::clamp(t,-3.f,1.5f)*2)*.5f;
        return uint8_t(zero+int(t*each));
    };
    std::vector<uint8_t> plain=out;
    if(past)for(auto& v:*past)v=out;
    parallel::rows(h,[&](int from,int to){for(int y=from;y<to;y++)for(int x=0;x<w;x++){
        const int i=y*w+x;
        plain[i]=step(x,y,1,1);
        if(past&&(x<beyond||x>=w-beyond))(*past)[0][i]=step(x,y,-1,1);
        if(past&&(y<beyond||y>=h-beyond))(*past)[1][i]=step(x,y,1,-1);
    }});
    return plain;
}

// sprite32::ramp for the graphics card, without its case for skin. Gray stone and plaster stay
// closer to gray than a white coat does.
inline const char* const kRamp=R"(
vec3 ramp32(vec3 base,float t){
    float v=max(base.r,max(base.g,base.b)),d=v-min(base.r,min(base.g,base.b)),h=0.;
    if(abs(t)<.02||v<=0.) return base;
    if(d>0.) h=60.*(v==base.r?(base.g-base.b)/d:v==base.g?2.+(base.b-base.r)/d:4.+(base.r-base.g)/d); if(h<0.) h+=360.;
    float s=d/v; bool gray=s<.06,pale=s<.2;
    if(t<0.){
        float k=min(1.,-t*.235)*(.45+.55*v);
        if(gray){ h=235.; s+=.09*k; v*=1.-.42*k; }
        else if(pale&&h>=75.&&h<200.){ h+=(225.-h)*min(1.,2.*k); s+=.06*k; v*=1.-.41*k; }
        else if(pale){ if(h>42.&&h<75.) h-=(h-32.)*k; s+=.13*k; v*=1.-.40*k; }
        else { h+=h<100.?-(h>42.?26.:11.)*k:h<280.?min(24.*k,280.-h):h>320.?min(6.*k,360.-h):0.; s+=(1.-s)*.5*k; v*=1.-.5*k; }
    }else{
        float k=min(1.,t*.40);
        if(!gray&&h<100.) h+=(55.-h)*.22*k;
        s*=1.-(h>320.||h<8.?.25:.6)*k*v; v+=(1.-v)*k*min(1.,.25+v*.8);
    }
    vec3 q=mod(vec3(5,3,1)+mod(h+720.,360.)/60.,6.);
    return v*(1.-clamp(s,0.,1.)*clamp(min(q,4.-q),0.,1.));
}
)";
}
