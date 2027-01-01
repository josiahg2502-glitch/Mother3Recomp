#pragma once
#include "materials.hpp"
#include "atmosphere.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// Distant alpine sky, clouds, snow-capped mountain ranges, foothills, and the
// deep misty valley / lake visible below Map 21's cliff plateau.
// Uses smooth continuous heightfields (zero vertical peak seams) and world-locked
// deterministic noise so the horizon stays painterly and completely flicker-free.
namespace ridge {

inline Color blend(Color a, Color b, float t) {
    const int k = std::clamp(static_cast<int>(t * 256.0f), 0, 256);
    const int inv = 256 - k;
    const unsigned r = (((a >> 16) & 255u) * static_cast<unsigned>(inv) + ((b >> 16) & 255u) * static_cast<unsigned>(k) + 128u) >> 8;
    const unsigned g = (((a >> 8) & 255u) * static_cast<unsigned>(inv) + ((b >> 8) & 255u) * static_cast<unsigned>(k) + 128u) >> 8;
    const unsigned bl = ((a & 255u) * static_cast<unsigned>(inv) + (b & 255u) * static_cast<unsigned>(k) + 128u) >> 8;
    return 0xFF000000u | (r << 16) | (g << 8) | bl;
}

// The field art already includes each cliff's vertical drop. Tilt the plateau,
// keeping the drop upright. The same height lookup positions scenery and feet.
struct Relief {
    static constexpr float tilt=.82f;
    int w=0,h=0,scale=0;
    Bytes elevation;
    std::vector<uint16_t> rows;

    int at(int x,int y) const {
        return unsigned(x)<unsigned(w)&&unsigned(y)<unsigned(h)?elevation[y*w+x]:0;
    }
    float level(int x,int y) const {
        return tilt*y-(1.f-tilt)*at(x,y);
    }
    static bool stone(Color c){
        return c==0xff83735a||c==0xffac9473||c==0xff9c8362||c==0xff625241;
    }
    // The clearing is a shelf between two cliffs. Its foreground tiles
    // share sand with the path, so measure the exposed rock faces outwards
    // from the lawn instead of flood-filling the sand.
    void clearing(const Image& land){
        w=land.w;h=land.h;scale=0;
        elevation.assign(land.pixel.size(),96);
        for(int x=0;x<w;x++)for(int dir:{-1,1}){
            int z=96;
            for(int y=dir<0?319:320;y>=0&&y<h;){
                int end=y;
                while(end>=0&&end<h&&stone(land.get(x,end)))end+=dir;
                bool wall=std::abs(end-y)>=9;
                if(end==y)end+=dir;
                for(;y!=end;y+=dir){
                    if(wall)z=std::clamp(z-dir,0,208);
                    elevation[y*w+x]=uint8_t(z);
                }
            }
        }
        // Thin ink seams and pebbles interrupt a face for just a few
        // columns. Select the middle profile before casting shadows.
        Bytes raw=elevation;
        for(int y=0;y<h;y++){
            auto* line=elevation.data()+y*w;
            for(int x=4;x<w-4;x++){
                auto src=raw.data()+y*w+x;
                std::array<uint8_t,9> profile;
                std::copy_n(src-4,9,profile.begin());
                std::nth_element(profile.begin(),profile.begin()+4,profile.end());
                line[x]=profile[4];
            }
            for(int x=1;x<w;x++)line[x]=std::min<int>(line[x],line[x-1]+2);
            for(int x=w-2;x>=0;x--)line[x]=std::min<int>(line[x],line[x+1]+2);
        }
        for(int y=205;y<495;y++)for(int x=105;x<650;x++){
            elevation[y*w+x]+=material::falloff(x-208,y-351,93,68,22)
                +material::falloff(x-507,y-320,137,85,24)
                +material::falloff(x-348,y-428,117,65,16);
        }
    }
    void build(const Image& land,const Image& front) {
        w=land.w;h=land.h;scale=0;
        elevation.assign(land.pixel.size(),0);
        // Follow each raised sandstone cap through the original ink contours.
        std::vector<int> cap;
        auto add=[&](int i){
            if(!elevation[i]&&land.pixel[i]==0xffeeac62){
                elevation[i]=96;cap.push_back(i);
            }
        };
        for(int i=0;i<w*h;i++)if(front.pixel[i]==0xffeeac62)add(i);
        for(size_t n=0;n<cap.size();n++){
            int i=cap[n];
            if(i%w)add(i-1);
            if(i%w<w-1)add(i+1);
            if(i>=w)add(i-w);
            if(i+w<w*h)add(i+w);
        }
        // Include the rim and small islands of detail (boulders, cracks).
        for(int y=1;y<h-1;y++){
            int last=-100;
            for(int x=0;x<w;x++){
                int i=y*w+x;
                if(!elevation[i])continue;
                if(x-last<=17)std::fill(elevation.begin()+y*w+last,elevation.begin()+i,96);
                last=x;
            }
        }
        // The ink outlines and rock faces span both map layers.
        for(int i=0;i<w*h;i++){
            Color c=land.pixel[i];
            if(stone(c)||c==0xff313131||c==0xffc58341||c==0xff94624a)elevation[i]=1;
        }
        for(int x=0;x<w;x++){
            int last=-100;
            for(int y=0;y<h;y++){
                int i=y*w+x;
                if(elevation[i]!=96)continue;
                if(y-last<45)for(int j=last+1;j<y;j++)elevation[j*w+x]=96;
                last=y;
            }
            int rise=96;
            for(int y=h-1;y>=0;y--){
                int i=y*w+x;
                if(x<540&&y<525){elevation[i]=0;continue;}
                bool shelf=(x>=544&&x<641&&y<550)||(x>=272&&x<356&&y<680);
                int limit=shelf?16:96;
                // The eastern sapling is painted over a continuous rock wall.
                bool wall=x>=656&&x<688&&y>=480&&y<590;
                rise=(wall||elevation[i])?std::min(rise+1,limit):0;
                elevation[i]=uint8_t(rise);
            }
        }
        // Gentle shoulders on either side of the trail, clear of the stairs.
        for(int y=350;y<std::min(h,705);y++)for(int x=30;x<std::min(w,650);x++){
            elevation[y*w+x]+=material::falloff(x-128,y-491,104,90,25)
                +material::falloff(x-442,y-477,106,81,25)
                +material::falloff(x-538,y-602,110,76,21)
                +material::falloff(x-237,y-611,95,84,16);
        }
        // Blend the low cactus shelves into the trail. No visible face
        // should drop faster than one vertical texel per cartridge pixel.
        for(int i=w*(h-1)-1;i>=0;i--){
            int below=elevation[i+w],low=below<40?std::max(0,below-1):0;
            elevation[i]=uint8_t(std::clamp(int(elevation[i]),low,below+1));
        }
    }
    void shade(Image& ground,const Image& land,int start=320)const{
        // Low-angle sunlight across the trail. Sample the height towards the
        // sun so a ledge can shade lower ground without blackening its top.
        for(int y=start;y<h;y++)for(int x=0;x<w;x++){
            int i=y*w+x,z=at(x,y);
            auto& c=ground.pixel[i];
            if(!c)continue;
            int shadow=0;
            for(int d=4;d<=46;d+=2)
                shadow=std::max(shadow,at(x-d,y-d/2)-z-2*d);
            int slope=0;
            for(int offset:{-2,0,2})
                slope+=std::clamp(at(x+6+offset,y+4)-at(x-6+offset,y-4),-7,6);
            int tone=slope;
            if(stone(land.pixel[i])){
                float seam=std::sin(y*.32f+std::sin(x*.17f)+x*.047f);
                int strata=int(8*seam)+int(material::seed(x/4,y/3)%8)-4;
                tone=tone/2+strata+(seam<-.9f?-9:0);
            }
            c=material::add(c,tone,tone*4/5,tone/2);
            if(shadow>0)c=blend(c,0xff39283f,std::min(.42f,shadow*.007f));
        }
    }
    // Cache inverse scanlines in world space. Moving the camera then only
    // translates the raster, without rescaling the rocks on every step.
    void prepare(int k) {
        if(k==scale)return;
        scale=k;
        int count=int(std::lround(h*tilt*k));
        rows.assign(w*count,0);
        for(int x=0;x<w;x++){
            int end=count;
            for(int y=h-1;y>=0&&end>0;y--){
                int start=std::max(0,int(std::lround(level(x,y)*k)));
                while(end>start)rows[(--end)*w+x]=uint16_t(y);
            }
        }
    }
    int source(int x,int row)const{
        if(unsigned(x)>=unsigned(w)||row<0||size_t(row)*w>=rows.size())return -1;
        return rows[row*w+x];
    }
};

inline Color screenMix(Color dst, Color src, float t) {
    const int k = std::clamp(static_cast<int>(t * 256.0f), 0, 256);
    if (k <= 0) return dst;
    const int dr = static_cast<int>((dst >> 16) & 255u);
    const int dg = static_cast<int>((dst >> 8) & 255u);
    const int db = static_cast<int>(dst & 255u);
    const int sr = static_cast<int>((src >> 16) & 255u);
    const int sg = static_cast<int>((src >> 8) & 255u);
    const int sb = static_cast<int>(src & 255u);
    const int tr = 255 - ((255 - dr) * (255 - sr) + 127) / 255;
    const int tg = 255 - ((255 - dg) * (255 - sg) + 127) / 255;
    const int tb = 255 - ((255 - db) * (255 - sb) + 127) / 255;
    const int inv = 256 - k;
    return 0xFF000000u |
           (static_cast<unsigned>((dr * inv + tr * k + 128) >> 8) << 16) |
           (static_cast<unsigned>((dg * inv + tg * k + 128) >> 8) << 8) |
           static_cast<unsigned>((db * inv + tb * k + 128) >> 8);
}

inline float value(int x, int y) {
    return static_cast<float>(material::seed(x, y) & 65535u) * (1.0f / 65535.0f);
}

inline float noise(float x, float y) {
    const int i = static_cast<int>(std::floor(x));
    const int j = static_cast<int>(std::floor(y));
    float u = x - static_cast<float>(i);
    float v = y - static_cast<float>(j);
    u = u * u * (3.0f - 2.0f * u);
    v = v * v * (3.0f - 2.0f * v);
    const float a = value(i, j);
    const float b = value(i + 1, j);
    const float c = value(i, j + 1);
    const float d = value(i + 1, j + 1);
    return (1.0f - v) * (a + (b - a) * u) + v * (c + (d - c) * u);
}

inline float fbm(float x, float y) {
    return 0.50f * noise(x, y) +
           0.26f * noise(x * 2.07f + 13.1f, y * 2.13f + 7.4f) +
           0.15f * noise(x * 4.21f + 27.3f, y * 4.19f + 19.2f) +
           0.09f * noise(x * 8.63f + 41.7f, y * 8.41f + 33.8f);
}

// Ridged multifractal for organic alpine mountain crests (no piecewise straight lines or seams!).
inline float ridged(float x, float seedY) {
    float r1 = 1.0f - std::abs(noise(x, seedY) * 2.0f - 1.0f);
    float r2 = 1.0f - std::abs(noise(x * 2.35f + 5.7f, seedY + 3.1f) * 2.0f - 1.0f);
    float r3 = 1.0f - std::abs(noise(x * 5.10f + 11.3f, seedY + 8.7f) * 2.0f - 1.0f);
    r1 = r1 * r1;
    r2 = r2 * r2;
    return 0.62f * r1 + 0.27f * r2 + 0.11f * r3;
}

// Smooth layered pine silhouette drawn with shaded crown boughs (sunlit upper-left).
inline void pine(Image& tex, int cx, int baseY, int h, int layer, int light) {
    if (h < 5) return;
    const float hf = static_cast<float>(h);
    const int tiers = std::max(3, std::min(7, h / 7 + 2));
    const float baseW = hf * (layer >= 2 ? 0.34f : 0.30f);

    Color dark = (layer == 0) ? 0xFF3E6E74u : ((layer == 1) ? 0xFF28585Cu : 0xFF174044u);
    Color mid  = (layer == 0) ? 0xFF5D927Cu : ((layer == 1) ? 0xFF3F7E5Eu : 0xFF2D6648u);
    Color lit  = (layer == 0) ? 0xFF8DB88Au : ((layer == 1) ? 0xFF7CA862u : 0xFF88B450u);
    if (light == 1) {
        lit = blend(lit, 0xFFFFD888u, 0.28f);
        dark = blend(dark, 0xFF2E3044u, 0.22f);
    } else if (light == 2) {
        dark = 0xFF0E1D34u;
        mid  = 0xFF1D3856u;
        lit  = 0xFF426A8Eu;
    }

    const float treeVar = value(cx, baseY) * 0.22f;
    for (int j = 0; j < h; ++j) {
        const float yn = static_cast<float>(j) / hf; // 0 = tip, 1 = base
        const float tierPos = yn * static_cast<float>(tiers);
        const float tierFrac = tierPos - std::floor(tierPos);
        const float tierFlare = 0.72f + 0.38f * tierFrac;
        const float jitter = 0.85f + 0.28f * value(cx / 2, baseY - h + j);
        const int halfW = std::max(1, static_cast<int>(baseW * (0.14f + 0.90f * yn) * tierFlare * jitter));
        const int py = baseY - h + j;
        if (py < 0 || py >= tex.h) continue;
        for (int i = -halfW; i <= halfW; ++i) {
            const int px = cx + i;
            if (px < 0 || px >= tex.w) continue;
            const float xn = static_cast<float>(i) / static_cast<float>(std::max(1, halfW));
            const float clump = noise(static_cast<float>(px) * 0.35f, static_cast<float>(py) * 0.35f);
            // Smooth upper-left sun + tier underside AO.
            const float sun = std::clamp(
                0.38f * (1.0f - yn) +
                0.34f * (-xn * 0.8f + 0.25f) +
                0.28f * clump +
                (tierFrac < 0.25f ? -0.14f : 0.08f) +
                treeVar - 0.14f,
                0.0f, 1.0f);
            Color c = (sun < 0.45f)
                ? blend(dark, mid, sun / 0.45f)
                : blend(mid, lit, (sun - 0.45f) / 0.55f);
            tex.put(px, py, c);
        }
    }
}

// Dappled crowns overlap in depth, with highlights confined to the upper branches.
inline void grove(Image& image,int cx,int base,int size,int light,int depth) {
    Color dark=0xff103f43,mid=0xff27805a,bright=0xffaacc52;
    if(light==2){dark=0xff11223d;mid=0xff1d4556;bright=0xff548080;}
    if(light==1){mid=0xff457f4c;bright=0xffd0d761;}
    int r=std::max(3,size/2);
    for(int i=0;i<22;++i){
        float theta=i*2.4f;
        int dx=int(.77f*r*std::sin(theta)),dy=int(.56f*r*std::cos(theta));
        int width=int(r*(.37f+.32f*value(i+base,cx)))+1;
        for(int y=-width;y<=width;y++)for(int x=-width;x<=width;x++){
            float a=float(x)/width,b=1.12f*y/width;
            int xx=cx+dx+x,yy=base-r+dy+y;
            float fleck=value(xx/2,yy/2);
            if(a*a+b*b>.84f+fleck*.31f)continue;
            float lit=std::clamp(.43f-.19f*a-.24f*b-.30f*(dy+.42f*dx)/r
                        +.44f*(fleck-.5f)+.14f*(value(xx,yy)-.5f),0.f,1.f);
            Color c=lit>.52f?blend(mid,bright,(lit-.52f)*2.06f):blend(dark,mid,lit*1.92f);
            if(depth)c=blend(c,light==2?0xff233860:0xff85b7c1,.12f*depth);
            image.put(xx,yy,c);
        }
    }
}

inline Image landscape(int light) {
    constexpr int w = 1920, h = 380;
    Image art(w, h);

    // Mood-specific painterly palette (inspired by DQ3 HD-2D alpine town vistas).
    Color skyTop = 0xFF2D6EC4u, skyMid = 0xFF69B0ECu, skyHor = 0xFFD4EEF8u;
    Color cldLit = 0xFFFFFEF8u, cldShd = 0xFF9AC0E2u;
    Color mistCol = 0xFFCDE9F4u;
    Color rockLit = 0xFFA2BED2u, rockShd = 0xFF4B648Cu;
    Color snowLit = 0xFFFFFEFAu, snowShd = 0xFF9ABBD8u;
    Color hillFar = 0xFF6E9CB0u, hillMid = 0xFF4E867Au, hillNear = 0xFF316658u;
    Color hillSun = 0xFF9CC27Cu;

    if (light == 1) {
        skyTop = 0xFF2554A8u; skyMid = 0xFF59B6EBu; skyHor = 0xFFFFEEB9u;
        cldLit = 0xFFFFF9DEu; cldShd = 0xFF9EC7E4u;
        mistCol = 0xFFB6E0E1u;
        rockLit = 0xFFB2C8C2u; rockShd = 0xFF374C7Eu;
        snowLit = 0xFFFFF7DBu; snowShd = 0xFF90AFD6u;
        hillFar = 0xFF547E96u; hillMid = 0xFF336456u; hillNear = 0xFF25594Au;
        hillSun = 0xFFB7BB60u;
    } else if (light == 2) {
        skyTop = 0xFF080F24u; skyMid = 0xFF162A52u; skyHor = 0xFF324F80u;
        cldLit = 0xFF5B7BA8u; cldShd = 0xFF1F3256u;
        mistCol = 0xFF28426Eu;
        rockLit = 0xFF4F6B94u; rockShd = 0xFF1A2844u;
        snowLit = 0xFFC4DAF4u; snowShd = 0xFF4A6490u;
        hillFar = 0xFF223656u; hillMid = 0xFF193048u; hillNear = 0xFF112438u;
        hillSun = 0xFF365E7Au;
    }

    // 1. Sky gradient + stars/moon (night) + sculpted sunlit cumulus cloud bank.
    const int moonX = 720, moonY = 92;
    for (int y = 0; y < h; ++y) {
        const float yn = static_cast<float>(y) / static_cast<float>(h);
        const Color sky = (yn < 0.36f)
            ? blend(skyTop, skyMid, yn / 0.36f)
            : blend(skyMid, skyHor, std::min(1.0f, (yn - 0.36f) / 0.44f));
        for (int x = 0; x < w; ++x) {
            Color c = sky;
            if (light == 2 && y < 230) {
                const unsigned s = material::seed(x, y);
                if ((s & 0x7FFu) == 0u) {
                    const float tw = 0.55f + 0.45f * static_cast<float>((s >> 11) & 255u) / 255.0f;
                    c = blend(c, 0xFFE6F0FFu, tw * (1.0f - yn * 1.4f));
                }
                const float mx = static_cast<float>(x - moonX);
                const float my = static_cast<float>(y - moonY);
                const float md = std::sqrt(mx * mx + my * my);
                if (md < 120.0f) {
                    const float glow = std::pow(1.0f - md / 120.0f, 2.2f);
                    c = screenMix(c, 0xFFA2CAFAu, glow * 0.55f);
                }
                if (md < 19.0f) {
                    const float rim = std::clamp((19.0f - md) * 0.35f, 0.0f, 1.0f);
                    c = blend(c, 0xFFF4F8FFu, rim);
                }
            }
            // Volumetric cumulus cloud puffs drifting softly across upper sky.
            if (y > 40 && y < 275) {
                const float band = 1.0f - std::abs(static_cast<float>(y) - 148.0f) / 118.0f;
                const float d = fbm(static_cast<float>(x) * 0.0068f + 1.5f, static_cast<float>(y) * 0.022f);
                const float dAbove = fbm(static_cast<float>(x) * 0.0068f + 1.5f - 0.03f, static_cast<float>(y - 12) * 0.022f);
                const float thresh = 0.60f - band * 0.08f;
                const float alpha = std::clamp((d - thresh) * 5.2f, 0.0f, 1.0f) * std::clamp(band * 1.8f, 0.0f, 1.0f);
                if (alpha > 0.01f) {
                    const float lit = std::clamp(0.62f + (d - dAbove) * 3.8f + (0.65f - yn) * 0.55f, 0.0f, 1.0f);
                    const Color cc = blend(cldShd, cldLit, lit);
                    c = blend(c, cc, alpha * (light == 2 ? 0.55f : 0.90f));
                }
            }
            // Golden hour horizon sun-bloom behind left-center peaks.
            if (light == 1) {
                const float sx = (static_cast<float>(x) - 680.0f) / 480.0f;
                const float sy = (static_cast<float>(y) - 210.0f) / 150.0f;
                const float sd = sx * sx + sy * sy;
                if (sd < 1.0f) {
                    c = screenMix(c, 0xFFFFD892u, (1.0f - sd) * (1.0f - sd) * 0.34f);
                }
            }
            art.put(x, y, c);
        }
    }

    // 2. Two continuous alpine mountain ranges — smooth signed slope shading, ZERO vertical seams!
    auto drawRange = [&](float seedY, float freq, float baseH, float amp, float snowLine,
                         float mistBack, float mistBottom, Color rLit, Color rShd, Color sLit, Color sShd) {
        std::vector<float> top(static_cast<std::size_t>(w));
        for (int x = 0; x < w; ++x) {
            const float fx = static_cast<float>(x);
            const float macro = 0.5f + 0.5f * std::sin(fx * 0.0046f + seedY * 1.7f);
            const float r = ridged(fx * freq, seedY);
            const float warp = fbm(fx * freq * 1.8f, seedY + 12.0f) * 0.18f;
            top[static_cast<std::size_t>(x)] = baseH - (r * 0.80f + macro * 0.20f + warp) * amp;
        }
        // Smooth out micro-jags for clean painterly silhouette edges.
        std::vector<float> smoothTop(static_cast<std::size_t>(w));
        for (int x = 0; x < w; ++x) {
            float acc = 0.0f;
            int cnt = 0;
            for (int k = -3; k <= 3; ++k) {
                acc += top[static_cast<std::size_t>(std::clamp(x + k, 0, w - 1))];
                ++cnt;
            }
            smoothTop[static_cast<std::size_t>(x)] = acc / static_cast<float>(cnt);
        }
        // Compute smoothed continuous derivative dh/dx so shading sweeps organically across ridges!
        std::vector<float> slope(static_cast<std::size_t>(w), 0.0f);
        for (int x = 0; x < w; ++x) {
            const float l = smoothTop[static_cast<std::size_t>(std::max(0, x - 14))];
            const float r = smoothTop[static_cast<std::size_t>(std::min(w - 1, x + 14))];
            slope[static_cast<std::size_t>(x)] = (r - l) / 28.0f; // negative = sunlit west face
        }
        for (int x = 0; x < w; ++x) {
            const float ridgeY = smoothTop[static_cast<std::size_t>(x)];
            const int y0 = std::max(0, static_cast<int>(std::floor(ridgeY)));
            const float sl = slope[static_cast<std::size_t>(x)];
            for (int y = y0; y < h; ++y) {
                const float d = static_cast<float>(y) - ridgeY;
                // Continuous organic ridge-normal perturbation across the face (smooth slope blend — ZERO vertical seams!).
                const float fx = static_cast<float>(x);
                const float fy = static_cast<float>(y);
                const float tilt = std::clamp(-sl * 0.55f, -0.50f, 0.50f);
                const float spur = fbm(fx * 0.016f + fy * 0.009f * tilt, fy * 0.018f + seedY);
                const float spurDx = fbm((fx + 5.0f) * 0.016f + fy * 0.009f * tilt, fy * 0.018f + seedY) - spur;
                const float rockTex = fbm(fx * 0.045f, fy * 0.055f + seedY * 2.0f);
                // Follow diagonal folds down from the summit, fading the
                // crest derivative as the intervening spurs take over.
                float fold=fbm((fx+fy*.87f)*.035f,fy*.013f+seedY);
                float crest=sl/(1.f+std::max(0.f,d)*.05f);
                const float faceLight = std::clamp(0.44f - crest * 0.82f - spurDx * 1.6f
                    + (rockTex - .5f)*.30f+(fold-.5f)*1.44f, 0.0f, 1.0f);

                // Smooth strata & snow shelf accumulation near high crests.
                const float snowNoise = fbm(fx * 0.022f, fy * 0.032f + seedY * 3.0f);
                const float snowFactor = std::clamp(
                    (snowLine - fy + (snowNoise - 0.45f) * 62.0f + (faceLight - 0.45f) * 26.0f) * 0.09f,
                    0.0f, 1.0f);

                Color rock = blend(rShd, rLit, faceLight);
                Color snow = blend(sShd, sLit, std::clamp(faceLight * 1.18f + 0.08f, 0.0f, 1.0f));
                Color c = blend(rock, snow, snowFactor);

                // Strong DQ3-style aerial perspective mist at far distance & valley floor.
                const float valleyFog = std::clamp(d * 0.0038f, 0.0f, mistBottom);
                c = blend(c, mistCol, std::clamp(mistBack + valleyFog, 0.0f, 0.85f));
                if (d < 1.5f) {
                    const Color prev = art.get(x, y);
                    c = blend(prev, c, std::clamp(d * 0.72f + 0.28f, 0.0f, 1.0f));
                }
                art.put(x, y, c);
            }
        }
    };

    // Far towering hazy alpine range + nearer bold rocky peaks (modeled after DQ3 HD-2D ref #3).
    drawRange(2.3f, 0.0057f, 264.f, 121.0f, 204.0f, 0.22f, 0.38f, rockLit, rockShd, snowLit, snowShd);
    drawRange(9.1f, 0.0051f, 294.0f, 97.0f, 221.0f, 0.09f, 0.30f,
              blend(rockLit, hillFar, 0.22f), blend(rockShd, hillMid, 0.18f), snowLit, snowShd);

    // 3. Soft valley mist band separating snow peaks from lush forested foothills.
    for (int y = 215; y < 315; ++y) {
        const float mt = 1.0f - std::abs(static_cast<float>(y) - 260.0f) / 52.0f;
        if (mt <= 0.0f) continue;
        for (int x = 0; x < w; ++x) {
            const float wisp = 0.65f + 0.35f * fbm(static_cast<float>(x) * 0.008f, static_cast<float>(y) * 0.04f);
            art.put(x, y, blend(art.get(x, y), mistCol, mt * mt * 0.28f * wisp));
        }
    }

    // 4. Three sweeping curved forested foothill bands + layered painterly pine forests.
    for (int b = 0; b < 3; ++b) {
        const Color baseCol = (b == 0) ? hillFar : ((b == 1) ? hillMid : hillNear);
        const float fogAmt = (b == 0) ? 0.38f : ((b == 1) ? 0.18f : 0.04f);
        for (int x = 0; x < w; ++x) {
            const float fx = static_cast<float>(x);
            const float curve = fbm(fx * (0.0026f + 0.0010f * static_cast<float>(b)), 4.0f + static_cast<float>(b) * 9.0f);
            const float wave = std::sin(fx * 0.005f + static_cast<float>(b) * 2.1f) * 14.0f;
            const int y0 = static_cast<int>(242.0f + static_cast<float>(b) * 34.0f + curve * (76.0f - static_cast<float>(b) * 14.0f) + wave);
            for (int y = std::max(0, y0); y < h; ++y) {
                const float d = static_cast<float>(y - y0);
                const float n = fbm(fx * 0.018f, static_cast<float>(y) * 0.028f + static_cast<float>(b) * 5.0f);
                Color c = blend(baseCol, hillSun, std::clamp(n * 0.62f + (1.0f - d / 90.0f) * 0.25f, 0.0f, 0.65f));
                c = blend(c, mistCol, std::clamp(fogAmt + d * 0.0018f, 0.0f, 0.58f));
                art.put(x, y, c);
            }
        }
        // Scatter varied conifers along each curved ridge line.
        const int step = (b == 0) ? 8 : ((b == 1) ? 6 : 5);
        for (int x = 0; x < w; x += step) {
            const float fx = static_cast<float>(x);
            const float curve = fbm(fx * (0.0026f + 0.0010f * static_cast<float>(b)), 4.0f + static_cast<float>(b) * 9.0f);
            const float wave = std::sin(fx * 0.005f + static_cast<float>(b) * 2.1f) * 14.0f;
            const int y0 = static_cast<int>(242.0f + static_cast<float>(b) * 34.0f + curve * (76.0f - static_cast<float>(b) * 14.0f) + wave);
            const int th = 12 + b * 9 + static_cast<int>(value(x, b + 51) * (12.0f + static_cast<float>(b) * 9.0f));
            pine(art, x + static_cast<int>(value(x, b + 7) * 5.0f) - 2, y0 + 16 + static_cast<int>(value(x, b + 19) * 8.0f), th, b, light);
        }
    }

    for(int k=0;k<3;k++)for(int x=-8;x<w+20;x+=9+k*3){
        int base=316+31*k+int(20*noise(x*.016f,5+k));
        int size=15+int(value(x,123)*18+noise(x*.019f,3+k)*28);
        if(value(x,91+k)>.72f)pine(art,x,base,size+18,1,light);
        else grove(art,x,base,size,light,3-k);
    }

    return art;
}

// Deep forested alpine gorge & shimmering mountain lake visible below Map 21's cliff rim.
// Replaces the original flat teal void & sketchy black squiggles with true 3D depth!
inline Image valley(int light) {
    constexpr int w = 1840, h = 520;
    Image art(w, h);

    Color mistCol   = 0xFFC5E5ECu;
    Color canopyFar = 0xFF3A7B64u;
    Color canopyMid = 0xFF235C48u;
    Color waterDeep = 0xFF19689Cu;
    Color waterShal = 0xFF42A8C2u;
    Color bankCol   = 0xFF6B8A5Au;

    if (light == 1) {
        mistCol   = 0xFFABDAE0u;
        canopyFar = 0xFF307460u;
        canopyMid = 0xFF1F5949u;
        waterDeep = 0xFF126698u;
        waterShal = 0xFF42ACC4u;
        bankCol   = 0xFF827E54u;
    } else if (light == 2) {
        mistCol   = 0xFF203860u;
        canopyFar = 0xFF18344Eu;
        canopyMid = 0xFF0E2238u;
        waterDeep = 0xFF0C264Au;
        waterShal = 0xFF224E78u;
        bankCol   = 0xFF244052u;
    }

    std::vector<std::uint8_t> isLand(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0u);
    for (int y = 0; y < h; ++y) {
        const float yn = static_cast<float>(y) / static_cast<float>(h); // 0 = far horizon, 1 = deep below cliff
        const float distMist = std::clamp(std::pow(1.0f - yn, 1.85f) * 0.42f, 0.0f, 0.44f);
        for (int x = 0; x < w; ++x) {
            const float fx = static_cast<float>(x);
            const float fy = static_cast<float>(y);

            // Winding alpine river / mountain lake curving organically through the valley floor.
            const float lakeCenter = 0.50f + 0.14f * std::sin(yn * 4.5f + 0.8f) + 0.07f * std::cos(yn * 9.0f);
            const float lakeWidth = 0.22f + yn * 0.24f + 0.06f * fbm(fx * 0.008f, fy * 0.015f);
            const float nx = fx / static_cast<float>(w);
            const float edgeDist = std::abs(nx - lakeCenter) - lakeWidth;

            Color c;
            if (edgeDist < 0.0f) {
                // Shimmering mountain lake with gentle horizontal wave reflections.
                const float depth = std::clamp(-edgeDist / 0.14f, 0.0f, 1.0f);
                const float rip = fbm(fx * 0.030f, fy * 0.12f);
                const float band = std::sin(fy * 0.38f + fbm(fx * 0.02f, fy * 0.04f) * 4.0f) * 0.5f + 0.5f;
                c = blend(waterShal, waterDeep, depth);
                const Color glintCol = (light == 2) ? 0xFF6B94CAu : (light == 1 ? 0xFFFFDDA0u : 0xFFCFF4FFu);
                c = blend(c, glintCol, std::clamp((rip - 0.56f) * 1.4f + band * 0.08f, 0.0f, 0.32f));
                if (edgeDist > -0.025f) {
                    c = blend(c, bankCol, (edgeDist + 0.025f) / 0.025f * 0.45f);
                }
            } else {
                isLand[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)] = (edgeDist > 0.02f) ? 1u : 0u;
                const float canopy = fbm(fx * 0.028f, fy * 0.045f);
                const float treeBump = noise(fx * 0.11f, fy * 0.14f);
                c = blend(canopyMid, canopyFar, std::clamp(canopy * 0.72f + treeBump * 0.35f, 0.0f, 1.0f));
                if (light != 2) {
                    const float sunPatch = fbm(fx * 0.009f + 2.0f, fy * 0.015f);
                    c = blend(c, (light == 1) ? 0xFF9C9058u : 0xFF6EA264u, std::clamp((sunPatch - 0.52f) * 0.9f, 0.0f, 0.28f));
                }
                if (edgeDist < 0.018f) {
                    c = blend(bankCol, c, edgeDist / 0.018f);
                }
            }

            const float hazeWisp = 0.68f + 0.32f * fbm(fx * 0.007f + 4.1f, fy * 0.025f);
            c = blend(c, mistCol, std::clamp(distMist * hazeWisp + (yn > 0.80f ? (yn - 0.80f) * 0.35f : 0.0f), 0.0f, 0.62f));
            art.put(x, y, c);
        }
    }

    for(int y=12;y<h+24;y+=14)for(int x=0;x<w;x+=14){
        int tx=x+int(value(x,y)*12),ty=y+int(value(y,x)*12);
        if(tx>=w||!isLand[std::min(h-1,ty)*w+tx])continue;
        int th=16+int(26*value(tx,ty));
        if(th<21)pine(art,tx,ty,th+21,1,light);
        else grove(art,tx,ty,th,light,2);
    }

    return art;
}

} // namespace ridge
