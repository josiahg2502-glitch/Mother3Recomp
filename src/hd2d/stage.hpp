#pragma once
#include "rom.hpp"
#include "surround.hpp"
#include "atmosphere.hpp"
#include "materials.hpp"
#include "hd2d.hpp"
#include "assets3d.hpp"
#include "ridge.hpp"
#include "vistas.hpp"
#include <initializer_list>

// Camera coordinates use cartridge pixels. A surface has a vertical face
// and an optional sloped top, with its far edge receding into the scene.
struct Surface {
    int left, top, foot, eave;
    float pitch;
    Image art;
    bool actor = false;
    bool behindCliff = false;
    bool foliage = false;
    bool penRail = false;
    bool noShadow = false;
    bool ahead = false;   // drawn over the map's front layer
    int kind = 0;         // props::Shape::kind: thing, tree, building
    bool round = false;   // a building as deep as it is wide
    int stamp = -1;       // equal stamps share one picture
    int fore = 0;         // an actor on a carpet that is a sprite: how much farther down that one reaches
    float dx = 0, dy = 0; // an actor between two frames: how far it still has to go
    int vx = 0, vy = 0;   // and how far it came since the frame before
    std::array<bool, 2> kept{};   // it keeps pace with the camera, across and down
    float height(float y) const {
        return foot - y - std::max(0.f, eave - y) * (1.f - pitch);
    }
};

#include "autostage.hpp"
#include "props.hpp"
#include "plants.hpp"
#include "terrain3d.hpp"
#include "cliffs.hpp"
#include "roomshade.hpp"
#include "rooms3d.hpp"
#include "detail_ground.hpp"
#include "horizon.hpp"
#include "tone.hpp"

struct Stage {
    int id = -1, lighting = -1, margin = 0;
    bool room = false;
    bool illustrated = false;
    Color empty = 0xff202020u;
    bool outside = false;           // the empty space lies around a room, nobody walks on it
    Image original, ground;
    std::array<Image,3> loops,loopArt;         // a side-on scene: far, middle and near layer
    std::vector<vistas::Sheet> sheets; // a painted vista in depth
    ridge::Relief relief;
    std::array<int, 80> cliffEdge{};
    std::vector<Surface> scenery;
    std::vector<int> owner;         // which piece of scenery each texel was cut for
    std::array<Color,256> palette{};
    std::array<Color,256> daytime{};          // as on the cartridge, whatever hour the map is built in
    std::array<Color,256> tones{};  // the palette the art here is drawn with, see FieldData
    std::array<unsigned,256> usage{};
    tone::Near near_;               // its palette, for the live one
    Image veil;
    std::vector<uint8_t> gaps;              // where the map lets them through
    bool hung=false,covered=false;            // the veil hangs on the map, like a mirror's glass; it fills its whole layer
    Image clouds;                             // a sky layer that drifts by itself, as the cartridge has it
    std::uint64_t key=0;
    terrain3d::Heights heights;
    cliffs::Cliffs cliffs;
    rooms3d::Look look;             // rooms: walls, light and grain
    std::vector<uint8_t> shade;     // rooms: light left around the furniture
    std::vector<uint8_t> contact;   // outdoors: light left where things touch the ground
    plants::Garden garden;          // flowers, tufts and stones on the ground
    std::vector<uint8_t> surfaces;  // material of each texel of the ground
    std::shared_ptr<const horizon::Bake> beyond; // the far landscape

    static Color tint(Color c, int scale) {
        scale = std::clamp(scale, 0, 256);
        return 0xff000000 | ((((c & 0xff00ff) * scale) >> 8) & 0xff00ff) | ((((c & 0xff00) * scale) >> 8) & 0xff00);
    }
    static Color mix(Color first, Color second, int a) {
        a = std::clamp(a, 0, 256);
        return 0xff000000 | ((tint(first, 256 - a) & 0xffffff) + (tint(second, a) & 0xffffff));
    }
    void shadow(int x, int y, int width, int radius, int opacity) {
        for (int j = -radius; j <= radius; ++j) for (int i = -width; i <= width; ++i) {
            float d = float(i * i) / (width * width) + float(j * j) / (radius * radius);
            if (d < 1) {
                Color cur = ground.get(x + i, y + j);
                if (cur) ground.put(x + i, y + j, tint(cur, 256 - int((1 - d) * opacity)));
            }
        }
    }

    float stand(int x,int y)const{
        const auto& t=heights;
        if(!t.w)return 0;
        x=std::clamp(x,0,t.w-1);y=std::clamp(y,0,t.h-1);
        for(int d=0;d<20;d++)for(int v:{y-d,y+d})
            if(v>=0&&v<t.h&&t.solid[size_t(v)*t.w+x]==0)return t.at(x,v);
        return t.at(x,y);
    }

    static bool isMap21TealVoid(Color c) {
        return c == 0xff10838bu || c == 0xff004a41u || c == 0xff006a5au;
    }

    // Cutting by color leaves stray specks behind, each with a shadow of its own.
    static void tidy(Image& art) {
        std::vector<uint8_t> seen(art.pixel.size());
        std::vector<int> piece;
        for (size_t i = 0; i < art.pixel.size(); i++) {
            if (!art.pixel[i] || seen[i]) continue;
            piece.assign(1, int(i));
            seen[i] = 1;
            for (size_t n = 0; n < piece.size(); n++)
                for (int y = piece[n] / art.w - 1; y <= piece[n] / art.w + 1; y++)
                    for (int x = piece[n] % art.w - 1; x <= piece[n] % art.w + 1; x++)
                        if (art.get(x, y) && !seen[size_t(y) * art.w + x]) seen[size_t(y) * art.w + x] = 1, piece.push_back(y * art.w + x);
            if (piece.size() < 9 && art.pixel.size() > 40 * piece.size()) for (int p : piece) art.pixel[p] = 0;
        }
    }

    // A building open to the sky has the same dark around it as a closed one:
    // it dies away in steps instead of standing there as a grey slab.
    void dimVoid() {
        // Below the flying saloon only its own dark, no second sky.
        if (id == 879) std::fill(original.pixel.begin() + std::ptrdiff_t(512) * original.w, original.pixel.end(), original.pixel[0]);
        const auto hollow = terrain3d::voids(original);
        const int w = original.w, h = original.h;
        if (std::count(hollow.begin(), hollow.end(), 1) * 25 < std::ptrdiff_t(hollow.size())) return;
        // Distance to the building, across in ones and aslant in one and a half.
        std::vector<int> far(hollow.size());
        for (size_t i = 0; i < far.size(); i++) far[i] = hollow[i] ? 9999 : 0;
        auto pull = [&](int x, int y, int u, int v, int d) {
            if (unsigned(u) < unsigned(w) && unsigned(v) < unsigned(h))
                far[size_t(y) * w + x] = std::min(far[size_t(y) * w + x], far[size_t(v) * w + u] + d);
        };
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) pull(x, y, x - 1, y, 2), pull(x, y, x, y - 1, 2), pull(x, y, x - 1, y - 1, 3), pull(x, y, x + 1, y - 1, 3);
        for (int y = h; y-- > 0;) for (int x = w; x-- > 0;) pull(x, y, x + 1, y, 2), pull(x, y, x, y + 1, 2), pull(x, y, x + 1, y + 1, 3), pull(x, y, x - 1, y + 1, 3);
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            const size_t i = size_t(y) * w + x;
            if (!hollow[i]) continue;
            const float d = far[i] / 220.f + ((x + y) & 1 ? .012f : -.012f);
            const float k = std::floor(std::max(0.f, 1 - d) * 14.f) / 14.f;
            ground.pixel[i] = rooms3d::scaled(0xff767b88u, .10f + .26f * k * k);
        }
    }
    // One small, full rectangle on the layer is a mirror's glass. Smoke and light have other shapes.
    // Its layer may be shorter than the map, and must not repeat below.
    bool pane() {
        if (covered || !veil.w) return false;
        int x0 = veil.w, y0 = veil.h, x1 = -1, y1 = -1, n = 0;
        for (int y = 0; y < veil.h; y++) for (int x = 0; x < veil.w; x++) if (veil.pixel[size_t(y) * veil.w + x]) {
            x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); n++;
        }
        const int w = x1 - x0 + 1, h = y1 - y0 + 1;
        if (!n || w > 64 || h > 64 || n * 10 < w * h * 9) return false;
        if (veil.w < original.w || veil.h < original.h) {
            Image all(std::max(veil.w, original.w), std::max(veil.h, original.h));
            for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) all.put(x, y, veil.get(x, y));
            veil = std::move(all);
        }
        return true;
    }
    void build(int number, FieldData field, int light) {
        id = number;
        lighting = light;
        clouds = horizon::adrift(number) ? field.base : Image{};
        margin = surround::widen(number, field);
        gaps.clear();
        if (clouds.w) for (Color c : field.front.pixel) gaps.push_back(!c);
        palette = field.palette;
        daytime = field.daytime;
        tones = palette;
        usage = field.usage;
        near_.build(tones, usage);
        veil = field.veil;
        covered = veil.w && std::count(veil.pixel.begin(), veil.pixel.end(), 0u) * 2 < std::ptrdiff_t(veil.pixel.size());
        key = field.key;
        room = id == 103 || id == 141;
        hung = room && !covered && veil.w >= original.w && veil.h >= original.h;
        relief={};
        scenery.clear();
        owner.clear();
        garden = {};
        original = field.base;
        for (size_t i = 0; i < original.pixel.size(); i++)
            if (field.front.pixel[i]) original.pixel[i] = field.front.pixel[i];
        // Where the story takes the ground away, the game shows its bare black, not the view beyond the map.
        if (!field.moved.empty()) for (int y = 0; y < original.h; y++) for (int x = 0; x < original.w; x++)
            if (Color& c = original.pixel[size_t(y) * original.w + x]; !c && field.moved[size_t(y / 16) * field.columns + x / 16]) c = 0xff000000u | palette[0];
        illustrated = vistas::matches(id, original);
        sheets.clear();
        for (auto& l : loops) l = {};
        if (sideOn(id)) {
            illustrated = true;
            // The sky is one screen wide, and the rest of its layer is empty.
            loops[0] = id == 204 || page(id) ? field.base : Image(256, field.base.h);
            for (int y = 0; y < loops[0].h; y++) for (int x = 0; x < loops[0].w; x++) loops[0].put(x, y, field.base.get(x, y));
            loops[1] = std::move(field.front);
            // The map fills one screen. Its paper goes on folded over, without a second island.
            if (id == 219) {
                Image land(480, 320), paper(480, 320);
                for (int y = 0; y < 320; y++) for (int x = 0; x < 480; x++) {
                    land.put(x, y, x < 240 && y < 160 ? loops[0].get(x, y) : loops[0].get(0, 0));
                    paper.put(x, y, loops[1].get(std::min(x, 479 - x), std::min(y, 319 - y)));
                }
                loops[0] = std::move(land); loops[1] = std::move(paper);
            }
            loops[2] = std::move(field.veil);
            veil = {};
            loopArt = loops;
            for (auto& l : loops) for (auto& c : l.pixel) if (c) c = atmosphere::grade(c, light);
            ground = original;
            return;
        }
        if (illustrated) {
            ground = vistas::bake(original, id, light);
            sheets = vistas::sheets(original, id, light);
            return;
        }
        ground = original;
        struct PendingShadow { int x, y, width, radius, opacity; };
        std::vector<PendingShadow> pendingShadows;

        enum Mask { solid, wood, backWall };
        auto lift = [&](int x, int y, int end, int foot, int eave, float pitch, Mask mode = solid) {
            Surface s{x, y, foot, eave, pitch, Image(end - x, foot - y)};
            int w = end - x;
            for (int v = y; v < foot; v++) for (int u = x; u < end; u++) {
                Color c = original.get(u, v);
                if (!c) continue;
                int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
                auto isMap2Cobble=[&](Color q){
                    int qr=(q>>16)&255, qg=(q>>8)&255, qb=q&255;
                    return qr>195&&qg>210&&qb>205&&std::abs(qr-qb)<36;
                };
                if(mode==wood && ((g>r&&g>b && !(id==2&&x==80&&u>=86&&u<=198&&v>=532&&v<=586))||
                                  (b>r&&b>g && !(id==2&&x==80&&u>=86&&u<=198&&v>=530&&v<=562))||
                                  c==0xffeeac62||
                                  (id==2&&isMap2Cobble(c)&&!(x==80&&u>=86&&u<=198&&v>=532&&v<=586))))continue;
                if(id==1&&x==272&&y==478&&c==0xff83f6bdu)continue;
                if(id==2&&(x==274||x==460)&&(isMap2Cobble(c)||(g>r+14&&g>b)))continue;
                if (id == 21 && x == 211 && v >= 433 && u >= 316) continue;
                if (id == 21 && x == 211 && v < 324 && c == 0xff313131) {
                    auto isSky = [&](int px, int py) {
                        Color q = original.get(px, py);
                        return q && (int(q & 255) > int((q >> 16) & 255)) && (int(q & 255) > int((q >> 8) & 255));
                    };
                    if ((isSky(u, v - 2) && isSky(u, v + 2)) || (isSky(u, v - 1) && isSky(u, v + 1)) ||
                        (v >= 320 && v <= 321 && (u < 220 || u > 308))) continue;
                }
                if (id == 21 && mode == solid && g > r && g > b) continue;
                if (id == 71 && mode == solid && c == 0xff299ca4) continue;
                if (mode == backWall && c == 0xff202020) continue;
                s.art.put(u - x, v - y, c);
                Color behind = field.front.get(u, v) ? field.base.get(u, v) : 0;
                if (mode == backWall) behind = 0xff202020;
                else if (room) behind = original.get(id == 103 ? 288 + (u & 15) : 272 + (u & 15), 128 + (v & 15));
                else if (!behind || mode == wood || mode == solid)
                    behind = original.get(x - 1, v);
                if (id == 21) behind = v >= 350 ? 0xff8be69c : 0u;
                if (id == 1 && x == 272 && y == 478) behind = 0xff83f6bdu;
                if (id == 2 && (x == 274 || x == 460)) behind = original.get(x - 1, v);
                if (id == 2 && x == 80 && isMap2Cobble(original.get(u, v))) behind = original.get(u, v);
                ground.put(u, v, behind);
            }
            scenery.push_back(std::move(s));
            if (mode != backWall) pendingShadows.push_back({(x + end) / 2 + 3, foot - 2, w / 2 + 6, mode == solid ? 6 : 10, 56});
        };

        if (room) {
            // One seamless texel grid: the cartridge art as it is.
        } else if (id == 21) {
            lift(211, 265, 349, 450, 355, .54f, wood);
            lift(130, 401, 190, 431, 411, .3f, wood);
            lift(146, 496, 222, 512, 500, .5f, wood);
            scenery.back().penRail = true;
            lift(354, 480, 430, 496, 484, .5f, wood);
            scenery.back().penRail = true;
            lift(321, 433, 336, 449, 434, .8f);
            lift(193, 416, 207, 432, 417, .8f);
            pendingShadows.push_back({273, 424, 84, 20, 56});

            // Clear flat teal valley void & sketchy black squiggles below the plateau rim so
            // ridge::valley(light) shows a lush misty forested gorge & shimmering mountain lake!
            for (int y = 0; y < ground.h; ++y) {
                for (int x = 0; x < ground.w; ++x) {
                    const Color c = original.get(x, y);
                    if ((y < 320 && (x < 704 || (c&255) > ((c>>16)&255))) || isMap21TealVoid(c)) {
                        ground.put(x, y, 0u);
                    } else if (c == 0xff313131u) {
                        // Erase dark floating squiggle outlines embedded inside the teal valley void.
                        int tealN = 0;
                        for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx) {
                            if (dx == 0 && dy == 0) continue;
                            if (isMap21TealVoid(original.get(x + dx, y + dy))) ++tealN;
                        }
                        bool nearLand = false;
                        for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
                            Color nb = original.get(x + dx, y + dy);
                            if (nb && nb != 0xff313131u && !isMap21TealVoid(nb)) nearLand = true;
                        }
                        if (tealN >= 6 && !nearLand) {
                            ground.put(x, y, 0u);
                        }
                    }
                }
            }
            // Lift stray clipped bottom cabin-back row teal pixels cleanly above horizon.
            for (int y = 0; y < 326; ++y) for (int x = 0; x < ground.w; ++x) {
                if (ground.get(x, y) == 0xff313131u && !original.get(x, y + 1)) ground.put(x, y, 0u);
            }

            // Cacti straddle both layers; lift stem, ribs, spines, and arms together.
            auto cactus = [&](int x, int foot, bool occluded) {
                Surface s{x - 16, foot - 32, foot, foot - 24, 1, Image(32, 32), false, occluded};
                for (int j = 0; j < 32; j++) for (int i = 0; i < 32; i++) {
                    auto c = original.get((occluded ? 464 : x) - 16 + i, (occluded ? 734 : foot) - 32 + j);
                    if (c != 0xff6a9452 && c != 0xff83c56a && c != 0xff396239 && c != 0xff313131) continue;
                    int u = x - 16 + i, v = foot - 32 + j;
                    s.art.put(i, j, c);
                    if (occluded && original.get(u, v) != c) continue;
                    ground.put(u, v, 0xffeeac62);
                }
                scenery.push_back(std::move(s));
                pendingShadows.push_back({x, foot - 2, 11, 4, 52});
            };
            cactus(304, 638, false); cactus(336, 654, false);
            cactus(464, 734, false); cactus(496, 718, true);
            // The same tree crosses two layers on three ledges. Take the
            // unobstructed copy so the central shrub stays on its own tile.
            for(auto [x,y] : {std::pair{560,448},{592,472},{656,424}}){
                Surface tree{x,y,y+48,y,1,Image(32,48)};
                for(int j=0;j<48;j++)for(int i=0;i<32;i++){
                    Color c=original.get(560+i,448+j);
                    if(c==0xffeeac62||original.get(x+i,y+j)!=c)continue;
                    tree.art.put(i,j,c);
                    ground.put(x+i,y+j,0xffeeac62);
                }
                scenery.push_back(std::move(tree));
                pendingShadows.push_back({x+17,y+46,15,6,66});
            }
            for (int j = 0; j < 80; j++) {
                int u = 496;
                while (u < 544 && !field.front.get(u, 662 + j)) ++u;
                cliffEdge[j] = u;
            }
            for (int j = 0; j < field.rows; j++) for (int i = 0; i < field.columns; i++) {
                unsigned tile = field.tiles[j * field.columns + i];
                bool flowers = tile == 642 || tile == 643 || tile == 650 || tile == 651 || (tile >= 656 && tile <= 659);
                bool stone = tile == 95 || tile == 396 || tile == 397;
                bool bush = tile == 320 || tile == 321 || tile == 332;
                if (!flowers && !stone && !bush) continue;
                int x = i * 16, y = j * 16;
                Surface s{x, y, y + 16, y, 1, Image(16, 16)};
                s.foliage = bush;
                s.noShadow = flowers;
                for (int v = 0; v < 16; v++) for (int u = 0; u < 16; u++) {
                    Color c = original.get(x + u, y + v);
                    if (flowers ? c == 0xff8be69c : (c == 0xffeeac62 || c == 0xffc58341 || c == 0xff94624a)) continue;
                    if (!flowers && u < 2 && (tile == 321 || tile == 397)) continue;
                    s.art.put(u, v, c);
                    ground.put(x + u, y + v, flowers ? 0xff8be69c : 0xffeeac62);
                }
                if (!flowers) pendingShadows.push_back({x + 9, y + 14, 9, 4, 48});
                scenery.push_back(std::move(s));
            }
            relief.build(original,field.front);
        } else if (const auto* spots = props::find(id)) {
            props::raise(*this, field, *spots);
            if (id == 14) {
            // Keep the top-right gap between the sandstone ledges open to the valley.
            for(int x=320;x<ground.w;x++)for(int y=0;y<320;y++){
                auto& c=ground.pixel[y*ground.w+x];
                if(c==0xffeeac62||ridge::Relief::stone(c)||c==0xffc58341)break;
                if((c&255)>((c>>16)&255)||c==0xff313131)c=0;
            }
            relief.clearing(ground);
            }
        } else {
            autostage::populate(*this, field);
        }

        std::stable_sort(scenery.begin(), scenery.end(), [](const Surface& a, const Surface& b) {
            return a.foot < b.foot;
        });

        // The ground keeps the cartridge's colors: light and shadow come later.
        // Outdoor scenes use Scene::drawField()'s directional silhouette castShadow pass
        // exclusively so props never stack baked ovals beneath cast shadows.
        (void)pendingShadows;
        if (!room && (relief.w || props::find(id))) garden = plants::raise(*this, [&](Color c) { return atmosphere::grade(c, light); });
        for (auto& c : ground.pixel) if (c) c = atmosphere::grade(c, light);

        std::vector<uint8_t> lifted(original.pixel.size());
        for (const auto& s : scenery) for (int j = 0; j < s.art.h; j++) for (int i = 0; i < s.art.w; i++) {
            const int x = s.left + i, y = s.top + j;
            if (s.art.pixel[size_t(j) * s.art.w + i] && unsigned(x) < unsigned(original.w) && unsigned(y) < unsigned(original.h))
                lifted[size_t(y) * original.w + x] = 1;
        }
        if (!room && !relief.w && !illustrated) dimVoid();
        heights = terrain3d::build(original, ground, field.attr, lifted, room);
        shade.clear();
        if (room) shade = roomshade::light(original, field.attr, heights.solid);
        contact.clear();
        if (!room) contact = props::contact(*this), plants::settle(garden, contact, original.w, original.h);
        int spare = 0, trodden = 0;
        for (int r = 0; r < field.rows; r++) for (int c = 0; c < field.columns; c++) {
            const unsigned a = field.attr[size_t(r) * field.columns + c];
            if (heights.solid[size_t(r * 16 + 8) * original.w + c * 16 + 8] != 2) continue;
            ++spare; trodden += !((a | a >> 16) & 1);
        }
        outside = room && trodden * 25 < spare;
        // What the game shows where the map has nothing: usually a flat dark.
        std::unordered_map<Color, int> filler;
        int most = 0;
        empty = 0xff000000u | palette[0];
        for (size_t i = 0; i < original.pixel.size(); i++)
            if (heights.solid[i] == 2 && ++filler[original.pixel[i]] > most) {
                most = filler[original.pixel[i]];
                empty = 0xff000000u | (original.pixel[i] ? original.pixel[i] : palette[0]);
            }
        if (room) rooms3d::build(*this, field);
        surfaces = ground::survey(ground, original, heights.solid, room);
        if (room) for (size_t i = 0; i < look.water.size(); i++) {
            if (look.water[i]) surfaces[4 * i] = ground::Water;
            else if (surfaces[4 * i] == ground::Water) surfaces[4 * i] = ground::Stone;
        }
        // The floors of caves have no boards.
        if (room && look.cave) for (size_t i = 0; i < surfaces.size(); i += 4)
            if (surfaces[i] == ground::Soil || surfaces[i] == ground::Wood) {
                surfaces[i] = ground::Soil; surfaces[i + 2] = 0; surfaces[i + 3] &= uint8_t(~2);
            }
        beyond = horizon::baked(id);
        // The highlands were measured by hand.
        if (relief.w) {
            // A third of the height: enough to feel the ledges, too little to tear them.
            for (size_t i = 0; i < heights.up.size(); i++) heights.up[i] = .35f * relief.elevation[i];
            terrain3d::soften(heights);
        }

        cliffs = {};
        if (!room) cliffs = cliffs::build(original, lifted, field.attr, heights, relief.w != 0);
        // Under the sea light comes from all sides: no reef shades another.
        if (id >= 326 && id <= 331) for (size_t i = 3; i < cliffs.map.size(); i += 4) cliffs.map[i] = 0, cliffs.past[i / 4] = 0;

        for (auto& s : scenery) {
            if (s.stamp < 0) {
                tidy(s.art);
                const auto mat = assets3d::classify(s.art, id, room);
                if (mat == assets3d::Material::Foliage || mat == assets3d::Material::Conifer) s.foliage = true;
            } else s.foliage = s.kind == 1;
            if (light) for (auto& c : s.art.pixel) if (c) c = atmosphere::grade(c, light);
        }
        if (field.baseTones.w) partTones(field);
    }
    // Everything is found and cut out by the map's own colors. Only then does each entry of the palette
    // get the color that is its alone.
    void partTones(const FieldData& field) {
        tones = field.tones;
        near_.build(tones, usage);
        std::unordered_map<Color, Color> truth;       // unique to the color it stands for
        std::unordered_map<Color, int> shared;
        for (int i = 1; i < 256; i++) if (i % 16 && usage[i] && palette[i]) truth[tones[i]] = palette[i];
        for (auto [t, c] : truth) ++shared[c];
        const auto own = [&](const Image& from, int x, int y, Color c) {
            x -= margin;
            if (unsigned(x) >= unsigned(from.w) || unsigned(y) >= unsigned(from.h)) return Color(0);
            const Color t = from.pixel[size_t(y) * from.w + x];
            const auto it = t ? truth.find(t) : truth.end();
            return it != truth.end() && it->second == c ? t : Color(0);
        };
        const auto seen = [&](int x, int y, Color c) {
            const Color t = own(field.frontTones, x, y, c);
            return t ? t : own(field.baseTones, x, y, c);
        };
        const auto part = [&](Image& art, int left, int top) {
            // What the map does not show there goes with its like nearby.
            std::unordered_map<Color, Color> like;
            std::vector<uint32_t> open;
            for (int y = 0; y < art.h; y++) for (int x = 0; x < art.w; x++) {
                Color& c = art.pixel[size_t(y) * art.w + x];
                if (!c) continue;
                const auto n = shared.find(c);
                if (n == shared.end() || n->second < 2) continue;
                if (const Color t = seen(left + x, top + y, c)) like[c] = t, c = t;
                else if (const auto it = like.find(c); it != like.end()) c = it->second;
                else open.push_back(uint32_t(size_t(y) * art.w + x));
            }
            for (uint32_t i : open) if (const auto it = like.find(art.pixel[i]); it != like.end()) art.pixel[i] = it->second;
        };
        part(original, 0, 0);
        part(ground, 0, 0);
        for (auto& s : scenery) part(s.art, s.left, s.top);
        // Flowers and stones keep their pictures on a sheet of their own.
        for (const auto& p : garden.all) if (p.kind == plants::Flower || p.kind == plants::Still) {
            Image one(p.w, p.h);
            for (int y = 0; y < p.h; y++) for (int x = 0; x < p.w; x++) one.put(x, y, garden.atlas.get(p.u + x, p.v + y));
            part(one, int(p.x), p.foot - p.h);
            for (int y = 0; y < p.h; y++) for (int x = 0; x < p.w; x++) garden.atlas.put(p.u + x, p.v + y, one.get(x, y));
        }
    }
};
