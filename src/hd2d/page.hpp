#pragma once
// Full-screen menu pages (goods, equipment, status, shops). The page keeps its
// own pixels; the place the party stands in, soft and dim, replaces the black.
#include "scene.hpp"
#include "battle.hpp"
#include "sheet.hpp"

struct MenuPage {
    static constexpr int W=320,H=180;
    std::vector<float> soft;       // the field at W x H, blurred
    std::vector<uint8_t> out;
    std::vector<float> shadow;
    Fine fine;
    int width=0,height=0;

    static bool layout(const FieldFrame& f){
        const unsigned d=f.io.u16(0);
        if((d&7)||!(d&0xf00))return false;
        for(int bg=0;bg<4;bg++)if((f.io.u16(8+2*bg)>>8&31)!=28u+bg)return false;
        return true;
    }

    float there=1;                      // how far the place behind has come up
    void field(const Image& hd){
        soft.assign(W*H*3,0);
        if(hd.w<W||hd.h<H)return;
        const int sx=hd.w/W,sy=hd.h/H;
        for(int y=0;y<H;y++)for(int x=0;x<W;x++){
            float* s=&soft[(y*W+x)*3];
            for(int j=0;j<sy;j++)for(int i=0;i<sx;i++){
                const Color c=hd.pixel[size_t(y*hd.h/H+j)*hd.w+x*hd.w/W+i];
                s[0]+=c>>16&255;s[1]+=c>>8&255;s[2]+=c&255;
            }
            for(int n=0;n<3;n++)s[n]/=sx*sy;
        }
        // The blur reads black past the border; dividing by a blurred white
        // picture gives the edges their light back.
        std::vector<float> weight(W*H,1);
        BattleStage::blur(soft,W,H,3,4);
        BattleStage::blur(weight,W,H,1,4);
        for(int i=0;i<W*H*3;i++)soft[i]/=weight[i/3];
    }

    // Where nothing of the page lies: the screen itself, and the black that some pages paint
    // around their panels. The game's logo has no panels; its black belongs to it.
    std::vector<uint8_t> bare;
    static bool menu(const FieldFrame& f){return f.ram.u16(0x5c00)%256==10;}      // the game's own, shops with it
    bool open(const FieldFrame& f){      // true: panels alone, nothing reaches the rim
        bare.assign(240*160,0);
        int lit=0;
        for(int i=0;i<240*160;i++)bare[i]=f.tags[i]==0xffff,lit+=(f.screen.pixel[i]&0xffffff)!=0;
        if(lit<240*160/2&&!menu(f))return false;
        std::vector<int> next;
        // Beside a panel that is grayed out the game grays the black as well, and that fades with the page.
        const auto dark=[&](Color c){const unsigned v=c&255;return (v<=0x21&&(c&0xffffff)==v*0x10101)||!(c&0xf7f7f7);};      // one translation has a black that is a little red
        const auto see=[&](int i){
            if(bare[i]||!dark(f.screen.pixel[i])||(f.tags[i]&255)<128)return;
            bare[i]=1;next.push_back(i);
        };
        for(int x=0;x<240;x++)see(x),see(159*240+x);
        for(int y=0;y<160;y++)see(y*240),see(y*240+239);
        while(!next.empty()){
            const int i=next.back(),x=i%240,y=i/240;next.pop_back();
            if(x)see(i-1);
            if(x<239)see(i+1);
            if(y)see(i-240);
            if(y<159)see(i+240);
        }
        bool all=true;
        for(int x=0;x<240;x++)all&=bare[x]&&bare[159*240+x];
        for(int y=0;y<160;y++)all&=bare[y*240]&&bare[y*240+239];
        return all;
    }

    // sheet: the same page in fine lines, if it could be made.
    void draw(const FieldFrame& f,int scale,const Sheet* sheet=nullptr){
        width=W*scale;height=H*scale;
        out.resize(size_t(3)*width*height);
        constexpr int ox=(W-240)/2,oy=(H-160)/2;
        // The page fades with its palette; the backdrop follows its brightest pixel.
        int bright=0;
        shadow.assign(W*H,0);
        open(f);
        for(int y=0;y<160;y++)for(int x=0;x<240;x++)if(!bare[y*240+x]){
            const Color c=f.screen.pixel[y*240+x];
            bright=std::max(bright,int(std::max({c>>16&255,c>>8&255,c&255})));
            shadow[(y+oy+3)*W+x+ox+2]=1;
        }
        BattleStage::blur(shadow,W,H,1,3);
        fine.update(f.screen);
        // A page that is black all along its rim, like the game's logo, stands on nothing but black.
        bool black=true;
        const auto rim=[&](int i){black&=!bare[i]&&!(f.screen.pixel[i]&0xffffff);};
        for(int x=0;x<240;x++)rim(x),rim(159*240+x);
        for(int y=0;y<160;y++)rim(y*240),rim(y*240+239);
        const float level=black?0:.42f*bright/255*there;
        if(sheet)return sheet->lay(out,W,H,ox,oy,[&](int X,int Y,float* d){
            const float x=std::clamp((X+.5f)/scale-.5f,0.f,W-1.001f),y=std::clamp((Y+.5f)/scale-.5f,0.f,H-1.001f),u=x-int(x),v=y-int(y);
            const float* s=&soft[size_t(3)*(int(y)*W+int(x))];
            const float grain=((X*7+Y*13)&15)/16.f;
            for(int c=0;c<3;c++)d[c]=((s[c]*(1-u)+s[c+3]*u)*(1-v)+(s[c+3*W]*(1-u)+s[c+3*W+3]*u)*v)*level+grain*bright/255;
        });
        parallel::rows(height,[&](int from,int to){
            for(int Y=from;Y<to;Y++){
                const float y=std::clamp((Y+.5f)/scale-.5f,0.f,H-1.001f);
                const int y0=int(y);
                const float v=y-y0;
                uint8_t* d=&out[size_t(3)*Y*width];
                for(int X=0;X<width;X++,d+=3){
                    const float x=std::clamp((X+.5f)/scale-.5f,0.f,W-1.001f);
                    const int x0=int(x),at=y0*W+x0;
                    const float u=x-x0;
                    const float w[4]={(1-u)*(1-v),u*(1-v),(1-u)*v,u*v};
                    const int i[4]={at,at+1,at+W,at+W+1};
                    float dark=0;
                    for(int n=0;n<4;n++)dark+=shadow[i[n]]*w[n];
                    const float k=level*(1-.55f*dark),grain=((X*7+Y*13)&15)/16.f;
                    for(int c=0;c<3;c++){
                        float s=0;
                        for(int n=0;n<4;n++)s+=soft[i[n]*3+c]*w[n];
                        d[c]=uint8_t(std::min(255.f,s*k+grain*bright/255));
                    }
                }
                const int py=Y/scale-oy;
                if(py<0||py>=160)continue;
                d=&out[size_t(3)*(size_t(Y)*width+ox*scale)];
                for(int px=0;px<240;px++){
                    if(bare[py*240+px]){d+=3*scale;continue;}
                    for(int s=0;s<scale;s++,d+=3){
                        const Color c=fine.at(px*scale+s,Y-oy*scale,scale);
                        d[0]=uint8_t(c>>16);d[1]=uint8_t(c>>8);d[2]=uint8_t(c);
                    }
                }
            }
        });
    }
};
