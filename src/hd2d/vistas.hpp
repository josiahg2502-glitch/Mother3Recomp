#pragma once
#include "look.hpp"
#include "atmosphere.hpp"
#include "hd2d.hpp"
#include "lighting.hpp"
#include <initializer_list>
#include <vector>

// These fields are painted elevations. Projecting them as walkable
// floors bends the towers, foreshortens lettering and pulls the last
// column of the sea or lava all the way to the edges of a wide frame.
namespace vistas {
constexpr int pad=128;
inline bool moonlit(int id){return id==201||id==213;}
inline bool matches(int id,const Image& map){
    if(id==711)return true;                  // a room drawn on white, as it is remembered
    if(map.w!=256)return false;
    if(moonlit(id)||id==233||id==268)return map.h==256;
    return (id==226||id==236||id==237||id==445||id==447)&&map.h==512;
}

// Fold only the unoccupied scenery strips. Never mirror a landmark, a
// waterspout, the central road or a building into the extended view.
inline int fold(int d,int span){
    int p=d%(span*2);
    return std::min(p,2*span-1-p);
}
inline Color woodland(const Image& src,int x,int y){
    const bool east=x>=240;
    int d=east?x-240:-x-1;
    if(y<344)return src.get(255,y);
    if(y<390)return src.get(east?239-fold(d,130):fold(d,65),y);
    // Continue the lip of the overlook without repeating the boulder.
    if(east){
        int drop=int(.21f*d+4*std::sin(d*.074f));
        if(y>=456+drop)return src.get(239-fold(d,9),y-drop);
    }
    // Close the contour of the access road and the two pines that
    // actually cross the boundary. Leave a gap before the next stand.
    if(east&&d<5&&y>=408&&y<=430)return src.get(239-d,y);
    if(!east&&d<4&&(y<396||(y>=403&&y<=413)||(y>=439&&y<=450)))return src.get(d,y);
    // A few staggered stands of the small native pine, with gaps between
    // them. Mirroring the valley itself would clone roads and staircases.
    int cell=d/12,row=(y-390)/16;
    auto seed=hd2d::hash2(cell,row);
    int i=d%12-int(seed%5),j=(y-390)%16-int((seed>>8)%5);
    bool meadow=y>410+6*std::sin(x*.12f)&&y<483+9*std::sin(x*.065f);
    if(d<16&&y>=403&&y<=496){
        int v=std::clamp(y+int(4*std::sin(d*.3f)),403,496);
        Color edge=src.get(east?239:0,v);
        if(edge==src.get(0,470)||edge==src.get(0,495))meadow=edge==src.get(0,470);
    }
    if(cell>0&&i>=0&&i<8&&j>=0&&j<12&&(seed&7)){
        Color c=src.get(29+i,409+j);
        if(c==src.get(0,349))return c;
        if(c==src.get(33,414))return (seed&8)&&meadow?c:src.get(0,meadow?495:470);
    }
    return src.get(0,meadow?470:495);
}
inline Color sample(const Image& src,int id,int x,int y){
    if(id==268||id==711)return src.get(std::clamp(x,0,src.w-1),y);
    int u=x;
    if(id==236||id==237){
        // The final metatile is empty sky even below the treeline.
        if(x<0||x>=240)return woodland(src,x,y);
    }else if(id==226){
        // The castle by night. Sky and clouds go on further than the woods and hills.
        if(x<0||x>=240)u=x<0?fold(-x-1,y<125?60:28):239-fold(x-240,y<165?60:26);
    }else if(x<0||x>=256){
        const bool left=x<0;
        int d=left?-x-1:x-256;
        if(moonlit(id)){
            // Keep the moon, mountain silhouette and fork in the original frame.
            if(y<50)return src.get(0,0);
            if(left)u=fold(d,y<98?80:120);
            else if(y<92){
                if(y<73&&d>=31)return src.get(0,0);
                u=255-fold(d,29);
            }else{
                u=255-fold(d,78);
                if(id==201&&y>=197&&d>=14&&(y>=200||u>=228))return src.get(255,220);
            }
            if(id==213&&y>=197)return src.get(255,220);
        }else if(id==447){
            if(y>=208)u=96+(x&31);   // One full period of unobstructed waves.
            else if(y<174)u=96+(x+144)%48;
            else u=left?fold(d,16):255-fold(d,12);
        }else if(id==445){
            if(y<369)u=left?45+fold(d,134):96+fold(d,134);
            else if(y<420)u=left?36+fold(d,110):116+fold(d,114);
            else u=left?fold(d,89):255-fold(d,81);
        }else{
            // Clouds and sky only. The western tip reaches column zero.
            u=240+(x&15);
        }
    }
    return src.get(u,y);
}

// The open sea around the islands, below the clouds on the horizon.
inline bool sea(const Image& src,int x,int y){
    return y>=92&&y<src.h&&(unsigned(x)>=240u||src.get(x,y)==src.get(240+(x&15),y));
}
// The islands lie in the light from the upper left: whatever has a color of its own rises a little.
inline Color relief(const Image& src,Color c,int x,int y){
    if(unsigned(x)>=240u||y>=src.h)return c;
    if(sea(src,x,y)){
        // Deeper towards the viewer, with a few long swells.
        const float swell=std::sin(y*.83f+std::sin(x*.047f)*2.1f)+std::sin(y*.29f+x*.031f);
        const int d=-std::min(26,(y-92)/6)+(swell>1.35f?9:0);
        return hd2d::addRgb(c,d/2,d,d*2/3);
    }
    const int lum=int((c>>16&255)*77+(c>>8&255)*150+(c&255)*29)>>8;
    if(lum<96||lum>222||c==src.get(240+(x&15),y))return c;      // outlines, snow and clouds, the sky
    // Land against the water, woods against the open land; the lines drawn on it are no edges.
    const auto wood=[](Color q){return (q>>16&255)<40;};
    const auto other=[&](int u,int v){
        if(u<0||v<0||u>=240||v>=src.h)return true;
        const Color q=src.get(u,v);
        return sea(src,u,v)||q==src.get(240+(u&15),v)||wood(q)!=wood(c);
    };
    float d=0;
    for(auto [i,j]:{std::pair{-1.f,-1.f},{-1.4f,-.3f},{-.3f,-1.4f},{1.f,1.f},{1.4f,.3f},{.3f,1.4f}})
        for(int n=1;n<=7;n++)if(other(x+int(std::lround(i*n)),y+int(std::lround(j*n)))){d+=(i+j<0?1.1f:-1.7f)*(8-n);break;}
    const int by=int(std::lround(d+5-x*.05f));
    return hd2d::addRgb(c,by,by,by);
}

// The color of one texel as shown: night haze, swell, glow, distance.
inline Color finish(const Image& src,int id,int light,Color c,int x,int y){
    if(look::own())return id==268||id==711?c:atmosphere::grade(c,light);      // the painting as it is
    if(id==233)c=relief(src,c,x,y);
    if(moonlit(id)){
        if(c==src.get(0,0)){
            c=hd2d::mixRgb(0xff090f37u,c,std::min(245,y*3));
            if(y>3&&(hd2d::hash2(x,y)&511)==0)c=hd2d::mixRgb(c,0xffc8e6ffu,115);
        }else if(y>50&&y<165){
            c=hd2d::mixRgb(c,0xff8ca6dfu,std::min((y-50)*2,(165-y)/2));
        }
    }
    // Shade across the full panorama in world coordinates. Restrict
    // ripples to the open ocean, never the blue sky over the islands.
    if(id==447&&y>=256){
        float swell=std::sin(y*.41f+std::sin(x*.056f))+std::sin(y*.12f+x*.041f);
        int delta=int(5*swell)-std::min(30,(y-256)/3);
        c=hd2d::addRgb(c,delta/3,delta,delta);
    }
    if(id==445&&y>=340&&y<472&&(c>>16&255)<242){
        int glow=std::max(0,417-y);
        int cooler=std::max(0,y-423);
        c=hd2d::addRgb(c,glow/2-cooler*2/3,glow/5-cooler/2,-cooler/6);
    }
    if((id==236||id==237)&&y>=345&&(c>>16&255)<90){
        int haze=std::clamp(410-y,0,65);
        c=hd2d::mixRgb(c,0xff83d5e6u,haze);
    }
    return id==268||id==711?c:atmosphere::grade(c,light);
}

inline Image bake(const Image& src,int id,int light){
    Image wide(src.w+2*pad,src.h);
    for(int y=0;y<src.h;y++)for(int x=-pad;x<src.w+pad;x++)
        wide.put(x+pad,y,finish(src,id,light,sample(src,id,x,y),x,y));
    if(moonlit(id))lighting::addGlow(wide,56+pad,39,52,37,0xff73c5ffu,68);
    return wide;
}

// The painting in sheets, far to near. When the camera leaves the place the
// picture was painted for, a sheet moves with it by `pace`: far ones lag behind,
// near ones run ahead. The landmark's sheet has pace 0, because the game puts its
// own sprites, ships and explosions there. `sway` is a slow drift, in texels.
struct Sheet{Image art;float pace=0,sway=0;};

// The middle of the picture where the painting is whole.
inline int home(int id){
    return moonlit(id)?134:id==236||id==237?422:id==445?382:id==447?170:128;
}
inline bool among(Color c,std::initializer_list<unsigned> list){
    for(unsigned v:list)if((c&0xffffff)==v)return true;
    return false;
}
// What lies behind everything: sky, haze, fire.
inline Color farthest(const Image& src,int id,int x,int y){
    if(id==447)return y<174?src.get(96+((x+144)%48+48)%48,y):src.get(x&15,std::min(y,207));
    return src.get(id==233?240+(x&15):250,y);   // these end in an empty column of sky
}
constexpr int ink=-1;
// The sheet a texel belongs to, told by its color. Ink goes with what it outlines.
inline int owner(const Image& src,int id,Color c,int x,int y){
    if(moonlit(id)){
        if(among(c,{0x202020,0x202029}))return ink;
        if(y>=150&&among(c,{0x297bac,0x085a8b,0x7b73cd,0xac94f6,0x625ab4,0x83527b,0x5273bd,0x31184a}))return 3;
        if(y<96&&among(c,{0x836294,0x946aee,0x62418b,0x9c83ff,0x004aac,0x004173}))return 1;
        return y<84||among(c,{0x00008b,0x0018c5})?0:2;
    }
    if(id==236||id==237){
        if(y>=440&&(among(c,{0xeecdbd,0xe6bda4,0xbd8b8b})||(c==0xff8b5a8bu&&x>=145)))return 2;
        if(y>=440&&c==0xff20394au)return ink;
        return c==farthest(src,id,x,y)||(y<344&&among(c,{0xffffff,0xeef6ff,0xc5e6ff,0xb4e6f6,0x62bdc5}))?0:1;
    }
    if(id==445){
        if(c==0xff202020u&&y<440)return ink;
        if(among(c,{0xbd4a39,0xd55239})?y<410:c==0xff9c2918u&&y<402)return 1;
        return among(c,{0xff5a5a,0xfff639,0xffbd41,0xffde39,0xffac4a,0xff944a,0xff7b52,0xff6a52,0xff7352,0xff625a})?0:2;
    }
    if(id==447){
        if(y>=256)return 2;
        const bool sea=y>=208;
        if(c==(sea?src.get(96+(x&31),y):farthest(src,id,x,y)))return sea?2:0;
        const bool near=(x>=30&&x<66)||(x>=206&&x<242);
        if(sea||y<174)return near?4:3;
        // Two spouts cross the ends of the island; the row where the sky
        // turns red alternates between two shades.
        if(among(c,{0x5a4162,0x734162,0x6a4162,0x8b4a62,0x7b4162}))return near?4:x>=170&&x<200?3:x<30?3:1;
        return among(c,{0xac526a,0xbd526a})?0:1;
    }
    // The islands. The same cloud hangs in front of them three times.
    if(c==farthest(src,id,x,y))return 0;
    for(auto [left,top]:{std::pair{6,169},{38,57},{166,105}}){
        const int i=x-left,j=y-top;
        if(i<0||j<0||i>=49||j>=20)continue;
        const Color q=src.get(6+i,169+j);
        if(q!=src.get(0,0)&&(q>>8&255)>=220)return 3;
    }
    return y<92&&(x<34||(x>=108&&x<172))&&!among(c,{0xac7bf6,0x624ab4,0x8b62cd,0x7b52c5,0xb49cff,0xcdffff,0xc5deff})?1:2;
}

inline std::vector<Sheet> sheets(const Image& src,int id,int light){
    if(id==268||id==226||id==711)return {};
    const int w=src.w+2*pad,h=src.h;
    std::vector<Sheet> out;
    if(moonlit(id))out={{{},-.25f},{{},0},{{},0},{{},.1f}};
    else if(id==236||id==237)out={{{},-.25f},{{},0},{{},.2f}};
    else if(id==445)out={{{},-.15f},{{},-.06f},{{},0}};
    else if(id==447)out={{{},-.2f},{{},0},{{},0,4},{{},0},{{},.08f}};
    else out={{{},-.15f},{{},-.15f},{{},0},{{},.08f,3}};   // haze and far clouds are one: apart they tear
    Image flat(w,h);
    std::vector<int> own(size_t(w)*h);
    auto at=[&](int x,int y)->int&{return own[size_t(y)*w+x];};
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        flat.put(x,y,sample(src,id,x-pad,y));
        at(x,y)=owner(src,id,flat.get(x,y),x-pad,y);
    }
    // Ink belongs to the nearest thing it touches, thick ink step by step.
    for(int pass=0;pass<8;pass++){
        auto next=own;
        for(int y=0;y<h;y++)for(int x=0;x<w;x++)if(at(x,y)==ink){
            int best=ink;
            for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++)
                if(x+i>=0&&x+i<w&&y+j>=0&&y+j<h)best=std::max(best,at(x+i,y+j));
            // Treetops against the sky are ink all through.
            next[size_t(y)*w+x]=best==0?ink:best;
        }
        own=std::move(next);
    }
    for(auto& o:own)if(o==ink)o=1;
    const int front=int(out.size())-1;
    // The nearest ground is one piece: what does not hang together with the lower
    // edge goes back, and what it encloses is its own.
    if(moonlit(id)||id==236||id==237){
        auto reach=[&](bool near,int row){
            std::vector<uint8_t> seen(own.size());std::vector<int> open;
            auto visit=[&](int x,int y){
                if(x<0||y<0||x>=w||y>=h||seen[size_t(y)*w+x]||(at(x,y)==front)!=near)return;
                seen[size_t(y)*w+x]=1;open.push_back(y*w+x);
            };
            for(int x=0;x<w;x++)visit(x,row);
            while(!open.empty()){
                const int p=open.back();open.pop_back();
                visit(p%w-1,p/w);visit(p%w+1,p/w);visit(p%w,p/w-1);visit(p%w,p/w+1);
            }
            return seen;
        };
        const auto near=reach(true,(moonlit(id)?224:h)-1);
        for(size_t i=0;i<own.size();i++)if(own[i]==front&&!near[i])own[i]=front-1;
        const auto far=reach(false,0);
        for(size_t i=0;i<own.size();i++)if(own[i]!=front&&!far[i])own[i]=front;
    }
    for(int n=0;n<=front;n++){
        Image& art=out[n].art=Image(w,h);
        for(int y=0;y<h;y++)for(int x=0;x<w;x++){
            Color c=0;
            if(at(x,y)==n)c=flat.get(x,y);
            else if(id==447&&n==2){if(y>=208)c=src.get(96+((x-pad)&31),std::min(y,255));}
            else if(at(x,y)<n||(id==233&&n==1&&y>=92))continue;
            else if(id==233&&n==2&&y<80&&x<pad+90){
                // The western peak goes on under its cloud: flat, then down the slope.
                if(y<61+std::max(0,x-pad-62))continue;
                int v=y;while(at(x,v)>n)v++;
                if(at(x,v)==n)c=src.get(56,90);
            }
            else{
                // Fire and clouds go on sideways behind the rock.
                if(!n)for(int d=1;d<(id==445?40:moonlit(id)?9:0)&&!c;d++)for(int u:{x-d,x+d})
                    if(!c&&u>=0&&u<w&&at(u,y)==0)c=flat.get(u,y);
                // Behind a nearer sheet, carry on what ends at its edge.
                for(int d=1;d<=(moonlit(id)?n?14:0:48)&&!c;d++)for(int v:{y-d,y+d}){
                    if(c||v<0||v>=h||at(x,v)>n)continue;
                    if(at(x,v)<n){d=99;break;}
                    const int m=v<y?std::max(0,v-d+1):std::min(h-1,v+d-1);
                    c=flat.get(x,at(x,m)==n?m:v);
                }
                if(n==1&&(id==236||id==237)&&at(x,y)==front)c=woodland(src,-(x-pad)-1,y);
                if(!n&&(!c||(id!=445&&!moonlit(id))))c=moonlit(id)?src.get(0,0):farthest(src,id,x-pad,y);
                if(!n&&id==445&&y>380)c=0xfffff639u;
            }
            if(c)art.put(x,y,finish(src,id,light,c,x-pad,y));
        }
        if(!n&&moonlit(id))lighting::addGlow(art,56+pad,39,52,37,0xff73c5ffu,68);
    }
    return out;
}

// The outer clouds have a slower camera response than the landmarks.
// Copy the whole sprite on an integer grid, including its wispy tips.
inline void clouds(Image& frame,const Image& src,int id,int light,int k,int left,int top,float time,float lean){
    const bool island=id==233;
    const int sx=island?6:192,sy=island?169:321;
    const int w=island?49:32,h=island?20:15;
    auto drift=[&](int x,int y,float phase,int alpha){
        int x0=(x-left)*k+int(std::round(k*(8*std::sin(time*.16f+phase)+lean*24)));
        int y0=(y-top)*k;
        if(x0>=frame.w||x0+w*k<=0||y0>=frame.h||y0+h*k<=0)return;
        for(int j=0;j<h;j++)for(int i=0;i<w;i++){
            auto c=src.get(sx+i,sy+j);
            // Six lower-right pixels in the island crop belong to land.
            if(c==src.get(0,0)||(island&&((c>>8)&255)<220))continue;
            c=atmosphere::grade(c,light);
            for(int b=0;b<k;b++)for(int a=0;a<k;a++){
                int u=x0+i*k+a,v=y0+j*k+b;
                frame.put(u,v,hd2d::mixRgb(frame.get(u,v),c,alpha));
            }
        }
    };
    drift(-w-11,island?45:297,.5f,160);
    drift(263,island?150:251,3.4f,116);
}

inline void firelight(Image& frame,int left,int top,int k,float time){
    for(int i=-2;i<5;i++){
        float pulse=std::sin(i*7.4f+time*2.6f)+.5f*std::sin(i*5.2f+time*5.1f);
        lighting::addGlow(frame,(i*84+24-left)*k,(366-top+pulse)*k,83*k,52*k,
                          0xffff872du,86+int(13*pulse));
    }
    for(int i=0;i<100;i++){
        unsigned seed=hd2d::hash2(i,445);
        float rise=std::fmod(time*(9+(seed&7))+(seed>>8)%85,85.f);
        int u=(int(seed%512)-pad-left+int(4*std::sin(i+rise*.15f)))*k;
        int v=(352-top-int(rise))*k;
        int alpha=int((85-rise)*2);
        for(int j=0;j<k;j++)for(int a=0;a<k;a++)
            frame.put(u+a,v+j,hd2d::screenBlend(frame.get(u+a,v+j),0xffffca64u,alpha));
    }
}
}
