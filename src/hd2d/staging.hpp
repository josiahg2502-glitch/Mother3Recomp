#pragma once
// Scenes set by hand: how warm the light falls, how deep the shade is, how low the sun stands and
// where the camera looks. The light itself always comes from the upper left.
namespace staging {
struct Set {
    float warm=0;   // -1 cold, 1 golden
    float deep=0;   // how much darker the shade is
    float low=0;    // 1 the long shadows of a late sun
    float glow=0;   // how much more the lights bloom
    float full=0;   // stronger or, below 0, paler colors
    float up=0;     // the camera looks this much farther ahead, in pixels of the art
    bool operator==(const Set&)const=default;
};
struct Key {int from,to;Set set;};
// What the story lingers on.
inline constexpr Key kKeys[]={
    {14,14,{.45f,.15f,.55f,.15f,.03f}},{21,21,{.45f,.15f,.55f,.15f,.03f}},         // the highlands on the first morning
    {103,103,{.45f,.50f,0,.45f,.03f}},{141,141,{.45f,.50f,0,.45f,.03f}},           // Alec's cabin
    {101,101,{.35f,.50f,0,.45f,.02f}},                                                // Flint's house
    {81,83,{.35f,.35f,0,.55f,0}},{86,86,{.35f,.35f,0,.55f,0}},{88,89,{.35f,.35f,0,.55f,0}},   // the burning woods
    {130,130,{-.15f,.65f,0,.45f,0}},{170,170,{-.45f,.90f,0,.45f,-.10f}},       // the church, then and later
    {632,632,{-.40f,.95f,0,.70f,.03f}},{644,644,{-.40f,.75f,0,.60f,0}},               // the ghosts' feast, the ballroom
    {78,78,{-.10f,.20f,.25f,.50f,.05f}},{95,95,{.20f,.20f,.35f,.35f,.03f}},{98,98,{.25f,.20f,.35f,.35f,.02f}},   // the Magypsies
    {304,304,{0,.90f,0,.90f,.06f}},{455,455,{0,.90f,0,.70f,0}},                    // Club Titiboo, the theater
    {79,79,{-.45f,.20f,.35f,.15f,-.03f}},{187,189,{-.45f,.20f,.35f,.15f,-.03f}},   // the snowy mountain
    {180,180,{.10f,.15f,.20f,.55f,.10f}},                                          // the island through a mushroom's eyes
    {185,185,{.40f,.70f,0,.90f,.04f}},                                             // Fire Mountain
    {99,99,{.35f,.85f,0,.70f,.03f}},                                                  // the temple of Chupichupyoi
    {254,254,{-.10f,.15f,0,.45f,.08f}},{256,256,{-.10f,.15f,0,.45f,.08f}},         // New Pork City
    {706,708,{-.30f,.70f,0,.90f,.05f,12}},{802,802,{-.30f,.70f,0,.90f,.05f,12}},{810,810,{-.30f,.75f,0,.95f,.05f,12}},   // the way to the last Needle
};
// Where fog lies low over the ground, told by eye: by day and by night.
struct Mist {int from,to;float day,night;};
inline constexpr Mist kMist[]={
    {9,9,.22f,.55f},{221,221,.22f,.55f},                                          // the graveyard
    {10,10,.10f,.42f},{211,212,.10f,.42f},{222,222,.10f,.42f},                      // before Osohe Castle
    {12,12,.38f,.38f},{17,17,.16f,.42f},{71,71,.16f,.42f},{73,76,.16f,.42f},{86,86,.16f,.42f},{88,89,.16f,.42f},   // the Sunshine Forest
    {51,53,.40f,.40f},{55,56,.32f,.32f},{251,251,.36f,.36f},                       // the dark woods around the laboratory
    {95,95,.24f,.36f},{190,191,.24f,.36f},{248,250,.24f,.46f},
};
inline Mist mist(int id){for(const auto& m:kMist)if(id>=m.from&&id<=m.to)return m;return {};}
// Cloth that hangs outdoors: the place it stirs in, how wide one piece is, and how far its lower edge
// moves, in texels. A flag on a pole waves up and down instead.
struct Cloth {int id;float x0,y0,x1,y1,piece,reach;bool flag;};
inline constexpr Cloth kCloth[]={
    {2,88,609,120,622,8,1,false},{80,88,609,120,622,8,1,false},{210,88,609,120,622,8,1,false},          // the washing line
    {10,313,198,328,224,15,1.5f,false},{10,441,198,456,224,15,1.5f,false},{183,313,198,328,224,15,1.5f,false},{183,441,198,456,224,15,1.5f,false},
    {211,313,198,328,224,15,1.5f,false},{211,441,198,456,224,15,1.5f,false},{212,313,198,328,224,15,1.5f,false},{212,441,198,456,224,15,1.5f,false},
    {222,313,198,328,224,15,1.5f,false},{222,441,198,456,224,15,1.5f,false},                             // Osohe's banners
    {254,150,157,168,184,18,1,false},{262,348,107,357,117,9,1,true},                                    // New Pork City
};
inline constexpr bool snowy(int id){return id==79||(id>=187&&id<=189);}
// Tazmily and the land around it: first golden, later neat and electric, at last left behind.
inline constexpr bool tazmily(int id){return (id>=1&&id<=6)||id==8||id==9||id==11||(id>=30&&id<=36);}
inline constexpr Set kTimes[9]={
    {.30f,.05f,.25f,.10f,.03f},{.30f,.05f,.25f,.10f,.03f},{.22f,.05f,.18f,.08f,.02f},{.10f,.08f,.10f,.05f,0},
    {-.12f,.05f,0,.10f,-.05f},{-.16f,.08f,0,.12f,-.06f},{.35f,.10f,.60f,.10f,-.04f},
    {-.34f,.18f,.45f,.05f,-.16f},{-.45f,.28f,.70f,0,-.24f},
};
inline Set of(int id,int chapter,bool keys,bool times){
    if(keys)for(const auto& k:kKeys)if(id>=k.from&&id<=k.to)return k.set;
    if(times&&tazmily(id)&&chapter>=0&&chapter<9)return kTimes[chapter];
    return {};
}
}  // namespace staging
