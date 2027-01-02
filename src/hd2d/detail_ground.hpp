#pragma once
// Rich ground for every map and palette. survey() names the material of each texel
// from the art's own colors and shapes, kGroundBake draws faint blades, grain, stones and
// planks once per map as crisp pixels half a texel wide (multipliers for the art,
// 128 = unchanged), and kGroundDetail applies them and moves the water.
#include "hd2d.hpp"
#include <algorithm>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace ground {

enum Kind : uint8_t { None, Grass, Soil, Stone, Wood, Water, Snow, Seabed, Ember };

inline Kind kindOf(Color c) {
    const int r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
    const int most = std::max({r, g, b}), least = std::min({r, g, b}), sat = (most - least) * 100 / std::max(1, most);
    if (!c || most < 78) return None;
    if (r >= 250 && g >= 250 && b < 130) return None;                                     // yellow paint, not turf
    if (hd2d::isWaterColor(c)) return Water;
    if (least >= 236) return Snow;
    if (g > b + 20 && sat >= 29 && (g >= r || (g >= r - 14 && b < 100)) && (b > 40 || g > r + 20)) return Grass;
    if (r < 100 && g > r + 55 && b - g <= 44 && (most <= 200 || g > 240)) return Grass;   // teal and night woods
    if (b - g > 44 && r < 20 && b < 212) return Grass;                                    // deep blue night
    if (r > 120 && g < 45 && b < 75) return Ember;                                        // the burning woods
    if (g > r + 40 && b - g > 14 && b - g < 95 && b < 250) return Seabed;
    if (b > g + 4 && r * 10 > g * 23 && r > 150 && b < 110) return Ember;                 // the island in its other mood
    if (r > b + 28 && r > g && (g >= b - 10 || r > g + 50)) return Soil;
    if (r > g + 25 && b > g + 50 && least > 90 && most < 170) return Grass;
    if (r > g + 30 && b > g + 60) return Stone;                                           // purple carpets
    if (r < 200 && g > 250 && b > 250) return None;                                       // sky
    if (sat < 42 && !(most > 250 && least < 150)) return Stone;
    return None;
}

// Four bytes a texel: material, distance to another material (1/8 texel), mark of
// its own stone or plank (0: one wide field), and 1 open + 2 lying plank.
inline std::vector<uint8_t> survey(Image art, const Image& original, const std::vector<uint8_t>& solid, bool room) {
    // Shaded copies of a color are still that color: read them from the untouched map.
    for (size_t i = 0; i < art.pixel.size(); i++) {
        const Color a = art.pixel[i], b = original.pixel[i];
        if (a && b && std::max({std::abs(int(a >> 16 & 255) - int(b >> 16 & 255)), std::abs(int(a >> 8 & 255) - int(b >> 8 & 255)), std::abs(int(a & 255) - int(b & 255))}) < 48) art.pixel[i] = b;
    }
    const int w = art.w, h = art.h, n = w * h;
    std::vector<uint8_t> kind(n), out(size_t(n) * 4);
    // A color that fills areas is a field; one that never does is a painted mark.
    std::unordered_map<Color, std::array<int, 3>> use;
    for (int y = 1; y < h - 1; y++) for (int x = 1; x < w - 1; x++) {
        const int i = y * w + x; const Color c = art.pixel[i];
        auto& u = use[c]; u[0]++; u[2] += !solid[i];
        u[1] += c == art.pixel[i-1] && c == art.pixel[i+1] && c == art.pixel[i-w] && c == art.pixel[i+w];
    }
    std::unordered_map<Color, Kind> named;
    for (auto& [c, u] : use) named[c] = kindOf(c);
    std::vector<uint8_t> open(n);
    for (int i = 0; i < n; i++) {
        const Color c = art.pixel[i];
        const auto& u = use[c];
        // A common floor color is floor even where nobody can walk, and so are the
        // wide pale tops of mesas and decks (told from cliffs by their size below).
        const bool floor = u[2] * (room ? 4 : 12) >= u[0], top = !room && ((named[c] == Soil && (c >> 16 & 255) >= 215 && (c >> 16 & 255) < 246) || (named[c] == Stone && (c >> 8 & 255) >= 135) || named[c] == Grass);
        kind[i] = solid[i] == 2 || (solid[i] && !floor && !top) ? None : named[c];
        open[i] = kind[i] && u[1] * 100 > u[0] * 22;
    }
    // Length and start of the open run through each texel, across and down.
    std::vector<int> run[2], from[2];
    for (int d = 0; d < 2; d++) {
        run[d].resize(n); from[d].resize(n);
        const int lines = d ? w : h, length = d ? h : w, step = d ? w : 1;
        for (int l = 0; l < lines; l++) for (int k = 0; k < length;) {
            const int at = d ? l : l * w; int e = k;
            while (e < length && open[at + e * step] && art.pixel[at + e * step] == art.pixel[at + k * step]) e++;
            for (int q = k; q < e; q++) { run[d][at + q * step] = e - k; from[d][at + q * step] = k; }
            k = std::max(e, k + 1);
        }
    }
    // Pieces of one color: a small one is a stone or a plank, a long one a plank.
    std::vector<uint8_t> piece(n), lying(n), seen(n);
    std::vector<int> list;
    // Outdoors a stone has a color of its own: earth between two sleepers is the same earth as beside the track.
    std::vector<std::vector<int>> stones; std::unordered_map<Color, int> widest;
    for (int s = 0; s < n; s++) {
        if (seen[s] || !kind[s] || !open[s]) continue;
        list.assign(1, s); seen[s] = 1;
        int x0 = w, x1 = 0, y0 = h, y1 = 0;
        for (size_t k = 0; k < list.size(); k++) {
            const int i = list[k], x = i % w, y = i / w;
            x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
            auto add = [&](int j) { if (!seen[j] && open[j] && art.pixel[j] == art.pixel[s] && kind[j] == kind[s]) { seen[j] = 1; list.push_back(j); } };
            if (x) add(i - 1);
            if (x < w - 1) add(i + 1);
            if (i >= w) add(i - w);
            if (i + w < n) add(i + w);
        }
        const int pw = x1 - x0 + 1, ph = y1 - y0 + 1, area = int(list.size());
        const bool small = area < 900 && pw < 64 && ph < 64;
        const uint8_t mark = uint8_t(1 + (uint32_t(s) * 2654435761u >> 24) % 255);
        // Even, narrow runs between straight seams are planks, joined or not.
        int lie = -1, walls = 0;
        const int red = art.pixel[s] >> 16 & 255, blue = art.pixel[s] & 255;
        const bool carpet = room && kind[s] == Soil && red > 180 && (blue * 100 < red * 38 || int(art.pixel[s] >> 8 & 255) * 100 < red * 58);
        for (int i : list) walls += solid[i] != 0;
        const bool face = walls * 2 > area;
        // Rooms with boards have a grain of their own: in the others a narrow patch is a tile or a stain.
        if (kind[s] == Soil && !face && area > 24 && !room && red < 245) for (int d = 0; d < 2; d++) {
            std::vector<int> a, b;
            for (int i : list) { a.push_back(run[d][i]); b.push_back(run[1-d][i]); }
            std::nth_element(a.begin(), a.begin() + area / 2, a.end()); std::nth_element(b.begin(), b.begin() + area / 2, b.end());
            const int narrow = a[area/2], length = b[area/2];
            if (narrow < 4 || narrow > 18 || length < std::max(18, 2 * narrow)) continue;
            int even = 0; for (int i : list) even += std::abs(run[d][i] - narrow) <= 1 + narrow / 5;
            // Outdoors a bit of path between two trees, a ledge or a long rock wall is as narrow and even. But a board
            // fills its box, or several of them joined do, and none is wider or longer than those of the bridges.
            if (narrow > 14 || length > 110 || area * 100 < pw * ph * (std::min(pw, ph) >= 3 * narrow ? 65 : 85)) continue;
            if (even * 10 >= area * 7) lie = d;
        }
        // Indoors a small patch of earth is a stain, not a stone.
        const bool brick = !room && kind[s] == Soil && small && area > 9 && area < 300 && area * 10 > pw * ph * 7;
        if (brick && lie < 0) stones.push_back(list);
        widest[art.pixel[s]] = std::max(widest[art.pixel[s]], area);
        if (kind[s] == Soil && std::min(pw, ph) < 4) { for (int i : list) open[i] = 0; continue; }   // the lit rim of a plank
        for (int i : list) {
            if (face && area < (use[art.pixel[s]][2] * 12 < use[art.pixel[s]][0] ? 6000 : 1500)) { kind[i] = None; continue; }
            if (lie >= 0) { kind[i] = Wood; lying[i] = lie == 1; piece[i] = uint8_t(1 + (uint32_t(from[lie][i]) * 2654435761u >> 24) % 255); }
            else if (small && area > 9) piece[i] = mark;
            if (carpet && lie < 0) kind[i] = Stone;
            if (kind[i] == Snow && small) kind[i] = Stone;
        }
    }
    for (auto& one : stones) if (widest[art.pixel[one[0]]] < 900) for (int i : one) if (kind[i] && open[i]) kind[i] = Stone;
    // Marks and outlines belong to the field around them: only fields have borders.
    std::vector<uint8_t> wide(n);
    for (int i = 0; i < n; i++) wide[i] = open[i] || kind[i] == Water ? kind[i] : uint8_t(None);
    for (int pass = 0; pass < 4; pass++) {
        const auto was = wide;
        for (int y = 1; y < h - 1; y++) for (int x = 1; x < w - 1; x++) {
            const int i = y * w + x;
            if (!was[i]) for (int j : {i - 1, i + 1, i - w, i + w}) if (was[j]) { wide[i] = was[j]; break; }
        }
    }
    // Ropes and posts over water are no shore: land has to fill its surroundings.
    std::vector<int> sum(size_t(w + 1) * (h + 1));
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) sum[size_t(y+1)*(w+1)+x+1] = (kind[y*w+x] != Water) + sum[size_t(y)*(w+1)+x+1] + sum[size_t(y+1)*(w+1)+x] - sum[size_t(y)*(w+1)+x];
    auto land = [&](int x, int y) {
        const int l = std::max(0, x-8), r = std::min(w, x+9), t = std::max(0, y-8), b = std::min(h, y+9);
        return kind[y*w+x] != Water && 100 * (sum[size_t(b)*(w+1)+r] - sum[size_t(t)*(w+1)+r] - sum[size_t(b)*(w+1)+l] + sum[size_t(t)*(w+1)+l]) > 47 * (r - l) * (b - t);
    };
    // Where the woods burn into the night, one color runs into the next: no field ends there.
    auto alike = [&](int i, int j, int most) {
        const Color a = art.pixel[i], b = art.pixel[j];
        return a && b && std::max({std::abs(int(a >> 16 & 255) - int(b >> 16 & 255)), std::abs(int(a >> 8 & 255) - int(b >> 8 & 255)), std::abs(int(a & 255) - int(b & 255))}) <= most;
    };
    std::vector<int> away(n, 255);
    for (int i = 0; i < n; i++) {
        const int x = i % w;
        // Indoors tiles and stains lie flush: no edge is worn there.
        auto flush = [&](int k) { return room && (k == Soil || k == Stone); };
        auto border = [&](int j) { return wide[j] && wide[j] != wide[i] && !(flush(wide[i]) && flush(wide[j])) && !alike(i, j, 26); };
        if (kind[i] == Water) continue;
        if ((x && border(i-1)) || (x < w - 1 && border(i+1)) || (i >= w && border(i-w)) || (i + w < n && border(i+w))) away[i] = 4;
    }
    std::vector<int> shore(n, 255);
    for (int i = 0; i < n; i++) if (land(i % w, i / w)) shore[i] = 0;
    auto sweep = [&](int i, int j, int d) { if (wide[i] == wide[j]) away[i] = std::min(away[i], away[j] + d); shore[i] = std::min(shore[i], shore[j] + d); };
    for (int y = 1; y < h; y++) for (int x = 1; x < w - 1; x++) { const int i = y * w + x; sweep(i, i-1, 8); sweep(i, i-w, 8); sweep(i, i-w-1, 11); sweep(i, i-w+1, 11); }
    for (int y = h - 2; y >= 0; y--) for (int x = w - 2; x > 0; x--) { const int i = y * w + x; sweep(i, i+1, 8); sweep(i, i+w, 8); sweep(i, i+w+1, 11); sweep(i, i+w-1, 11); }
    // Water seen through the gaps of a bridge laps at nothing: slits no wider than a plank stay calm.
    std::vector<uint8_t> calm(n);
    std::vector<int> pool;
    for (int s = 0; s < n; s++) {
        if (kind[s] != Water || calm[s]) continue;
        pool.assign(1, s); calm[s] = 1;
        int l = w, r = 0, t = h, b = 0;
        for (size_t q = 0; q < pool.size(); q++) {
            const int i = pool[q], x = i % w, y = i / w;
            l = std::min(l, x); r = std::max(r, x); t = std::min(t, y); b = std::max(b, y);
            const auto step = [&](int j) { if (kind[j] == Water && !calm[j]) calm[j] = 1, pool.push_back(j); };
            if (x) step(i - 1);
            if (x < w - 1) step(i + 1);
            if (y) step(i - w);
            if (y < h - 1) step(i + w);
        }
        if (std::min(r - l, b - t) < 8 && l && t && r < w - 1 && b < h - 1) for (int i : pool) shore[i] = 60;
    }
    for (int i = 0; i < n; i++) {
        // Bit 4: a tuft or shaded fringe painted in the greens of the field.
        const Kind own = kind[i] ? named[art.pixel[i]] : None;
        bool turf = !open[i] && (own == Grass || own == Ember);
        if (turf) for (int j : {i - 1, i + 1, i - w, i + w}) if (j >= 0 && j < n && open[j] && alike(i, j, 10)) turf = false;
        out[4*i] = kind[i] == Water ? uint8_t(Water) : open[i] ? kind[i] : wide[i];
        out[4*i+1] = uint8_t(std::min(255, kind[i] == Water ? shore[i] : away[i])); out[4*i+2] = piece[i]; out[4*i+3] = uint8_t(open[i] | lying[i] << 1 | turf << 2);
    }
    return out;
}

inline const char* const kGroundBake = R"(#version 330 core
out vec4 o; uniform sampler2D uMat;
uint mixed(uint h){ h^=h>>16; h*=0x7feb352dU; h^=h>>15; h*=0x846ca68bU; return h^h>>16; }
float rnd(ivec2 p,int k){ return float(mixed(uint(p.x)*0x9E3779B1U^mixed(uint(p.y)*0x85EBCA77U+uint(k)*0xC2B2AE3DU))&0xffffffU)/16777216.; }
float soft(vec2 p,int k){ ivec2 i=ivec2(floor(p)); vec2 f=fract(p); f=f*f*(3.-2.*f);
    return mix(mix(rnd(i,k),rnd(i+ivec2(1,0),k),f.x),mix(rnd(i+ivec2(0,1),k),rnd(i+1,k),f.x),f.y); }
ivec4 mat(ivec2 f){ ivec2 s=textureSize(uMat,0); return ivec4(texelFetch(uMat,clamp(f>>1,ivec2(0),s-1),0)*255.+.5); }
// Small hand-drawn marks, five fine pixels wide and four high, top row first.
const int tuft[8]=int[8](0x09552,0x4A54E,0x11140,0x42210,0x00070,0x82900,0x25294,0x04C60);
bool ink(int shape,ivec2 q){ return q.x>=0&&q.x<5&&q.y>=0&&q.y<4&&(shape>>((3-q.y)*5+4-q.x)&1)==1; }
void main(){
    ivec2 f=ivec2(gl_FragCoord.xy); ivec4 m=mat(f); vec3 c=vec3(1); float a=.75, away=float(m.g)/8.; vec2 p=vec2(f)*.5;
    bool open=(m.a&1)==1; int kind=m.r;
    float speck=.5, block=rnd(f/ivec2(3,2),2)*.35+.32;   // even patches, no grit
    // Tone: big sunlit and shady patches, broken up block by block, in even steps.
    float big=soft(p/vec2(46,34),3)*.62+soft(p/vec2(15,11),4)*.38;
    float tone=floor((big-.5)*9.+block*1.3+speck*.5)/9.;
    if((kind==1||kind==8)&&open){
        a=1.; tone*=tone<0.?.4:.8;                  // a darker patch must not pass for a shadow
        c=1.+tone*(kind==8?vec3(.34,.40,.40):vec3(.80,.46,.26));
        float lush=smoothstep(.36,.66,soft(p/vec2(19,14),5)*.6+big*.4);
        for(int k=0;k<2;k++) for(int j=-1;j<1;j++) for(int i=-1;i<1;i++){
            ivec2 cell=k==0?ivec2(6,4):ivec2(9,7), id=f/cell+ivec2(i,j);
            float r=rnd(id,10+k); if(r>(k==0?.34:.08+.30*lush)) continue;
            ivec2 q=f-id*cell-ivec2(rnd(id,20+k)*float(cell.x),rnd(id,30+k)*float(cell.y));
            int shape=tuft[k==0?2+int(rnd(id,40)*4.):int(rnd(id,41)*8.)]; if(rnd(id,50+k)<.5) q.x=4-q.x;
            if(ink(shape,q)){ bool light=rnd(id,60+k)<.42; float s=k==0?.32:.55;
                c*=light?1.+s*(q.y<3?vec3(.36,.24,.14):vec3(-.20,-.13,-.10)):1.-s*(q.y<1?vec3(.16,.10,.09):vec3(.38,.25,.22)); }
        }
        // Worn yellow edge where the turf ends.
        if(away<3.6&&rnd(f/2,6)>away*.27) c*=vec3(1.10,1.01,.86);
        if(away<1.1) c*=vec3(.90,.92,.90);
    } else if((m.a&4)==4){
        c=vec3(.79,.85,.84);
    } else if((kind==2||kind==7)&&open){
        c=1.+tone*vec3(.26,.34,.42);
        // Trodden smooth here, loose grain there.
        float loose=smoothstep(.34,.62,soft(p/vec2(23,13),7));
        float g=rnd(f/ivec2(2,1),8);
        if(g<(.05+.12*loose)*(kind==7?.35:1.)) c*=vec3(.95,.94,.92); else if(g>.965-.07*loose) c*=vec3(1.03,1.035,1.04);
        if(away<1.3) c*=vec3(.82,.80,.80); else if(away<3.2&&rnd(f/2,12)>away*.30) c*=vec3(.91,.89,.86);
    } else if(kind==3&&open){
        c=vec3(1.+tone*.20);
        float g=rnd(f/ivec2(2,1),13); if(g<.055) c*=.965; else if(g>.955) c*=1.02;
        if(m.b>0){
            // One stone: its own shade, lit upper left edge, dark lower right one.
            float own=float(m.b)/255.; c*=mix(vec3(.88,.89,.90),vec3(1.05,1.04,1.02),fract(own*7.31));
            if(mat(f-ivec2(1,0)).b!=m.b||mat(f-ivec2(0,1)).b!=m.b) c*=1.08;
            else if(mat(f+ivec2(1,0)).b!=m.b||mat(f+ivec2(0,1)).b!=m.b) c*=.84;
        }
        if(away<1.) c*=.90;
    } else if(kind==4&&open){
        // Planks: each its own shade, long broken grain, now and then a knot.
        bool lying=(m.a&2)==2; ivec2 g=lying?f.yx:f; float own=float(m.b)/255.;
        c=mix(vec3(.88,.86,.84),vec3(1.07,1.05,1.02),fract(own*5.77));
        int bend=int(floor(2.*soft(vec2(g.y,m.b)/vec2(17,1),20)));
        float r=rnd(ivec2(g.x+bend,(g.y+int(rnd(ivec2(g.x+bend,m.b),21)*40.))/19),22);
        if(r<.24) c*=vec3(.93,.915,.90); else if(r>.86) c*=vec3(1.04,1.035,1.03);
        ivec2 e=lying?ivec2(0,1):ivec2(1,0);
        if(mat(f-e).b!=m.b) c*=1.12; else if(mat(f+e).b!=m.b) c*=.78;
    } else if(kind==6&&open){
        float d=floor((big-.5)*7.+block*.9)/7.; c=1.-max(0.,-d)*vec3(.30,.18,.05);
        if(away<2.) c*=vec3(.90,.95,1.);
    } else if(kind==5) a=min(.5,away/64.);
    o=vec4(c*.5,a);
}
)";

inline const char* const kGroundDetail = R"(
uniform sampler2D uDetail; uniform float uFoam;
// The cartridge's neon greens, pale paths and bright water in deeper natural colors.
// Sand that a rainy night has turned green is no meadow: the paint of the day tells.
float meadow=1.;
vec3 natural(vec3 c,bool thing){
    if(uTrue>.5) return c;                        // the look that keeps the pastel colors
    float most=max(c.r,max(c.g,c.b)), least=min(c.r,min(c.g,c.b)), sat=(most-least)/max(most,.01);
    float green=smoothstep(-.02,.06,c.g-c.b)*smoothstep(-.09,-.03,c.g-c.r)*smoothstep(.24,.34,sat)*smoothstep(.35,.7,most)*smoothstep(.20,.29,c.b);
    if(thing) green*=smoothstep(.27,.36,least);   // the turf at its foot, not its own leaves
    green*=mix(1.,smoothstep(.45,.36,c.b),smoothstep(-.01,.02,c.r-c.g));
    green*=meadow*smoothstep(.985,.96,min(c.r,c.g));      // roofs and domes are painted yellow
    vec3 k=mix(vec3(.84,.80,.60),vec3(.76,.83,.74),smoothstep(.5,.8,c.r));
    float teal=smoothstep(.10,.02,c.g-c.b)*smoothstep(.16,.26,c.g-c.r)*smoothstep(.20,.12,c.b-c.g)*smoothstep(.95,.80,most);
    float earth=smoothstep(.12,.22,c.r-c.b)*smoothstep(-.01,.05,c.r-c.g)*smoothstep(.5,.85,most)*(thing?0.:1.-green);
    float pave=smoothstep(.86,.95,least+.10)*smoothstep(.0,.05,c.g-c.r)*smoothstep(0.,-.04,c.b-c.g)*(1.-green);   // not the blue shade on snow
    c*=mix(vec3(1),k,green)*mix(vec3(1),vec3(.80,.90,.84),teal*(1.-green))*mix(vec3(1),mix(vec3(.97,.94,.86),vec3(.95,.89,.74),smoothstep(.6,.85,c.g)),earth);
    return c*mix(vec3(1),vec3(.97,.93,.86),pave);
}
vec3 waterStrokes(vec2 t,float away){
    ivec2 f=ivec2(floor(t)); vec3 c=vec3(0);
    for(int j=-1;j<1;j++) for(int i=-1;i<1;i++){
        vec2 cell=vec2(34,9); float row=floor(t.y/cell.y)+float(j), slide=floor(uTime*(1.5+hash(vec2(row,3.))*2.)+hash(vec2(row,7.))*90.);
        vec2 id=vec2(floor((t.x+slide)/cell.x)+float(i),row); float r=hash(id*1.37+2.1); if(r<.18) continue;
        float life=fract(uTime*.16+hash(id+9.)), full=8.+floor(hash(id+4.)*22.), len=floor(full*smoothstep(0.,.3,life)*smoothstep(1.,.7,life)); if(len<3.) continue;
        vec2 q=floor(vec2(t.x+slide,t.y))-id*cell-floor(vec2(hash(id+1.)*16.+(full-len)*.5,hash(id+2.)*8.));
        if(q.x<0.||q.x>=len) continue;
        float lift=q.x<len*.22||q.x>=len*.80?1.:0.; bool bright=r>.55;
        if(q.y==lift) c+=bright?vec3(.13,.27,.30):vec3(-.03,-.10,-.12);
        else if(bright&&q.y==lift+1.) c-=vec3(.02,.06,.07);
    }
    // Foam breathes along the shore; a second thin line runs out from it.
    float wash=sin(uTime*.9+t.x*.05+t.y*.07)*.5, broken=noise(vec2(f)/vec2(7,5)+vec2(uTime*.12,0.));
    if(uFoam<.5){}                                 // under the great bridge every cable would get a shore
    else if(away<1.3+wash*.6+broken*.8) c+=vec3(.52,.44,.24);
    else if(abs(away-3.4-wash)<.30&&broken>.42) c+=vec3(.22,.26,.20);
    vec2 g=floor(t/vec2(23,17)); float s=hash(g+5.), on=smoothstep(.82,1.,sin(uTime*(1.+s)+s*80.)); vec2 q=abs(floor(t)-g*vec2(23,17)-floor(vec2(hash(g),hash(g+3.))*vec2(17,11)+3.));
    if(s>.55&&on>0.&&((q.x==0.&&q.y<2.*on)||(q.y==0.&&q.x<3.*on))) c+=vec3(.8)*on;
    return c;
}
// Crisp at any size: each fine pixel stays even inside and only its rim is blended.
vec4 detailAt(vec2 uv){
    vec2 t=uv*2., px=max(fwidth(t),1e-4), b=floor(t+.5), n=uSizeOf*2.;
    return textureGrad(uDetail,(b+clamp((t-b)/px,-.5,.5))/n,dFdx(t)/n,dFdy(t)/n);
}
vec3 groundDetail(vec3 c,vec2 uv,bool water){
    if(uTrue>.5&&!water){
        // One even tone for each pixel of the art, and of its own color.
        vec3 m=textureLod(uDetail,(floor(uv)+.5)/uSizeOf,1.).rgb*2.;
        return clamp(c*mix(1.,dot(m,vec3(.3,.59,.11)),.55*uEase),0.,1.);
    }
    vec4 d=detailAt(uv); c=natural(c,false);
    if(!water){
        // A breeze leans the blades by half a texel as it passes.
        if(d.a>.95&&uWater>.5) d=detailAt(uv+vec2(.5*smoothstep(.62,.80,noise(uv/vec2(38,27)-vec2(uTime*.7,uTime*.12))),0));
        return clamp(c*d.rgb*2.,0.,1.);
    }
    float away=texture(uDetail,uv/uSizeOf).a*64.; vec2 px=fwidth(uv*2.);
    if(uTrue>.5) return clamp(c+waterStrokes(floor(uv)+.5,away)*.8*uEase,0.,1.);
    c*=mix(vec3(.92,.98,.98),vec3(.68,.66,.78),smoothstep(0.,22.,uFoam<.5?22.:away));
    vec3 s=vec3(0); for(int i=0;i<4;i++) s+=waterStrokes(uv*2.+(vec2(i&1,i>>1)-.5)*.5*px,away)*.25;
    return clamp(c+s*clamp(1.6-max(px.x,px.y),0.,1.),0.,1.);
}
)";
}
