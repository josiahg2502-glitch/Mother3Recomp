#pragma once
// HD view of a field in the game's own pixels: the map as one softly raised
// surface, whole props and flat characters standing on it, a shadow-mapped sun,
// lamps and a little bloom. Runs in its own hidden OpenGL 3.3 context and reads the
// finished picture back into Scene::frame. Any failure leaves the CPU view on.
#include "look.hpp"
#include "scene.hpp"
#include "horizon.hpp"
#include "detail_cliffs.hpp"
#include "detail_things.hpp"
#include "form32.hpp"
#include "detail_ground.hpp"
#include <SDL.h>
#include <SDL_opengl.h>
#include <SDL_opengl_glext.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <cassert>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gpu3d {

#define M3_GL(X) \
    X(PFNGLGENBUFFERSPROC,GenBuffers) X(PFNGLBINDBUFFERPROC,BindBuffer) X(PFNGLBUFFERDATAPROC,BufferData) \
    X(PFNGLMAPBUFFERRANGEPROC,MapBufferRange) X(PFNGLUNMAPBUFFERPROC,UnmapBuffer) \
    X(PFNGLCREATESHADERPROC,CreateShader) X(PFNGLSHADERSOURCEPROC,ShaderSource) X(PFNGLCOMPILESHADERPROC,CompileShader) \
    X(PFNGLGETSHADERIVPROC,GetShaderiv) X(PFNGLGETSHADERINFOLOGPROC,GetShaderInfoLog) X(PFNGLCREATEPROGRAMPROC,CreateProgram) \
    X(PFNGLATTACHSHADERPROC,AttachShader) X(PFNGLLINKPROGRAMPROC,LinkProgram) X(PFNGLGETPROGRAMIVPROC,GetProgramiv) \
    X(PFNGLGETPROGRAMINFOLOGPROC,GetProgramInfoLog) X(PFNGLUSEPROGRAMPROC,UseProgram) X(PFNGLGETUNIFORMLOCATIONPROC,GetUniformLocation) \
    X(PFNGLUNIFORM1IPROC,Uniform1i) X(PFNGLUNIFORM1FPROC,Uniform1f) X(PFNGLUNIFORM2FPROC,Uniform2f) X(PFNGLUNIFORM3FPROC,Uniform3f) \
    X(PFNGLUNIFORM4FPROC,Uniform4f) X(PFNGLUNIFORM4IPROC,Uniform4i) X(PFNGLUNIFORM2IPROC,Uniform2i) X(PFNGLUNIFORM4FVPROC,Uniform4fv) X(PFNGLUNIFORMMATRIX4FVPROC,UniformMatrix4fv) \
    X(PFNGLGENVERTEXARRAYSPROC,GenVertexArrays) X(PFNGLBINDVERTEXARRAYPROC,BindVertexArray) X(PFNGLGENFRAMEBUFFERSPROC,GenFramebuffers) \
    X(PFNGLBINDFRAMEBUFFERPROC,BindFramebuffer) X(PFNGLFRAMEBUFFERTEXTURE2DPROC,FramebufferTexture2D) X(PFNGLCHECKFRAMEBUFFERSTATUSPROC,CheckFramebufferStatus) \
    X(PFNGLGENRENDERBUFFERSPROC,GenRenderbuffers) X(PFNGLBINDRENDERBUFFERPROC,BindRenderbuffer) X(PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC,RenderbufferStorageMultisample) \
    X(PFNGLFRAMEBUFFERRENDERBUFFERPROC,FramebufferRenderbuffer) X(PFNGLBLITFRAMEBUFFERPROC,BlitFramebuffer) X(PFNGLACTIVETEXTUREPROC,ActiveTextureUnit) \
    X(PFNGLGENERATEMIPMAPPROC,GenerateMipmap) X(PFNGLDRAWARRAYSINSTANCEDPROC,DrawInstanced) \
    X(PFNGLGENSAMPLERSPROC,GenSamplers) X(PFNGLBINDSAMPLERPROC,BindSampler) X(PFNGLSAMPLERPARAMETERIPROC,SamplerParameteri) X(PFNGLTEXIMAGE3DPROC,TexImage3D)

inline const char* const kCommon=R"(#version 330 core
uniform mat4 uView; uniform mat4 uSun; uniform vec3 uTarget; uniform vec2 uStretch;
uniform float uTrue; uniform float uEase;   // look.hpp: the game's own colors, and how strong light and shade are
)";
inline const char* const kVertex=R"(
uniform sampler2D uShape; uniform ivec4 uRect; uniform vec4 uOrigin; uniform float uGround; uniform int uMirror; uniform vec3 uEye; uniform float uPull; uniform float uLay; uniform float uTall; uniform vec2 uFlip;   // on, and the height of the ground: everything hangs head down below it, as the water shows it
// Things: height, eave, pitch and width of the picture. In the shadow pass a slab
// (depth, steps, how much its far corners are rounded) gives buildings a body, and uTurn faces slim things to the sun.
uniform vec4 uFold; uniform vec3 uSlab; uniform vec2 uTurn; uniform float uTime;
out vec3 vWorld; out vec2 vUV;
int fold(int v,int n){ if(uMirror==0) return clamp(v,0,n-1); v=(v+64*n)%(2*n); return v<n?v:2*n-1-v; }
vec2 texel(ivec2 p){ ivec2 s=textureSize(uShape,0); return texelFetch(uShape,ivec2(fold(p.x,s.x),fold(p.y,s.y)),0).rg; }
const ivec2 corner[6]=ivec2[6](ivec2(0,0),ivec2(0,1),ivec2(1,0),ivec2(1,0),ivec2(0,1),ivec2(1,1));
void main(){
    vTurf=0.; vSoil=vec4(0);
    if(uFirst>=0){
        vec3 w; grow(corner[gl_VertexID],uFirst+gl_InstanceID,uTime,w,vUV); vWorld=w;
        vec3 v=(w-uTarget)*vec3(1,uStretch.x,uStretch.y); gl_Position=uView*vec4(v,1);
        if(uPull>0.){ vec4 near=uView*vec4(v+normalize(uEye-v)*uPull,1); gl_Position.z=near.z/near.w*gl_Position.w; }
        return;
    }
    if(uFold.x>0.){
        ivec2 c=corner[gl_VertexID%6]; float y=gl_VertexID<6?(c.y==0?uFold.y:uFold.x):(c.y==0?0.:uFold.y);
        float x=float(c.x)*uFold.w, up=uFold.x-y-max(0.,uFold.y-y)*(1.-uFold.z), back=uFold.x-y-up;
        vec3 w=uOrigin.xyz+vec3(x,up,-back);
        if(uTall>0.) w.y=uOrigin.y+up*uTall;
        if(uTurn.x!=0.) w=uOrigin.xyz+vec3(uFold.w*.5,uTall>0.?up*uTall:up,0)+(x-uFold.w*.5)*vec3(uTurn.x,0,uTurn.y);
        if(uSlab.y>1.){
            float d=float(gl_InstanceID)/(uSlab.y-1.); w.z-=uSlab.x*d;
            w.x+=(.5-float(c.x))*2.*min(uFold.w*.4,uSlab.z*(1.-sqrt(1.-d*d)));
        }
        vWorld=w; vUV=vec2(x,y); if(uFlip.x>.5) w.y=2.*uFlip.y-w.y;
        vec3 v=(w-uTarget)*vec3(1,uStretch.x,uStretch.y); gl_Position=uView*vec4(v,1);
        // Indoors furniture stays where it is painted, but is as near as if it stood.
        if(uLay>.5){ vec4 stood=uView*vec4(v+normalize(uEye-v)*uPull,1); gl_Position=uView*vec4((uOrigin.xyz+vec3(x,0,y-uFold.x)-uTarget)*vec3(1,uStretch.x,uStretch.y),1); gl_Position.z=stood.z/stood.w*gl_Position.w; return; }
        if(uPull>0.){ vec4 near=uView*vec4(v+normalize(uEye-v)*uPull,1); gl_Position.z=near.z/near.w*gl_Position.w; }
        return;
    }
    int q=gl_VertexID/6; ivec2 p=uRect.xy+(ivec2(q%uRect.z,q/uRect.z)+corner[gl_VertexID%6])*uRect.w;
    vec2 s=.25*(texel(p)+texel(p-ivec2(1,0))+texel(p-ivec2(0,1))+texel(p-ivec2(1)));
    vec3 w=vec3(uOrigin.x+p.x, uOrigin.y+s.r, uOrigin.z+uGround*p.y+s.g);
    vWorld=w; vUV=vec2(p);
    if(uLay>.5) w=vec3(uOrigin.x+p.x,uOrigin.y,uOrigin.z+uGround*p.y);
    vec3 v=(w-uTarget)*vec3(1,uStretch.x,uStretch.y);
    gl_Position=uView*vec4(v,1);
    // The game already hid what stands behind something. Small errors in the
    // terrain's shape must not hide more of a character.
    if(uPull>0.){ vec4 near=uView*vec4(v+normalize(uEye-v)*uPull,1); gl_Position.z=near.z/near.w*gl_Position.w; }
}
)";
inline const char* const kFragment=R"(
in vec3 vWorld; in vec2 vUV; flat in float vTurf; flat in vec4 vSoil;   // blades of grass: the row of the ground they grow from
uniform sampler2D uArt; uniform vec2 uSizeOf;
// Hard fine pixels at any size: colors mix only within the one screen pixel a seam crosses.
vec4 paint(vec2 uv){ vec2 n=vec2(textureSize(uArt,0)),t=uv/uSizeOf*n,w=clamp(fwidth(t),1e-4,1.),seam=floor(t+.5),x=dFdx(t)/n,y=dFdy(t)/n;
    return textureGrad(uArt,(seam+clamp((t-seam)/w,-.5,.5))/n,x,y); }
// The same paint a little aside; the jump from one row to the next must not blur it.
vec4 paint(vec2 uv,vec2 by){ vec2 n=vec2(textureSize(uArt,0)),t=uv/uSizeOf*n,w=clamp(fwidth(t),1e-4,1.),x=dFdx(t)/n,y=dFdy(t)/n; t+=by/uSizeOf*n; vec2 seam=floor(t+.5);
    return textureGrad(uArt,(seam+clamp((t-seam)/w,-.5,.5))/n,x,y); }
vec2 aside=vec2(0);   // how far the wind has moved this spot
uniform int uCloths; uniform vec4 uCloth[4]; uniform vec4 uHang[4];   // where cloth hangs; the width of a piece, how far it moves, and whether it is a flag
vec2 stir(vec2 at,float time){
    for(int i=0;i<uCloths;i++){
        vec4 k=uCloth[i]; if(any(lessThan(at,k.xy))||any(greaterThanEqual(at,k.zw))) continue;
        float piece=floor((at.x-k.x)/uHang[i].x), wind=.55+.45*sin(time*.6+k.x*.02+piece*.5);
        if(uHang[i].z>.5){ float far=(floor(at.x)-k.x+.5)/(k.z-k.x); return vec2(0,floor((sin(time*5.-far*4.)*far*uHang[i].y*wind)*2.+.5)*.5); }
        float down=(floor(at.y)-k.y+.5)/(k.w-k.y);
        return vec2(-floor((sin(time*1.9+piece*1.3-down*2.6)*.5+.5)*smoothstep(.1,1.,down)*uHang[i].y*wind*2.+.5)*.5,0);
    }
    return vec2(0);
}
uniform float uDeep; uniform vec3 uMood; uniform sampler2DShadow uShade; uniform sampler2D uDepth; uniform sampler2D uSky; uniform vec3 uL; uniform float uClear; uniform float uCloud; uniform vec3 uAmbient;
uniform sampler3D uTone; uniform float uToned; uniform float uFlat; uniform float uPale; uniform float uBold; uniform float uForm; uniform float uFormed; uniform sampler2D uForms; uniform float uLevel; uniform float uKind; uniform int uLamps; uniform vec4 uLampAt[64]; uniform vec4 uLampColor[64]; uniform float uTime;
uniform sampler2D uAo; uniform sampler2D uRoomLight; uniform float uDay; uniform float uRoom; uniform float uMelt; uniform vec4 uSpot; uniform float uDepthOnly; uniform float uClay; uniform float uWater; uniform vec3 uSunColor; uniform float uGray; uniform float uPanes; uniform float uAloft; uniform sampler2D uClouds; uniform vec3 uAdrift; uniform vec4 uOnly;
layout(location=0) out vec4 oColor;
float noise(vec2 p){ vec2 i=floor(p),f=fract(p); f=f*f*(3.-2.*f); vec2 e=vec2(0,1);
    #define H(q) fract(sin(dot(q,vec2(12.9898,78.233)))*43758.5453)
    return mix(mix(H(i+e.xx),H(i+e.yx),f.x),mix(H(i+e.xy),H(i+e.yy),f.x),f.y); }
// Whether the sun arrives, asked at the middle of a pixel of the art: shadows are pixel art too.
float sunlight(vec3 world){
    vec3 q=(uSun*vec4((world-uTarget)*vec3(1,uStretch.x,uStretch.y),1)).xyz*.5+.5;
    if(any(lessThan(q,vec3(0)))||any(greaterThan(q,vec3(1)))) return 1.;
    float lit=0.; for(int i=0;i<4;i++) lit+=texture(uShade,vec3(q.xy+(vec2(i&1,i>>1)-.5)*.0006,q.z-.0012));
    return step(2.,lit);
}
// The same for the ground. A lone crumb of light or shade at a ragged edge goes with its neighbors.
float groundlight(vec3 world){
    float lit=sunlight(world),same=0.;
    for(int i=0;i<4;i++){
        vec3 at=world+vec3(i<2?float(i*2-1):0.,0,i<2?0.:float(i*2-5));
        vec3 q=(uSun*vec4((at-uTarget)*vec3(1,uStretch.x,uStretch.y),1)).xyz*.5+.5;
        same+=step(.5,any(lessThan(q,vec3(0)))||any(greaterThan(q,vec3(1)))?1.:texture(uShade,vec3(q.xy,q.z-.0012)));
    }
    return same<1.5?0.:same>2.5?1.:lit;
}
// Whose shadow this is may stand on ground far below, where the paint shows a rock face in between: no shade falls upward.
uniform sampler2D uTiers; uniform sampler2D uWho; uniform float uTier; uniform float uTiered;
bool fromBelow(vec3 world,float own){
    if(uTiered<.5||own<.5) return false;
    vec2 at=(uSun*vec4((world-uTarget)*vec3(1,uStretch.x,uStretch.y),1)).xy*.5+.5; bool below=false;
    for(int i=0;i<9;i++){
        float who=texture(uWho,at+vec2(i%3-1,i/3-1)*.0007).r*255.;
        if(who>.5){ if(own-who<7.5) return false; below=true; }
    }
    return below;
}
uniform usampler2D uNear; uniform vec2 uNearAt; uniform sampler2D uPool; uniform vec4 uPooled; uniform vec2 uFlip; uniform int uRingCount; uniform vec4 uRings[24];   // the upside-down picture, its share, the size of a texel in it and of a pixel; rings: place, age, and half the width of who made it plus the strength, below 1
uniform float uDamp; uniform float uFog; uniform vec3 uFogTone;   // how wet the ground still is; low fog
uniform float uWet; uniform int uFeetCount; uniform vec4 uFeet[48];   // where characters stand, and the size of the shade below them
float underfoot(vec2 t){ for(int i=0;i<uFeetCount;i++){ vec2 d=(t-uFeet[i].xy)/uFeet[i].zw; if(dot(d,d)<=1.) return 0.; } return 1.; }
float hash(vec2 p){ return fract(sin(dot(p,vec2(12.9898,78.233)))*43758.5453); }
// Fog drifts over the ground in slow banks and hardly reaches above a waist.
vec3 mist(vec3 o,vec2 at,float up){
    if(uFog<=0.||uFlip.x>.5) return o;
    float n=noise((at+vec2(uTime*5.,uTime*.8))/vec2(120,46))*.62+noise((at+vec2(uTime*8.5,-uTime*1.1))/vec2(47,21))*.38;
    return mix(o,uFogTone*uLevel*uLevel,uFog*smoothstep(.30,.78,n)*exp(-max(up,0.)/17.));
}
// How deep a hollow of the ground is. In the deepest ones the rain stays.
float hollow(vec2 g){ vec2 q=g*vec2(.029,.066); return noise(mat2(.8,.6,-.6,.8)*q+vec2(3.7,9.1))*.60+noise(mat2(.3,.95,-.95,.3)*q*2.3+5.3)*.28+noise(mat2(.6,-.8,.8,.6)*q*5.1+1.7)*.12; }
// How clearly the water shows what is this high above it.
float depthOf(){ return 1.-.80*smoothstep(0.,85.,vWorld.y-uFlip.y); }
vec3 hourly(vec3 c){ return texture(uTone,clamp(c,0.,1.)*(31./32.)+.5/32.).rgb; }
// The paint at one place in the colors of the hour. On a seam each side is asked for on its own:
// half green, half ink is no color of the map, and the table would take it for another's.
vec3 hourAt(vec2 uv,vec3 blend){
    vec2 n=vec2(textureSize(uArt,0)),t=uv/uSizeOf*n,wide=fwidth(t),w=clamp(wide,1e-4,1.); t+=aside/uSizeOf*n; vec2 seam=floor(t+.5);
    if(max(wide.x,wide.y)>1.5) return hourly(blend);
    vec2 q=seam+clamp((t-seam)/w,-.5,.5)-.5; ivec2 i=ivec2(floor(q)); vec2 f=q-floor(q); vec3 sum=vec3(0); float all=0.;
    for(int k=0;k<4;k++){
        ivec2 o=ivec2(k&1,k>>1); float part=(o.x==1?f.x:1.-f.x)*(o.y==1?f.y:1.-f.y); if(part<.004) continue;
        vec4 s=texelFetch(uArt,clamp(i+o,ivec2(0),ivec2(n)-1),0); if(s.a<.5) continue;
        sum+=part*hourly(s.rgb/s.a); all+=part;
    }
    return all>0.?sum/all:hourly(blend);
}
)";
inline const char* const kFragmentMain=R"(
void main(){
    // Another room on the same map stays out of the picture.
    if(uOnly.z>uOnly.x){ vec2 q=uKind<.5?vUV:vWorld.xz; if(any(lessThan(q,uOnly.xy))||any(greaterThan(q,uOnly.zw))) discard; }
    vec2 uv=vUV; if(uCloths>0&&uKind<1.5&&uDepthOnly<.5) aside=stir(uKind<.5?vUV:uSpot.xy+vec2(vUV.x,vUV.y-uSpot.z),uTime);
    vec4 raw=aside==vec2(0)?paint(uv):paint(uv,aside);
    bool water=uWater>.5&&texture(uAo,vUV/uSizeOf).g>.5;
    // The waves move the water only: what stands at its edge keeps its outline.
    if(water&&uTrue<.5){
        float calm=1.; for(int k=0;k<8;k++){ float r=float(k)*.7854; calm=min(calm,texture(uAo,(vUV+1.4*vec2(cos(r),sin(r)))/uSizeOf).g); }
        uv+=smoothstep(.5,.95,calm)*.45*vec2(sin(uv.y*.55+uTime*1.7)+sin(uv.y*.21-uTime),sin(uv.x*.4+uTime*1.3));
    }
    vec4 c=water?paint(uv):raw;
    // The clouds of a layer that drifts by itself fill the gaps of the map.
    bool afloat=false;
    if(uAdrift.z>.5&&uKind<.5&&c.a<.99){ ivec2 n=textureSize(uClouds,0),at=ivec2(floor(vUV+uAdrift.xy)); vec4 s=texelFetch(uClouds,uAdrift.z>1.5?clamp(at,ivec2(0),n-1):(at+64*n)%n,0); afloat=c.a<.5; c+=(1.-c.a)*s; }
    float wide=max(length(dFdx(vUV)),length(dFdy(vUV)));
    float a=clamp((c.a-.5)/max(fwidth(c.a),1e-3)+.5,0.,1.);
    if(a<=.02) discard;
    if(uDepthOnly>.5){ if(c.a<.5) discard; oColor=vec4(uTier/255.); return; }
    vec3 base=c.rgb/max(c.a,1e-3);
    base=mix(base,vec3(.80,.76,.71),uClay);
    // Characters keep the game's exact colors; standing in the shade only dims
    // them a little. Alpha 2 tells the final pass.
    vec3 paint_=base;
    // Flowers and loose stones are on a sheet of their own, and no part of the thing drawn before them.
    if(uKind>.5&&uKind<1.5&&vTurf<=0.&&vSoil.a>-.5&&uRoom<.5) base=thingDetail(uArt,uv+aside,base,wide);
    vec3 off=vec3(uL.x*uClear,2.2+uL.y*uClear,uL.z*uClear+2.);
    if(uKind>1.5){
        // Someone walks into the shade as a whole, step by step, not cut by its edge.
        float lit=0.; for(int i=0;i<6;i++) lit+=sunlight(uOrigin.xyz+vec3(uFold.w*(.25+.5*float(i&1)),2.+float(i>>1)*6.,2.)); lit/=6.;
        if(lit<1.&&fromBelow(uOrigin.xyz+vec3(uFold.w*.5,2.,2.),uTier)) lit=1.;
        if(uFlip.x>.5){ if(a<.5) discard; a=.5*depthOf(); }
        vec3 own=base*base*mix(mix(vec3(.74,.77,.86),mix(vec3(1),vec3(.76,.79,.88),uEase),uTrue),vec3(1),max(uFlat,lit*thingSun()));
        oColor=vec4(mix(own,mist(own,uOrigin.xz+vec2(floor(vUV.x),0),floor(vWorld.y-uOrigin.y)),.45),a*2.); return;
    }
    vec3 dry=c.rgb/max(c.a,1e-3); dry*=dry; float gray=0.;
    // The game's live palette, asked for the plain paint: a mark on it must not pass for another color.
    if(uToned>.5){
        // Grass goes by its ground: the same green elsewhere may be a tree's, with a night of its own.
        if(vSoil.a>.5) paint_=vSoil.rgb;
        vec3 now=vSoil.a>.5||afloat?hourly(paint_):hourAt(uv,paint_), part=(base+.04)/(paint_+.04);
        float top=max(now.r,max(now.g,now.b));
        gray=uGray*(1.-smoothstep(.04,.14,(top-min(now.r,min(now.g,now.b)))/max(top,.02)));
        part=mix(part,vec3(dot(part,vec3(.3,.59,.11))),gray);
        // On ground of another hue only its lightness counts, and the ground's strongest color fades least.
        if(vSoil.a>.5){
            const vec3 weight=vec3(.3,.6,.1);
            vec3 hue=now/max(max(now.r,max(now.g,now.b)),.02);
            float turned=length(hue-paint_/max(max(paint_.r,max(paint_.g,paint_.b)),.02)), dim=(dot(base,weight)+.04)/(dot(paint_,weight)+.04);
            part=mix(part,mix(vec3(dim),vec3(1),.25+.35*hue*hue),smoothstep(.15,.5,turned));
        }
        // In a pale memory the blades hardly stand out from their ground, as in the game.
        vec3 blade=hourly(clamp(base,0.,1.));
        base=now*mix(part,vec3(1),uFlat*uFlat);    // plain white or gray shows no marks either
        if(vSoil.a>.5&&uPale>0.) base=mix(base,mix(now,blade,.35),min(1.,uPale*2.5));
        meadow=smoothstep(-.02,.06,paint_.g-paint_.r);
    }
    // Light and shade of the thing's own form, in the colors of the hour, as the characters have it.
    if(uKind>.5&&uKind<1.5&&vTurf<=0.&&vSoil.a>-.5&&uForm>0.){
        float t=0.,all=0.; for(int i=0;i<4;i++){ float q=texelFetch(uPatch,ivec2(clamp(uv+aside+(vec2(i&1,i>>1)-.5)*wide*.5,vec2(0),uFold.wx-1.)),0).a*255.; if(q>.5){ t+=(q-128.)/16.; all+=1.; } }
        if(all>0.) base=ramp32(base,t/all*uForm*(1.-uFlat));
    }
    if(uKind<.5&&uFormed>.5&&!water&&uForm>0.){
        float t=0.,all=0.; for(int i=0;i<4;i++){ vec2 at=(floor(uv+aside+(vec2(i&1,i>>1)-.5)*wide*.5)+.5)/uSizeOf; vec4 f=texture(uForms,at); float q=(uRoom>.5||at==clamp(at,0.,1.)?f.r:at.x==clamp(at.x,0.,1.)?f.b:f.g)*255.; if(q>.5){ t+=(q-128.)/16.; all+=1.; } }
        if(all>0.) base=ramp32(base,t/all*(uRoom>.5?1.:.6)*uForm*(1.-uFlat));
    }
    vec3 plain=base;
    // The original look: the cartridge's own pixels, and nothing laid over them. It also asks the least of a weak card.
    if(uTrue>.5&&uEase<=0.&&uFlip.x<.5){ oColor=vec4(plain*plain,a); return; }
    // The cartridge's own clouds are neither snow nor paving.
    bool cloud=afloat||(uAloft>.5&&uKind<.5&&min(c.r,min(c.g,c.b))>.76&&c.b>=c.r-.01);
    if(uKind<1.5&&(uRoom<.9||(water&&uKind<.5))&&!cloud) {
        vec3 was=base; base=uKind<.5?groundDetail(base,vUV,water):natural(base,true);
        if(uRoom>.5){ if(water) base=mix(was,base,.55); if(uKind<.5&&uMelt>.5) base=lava(base,vUV,uTime); }
    }
    float corner=uKind<.5&&uCliffs>.5?cliffs(base,vUV):1.;
    // After rain the ground is darker, and the lowest places hold water.
    float puddle=0., bank=0., rim_=0.;
    if(uKind<.5&&uDamp>0.&&!water&&!cloud&&vTurf<=0.&&(uCliffs<.5||texture(uCliff,(floor(vUV)+.5)/uSizeOf).r*255.<16.)){
        vec2 g=floor(vUV*2.)*.5; float line=mix(.62,.75,smoothstep(-.02,.06,c.g-c.r))+(1.-uDamp)*.25;
        puddle=step(line,hollow(g)); bank=puddle*(1.-step(line,hollow(g-vec2(0,1.)))); rim_=puddle*(1.-step(line,hollow(g+vec2(0,.5))));
        base*=mix(vec3(1),vec3(.90,.92,.95),min(1.,uDamp*1.6));
    }
    base=mix(plain,base,uLevel);                  // added blades and grains fade with the picture
    base*=base;                                   // roughly linear light
    // The art carries its own shading. Light only takes away: shadows, the shade
    // where something touches the ground, and slow clouds.
    vec2 mid=floor(vUV)+.5, to=vTurf>0.?vec2(0):mid-vUV;
    // The wide shade of a cliff stays light, or it would pass for more rock.
    vec3 asked=uKind<.5?vWorld+vec3(to.x,2.2,to.y):vWorld+vec3(to.x,-to.y,0)+off;
    float arrives=uKind<.5?groundlight(asked):sunlight(asked);
    if(arrives<1.&&fromBelow(asked,uKind<.5?texture(uTiers,mid/uSizeOf).r*255.:uTier)) arrives=1.;
    float lit=uKind<.5?arrives*mix(.42,1.,step(.5,cliffSun(mid,0.)))*underfoot(mid):arrives*thingSun();
    // Rock faces are shaded by the artist: a shadow falling down them would only streak.
    if(uKind<.5&&uCliffs>.5&&texture(uCliff,(floor(vUV)+.5)/uSizeOf).r*255.>96.) lit=underfoot(mid);
    // Indoors the light comes from everywhere: soft shade around things, and only feet have their own.
    if(uRoom>.5) lit=uKind<.5?underfoot(mid):1.;
    // Nothing on the ground throws a shadow at the sky, a cloud or the city far below.
    if(cloud||(uKind<.5&&abs(texture(uAo,mid/uSizeOf).g-100./255.)<.01)) lit=1.;
    if(uEase<=0.) lit=1.;
    float sky=uCloud>0.?smoothstep(.42,.72,noise((vWorld.xz+vec2(uTime*7.,uTime*2.5))/210.)*.65+noise((vWorld.xz+vec2(uTime*9.,0))/90.)*.35)*uCloud:0.;
    // Warm sun, cool shade, and light that lies unevenly over the land.
    float pool=uCloud>0.?.94+.10*(noise(vWorld.xz/190.+7.)*.65+noise(vWorld.xz/74.)*.35):1.;
    vec3 shadeOf=uAmbient*mix(vec3(1),vec3(.74,.80,.94),uBold), sunOf=uSunColor*mix(vec3(1),vec3(1.04,1.02,.99),uBold), nook=mix(vec3(.50,.54,.66),vec3(.30,.35,.50),uBold);
    if(uTrue>.5){ shadeOf=uAmbient; sunOf=uSunColor; nook=mix(vec3(1),vec3(.52,.56,.68),uEase); sky*=uEase; pool=mix(1.,pool,uEase); }
    vec3 light=mix(uKind<.5||vTurf>0.?shadeOf:mix(shadeOf,sunOf,.35),sunOf,lit)*(1.-sky)*pool;
    if(vTurf>0.) light*=mix(vec3(1),mix(nook,vec3(1),texture(uAo,vec2(vWorld.x,vTurf-3.)/vec2(textureSize(uAo,0))).r),.6);
    // Rain takes the sun's shadows, but not the dark right under somebody's soles.
    if(uKind<.5&&uWet>0.) light*=mix(vec3(1),vec3(.42,.45,.60),uWet*(1.-underfoot(mid)));
    light*=mix(mix(vec3(.26,.25,.34),vec3(1),uTrue*(1.-uEase)),vec3(1),corner);
    // The open sky lights the top of a tree, a stone or a rock face, and little of it reaches the foot.
    // A building's walls are flat: only their last bit above the ground lies in its own shade.
    if(uBold>0.&&uRoom<.5&&!cloud){
        float low=0.,high=0.;
        if(uKind>.5&&uKind<1.5&&vTurf<=0.&&vSoil.a>-.5&&uFold.x>=12.){
            vec2 at=(floor(vUV)+.5)/uFold.wx;
            if(uSort<1.5){ low=smoothstep(.30,1.,at.y+.22*(at.x-.5)); high=smoothstep(.45,0.,at.y+.5*(at.x-.5)); }
            else low=.45*smoothstep(9.,0.,uFold.x-floor(vUV.y)-.5);
        }else if(uKind<.5&&uCliffs>.5){
            vec4 rock=texture(uCliff,mid/uSizeOf);
            if(rock.r*255.>=96.){ float down=rock.g*63.75,up=rock.b*63.75,tall=down+up; if(tall>10.){ low=.8*smoothstep(.25,1.,down/tall); high=.6*smoothstep(.35,0.,down/tall); } }
        }
        light*=mix(mix(vec3(1),vec3(.62,.62,.74),low*uBold),vec3(1.10,1.08,1.03),high*uBold);
    }
    if(uKind<.5) light*=mix(nook,vec3(1),texture(uAo,mid/uSizeOf).r);
    if(uRoom>.5){
        // The floor's light falls on what stands there, a little less near its foot.
        vec2 m=uKind<.5?vUV:vec2(uSpot.x+vUV.x,uSpot.y);
        vec4 here=mix(texture(uRoomLight,m/vec2(textureSize(uRoomLight,0))),texture(uRoomLight,vec2(m.x,uKind<.5?m.y:uSpot.y-uSpot.z+vUV.y)/vec2(textureSize(uRoomLight,0))),.4);
        light=(here.rgb*(255./128.)+here.a*uDay*vec3(1.,.9,.6))*mix(mix(vec3(.69,.66,.75),vec3(.52,.49,.62),uBold),vec3(1),lit);
        if(uKind>.5) light*=mix(.80,1.,smoothstep(0.,11.,uSpot.z-vUV.y));
        light=pow(max(light,0.),vec3(1.+1.1*uDeep))*uMood*(1.-.22*uDeep);   // as the scene is set
        // The painted room is lit already: ours only leans on it, and never makes it darker as a whole.
        if(uTrue>.5) light=mix(vec3(1),light/max(.6,dot(uMood,vec3(.33))),uEase*.7);
    }
    float panes=0.; vec3 warm=vec3(0);
    // Pools of light end in whole pixels of the art, as shadows do.
    vec3 spot=vWorld+(uKind<.5?vec3(to.x,0,to.y):vec3(to.x,-to.y,0));
    // Which of them reach this place at all: a bit each.
    uvec2 near=uLamps>0?texelFetch(uNear,ivec2(clamp((spot.xz-uNearAt)/32.,vec2(0),vec2(63))),0).rg:uvec2(0u);
    for(int n=0;n<64&&(near.x|near.y)!=0u;n++){
        bool low=near.x!=0u; uint bit=low?near.x&(~near.x+1u):near.y&(~near.y+1u); if(low) near.x^=bit; else near.y^=bit;
        int i=(floatBitsToInt(float(bit))>>23)-(low?127:95);
        vec3 to=(uLampAt[i].xyz-spot)*vec3(1,uStretch.x,uStretch.y); float k=clamp(1.-length(to)/uLampAt[i].w,0.,1.);
        if(uLampColor[i].a<=0.){ light+=uLampColor[i].rgb*k*k*(uRoom>.5?.62+.6*uDeep:.4); if(uRoom<.5) warm+=uLampColor[i].rgb*k*k*.35; continue; }
        // A lit window: its panes shine, its bars stay. The color given is the panes' own.
        light+=vec3(1.8,1.35,.8)*uPanes*k*k*.22;
        // It falls out of the window onto the ground before the house.
        vec3 ahead=(uLampAt[i].xyz*vec3(1,0,1)+vec3(0,spot.y,15)-spot)*vec3(1,0,uStretch.y); float pool=clamp(1.-length(ahead)/46.,0.,1.);
        vec3 glow=vec3(1.,.60,.24)*(uKind<.5?pool*(1.6-.6*pool)*.42:k*k*.26);
        warm=max(warm,glow)+.25*min(warm,glow);
        vec3 off=abs(sqrt(dry)-sqrt(uLampColor[i].rgb));
        float slats=step(99.,uLampColor[i].a);   // thin glass between dark boards asks for a closer match
        if(uKind>.5&&all(lessThan(abs(to.xy/vec2(1,uStretch.x)),vec2(uLampColor[i].a-100.*slats)))&&abs(to.z)<9.) panes=max(panes,smoothstep(.16,.08,max(off.r,max(off.g,off.b))*(1.+1.6*slats)));
    }
    vec3 o=mix(base*light,vec3(1.25,.70,.24)*(.85+.3*fract(vUV.y*.09))*uLevel*uLevel,panes*uPanes);   // the level is that of the display, squared as base is
    // Lamplight brings out the colors of the day.
    o+=dry*warm*uPanes*uLevel*uLevel*(1.-.72*smoothstep(.15,.75,dot(dry,vec3(.3,.6,.1))));
    if(cloud) o*=vec3(.97,1.02,1.22);
    // Pale blue stone, ice and the shade on snow stay cool: a golden sun would turn them green.
    else if(uRoom<.5){
        float lead=plain.b-plain.r, cool=smoothstep(0.,.03,plain.b-plain.g)*smoothstep(.03,.10,lead)*(1.-smoothstep(.28,.42,lead));
        // So does the pale water of a hot spring, which has as much green in it as blue.
        float spring=smoothstep(-.03,-.01,plain.b-plain.g)*smoothstep(.12,.20,lead)*(1.-smoothstep(.42,.50,lead))*smoothstep(.85,.93,plain.g);
        cool=max(cool,spring);
        if(uKind<.5) o*=mix(1.,.93+.09*(sin(vUV.y*.23+sin(vUV.x*.05+uTime*.3)*1.6+uTime*.6)*.5+.5),spring);
        // What lies in the shade has no gold to lose, and would look like a puddle.
        o*=mix(vec3(1),mix(vec3(.92,.98,1.27),vec3(.98,.99,1.60),spring),cool*clamp((uSunColor.r-uSunColor.b)*6.,0.,1.)*mix(.15,1.,lit));
    }
    if(water){
        // Long lazy swells, in world space.
        vec2 p=vUV; float swell=sin(p.y*.19+sin(p.x*.031+uTime*.35)*1.7+uTime*.8)*.5+.5;
        o*=.95+.10*swell;
        if(uPooled.x>0.){
            // Row by row the picture is pushed aside by whole pixels of the art, and short strokes of it are missing.
            float row=floor(vUV.y), push=floor(1.1*sin(row*.83+uTime*1.9)+.8*sin(row*.31-uTime*1.1)+.5);
            vec4 seen=texture(uPool,gl_FragCoord.xy*uPooled.zw+vec2(push*uPooled.y,0));
            float dash=floor((floor(vUV.x)+floor(hash(vec2(row,7.))*60.)+push*2.)/(9.+floor(hash(vec2(row,5.))*12.)));
            float gap=step(.80,hash(vec2(dash,row+17.*floor(uTime*1.1+hash(vec2(row,3.))))));
            o=mix(o,seen.rgb/max(seen.a,.01)*vec3(.62,.80,.98),min(seen.a,1.)*uPooled.x*(1.-.7*gap));
        }
    }
    if(puddle>0.){
        vec3 sky_=uAmbient*vec3(.60,.76,1.)*uLevel*uLevel; o=mix(o*vec3(.58,.64,.74),sky_,.16);
        // Glints of the sky lie on it in short level strokes.
        float row=floor(vUV.y*2.), stroke=hash(vec2(floor((vUV.x*2.+floor(hash(vec2(row,2.))*40.)+floor(uTime*1.2*(hash(vec2(row,4.))-.5)*3.))/11.),row));
        o=mix(o,sky_,.42*step(.92,stroke)); o=mix(o,sky_,.45*rim_);
        if(uPooled.x>0.){
            float push=floor(.9*sin(floor(vUV.y)*.83+uTime*1.3)+.5); vec4 seen=texture(uPool,gl_FragCoord.xy*uPooled.zw+vec2(push*uPooled.y,0));
            o=mix(o,seen.rgb/max(seen.a,.01)*vec3(.70,.80,.92),min(seen.a,1.)*.52);
        }
        o*=1.-.38*bank;
    }
    if(uKind<1.5) o=mist(o,uKind<.5?floor(vUV):vec2(floor(vWorld.x),uFold.x>0.?uOrigin.z:vWorld.z),uKind>.5&&uFold.x>0.&&vTurf<=0.?floor(uFold.x-vUV.y):0.);
    // Rings around whoever stands or wades in it, on the half-texel grid of the ground.
    if(uKind<.5&&uRingCount>0&&(water||(plain.g>.8&&plain.b>.8&&plain.b-plain.r>.1))){
        vec2 p=floor(vUV*2.)*.5+.25; float crest=0.,trough=0.;
        for(int i=0;i<uRingCount;i++){
            float r=length((p-uRings[i].xy)*vec2(1.,1.9)), at=floor(uRings[i].w)+1.+uRings[i].z*13., k=fract(uRings[i].w)*(1.-uRings[i].z);
            crest=max(crest,k*step(abs(r-at),.55)); trough=max(trough,k*step(abs(r-at+1.2),.6));
        }
        o=mix(o*(1.-.30*trough),vec3(.82,.95,1.)*uLevel*uLevel*mix(1.,.45,uPanes),crest*.55);
    }
    o=mix(o,vec3(dot(o,vec3(.3,.59,.11))),gray);
    // White is white: a flash leaves neither light nor shade. What it has bleached already keeps no gold of the sun.
    if(uFlat>0.){
        const vec3 weight=vec3(.3,.59,.11); vec3 pure=plain*plain;
        o=mix(o,pure*min(1.,dot(o,weight)/max(dot(pure,weight),.01)),smoothstep(0.,.2,uFlat)*smoothstep(.78,.95,min(plain.r,min(plain.g,plain.b))));
    }
    if(uFlip.x>.5){ if(a<.5) discard; a=depthOf(); o*=a; }
    oColor=vec4(mix(o,plain*plain,uFlat),a);
}
)";
inline const char* const kScreen=R"(#version 330 core
out vec2 vUV; void main(){ vUV=vec2((gl_VertexID<<1)&2,gl_VertexID&2); gl_Position=vec4(vUV*2.-1.,0,1); }
)";
inline const char* const kEnlarge=R"(#version 330 core
out vec4 o; uniform sampler2D uArt; uniform int uFine;
void main(){ vec4 c=texelFetch(uArt,ivec2(gl_FragCoord.xy)/uFine,0); o=c.a<.5?vec4(0):vec4(c.rgb,1); }
)";
inline const char* const kBlur=R"(#version 330 core
in vec2 vUV; out vec4 o; uniform sampler2D uColor; uniform vec2 uStep; uniform float uCut;
void main(){ vec3 s=vec3(0); float w=0.; for(int i=-6;i<=6;i++){ float k=exp(-float(i*i)/14.); vec4 t=texture(uColor,vUV+uStep*float(i)); vec3 c=t.rgb;
    // People and animals are lit, not lamps, however pale. Fire and explosions, all red and yellow, do shine.
    if(uCut>0.) c*=smoothstep(uCut,uCut*2.2,dot(c,vec3(.3,.6,.1)))*(1.-clamp(t.a-1.,0.,1.)*(1.-smoothstep(.86,.97,c.r-c.b))); s+=c*k; w+=k; } o=vec4(s/w,1); }
)";
inline const char* const kFinal=R"(#version 330 core
in vec2 vUV; out vec4 o; uniform sampler2D uColor; uniform sampler2D uBloom; uniform float uGlow; uniform float uFull; uniform float uBold; uniform float uNight; uniform float uCold; uniform float uGray; uniform float uRich; uniform float uFlat; uniform sampler2D uLand; uniform sampler2D uSway; uniform float uSways; uniform float uTrue; uniform float uEase;
// Deeper mids, fuller color, golden lights over blue shade; silver blue at night.
vec3 grade(vec3 c){
    if(uTrue>.5) return clamp(c,0.,1.);
    vec3 as=c;
    c=mix(c,c*c*(3.-2.*c),mix(.26,.34,uBold)); float l=dot(c,vec3(.30,.59,.11));
    c=max(mix(vec3(l),c,mix(1.11,1.02,uNight)*uFull),0.);
    vec3 day=mix(vec3(.93,.96,1.06),mix(vec3(1.03,.985,.89),vec3(.985,1.,1.03),uCold),smoothstep(.12,.75,l)), moon=mix(vec3(.88,.96,1.07),vec3(.95,1.01,1.04),smoothstep(.1,.7,l)), tone=mix(day,moon,uNight);
    return mix(clamp(c*mix(tone,vec3(dot(tone,vec3(.3,.59,.11))),uGray),0.,1.),as,uRich);   // what the game has made fuller already stays as it is
}
void main(){
    vec2 u=vec2(vUV.x,1.-vUV.y);                  // rows come back top first
    vec4 raw=texture(uColor,u);
    if(uSways>.5){     // the land ripples line by line, and nobody who stands on it
        float x=abs(u.x+texelFetch(uSway,ivec2(0,int(gl_FragCoord.y)),0).r);
        raw=mix(texture(uLand,vec2(1.-abs(1.-x),u.y)),raw,clamp(raw.a-1.,0.,1.));
    }
    vec3 s=raw.rgb+texture(uBloom,u).rgb*uGlow;
    // The sun stands at the upper left; the picture darkens softly away from it.
    vec2 m=vUV-.5; float fall=1.-(dot(m,m)*mix(.42,.62,uNight)+.10*(m.x+m.y))*mix(1.,.3*uEase,uTrue);
    float who=clamp(raw.a-1.,0.,1.);
    // What is brighter than white goes into the alpha, for an HDR display.
    float over=clamp((max(s.r,max(s.g,s.b))*fall-1.)/1.5,0.,1.)*(1.-who);
    s=grade(sqrt(clamp(s*fall,0.,1.)));
    vec3 own=sqrt(max(raw.rgb,0.)); s=mix(s,mix(own,grade(own),.25),who); s=mix(s,min(own,1.),max(uFlat,smoothstep(0.,.2,uFlat)*smoothstep(.78,.95,min(own.r,min(own.g,own.b))))); over*=1.-uFlat;
    o=vec4(s+(fract(sin(dot(gl_FragCoord.xy,vec2(12.9898,78.233)))*43758.5453)-.5)/255.,raw.a>1.5?2./255.:1.-over*127./255.);  // 2 marks characters
}
)";

// Rain: bars that stand at a place of the world, three texels of a table for each, see rain::Bar.
inline const char* const kRainVertex=R"(
uniform sampler2D uBars; uniform vec3 uEye; uniform vec2 uTexel; uniform float uPull;
out vec4 vInk; out float vDown; flat out float vTaper;
const vec2 corner[6]=vec2[6](vec2(0,0),vec2(0,1),vec2(1,0),vec2(1,0),vec2(0,1),vec2(1,1));
vec4 at(int i){ int w=textureSize(uBars,0).x; return texelFetch(uBars,ivec2(i%w,i/w),0); }
void main(){
    vec4 spot=at(3*gl_InstanceID), box=at(3*gl_InstanceID+1); vInk=at(3*gl_InstanceID+2); vTaper=spot.w;
    vec2 c=corner[gl_VertexID]; vDown=c.y;
    vec3 v=(spot.xyz-uTarget)*vec3(1,uStretch.x,uStretch.y); gl_Position=uView*vec4(v,1);
    vec4 near=uView*vec4(v+normalize(uEye-v)*uPull,1); gl_Position.z=near.z/near.w*gl_Position.w;
    gl_Position.xy+=(box.xy+c*box.zw)*uTexel*gl_Position.w;
}
)";
inline const char* const kRainFragment=R"(#version 330 core
in vec4 vInk; in float vDown; flat in float vTaper; out vec4 o;
void main(){ o=vec4(vInk.rgb*vInk.rgb,vInk.a*(vTaper>.5?(floor(min(vDown,.999)*3.)+1.)/3.:1.)); }
)";

// Every program of the view. The build turns them into SPIR-V (tools/shaders/pack.cpp).
struct Source {const char* name;std::string vertex,fragment;};
inline std::vector<Source> sources(){
    return {
        {"field",std::string(kCommon)+plants::kVertex+kVertex,std::string(kCommon)+things::kDetail+form32::kRamp+kFragment+ground::kGroundDetail+kCliffs+rooms3d::kLava+kFragmentMain},
        {"enlarger",kScreen,kEnlarge},{"grain",kScreen,rooms3d::kGrain},{"bake",kScreen,ground::kGroundBake},
        {"blur",kScreen,kBlur},{"final",kScreen,kFinal},{"farSky",kScreen,horizon::kSky},
        {"sky",kScreen,"#version 330 core\nin vec2 vUV;out vec4 o;uniform sampler2D uSky;void main(){vec3 c=texture(uSky,vec2(vUV.x,1.-vUV.y)).rgb;o=vec4(c*c,1);}"},
        {"rain",std::string(kCommon)+kRainVertex,kRainFragment},
    };
}
// The texture unit each of them reads from, the same in every picture. It is written into the prepared
// shaders as well: without it all of them say unit 0, and not every driver heeds a correction made later.
inline int unit(std::string_view sampler){
    static constexpr std::pair<std::string_view,int> units[]={{"uArt",0},{"uShape",1},{"uShade",2},{"uAo",3},{"uPatch",4},{"uDepth",5},{"uCliff",6},
        {"uRoomLight",7},{"uPlants",8},{"uDetail",9},{"uTone",10},{"uClouds",11},{"uForms",12},{"uTiers",13},{"uWho",14},{"uPool",15},{"uNear",16},
        {"uMat",0},{"uMatter",1},{"uColor",0},{"uBloom",2},{"uLand",3},{"uSway",4},{"uBars",0},{"uSky",0}};
    for(const auto& [name,at]:units)if(name==sampler)return at;
    return -1;
}
namespace packed {
struct Place {const char* name;int slot;};
struct Pack {const char* name;std::span<const std::uint32_t> vertex,fragment;std::span<const Place> places;};
#ifdef M3_HD_SHADERS
#include M3_HD_SHADERS
#else
inline constexpr std::array<Pack,0> packs{};
#endif
}

// All of a map that can be worked out without the graphics card, off the game thread.
struct Ready {
    int id=-1,light=0;std::uint64_t key=0;
    Image art;                             // the ground, with holes where something lies beyond
    Image clouds;                          // what drifts by beyond them
    std::array<float,3> mean{};bool holes=false;
    std::vector<float> shape,plants,plantZ;
    std::vector<uint8_t> ao;
    std::vector<uint8_t> wet;              // blocks of 32 with water in them
    std::vector<uint8_t> form;             // light and shade of a room, or of the rock faces, see form32
    std::vector<uint8_t> lit;              // that, twice more for the mirrored land beside and above the map, and the sun beside it
    std::vector<std::vector<uint32_t>> patches; // the materials of each thing; empty where it shares another's
    lighting::AutoCache lamps;
    Ready()=default;
    Ready(const Stage& st,int light):id(st.id),light(light),key(st.key),art(st.ground){
        const auto& hs=st.heights;
        if(!hs.w)return;                   // a painted vista: the CPU draws it
        if(st.room)for(size_t i=0;i<art.pixel.size();i++){
            if(hs.solid[i]==2)art.pixel[i]=0;
            else if(!art.pixel[i])art.pixel[i]=atmosphere::grade(st.original.pixel[i],light);
        }
        // A room's pieces lie right on their place in the picture. Under their rim it goes on, or the ground
        // filled in below would shine through the soft edge as a hairline.
        if(st.room)for(const auto& c:st.scenery)for(int y=0;y<c.art.h;y++)for(int x=0;x<c.art.w;x++){
            const int u=c.left+x,v=c.top+y;
            const Color own=c.art.get(x,y);
            if(!own||unsigned(u)>=unsigned(art.w)||unsigned(v)>=unsigned(art.h)||!art.get(u,v)||own!=atmosphere::grade(st.original.get(u,v),light))continue;
            if(!x||!y||x==c.art.w-1||y==c.art.h-1||!c.art.get(x-1,y)||!c.art.get(x+1,y)||!c.art.get(x,y-1)||!c.art.get(x,y+1))art.put(u,v,own);
        }
        // Outside, where one thing stands right behind another, the ground between them has their colors,
        // or the grass would draw a line from one to the other.
        else{
            std::vector<int> who(art.pixel.size(),-1);
            auto each=[&](auto use){for(size_t n=0;n<st.scenery.size();n++){const auto& c=st.scenery[n];
                for(int y=0;y<c.art.h;y++)for(int x=0;x<c.art.w;x++){const int u=c.left+x,v=c.top+y;
                    if(c.art.get(x,y)&&unsigned(u)<unsigned(art.w)&&unsigned(v)<unsigned(art.h))use(int(n),x,y,size_t(v)*art.w+u);}}};
            each([&](int n,int,int,size_t i){who[i]=n;});
            each([&](int n,int x,int y,size_t i){
                if(who[i]!=n||!art.pixel[i])return;
                const auto& c=st.scenery[n];const size_t up=i-art.w,down=i+art.w;
                for(int k=1;k<4;k++)if(!c.art.get(x-k,y)||!c.art.get(x+k,y))return;      // seen at an angle it would look out at the side
                const bool over=!c.art.get(x,y+1)&&down<who.size()&&who[down]>=0&&who[down]!=n,under=!c.art.get(x,y-1)&&i>=size_t(art.w)&&who[up]>=0&&who[up]!=n;
                if(over||under)art.pixel[i]=c.art.get(x,y);
            });
        }
        // Each entry of the palette has a color that is its alone; what a thing is, the map's own color tells.
        Image plain=st.original,adrift=st.clouds;
        if(st.tones!=st.palette){
            std::unordered_map<Color,Color> own;
            for(int i=1;i<256;i++)if(i%16&&st.usage[i]&&st.palette[i])own[st.tones[i]]=st.palette[i];
            for(Image* art:{&plain,&adrift})for(Color& c:art->pixel)if(const auto it=own.find(c);it!=own.end())c=it->second;
        }
        {
            // What was filled in with sky behind a tall thing opens too, or it would show there as a pale rim.
            const Image full=art;horizon::cut(art,plain,st.id);const auto& flat=horizon::find(st.id).flat;
            std::vector<uint8_t> under(art.pixel.size());
            for(const auto& c:st.scenery)for(int y=0;y<c.art.h;y++)for(int x=0;x<c.art.w;x++){const int u=c.left+x,v=c.top+y;if(c.art.get(x,y)&&unsigned(u)<unsigned(art.w)&&unsigned(v)<unsigned(art.h))under[size_t(v)*art.w+u]=1;}
            std::vector<Color> sky;std::vector<int> open;
            for(size_t i=0;i<art.pixel.size();i++)if(full.pixel[i]&&!art.pixel[i]){
                open.push_back(int(i));
                if(std::find(flat.begin(),flat.end(),plain.pixel[i])!=flat.end()&&std::find(sky.begin(),sky.end(),full.pixel[i])==sky.end())sky.push_back(full.pixel[i]);
            }
            if(sky.size()<=16)for(size_t n=0;n<open.size();n++){
                const int x=open[n]%art.w,y=open[n]/art.w;
                for(auto [u,v]:{std::pair{x-1,y},{x+1,y},{x,y-1},{x,y+1}})
                    if(unsigned(u)<unsigned(art.w)&&unsigned(v)<unsigned(art.h)&&under[size_t(v)*art.w+u]&&art.get(u,v)&&std::find(sky.begin(),sky.end(),art.get(u,v))!=sky.end()){art.pixel[size_t(v)*art.w+u]=0;open.push_back(v*art.w+u);}
            }
        }
        if(st.clouds.w){
            clouds=st.clouds;
            horizon::cut(clouds,adrift,st.id);
            for(Color& c:clouds.pixel)c=atmosphere::grade(c,light);
            for(size_t i=0;i<art.pixel.size()&&i<st.gaps.size();i++)if(st.gaps[i])art.pixel[i]=0;
        }
        double sum[3]={};size_t many=0;
        for(Color c:art.pixel)if(c){sum[0]+=c>>16&255;sum[1]+=c>>8&255;sum[2]+=c&255;many+=255;}
        for(int i=0;i<3;i++)mean[i]=float(sum[i]/std::max<size_t>(1,many));
        holes=std::any_of(art.pixel.begin(),art.pixel.end(),[](Color c){return !c;});
        shape.resize(art.pixel.size()*2);
        for(size_t i=0;i<hs.up.size();i++)shape[2*i]=shape[2*i+1]=st.room?st.look.up[i]:hs.up[i];
        // Shadows under a room's furniture, and where the water is.
        ao.resize(art.pixel.size()*2);
        for(size_t i=0;i<ao.size()/2;i++){
            ao[2*i]=st.shade.empty()?255:st.shade[i];
            if(!st.contact.empty())ao[2*i]=st.contact[i];
            ao[2*i+1]=(st.room?st.look.water[i]!=0:hd2d::isWaterColor(plain.pixel[i]))?255:0;
        }
        // Far away beyond New Pork City's railings: its night sky and the skyline, marked by eye.
        // And the top of the factory's wall (57), which stands higher than the trees behind it.
        struct Beyond{int id,x0,y0,x1,y1;};
        for(const Beyond& b:{Beyond{257,0,0,90,302},{257,90,0,175,236},{257,384,0,446,236},{257,470,0,512,302},{258,0,0,300,44},{258,176,160,220,236},
                             {258,452,0,512,512},{260,0,0,0,0},{262,0,0,142,300},{262,0,300,28,512},{262,434,0,512,300},{57,288,112,768,176}})
            if(b.id==st.id)for(int y=0;y<art.h;y++)for(int x=0;x<art.w;x++)
                if((x>=b.x0&&x<b.x1&&y>=b.y0&&y<b.y1)||plain.get(x,y)==0xff7b738bu)ao[2*(size_t(y)*art.w+x)+1]=100;
        // On its own while the things below get theirs.
        const auto shaped=std::async(std::launch::async,[&]{
        if(st.room)form=form32::steps(plain,0,{},{},rooms3d::outlook(st.id,plain));
        else{
            // Rock faces have a form of their own; beside them only what is built does.
            std::vector<uint8_t> land(plain.pixel.size()),face;
            std::array<std::vector<uint8_t>,2> past,facePast;
            const bool rock=st.cliffs.any();
            for(size_t i=0;i<land.size();i++){
                const auto kind=4*i<st.surfaces.size()?st.surfaces[4*i]:0;
                land[i]=(kind&&kind!=ground::Stone&&kind!=ground::Wood)||
                    (st.id==65&&(bridge65::isConcrete(plain.pixel[i])||bridge65::isDeckPaint(plain.pixel[i])))||   // a road behind cables
                    (rock&&st.cliffs.map[4*i]>=16&&st.cliffs.map[4*i]<=96);
            }
            Image open=plain;
            for(const auto& s:st.scenery)for(int y=0;y<s.art.h;y++)for(int x=0;x<s.art.w;x++)if(s.art.pixel[size_t(y)*s.art.w+x])open.put(s.left+x,s.top+y,0);
            std::future<std::vector<uint8_t>> other;
            if(rock){
                face.resize(land.size());
                for(size_t i=0;i<face.size();i++)face[i]=st.cliffs.map[4*i]>96;
                other=std::async(std::launch::async,[&]{return form32::steps(plain,0,{},face,{},&facePast);});
            }
            form=form32::steps(open,0,land,{},{},&past);
            if(rock){
                const auto faces=other.get();
                for(size_t i=0;i<form.size();i++)if(st.cliffs.map[4*i]>96){form[i]=faces[i];for(int k=0;k<2;k++)past[k][i]=facePast[k][i];}
            }
            lit.resize(form.size()*4);
            for(size_t i=0;i<form.size();i++)lit[4*i]=form[i],lit[4*i+1]=past[0][i],lit[4*i+2]=past[1][i],lit[4*i+3]=rock?st.cliffs.past[i]:0;
        }
        });
        if(st.room)shaped.wait();
        // Materials are told by the colors of the day.
        std::unordered_map<Color,Color> day;Color last=0;
        for(size_t i=0;i<plain.pixel.size();i++)if(const Color c=st.original.pixel[i];c!=last)last=c,day.try_emplace(atmosphere::grade(c,light),plain.pixel[i]);
        // The lake goes on behind the house that stands in it.
        if(!st.room)for(const auto& s:st.scenery)for(int y=std::max(0,-s.top);y<s.art.h&&s.top+y<art.h;y++)for(int x=std::max(0,-s.left);x<s.art.w&&s.left+x<art.w;x++)
            if(s.art.pixel[size_t(y)*s.art.w+x]){
                const size_t i=size_t(s.top+y)*art.w+s.left+x;const auto under=day.find(art.pixel[i]);
                if(under!=day.end()&&hd2d::isWaterColor(under->second))ao[2*i+1]=255;
            }
        {
            const int across=(art.w+31)/32;
            wet.assign(size_t(across)*((art.h+31)/32),0);
            for(size_t i=0;i<ao.size()/2;i++)if(ao[2*i+1]==255)wet[i/art.w/32*across+i%art.w/32]=1;
        }
        std::vector<int> stamps;
        patches.resize(st.scenery.size());
        for(size_t n=0;n<patches.size();n++){
            const auto& c=st.scenery[n];
            if(c.art.w<2||c.art.h<2)continue;
            if(c.stamp>=0){
                if(std::find(stamps.begin(),stamps.end(),c.stamp)!=stamps.end())continue;
                stamps.push_back(c.stamp);
            }
            Image paint=c.art;for(Color& v:paint.pixel)if(auto it=day.find(v);it!=day.end())v=it->second;
            patches[n]=things::patches(paint,c.kind,c.foliage?0:c.eave-c.top);
            auto own=form32::steps(paint,c.kind);
            // A room is one piece, however it is cut: a wall is not to end where a table's picture does.
            if(st.room)for(int y=0;y<c.art.h;y++)for(int x=0;x<c.art.w;x++){
                const int u=c.left+x,v=c.top+y;
                if(unsigned(u)<unsigned(plain.w)&&unsigned(v)<unsigned(plain.h)&&paint.get(x,y)&&paint.get(x,y)==plain.get(u,v))own[size_t(y)*c.art.w+x]=form[size_t(v)*plain.w+u];
            }
            for(size_t i=0;i<own.size();i++)patches[n][i]=(patches[n][i]&0xffffffu)|uint32_t(own[i])<<24;
        }
        shaped.wait();
        plants=plants::instances(st.garden,st.ground,!st.room&&!st.relief.w,[&](int x,int y){return st.stand(x,y);},plantZ);
        lighting::rebuildAutoCache(lamps,st.id,plain,st.room);
        // Lamps, candles and stoves placed by hand (lighting::applyPracticals has them for the flat view).
        struct Lit{int id;lighting::AutoEmitter e;};
        for(const Lit& l:{Lit{101,{312,100,0xffffb856u,40,104}},{101,{184,117,0xffff8234u,34,92}},{103,{232,134,0xffffc062u,34,88}},
                          {103,{358,154,0xffffb24eu,34,92}},{103,{232,109,0xffff7a34u,28,84}},{141,{180,96,0xffffb856u,40,104}},{141,{239,108,0xffff7a34u,24,80}},
                          {131,{280,101,0xffffb554u,40,100}},{131,{280,191,0xffffaa42u,30,84}},{171,{280,101,0xffffb554u,40,100}},{171,{280,191,0xffffaa42u,30,84}}})
            if(l.id==st.id&&st.room&&l.e.x<plain.w&&l.e.y<plain.h)lamps.emitters.push_back(l.e);
    }
};

// One map on the graphics card. A second one fills up in small steps while the first is on screen.
struct Loaded {
    struct Prop {int solid=0;GLuint big=0,patch=0;int w=0,h=0;float x=0,y=0,z=0,eave=0,pitch=1;int kind=0,source=-1;bool unshaded=false,round=false;float air=0;};
    struct Window{float x,y,z,half;Color c;};
    GLuint cloudArt=0,groundArt=0,groundBig=0,groundShape=0,groundAo=0,groundCliff=0,groundTier=0,groundForm=0,groundMat=0,groundDetail=0,roomLight=0,roomMatter=0;
    GLuint plantArt=0,plantAt=0;int plantH=0;
    GLuint farArt=0;Color farFor=0;
    std::vector<Prop> props;
    std::vector<GLuint> pictures;      // of the props; equal ones share one
    std::vector<Window> windows;       // on the fronts of buildings, lit at night
    std::vector<float> plantZ;         // depth of each, in order
    std::vector<Color> patchBase;
    std::array<float,3> mean{};        // average color of the ground
    lighting::AutoCache lamps;
    horizon::View view_;               // what lies beyond this map, and its layers
    int mapW=0,mapH=0;
    bool holes=false;
    int shownId=-1;std::uint64_t shownKey=0;const void* shownArt=nullptr;
    // While it fills up.
    Ready work;const void* filling=nullptr;size_t step=0;
    std::unordered_map<int,GLuint> shared;
    std::unordered_map<GLuint,GLuint> patchOf;
};

// Where the programs a driver has built from text are kept, so only the first start waits for it. Empty: nowhere.
inline std::string& keptIn(){static std::string folder;return folder;}

class Renderer : Loaded {
#define X(type,name) type name=nullptr;
    M3_GL(X)
#undef X
    SDL_Window* window=nullptr;
    SDL_GLContext context=nullptr;
    GLuint field=0,enlarger=0,rough=0,growFbo=0,blur=0,final=0,sky=0,farSky=0,vao=0;
    GLuint shadowMap=0,shadowWho=0,shadowFbo=0,bake=0,grain=0,skyArt=0,actorArt=0,actorShape=0;
    GLuint msaa=0,msColor=0,msDepth=0,sceneFbo=0,sceneColor=0,outFbo=0,outColor=0,landFbo=0,landColor=0,swayArt=0,glowFbo[2]{},glow[2]{};
    std::unordered_map<std::string,GLint> places;
    GLuint rawDepth=0,toneArt=0;std::vector<Color> toneHeld;
    Loaded next;                       // the map that comes after this one
    int W=0,H=0;
    float rise=0,riseBefore=0,lastTime=-1;bool arriving=true;
    bool failed=false;
    // How much a scene is a moonlit one: dark and blue, by its art or by the game's live colors.
    float night(const Scene& s)const{
        // Of the land itself, and of what the live colors make of plain white.
        auto of=[&](std::array<float,3> v,float bright,float steep){
            float c[3]={v[0],v[1],v[2]};
            if(s.mooded)for(int o=0;o<3;o++){c[o]=s.mood[o][3]/255;for(int i=0;i<3;i++)c[o]+=s.mood[o][i]*v[i];}
            const float l=.3f*c[0]+.59f*c[1]+.11f*c[2];
            return std::clamp((bright-l)*steep,0.f,1.f)*std::clamp((c[2]-std::max(c[0],c[1]))*9,0.f,1.f);
        };
        return std::max(of(mean,.44f,6),s.mooded?of({1,1,1},.90f,8):0.f);
    }
    // What shines at night is brighter than the land: pale paving under the moon is no lamp.
    float shine(const Scene& s)const{
        const auto c=moodMean(s);
        const float l=.3f*c[0]+.59f*c[1]+.11f*c[2];
        return std::max(.30f,l*l*1.7f);
    }
    // The land's average color as the game's live colors have it.
    std::array<float,3> moodMean(const Scene& s)const{
        auto c=mean;
        if(s.mooded)for(int o=0;o<3;o++){c[o]=s.mood[o][3]/255;for(int i=0;i<3;i++)c[o]+=s.mood[o][i]*mean[i];}
        return c;
    }
    GLuint nearArt=0;                   // which lamps reach where
    static constexpr int shadowSize=4096;

    GLuint shader(GLenum kind,std::string text){
        GLuint s=CreateShader(kind);const char* p=text.c_str();
        ShaderSource(s,1,&p,nullptr);CompileShader(s);
        GLint ok=0;GetShaderiv(s,GL_COMPILE_STATUS,&ok);
        if(!ok){char log[2048]="";GetShaderInfoLog(s,sizeof log,nullptr,log);std::fprintf(stderr,"[mother3:3d] shader: %s\n",log);failed=true;}
        return s;
    }
    GLuint program(const std::string& v,const std::string& f){
        GLuint p=CreateProgram();AttachShader(p,shader(GL_VERTEX_SHADER,v));AttachShader(p,shader(GL_FRAGMENT_SHADER,f));LinkProgram(p);
        GLint ok=0;GetProgramiv(p,GL_LINK_STATUS,&ok);
        if(!ok){char log[2048]="";GetProgramInfoLog(p,sizeof log,nullptr,log);std::fprintf(stderr,"[mother3:3d] link: %s\n",log);failed=true;}
        return p;
    }
    static GLuint texture(GLenum format,int w,int h,GLenum layout,GLenum type,const void* data,GLenum filter){
        GLuint t;glGenTextures(1,&t);glBindTexture(GL_TEXTURE_2D,t);
        glTexImage2D(GL_TEXTURE_2D,0,GLint(format),w,h,0,layout,type,data);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GLint(filter));glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GLint(filter));
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        return t;
    }
    static GLuint artTexture(const Image& a){return texture(GL_RGBA8,a.w,a.h,GL_BGRA,GL_UNSIGNED_BYTE,a.pixel.data(),GL_NEAREST);}
    // Asked for hundreds of times a picture, always with the same few literals.
    std::unordered_map<const char*,std::pair<GLuint,GLint>> asked;
    GLint loc(GLuint p,const char* n){
        auto& known=asked[n];
        if(known.first!=p)known={p,place(p,n)};
        return known.second;
    }
    GLint place(GLuint p,const char* n){auto [at,fresh]=places.try_emplace(std::to_string(p)+n,-1);if(fresh&&!fromPack)at->second=GetUniformLocation(p,n);return at->second;}
    // The shaders the build prepared. A driver that cannot take them compiles the text instead.
    bool fromPack=false;
    GLuint prepared(const packed::Pack& pack,PFNGLSHADERBINARYPROC load,PFNGLSPECIALIZESHADERPROC specialize){
        const GLuint p=CreateProgram();GLint ok=0;
        for(auto [kind,code]:{std::pair{GL_VERTEX_SHADER,pack.vertex},std::pair{GL_FRAGMENT_SHADER,pack.fragment}}){
            GLuint s=CreateShader(GLenum(kind));
            load(1,&s,GL_SHADER_BINARY_FORMAT_SPIR_V,code.data(),GLsizei(code.size_bytes()));
            specialize(s,"main",0,nullptr,nullptr);GetShaderiv(s,GL_COMPILE_STATUS,&ok);
            if(!ok)return 0;
            AttachShader(p,s);
        }
        LinkProgram(p);GetProgramiv(p,GL_LINK_STATUS,&ok);
        if(!ok)return 0;
        for(const auto& place:pack.places)places[std::to_string(p)+place.name]=place.slot;
        return p;
    }
    // The programs as this very driver has built them before. Another driver, or other shaders, and they are built anew.
    using GetBinary=void(APIENTRY*)(GLuint,GLsizei,GLsizei*,GLenum*,void*);
    using SetBinary=void(APIENTRY*)(GLuint,GLenum,const void*,GLsizei);
    static std::uint64_t builtFor(const std::vector<Source>& text){
        std::uint64_t h=14695981039346656037ull;
        const auto add=[&](std::string_view s){for(const unsigned char c:s)h=(h^c)*1099511628211ull;h=(h^255)*1099511628211ull;};
        for(const auto& t:text)add(t.vertex),add(t.fragment);
        for(const GLenum n:{GL_VENDOR,GL_RENDERER,GL_VERSION})if(const auto* s=reinterpret_cast<const char*>(glGetString(n)))add(s);
        return h;
    }
    static std::string keptFile(){return keptIn().empty()?std::string():keptIn()+"/hd_shaders.bin";}
    bool recall(GLuint* const* all,const std::vector<Source>& text){
        const auto set=reinterpret_cast<SetBinary>(SDL_GL_GetProcAddress("glProgramBinary"));
        const auto file=keptFile();
        if(!set||file.empty())return false;
        std::ifstream in(std::filesystem::u8path(file),std::ios::binary);
        std::uint64_t key=0;
        if(!in.read(reinterpret_cast<char*>(&key),8)||key!=builtFor(text))return false;
        bool good=true;
        for(size_t i=0;i<text.size()&&good;i++){
            std::uint32_t head[2]{};
            good=bool(in.read(reinterpret_cast<char*>(head),8))&&head[1]>0&&head[1]<(64u<<20);
            std::vector<char> code(good?head[1]:0);
            good=good&&in.read(code.data(),std::streamsize(code.size()));
            if(!good)break;
            const GLuint p=*all[i]=CreateProgram();GLint ok=0;
            set(p,head[0],code.data(),GLsizei(code.size()));GetProgramiv(p,GL_LINK_STATUS,&ok);
            good=ok!=0;
        }
        while(glGetError()!=GL_NO_ERROR)good=false;
        return good;
    }
    void keep(GLuint* const* all,const std::vector<Source>& text){
        const auto get=reinterpret_cast<GetBinary>(SDL_GL_GetProcAddress("glGetProgramBinary"));
        const auto file=keptFile();
        if(!get||file.empty()||failed)return;
        std::string bytes;
        const auto add=[&](const void* p,size_t n){bytes.append(static_cast<const char*>(p),n);};
        const auto key=builtFor(text);add(&key,8);
        for(size_t i=0;i<text.size();i++){
            GLint size=0;GetProgramiv(*all[i],0x8741,&size);          // GL_PROGRAM_BINARY_LENGTH
            std::vector<char> code(size_t(std::max(size,0)));GLenum format=0;GLsizei got=0;
            if(size>0)get(*all[i],size,&got,&format,code.data());
            if(got<=0){while(glGetError()!=GL_NO_ERROR);return;}
            const std::uint32_t head[2]={format,std::uint32_t(got)};add(head,8);add(code.data(),size_t(got));
        }
        std::error_code none;std::filesystem::create_directories(std::filesystem::u8path(keptIn()),none);
        std::ofstream(std::filesystem::u8path(file),std::ios::binary).write(bytes.data(),std::streamsize(bytes.size()));
    }
    // AMD's driver has drawn the prepared shaders wrong (stripes for ground, seven pictures a second). It gets the text.
    static bool takesPack(){
        if(std::getenv("M3_HD2D_GLSL"))return false;
        const auto* s=reinterpret_cast<const char*>(glGetString(GL_VENDOR));
        const std::string vendor=s?s:"";
        return vendor.find("ATI")==std::string::npos&&vendor.find("AMD")==std::string::npos;
    }
    void programs(bool usePack){
        GLuint* all[]={&field,&enlarger,&grain,&bake,&blur,&final,&farSky,&sky,&rainfall};
        places.clear();asked.clear();fromPack=false;
        auto load=reinterpret_cast<PFNGLSHADERBINARYPROC>(SDL_GL_GetProcAddress("glShaderBinary"));
        auto specialize=reinterpret_cast<PFNGLSPECIALIZESHADERPROC>(SDL_GL_GetProcAddress("glSpecializeShader"));
        if(!specialize)specialize=reinterpret_cast<PFNGLSPECIALIZESHADERPROC>(SDL_GL_GetProcAddress("glSpecializeShaderARB"));
        if(usePack&&load&&specialize&&std::size(packed::packs)==std::size(all)&&SDL_GL_ExtensionSupported("GL_ARB_gl_spirv")){
            fromPack=true;
            for(size_t i=0;fromPack&&i<std::size(all);i++)fromPack=(*all[i]=prepared(packed::packs[i],load,specialize))!=0;
            while(glGetError()!=GL_NO_ERROR)fromPack=false;
        }
        if(!fromPack){
            places.clear();asked.clear();const auto text=sources();
            const bool kept=recall(all,text);
            if(!kept){for(size_t i=0;i<text.size();i++)*all[i]=program(text[i].vertex,text[i].fragment);keep(all,text);}
            std::fprintf(stderr,"[mother3:3d] shaders %s\n",kept?"kept from the last start":"compiled from text");
        }else std::fprintf(stderr,"[mother3:3d] shaders prepared by the build\n");
    }
    void bind(GLuint p,const char* n,int at,GLuint t){
        assert(at==unit(n));
        ActiveTextureUnit(GL_TEXTURE0+at);glBindTexture(GL_TEXTURE_2D,t);Uniform1i(loc(p,n),at);
    }

    // Test aid: what the game had to wait for.
    struct Waited {
        const char* what;std::chrono::steady_clock::time_point from=std::chrono::steady_clock::now();
        ~Waited(){
            static const bool trace=std::getenv("M3_HD2D_TRACE")!=nullptr;
            if(trace)std::fprintf(stderr,"[mother3:3d] %s took %.1f ms\n",what,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-from).count());
        }
    };
    bool start(){
        if(failed)return false;
        if(context)return true;
        const Waited waited{"start"};
        SDL_Window* heldWindow=SDL_GL_GetCurrentWindow();SDL_GLContext held=SDL_GL_GetCurrentContext();
        SDL_InitSubSystem(SDL_INIT_VIDEO);
        SDL_GL_ResetAttributes();
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,3);SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_CORE);
        window=SDL_CreateWindow("m3-3d",0,0,16,16,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN);
        if(window)context=SDL_GL_CreateContext(window);
        SDL_GL_ResetAttributes();
        if(!context){
            std::fprintf(stderr,"[mother3:3d] no OpenGL 3.3 (%s), using the CPU view\n",SDL_GetError());
            if(window)SDL_DestroyWindow(window);
            window=nullptr;failed=true;
            SDL_GL_MakeCurrent(heldWindow,held);
            return false;
        }
        SDL_GL_SetSwapInterval(0);
#define X(type,name) name=reinterpret_cast<type>(SDL_GL_GetProcAddress(std::string(#name)=="ActiveTextureUnit"?"glActiveTexture":std::string(#name)=="DrawInstanced"?"glDrawArraysInstanced":"gl" #name));if(!name)failed=true;
        M3_GL(X)
#undef X
        if(!failed){
            programs(takesPack());
            if(failed&&!fromPack){failed=false;programs(true);}       // a driver that cannot read the text
            GenVertexArrays(1,&vao);BindVertexArray(vao);
            shadowMap=texture(GL_DEPTH_COMPONENT32F,shadowSize,shadowSize,GL_DEPTH_COMPONENT,GL_FLOAT,nullptr,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_COMPARE_MODE,GL_COMPARE_REF_TO_TEXTURE);
            GenSamplers(1,&rawDepth);
            for(auto [k,v]:{std::pair<GLenum,GLint>{GL_TEXTURE_COMPARE_MODE,GL_NONE},{GL_TEXTURE_MIN_FILTER,GL_NEAREST},{GL_TEXTURE_MAG_FILTER,GL_NEAREST},{GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE},{GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE}})SamplerParameteri(rawDepth,k,v);
            GenFramebuffers(1,&shadowFbo);BindFramebuffer(GL_FRAMEBUFFER,shadowFbo);
            FramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,shadowMap,0);
            shadowWho=texture(GL_R8,shadowSize,shadowSize,GL_RED,GL_UNSIGNED_BYTE,nullptr,GL_NEAREST);
            FramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,shadowWho,0);
            std::fprintf(stderr,"[mother3:3d] %s\n",failed?"shaders failed, using the CPU view":reinterpret_cast<const char*>(glGetString(GL_RENDERER)));
        }
        SDL_GL_MakeCurrent(heldWindow,held);
        return !failed;
    }
    GLuint pixelsBack=0;size_t backSize=0;
    void targets(int w,int h){
        if(w==W&&h==H)return;
        if(W){
            GLuint t[]={sceneColor,outColor,glow[0],glow[1],std::exchange(landColor,0u),std::exchange(poolColor,0u),std::exchange(poolDepth,0u)};glDeleteTextures(7,t);
        }else{
            GenFramebuffers(1,&msaa);GenFramebuffers(1,&sceneFbo);GenFramebuffers(1,&outFbo);GenFramebuffers(2,glowFbo);
            GenRenderbuffers(1,&msColor);GenRenderbuffers(1,&msDepth);
        }
        W=w;H=h;
        BindRenderbuffer(GL_RENDERBUFFER,msColor);RenderbufferStorageMultisample(GL_RENDERBUFFER,4,GL_RGBA16F,w,h);
        BindRenderbuffer(GL_RENDERBUFFER,msDepth);RenderbufferStorageMultisample(GL_RENDERBUFFER,4,GL_DEPTH_COMPONENT24,w,h);
        BindFramebuffer(GL_FRAMEBUFFER,msaa);
        FramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,msColor);
        FramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,msDepth);
        if(CheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)failed=true;
        sceneColor=texture(GL_RGBA16F,w,h,GL_RGBA,GL_FLOAT,nullptr,GL_LINEAR);
        BindFramebuffer(GL_FRAMEBUFFER,sceneFbo);
        FramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,sceneColor,0);
        for(int i=0;i<2;i++){
            glow[i]=texture(GL_RGBA16F,w/4,h/4,GL_RGBA,GL_FLOAT,nullptr,GL_LINEAR);
            BindFramebuffer(GL_FRAMEBUFFER,glowFbo[i]);FramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,glow[i],0);
        }
        outColor=texture(GL_RGBA8,w,h,GL_BGRA,GL_UNSIGNED_BYTE,nullptr,GL_NEAREST);
        BindFramebuffer(GL_FRAMEBUFFER,outFbo);FramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,outColor,0);
    }
    // Art on a grid three times as fine, for materials and grain; its own pixels stay whole.
    // Parts let animated tiles refresh only their own area.
    static constexpr int scale=3;
    const float* grainAt=nullptr;     // rooms: where on the map this picture lies
    void enlarge(GLuint from,GLuint to,int x,int y,int pw,int ph,bool copies=true){
        if(!growFbo)GenFramebuffers(1,&growFbo);
        glDisable(GL_DEPTH_TEST);glDisable(GL_BLEND);
        auto into=[&](GLuint t,int vx,int vy,int vw,int vh){
            BindFramebuffer(GL_FRAMEBUFFER,growFbo);
            FramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,t,0);
            glViewport(vx,vy,vw,vh);
        };
        UseProgram(enlarger);
        if(grainAt){
            // The grain looks around itself: what lies next to a part painted anew has to be there too.
            int w=0,h=0;ActiveTextureUnit(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,from);
            glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&w);glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&h);
            constexpr int rim=24;
            const int x0=std::max(0,x-rim),y0=std::max(0,y-rim),x1=std::min(w,x+pw+rim),y1=std::min(h,y+ph+rim);
            glDeleteTextures(1,&rough);rough=texture(GL_RGBA8,x1*scale,y1*scale,GL_BGRA,GL_UNSIGNED_BYTE,nullptr,GL_NEAREST);
            into(rough,x0*scale,y0*scale,(x1-x0)*scale,(y1-y0)*scale);
        }
        else into(to,x*scale,y*scale,pw*scale,ph*scale);
        bind(enlarger,"uArt",0,from);Uniform1i(loc(enlarger,"uFine"),scale);
        if(grainAt){
            glDrawArrays(GL_TRIANGLES,0,3);
            UseProgram(grain);into(to,x*scale,y*scale,pw*scale,ph*scale);bind(grain,"uArt",0,rough);bind(grain,"uMatter",1,roomMatter);
            Uniform2i(loc(grain,"uFrom"),0,0);Uniform2i(loc(grain,"uMap"),int(grainAt[0])*scale,int(grainAt[1])*scale);
        }
        glDrawArrays(GL_TRIANGLES,0,3);
        ActiveTextureUnit(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,to);if(copies)GenerateMipmap(GL_TEXTURE_2D);
    }
    GLuint bigTexture(GLuint from,int w,int h,bool mirror){
        const GLuint t=bigRoom(w,h,mirror);
        enlarge(from,t,0,0,w,h);
        return t;
    }
    GLuint bigRoom(int w,int h,bool mirror){
        GLuint t=texture(GL_RGBA8,w*scale,h*scale,GL_BGRA,GL_UNSIGNED_BYTE,nullptr,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTexParameterf(GL_TEXTURE_2D,GL_TEXTURE_MAX_ANISOTROPY_EXT,8);
        if(mirror){glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_MIRRORED_REPEAT);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_MIRRORED_REPEAT);}
        return t;
    }
    GLuint fineTexture(const Image& a){
        GLuint t=texture(GL_RGBA8,a.w,a.h,GL_BGRA,GL_UNSIGNED_BYTE,a.pixel.data(),GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        GenerateMipmap(GL_TEXTURE_2D);
        return t;
    }
    // Blades, pebbles and stones for the whole map at two fine pixels a texel.
    void detailGround(const Stage& st,bool mirror){
        glDeleteTextures(1,&groundMat);glDeleteTextures(1,&groundDetail);
        const auto& found=st.surfaces;
        groundMat=texture(GL_RGBA8,mapW,mapH,GL_RGBA,GL_UNSIGNED_BYTE,found.data(),GL_NEAREST);
        groundDetail=texture(GL_RGBA8,mapW*2,mapH*2,GL_RGBA,GL_UNSIGNED_BYTE,nullptr,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTexParameterf(GL_TEXTURE_2D,GL_TEXTURE_MAX_ANISOTROPY_EXT,8);
        if(mirror){glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_MIRRORED_REPEAT);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_MIRRORED_REPEAT);}
        BindFramebuffer(GL_FRAMEBUFFER,growFbo);FramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,groundDetail,0);
        glViewport(0,0,mapW*2,mapH*2);glDisable(GL_DEPTH_TEST);glDisable(GL_BLEND);
        UseProgram(bake);bind(bake,"uMat",0,groundMat);glDrawArrays(GL_TRIANGLES,0,3);
        glBindTexture(GL_TEXTURE_2D,groundDetail);GenerateMipmap(GL_TEXTURE_2D);
    }
    std::vector<Prop> moving;                          // scenery with something animated in it now, painted anew
    std::unordered_map<int,Image> changedBefore;       // and what of it
    std::array<float,12> castKey{};std::array<float,3> castAt{};std::array<float,16> castSun{};   // what the shadow map was drawn for
    const Scene* patchFor=nullptr;unsigned patchTurn=0;   // the frame it was done for
    std::array<int,6> skyKey{};const Scene* skyFor=nullptr;  // and the far view
    std::unordered_map<uint64_t,GLuint> figures;       // poses on the card, by what sprite32 knows them as
    GLuint rainfall=0,rainArt=0;std::vector<rain::Bar> bars;
    std::vector<Color> lastPatch;
    int turnsOf=-1;std::uint64_t turnsKey=0;           // the place, and how the story has it
    std::unordered_set<Color> turns;                   // every color of it that has been seen turning
    std::vector<std::array<int,3>> turnsAt;            // the rows of cells that wear one
    std::vector<Scene::Flip> lastBeside;
    int lastLeft=0,lastTop=0;bool lastPainted=false;   // where it went, and whether it differs from the map
    // One small part of putting a map on the graphics card. True when it is all there.
    bool loadStep(const Stage& st){
        const Ready& r=work;const float corner[2]={0,0};
        const bool mirror=!st.room&&!st.relief.w;
        auto mirrored=[&]{if(mirror){glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_MIRRORED_REPEAT);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_MIRRORED_REPEAT);}};
        glPixelStorei(GL_UNPACK_ALIGNMENT,4);
        const size_t at=step++;
        if(at==0){
            for(GLuint* t:{&cloudArt,&groundArt,&groundBig,&groundShape,&groundAo,&groundCliff,&groundTier,&groundForm,&roomLight,&roomMatter,&plantArt,&plantAt})glDeleteTextures(1,t),*t=0;
            glDeleteTextures(GLsizei(pictures.size()),pictures.data());pictures.clear();
            props.clear();windows.clear();shared.clear();patchOf.clear();
            mapW=st.ground.w;mapH=st.ground.h;mean=r.mean;holes=r.holes;
            view_=horizon::find(st.id);
            if(r.clouds.w)cloudArt=artTexture(r.clouds);
            groundArt=artTexture(r.art);groundBig=bigRoom(mapW,mapH,mirror);
            if(st.room){
                glPixelStorei(GL_UNPACK_ALIGNMENT,1);
                roomLight=texture(GL_RGBA8,mapW,mapH,GL_RGBA,GL_UNSIGNED_BYTE,st.look.light.data(),GL_LINEAR);
                roomMatter=texture(GL_R8,mapW,mapH,GL_RED,GL_UNSIGNED_BYTE,st.look.matter.data(),GL_NEAREST);
            }
        }else if(at==1){
            if(st.room&&!look::own())grainAt=corner;
            enlarge(groundArt,groundBig,0,0,mapW,mapH,false);
        }else if(at==2){
            glBindTexture(GL_TEXTURE_2D,groundBig);GenerateMipmap(GL_TEXTURE_2D);
        }else if(at==3){
            groundShape=texture(GL_RG32F,mapW,mapH,GL_RG,GL_FLOAT,r.shape.data(),GL_NEAREST);
            if(view_.kind&&farFor!=(view_.top^Color(view_.kind)<<24)){
                farFor=view_.top^Color(view_.kind)<<24;
                glDeleteTextures(1,&farArt);farArt=artTexture(st.beyond?st.beyond->art:horizon::Bake(view_).art);
            }
        }else if(at==4){
            glPixelStorei(GL_UNPACK_ALIGNMENT,2);
            wetBlocks=r.wet;
            groundAo=texture(GL_RG8,mapW,mapH,GL_RG,GL_UNSIGNED_BYTE,r.ao.data(),GL_LINEAR);
            mirrored();
            glPixelStorei(GL_UNPACK_ALIGNMENT,4);
            if(st.cliffs.any()){groundCliff=texture(GL_RGBA8,mapW,mapH,GL_RGBA,GL_UNSIGNED_BYTE,st.cliffs.map.data(),GL_LINEAR);mirrored();}
            if(!st.cliffs.tier.empty()){glPixelStorei(GL_UNPACK_ALIGNMENT,1);groundTier=texture(GL_R8,mapW,mapH,GL_RED,GL_UNSIGNED_BYTE,st.cliffs.tier.data(),GL_NEAREST);mirrored();glPixelStorei(GL_UNPACK_ALIGNMENT,4);}
            if(!r.lit.empty()){groundForm=texture(GL_RGBA8,mapW,mapH,GL_RGBA,GL_UNSIGNED_BYTE,r.lit.data(),GL_NEAREST);mirrored();}
            else if(!r.form.empty()){glPixelStorei(GL_UNPACK_ALIGNMENT,1);groundForm=texture(GL_R8,mapW,mapH,GL_RED,GL_UNSIGNED_BYTE,r.form.data(),GL_NEAREST);mirrored();glPixelStorei(GL_UNPACK_ALIGNMENT,4);}
        }else if(at==5){
            detailGround(st,mirror);
        }else if(at-6<st.scenery.size()){
            loadThing(st,at-6);
        }else{
            glDeleteTextures(1,&plantArt);glDeleteTextures(1,&plantAt);plantArt=plantAt=0;
            plantZ=std::move(work.plantZ);
            if(!plantZ.empty()){
                work.plants.resize((plantZ.size()+255)/256*256*12);plantH=st.garden.atlas.h;
                plantAt=texture(GL_RGBA32F,768,int(work.plants.size()/3072),GL_RGBA,GL_FLOAT,work.plants.data(),GL_NEAREST);
                GLuint art=artTexture(st.garden.atlas);plantArt=bigTexture(art,st.garden.atlas.w,plantH,false);glDeleteTextures(1,&art);
            }
            lamps=std::move(work.lamps);patchBase=std::move(work.art.pixel);work=Ready{};
            shownId=st.id;shownKey=st.key;shownArt=st.ground.pixel.data();
        }
        grainAt=nullptr;glPixelStorei(GL_UNPACK_ALIGNMENT,4);
        return shownArt==st.ground.pixel.data();
    }
    void loadThing(const Stage& st,size_t n){
        const auto& c=st.scenery[n];
        if(c.art.w<2||c.art.h<2)return;
        Prop p;p.w=c.art.w;p.h=c.art.h;p.source=int(n);p.kind=c.kind;p.round=c.round;p.unshaded=c.noShadow;
        // Leaves of the older scenes stand straight whatever their eave says.
        p.eave=c.foliage?0.f:float(c.eave-c.top);p.pitch=c.foliage?1.f:c.pitch;
        GLuint& big=c.stamp<0?p.big:shared[c.stamp];
        if(!big){
            const float spot[2]={float(c.left),float(c.top)};
            if(st.room&&!look::own())grainAt=spot;
            GLuint art=artTexture(c.art);big=bigTexture(art,p.w,p.h,false);glDeleteTextures(1,&art);
            grainAt=nullptr;
            pictures.push_back(big);
            patchOf[big]=texture(GL_RGBA8,p.w,p.h,GL_BGRA,GL_UNSIGNED_BYTE,work.patches[n].data(),GL_NEAREST);
            pictures.push_back(patchOf[big]);
        }
        p.big=big;p.patch=patchOf[big];
        p.x=float(c.left);p.y=st.stand(c.left+c.art.w/2,c.foot);p.z=float(c.foot)+p.y;
        props.push_back(p);
        if(c.kind==2&&c.art.w>=48&&c.art.h>=40)findWindows(c,p);
        // The ground goes on mirrored past the edge of the map, and so do its trees.
        if(c.stamp<0||c.kind>1||st.relief.w||st.room)return;
        const float reachOut=420;
        std::vector<std::pair<float,int>> xs{{p.x,0}},zs{{p.z,0}};
        if(p.x>0&&p.x<reachOut)xs.push_back({-p.x-p.w,1});
        if(p.x+p.w<mapW&&p.x+p.w>mapW-reachOut)xs.push_back({2*mapW-p.x-p.w,1});
        if(c.foot<reachOut&&c.top>0)zs.push_back({p.h*.5f-p.z+2*p.y,1});
        if(c.foot<mapH&&c.foot>mapH-reachOut)zs.push_back({2*mapH-p.z+p.h*.25f+2*p.y,1});
        for(auto [x,a]:xs)for(auto [z,b]:zs)if(a||b){Prop q=p;q.x=x;q.z=z;q.source=-1;props.push_back(q);}
    }
    // Everything at once, for a map nobody prepared.
    void loadMap(const Stage& st,int light){
        const Waited waited{"map upload"};
        lastPatch.clear();lastBeside.clear();     // both were of the map before
        work=Ready(st,light);filling=st.ground.pixel.data();step=0;shownArt=nullptr;arriving=true;
        while(!loadStep(st));
    }
    // Panes come in even little groups: two or more equal, evenly filled blocks
    // beside each other with a thin bar between. The bar has a color or
    // is lighter than they are: between bricks, planks and tiles there is only a dark joint.
    // What has no roof, a gate or a sign, may be blue without a pane of glass in it.
    void findWindows(const Surface& c,const Prop& p){
        const Image& a=c.art;std::vector<uint8_t> seen(a.pixel.size());std::vector<int> blob;
        struct Pane{int x0,y0,x1,y1;Color c;};std::vector<Pane> panes,slats;
        int blue=0,solid=1;                    // of a truck or a tin roof, that is, not of its glass
        for(Color k:a.pixel)if(k)blue+=int(k&255)-int(k>>16&255),solid++;
        blue=std::max(0,blue/solid);
        const auto bright=[](Color c){return int(c>>16&255)*3+int(c>>8&255)*6+int(c&255);};
        const auto brown=[](Color c){return (c>>19&31)==13&&(c>>11&31)==10&&(c>>3&31)==8;};   // the glass of the inn
        for(int i=0;i<int(a.pixel.size());i++){
            const Color k=a.pixel[i];if(!k||seen[i])continue;
            blob.assign(1,i);seen[i]=1;Pane q{a.w,a.h,0,0,k};
            for(size_t n=0;n<blob.size();n++){
                const int x=blob[n]%a.w,y=blob[n]/a.w;
                q.x0=std::min(q.x0,x);q.x1=std::max(q.x1,x);q.y0=std::min(q.y0,y);q.y1=std::max(q.y1,y);
                for(auto [u,v]:{std::pair{x-1,y},{x+1,y},{x,y-1},{x,y+1}})
                    if(unsigned(u)<unsigned(a.w)&&unsigned(v)<unsigned(a.h)&&!seen[v*a.w+u]&&a.pixel[v*a.w+u]==k){seen[v*a.w+u]=1;blob.push_back(v*a.w+u);}
            }
            const int w=q.x1-q.x0+1,h=q.y1-q.y0+1;
            const int r=k>>16&255,g=k>>8&255,b=k&255;
            const bool glass=(std::max({r,g,b})<100&&std::abs(r-b)<20)||(p.pitch<1&&b>r+16+blue&&b>=g)||k==0xffff9c20u||brown(k);
            if(glass&&w>1&&w<=9&&h>1&&h<=11&&blob.size()>5&&int(blob.size())*10>=w*h*8)panes.push_back(q);
            // The glass of the village behind the slats of a shutter.
            if(k==0xff522041u&&w>=3&&w<=10&&h==1)slats.push_back(q);
        }
        std::vector<uint8_t> shut(slats.size());
        for(size_t i=0;i<slats.size();i++)if(!shut[i]){
            Pane q=slats[i];int n=1;
            for(size_t j=i+1;j<slats.size();j++){
                const Pane& o=slats[j];
                if(shut[j]||o.c!=q.c||o.x0>q.x1+9||o.x1<q.x0-9||o.y0-q.y1>6||o.x1-q.x0>30)continue;
                shut[j]=1;n++;q={std::min(q.x0,o.x0),std::min(q.y0,o.y0),std::max(q.x1,o.x1),std::max(q.y1,o.y1),q.c};
            }
            if(n<6||q.y1-q.y0<8)continue;
            const float y=(q.y0+q.y1+1)*.5f,lean=std::max(0.f,p.eave-y)*(1-p.pitch);
            windows.push_back({p.x+(q.x0+q.x1+1)*.5f,p.y+p.h-y-lean,p.z-lean,std::max(q.x1-q.x0,q.y1-q.y0)*.5f+101.f,q.c});
        }
        std::vector<uint8_t> used(panes.size());
        for(size_t i=0;i<panes.size();i++)if(!used[i]){
            Pane q=panes[i];int n=1,row=1;const int w=q.x1-q.x0,h=q.y1-q.y0;
            for(size_t j=i+1;j<panes.size();j++){
                const Pane& o=panes[j];
                if(used[j]||o.c!=q.c||std::abs(o.x1-o.x0-w)>1||std::abs(o.y1-o.y0-h)>1)continue;
                const bool beside=std::abs(o.y0-q.y0)<2&&o.x0-q.x1>1&&o.x0-q.x1<9,below=std::abs(o.x0-q.x0)<2&&o.y0-q.y1>1&&o.y0-q.y1<6;
                const bool corner=n>1&&o.x0>=q.x0-1&&o.x1<=q.x1+1&&o.y0>=q.y0-1&&o.y0-q.y1<6;
                if(!beside&&!below&&!corner)continue;
                if(!corner){
                    bool bar=(brown(q.c)||int(q.c&255)>int(q.c>>16&255)+16+blue)&&w<=h+2;      // blue panes, not blue bricks, are glass whatever holds them
                    const auto look=[&](int x,int y){const Color k=a.get(x,y);bar|=!props::ink(k)||bright(k)>bright(q.c)+40;};
                    if(beside)for(int x=q.x1+1,y=(std::max(q.y0,o.y0)+std::min(q.y1,o.y1))/2;x<o.x0;x++)look(x,y);
                    else for(int y=q.y1+1,x=(q.x0+q.x1)/2;y<o.y0;y++)look(x,y);
                    if(!bar)continue;
                }
                row+=beside;used[j]=1;n++;q={std::min(q.x0,o.x0),std::min(q.y0,o.y0),std::max(q.x1,o.x1),std::max(q.y1,o.y1),q.c};
                if(n==6)break;
            }
            // Neither a ladder nor a long row, a grille or a sheet of tin, nor the two handles of a door.
            if(n%2||row<2||(row==n&&n>2)||(n==2&&w<=h&&(w+1)*(h+1)<24))continue;
            const float y=(q.y0+q.y1+1)*.5f,lean=std::max(0.f,p.eave-y)*(1-p.pitch);
            windows.push_back({p.x+(q.x0+q.x1+1)*.5f,p.y+p.h-y-lean,p.z-lean,std::max(q.x1-q.x0,q.y1-q.y0)*.5f+1.f,q.c});
        }
    }
    using Mat=std::array<float,16>;
    static Mat multiply(const Mat& a,const Mat& b){
        Mat r{};for(int c=0;c<4;c++)for(int i=0;i<4;i++)for(int k=0;k<4;k++)r[c*4+i]+=a[k*4+i]*b[c*4+k];return r;
    }
    float phi=.62f; // camera elevation
    // The art is drawn in its own oblique perspective, so the camera adds next to none:
    // whatever is straight or upright in the original stays so all over the screen.
    static float depthOf(const Scene&){return 1.f;}
    // Near the two plateau exits the party is only a few pixels from
    // the edge. Reduce perspective there so the far corners stay on the
    // terrain without pushing the party out of view on the near side.
    static float lens(const Scene& s){return s.stage.id==14||s.stage.id==21?120.f:24.f;}
public:
    bool ready(){return start();}
    // Fills the spare set with the next map for about so many milliseconds. True when show() may follow.
    bool fill(const Stage& st,Ready& ready,double budget){
        if(!start()||!st.heights.w||ready.shape.empty()&&next.filling!=st.ground.pixel.data())return true;
        SDL_Window* heldWindow=SDL_GL_GetCurrentWindow();SDL_GLContext held=SDL_GL_GetCurrentContext();
        if(SDL_GL_MakeCurrent(window,context)!=0)return true;
        BindVertexArray(vao);
        if(next.filling!=st.ground.pixel.data()){
            next.work=std::move(ready);next.filling=st.ground.pixel.data();next.step=0;next.shownArt=nullptr;
        }
        const auto from=std::chrono::steady_clock::now();
        std::swap<Loaded>(*this,next);
        bool done=false;
        // The ground comes in big pieces, one each time. The things on it are small.
        do{done=loadStep(st);glFinish();}
        while(!done&&(step>6||budget>=10)&&std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-from).count()<budget);
        std::swap<Loaded>(*this,next);
        SDL_GL_MakeCurrent(heldWindow,held);
        return done;
    }
    void show(){
        if(!next.shownArt)return;
        std::swap<Loaded>(*this,next);lastPatch.clear();lastBeside.clear();arriving=true;
        next.shownArt=next.filling=nullptr;next.shownId=-1;
    }
    std::array<float,2> project(const Scene& s,float x,float up,float z)const{
        const float groundScale=depthOf(s),cz=std::cos(phi),sz=std::sin(phi),f=lens(s)*s.height,D=f/s.zoom;
        float dx=x-s.cx,dy=(up-rise)/cz,dz=(z-(s.cy+rise))*groundScale/sz;
        float d=std::max(20.f,D-(dy*sz+dz*cz));
        return {s.width*.5f+dx*f/d,s.height*.5f-(dy*cz-dz*sz)*f/d};
    }
    // The picture that draw() sent off with scene.sendOnly set.
    bool fetch(Scene& s){
        if(!pixelsBack||s.width!=W||s.height!=H||s.frame.pixel.size()!=size_t(W)*H)return false;
        SDL_Window* heldWindow=SDL_GL_GetCurrentWindow();SDL_GLContext held=SDL_GL_GetCurrentContext();
        if(SDL_GL_MakeCurrent(window,context)!=0)return false;
        BindBuffer(GL_PIXEL_PACK_BUFFER,pixelsBack);
        const auto* from=static_cast<const Color*>(MapBufferRange(GL_PIXEL_PACK_BUFFER,0,GLsizeiptr(backSize),GL_MAP_READ_BIT));
        if(from){
            Color* to=s.frame.pixel.data();
            parallel::rows(H,[&](int a,int b){std::copy(from+size_t(a)*W,from+size_t(b)*W,to+size_t(a)*W);});
            UnmapBuffer(GL_PIXEL_PACK_BUFFER);
        }
        BindBuffer(GL_PIXEL_PACK_BUFFER,0);
        SDL_GL_MakeCurrent(heldWindow,held);
        return from!=nullptr;
    }
    // Draws scene.stage and scene.actors into scene.frame.
    bool draw(Scene& s,float time){
        if(!start())return false;
        SDL_Window* heldWindow=SDL_GL_GetCurrentWindow();SDL_GLContext held=SDL_GL_GetCurrentContext();
        if(SDL_GL_MakeCurrent(window,context)!=0)return false;
        BindVertexArray(vao);
        targets(s.width,s.height);
        if(shownId!=s.stage.id||shownKey!=s.stage.key||shownArt!=s.stage.ground.pixel.data())loadMap(s.stage,s.light);
        // Follow the height the party stands on, without jolts on stairs.
        const float want=s.stand(s.left+120,s.top+88),dt=std::clamp(s.now-lastTime,0.f,.1f);
        const bool other=arriving;              // another map than in the picture before
        if(s.now!=lastTime||arriving){
            riseBefore=rise;
            if(std::exchange(arriving,false)||lastTime<0||std::abs(want-rise)>120)riseBefore=rise=want;
            else rise+=(want-rise)*(1-std::exp(-6*dt));
            lastTime=s.now;
        }
        // A picture between two frames shows a height between theirs.
        struct Keep {float& at;float was;~Keep(){at=was;}} keep{rise,rise};
        if(s.moment<1)rise=riseBefore+(rise-riseBefore)*s.moment;
        const float cosE=std::cos(phi),sinE=std::sin(phi),f=lens(s)*s.height,D=f/s.zoom,nearZ=D*.4f,farZ=D*2.4f;
        const float groundScale=depthOf(s),stretchY=1/cosE,stretchZ=groundScale/sinE;
        const float tx=s.cx,ty=rise,tz=s.cy+rise;
        Mat look={1,0,0,0, 0,cosE,sinE,0, 0,-sinE,cosE,0, 0,0,-D,1};
        Mat frustum={2*f/s.width,0,0,0, 0,2*f/s.height,0,0, 0,0,-(farZ+nearZ)/(farZ-nearZ),-1, 0,0,-2*farZ*nearZ/(farZ-nearZ),0};
        const Mat view=multiply(frustum,look);
        const float dark=s.gloom=s.light==2?1.f:night(s);
        // Snow stays white: under a pale, bluish land the sun loses its gold.
        // Nor does a pale blue memory of a meadow turn green in it.
        const auto pale=[](const std::array<float,3>& c,bool memory){
            return std::clamp((.59f*c[1]+.3f*c[0]+.11f*c[2]-.52f)*8,0.f,1.f)*std::clamp((c[2]-c[0]-.01f)*40,0.f,1.f)*
                std::max(std::clamp(1.6f-std::abs(c[1]-(c[0]+c[2])/2)*12,0.f,1.f),memory?std::clamp((c[2]-c[1]+.03f)*30,0.f,1.f):0.f);
        };
        // The bare concrete of the tower stays gray, for all the warm beams between.
        const float bare=s.stage.id>=866&&s.stage.id<=873?.7f:0.f;
        const float memory=s.mooded?pale(moodMean(s),true):0.f,cold=std::max({pale(mean,false),memory,bare});
        const float white=s.stage.room?std::clamp(1.1f-(mean[0]-mean[2])*5,0.f,1.f):cold;
        const bool night=dark>.5f,room=s.stage.room;
        const float L[3]={room?-.55f:-.90f,(room?1.25f:1.3f)-.45f*s.set.low,.55f};
        const float ln=std::sqrt(L[0]*L[0]+L[1]*L[1]+L[2]*L[2]);
        const float l[3]={L[0]/ln,L[1]/ln,L[2]/ln};
        const float reach=.62f*s.width/s.zoom+90;
        const float rl=std::sqrt(l[0]*l[0]+l[2]*l[2]);
        const float r[3]={l[2]/rl,0,-l[0]/rl},u[3]={l[1]*r[2]-l[2]*r[1],l[2]*r[0]-l[0]*r[2],l[0]*r[1]-l[1]*r[0]};
        const float g=1/reach,gz=1/(reach*2.2f);
        Mat sun={r[0]*g,u[0]*g,-l[0]*gz,0, r[1]*g,u[1]*g,-l[1]*gz,0, r[2]*g,u[2]*g,-l[2]*gz,0, 0,0,0,1};
        // Move in whole steps of the shadow map, or the edges crawl as the camera moves.
        for(int i=0;i<2;i++){
            const float at=(sun[i]*tx+sun[4+i]*ty*stretchY+sun[8+i]*tz*stretchZ)*shadowSize/2;
            sun[12+i]=(at-std::floor(at))*2/shadowSize;
        }
        // Only what stands still casts shadows here, and the map of them reaches well past the picture:
        // it holds until the camera has gone some way.
        const auto cell=s.shownRoom();
        const bool apart=s.splitRoom();
        const std::array<float,12> sunKey{look::own()?1.f:0.f,float(s.stage.id),reach,l[0],l[1],l[2],float(props.size()),apart?1.f:0.f,float(cell.x0),float(cell.y0),float(cell.x1),float(cell.y1)};
        const bool castAnew=other||sunKey!=castKey||std::abs(tx-castAt[0])>16||std::abs(ty-castAt[1])>8||std::abs(tz-castAt[2])>16;
        if(castAnew)castKey=sunKey,castAt={tx,ty,tz},castSun=sun;
        else{
            sun=castSun;
            for(int i=0;i<3;i++)sun[12+i]+=sun[i]*(tx-castAt[0])+sun[4+i]*(ty-castAt[1])*stretchY+sun[8+i]*(tz-castAt[2])*stretchZ;
        }

        // Animated tiles are painted onto the ground where they belong.
        glPixelStorei(GL_UNPACK_ALIGNMENT,4);
        std::unordered_map<int,Image> changed;
        // Once per frame: the moments before it show the same tiles.
        if(const bool same=!other&&s.turn&&patchFor==&s&&patchTurn==s.turn;same){
        }else if(patchFor=&s,patchTurn=s.turn;s.patch.size()!=240*160){
            for(auto& p:moving)glDeleteTextures(1,&p.big);
            moving.clear();changedBefore.clear();
        }else{
            std::vector<Color> box(240*160);
            bool painted=false;
            for(int y=0;y<160;y++)for(int x=0;x<240;x++){
                int X=std::clamp(s.left+x,0,mapW-1),Y=std::clamp(s.top+y,0,mapH-1);
                Color c=s.patch[size_t(y)*240+x],b=patchBase[size_t(Y)*mapW+X];
                const int of=s.stage.owner.empty()?-1:s.stage.owner[size_t(Y)*mapW+X];
                if(of>=0&&c){
                    const auto& prop=s.stage.scenery[of];
                    Image& over=changed[of];
                    if(!over.w)over=Image(prop.art.w,prop.art.h);
                    over.put(X-prop.left,Y-prop.top,c);
                    c=0;
                }
                box[size_t(y)*240+x]=c&&b?atmosphere::grade(c,s.light):b;
                painted|=c&&b;
            }
            // The animated cells beside the LCD go on as well, as far as the view reaches.
            std::vector<Scene::Flip> beside;
            for(const auto& c:s.flips){
                if(c.x<0||c.y<0||c.x+16>mapW||c.y+16>mapH||std::abs(c.x+8-s.cx)>s.width*.5f/s.zoom+40||std::abs(c.y+8-s.cy)>s.height*.5f/s.zoom+60)continue;
                Scene::Flip lies{c.x,c.y,Image(16,16)};
                for(int y=0;y<16;y++)for(int x=0;x<16;x++){
                    const int X=c.x+x,Y=c.y+y;const size_t i=size_t(Y)*mapW+X;
                    const Color b=patchBase[i],was=s.stage.original.get(X,Y);
                    Color n=c.art.get(x,y);
                    if(n==was||hd2d::isWaterColor(n))n=0;
                    const int of=s.stage.owner.empty()?-1:s.stage.owner[i];
                    if(of>=0&&n&&!(X>=s.left&&Y>=s.top&&X<s.left+240&&Y<s.top+160)){
                        const auto& prop=s.stage.scenery[of];
                        Image& over=changed[of];
                        if(!over.w)over=Image(prop.art.w,prop.art.h);
                        over.put(X-prop.left,Y-prop.top,n);
                    }
                    if(of>=0)n=0;
                    lies.art.put(x,y,n&&b?atmosphere::grade(n,s.light):b);
                }
                beside.push_back(std::move(lies));
            }
            // And so do the colors that turn. Where the map wears them is looked up once for each.
            if(other||turnsOf!=s.stage.id||turnsKey!=s.stage.key)turnsOf=s.stage.id,turnsKey=s.stage.key,turns.clear(),turnsAt.clear();
            bool fresh=false;
            for(const auto& t:s.turned)fresh|=turns.insert(t[0]).second;
            if(fresh){
                turnsAt.clear();
                for(int y=0;y+16<=mapH;y+=16)for(int x=0,from=-1;x<=mapW;x+=16){
                    bool any=false;
                    for(int j=0;j<16&&!any&&x+16<=mapW;j++)for(int i=0;i<16&&!any;i++)any=turns.count(s.stage.original.get(x+i,y+j))!=0;
                    if(any&&from<0)from=x;
                    if(from>=0&&(!any||x-from>=128))turnsAt.push_back({from,y,x-from}),from=any?x:-1;
                }
            }
            if(!s.turned.empty())for(const auto& [cx,cy,cw]:turnsAt){
                if(cx+cw<s.cx-s.width*.5f/s.zoom-40||cx>s.cx+s.width*.5f/s.zoom+40||std::abs(cy+8-s.cy)>s.height*.5f/s.zoom+60)continue;
                if(cx>=s.left&&cy>=s.top&&cx+cw<=s.left+240&&cy+16<=s.top+160)continue;
                Scene::Flip lies{cx,cy,Image(cw,16)};
                for(int y=0;y<16;y++)for(int x=0;x<cw;x++){
                    const int X=cx+x,Y=cy+y;const size_t i=size_t(Y)*mapW+X;
                    const Color b=patchBase[i],was=s.stage.original.get(X,Y);
                    Color n=0;
                    for(const auto& t:s.turned)if(t[0]==was){n=t[1];break;}
                    const int of=s.stage.owner.empty()?-1:s.stage.owner[i];
                    if(of>=0&&n&&!(X>=s.left&&Y>=s.top&&X<s.left+240&&Y<s.top+160)){
                        const auto& prop=s.stage.scenery[of];
                        Image& over=changed[of];
                        if(!over.w)over=Image(prop.art.w,prop.art.h);
                        over.put(X-prop.left,Y-prop.top,n);
                    }
                    if(of>=0)n=0;
                    lies.art.put(x,y,n&&b?atmosphere::grade(n,s.light):b);
                }
                // A cell that is exchanged as well stays as it was painted for that.
                for(const auto& o:beside)if(o.y==cy&&o.art.w==16&&o.x>=cx&&o.x+16<=cx+cw)
                    for(int y=0;y<16;y++)std::copy_n(&o.art.pixel[size_t(y)*16],16,&lies.art.pixel[size_t(y)*cw+o.x-cx]);
                beside.push_back(std::move(lies));
            }
            const auto asBefore=[&]{
                if(other||changed.size()!=changedBefore.size())return false;
                return std::all_of(changed.begin(),changed.end(),[&](const auto& e){const auto it=changedBefore.find(e.first);return it!=changedBefore.end()&&it->second.w==e.second.w&&it->second.pixel==e.second.pixel;});
            };
            if(!asBefore()){
            for(auto& p:moving)glDeleteTextures(1,&p.big);
            moving.clear();
            for(const auto& p:props)if(auto it=changed.find(p.source);it!=changed.end()){
                const float spot[2]={p.x,p.z-p.y-p.h};
                if(room&&!look::own())grainAt=spot;
                Prop q=p;GLuint art=artTexture(it->second);q.big=bigTexture(art,p.w,p.h,false);glDeleteTextures(1,&art);
                moving.push_back(q);
            }
            changedBefore=std::move(changed);
            }
            const float corner[2]={0,0};
            grainAt=room&&!look::own()?corner:nullptr;
            if(s.left>=0&&s.top>=0&&s.left+240<=mapW&&s.top+160<=mapH&&(box!=lastPatch||beside!=lastBeside)){
                const auto lay=[&](int left,int top,const std::vector<Color>& art,int w=240,int h=160){
                    glBindTexture(GL_TEXTURE_2D,groundArt);
                    glTexSubImage2D(GL_TEXTURE_2D,0,left,top,w,h,GL_BGRA,GL_UNSIGNED_BYTE,art.data());
                    enlarge(groundArt,groundBig,left,top,w,h);
                };
                // What the view leaves behind goes back to the map's own.
                if(lastPainted&&!lastPatch.empty()&&(lastLeft!=s.left||lastTop!=s.top)){
                    for(int y=0;y<160;y++)std::copy_n(&patchBase[size_t(lastTop+y)*mapW+lastLeft],240,&lastPatch[size_t(y)*240]);
                    lay(lastLeft,lastTop,lastPatch);
                }
                for(const auto& c:lastBeside)if(std::none_of(beside.begin(),beside.end(),[&](const auto& n){return n.x==c.x&&n.y==c.y&&n.art.w>=c.art.w;})){
                    const int w=c.art.w;
                    Image own(w,16);
                    for(int y=0;y<16;y++)std::copy_n(&patchBase[size_t(c.y+y)*mapW+c.x],w,&own.pixel[size_t(y)*w]);
                    lay(c.x,c.y,own.pixel,w,16);
                }
                for(const auto& c:beside)
                    if(!(c.x>=s.left&&c.y>=s.top&&c.x+c.art.w<=s.left+240&&c.y+16<=s.top+160))lay(c.x,c.y,c.art.pixel,c.art.w,16);
                lastBeside=beside;
                lay(s.left,s.top,box);
                lastPatch=box;lastLeft=s.left;lastTop=s.top;lastPainted=painted;
            }
            grainAt=nullptr;
        }
        std::vector<Prop> people;std::vector<float> feet;
        if(figures.size()>600){for(auto& [key,t]:figures)glDeleteTextures(1,&t);figures.clear();}
        if(s.passing.w>0)feet={std::round(s.passing.x),std::round(s.passing.y),s.passing.w+.4f,s.passing.h+.4f};
        for(const auto& a:s.actors){
            if(a.noShadow||a.art.w<1)continue;
            const float air=s.airborne(a);
            Prop p;p.w=a.art.w;p.h=a.art.h;p.solid=int(a.art.pixel.size()-std::count(a.art.pixel.begin(),a.art.pixel.end(),0u));
            {
                const auto& drawn=s.sprites32.get(a.art);
                auto& known=figures[s.sprites32.last];
                if(!known)known=fineTexture(drawn);
                p.big=known;
            }
            float base=s.stand(a.left+a.art.w/2,int(a.foot+air));
            p.x=float(a.left);p.y=base+air-.5f;p.z=a.foot+air+base-1.f;p.kind=1;
            // The game shows someone in front of a piece that stands nearer than their feet: they are
            // on its porch or steps, sit at a table, lie in bed or lean over a counter. They go on its front.
            if(air<1)for(const auto& c:s.stage.scenery){
                if(c.foot+2<a.foot||(s.stage.room&&c.foot>a.foot+90)||c.foot+1.f<=p.z-base||(!s.stage.room&&c.foot<=a.foot+2)||!s.shownOver(a,c))continue;
                p.z=c.foot+1.f+base;p.y=base+c.foot-a.foot-.5f;
            }
            p.x+=a.dx;p.z+=a.dy+a.fore;p.y+=a.fore;p.air=air;
            people.push_back(p);
            // The big ones lie down, turn and stand close together: where they touch the ground
            // is where the game put their shadows. A cow seen from the front is big as well.
            const bool broad=a.art.w>=30||std::any_of(s.gbaShadows.begin(),s.gbaShadows.end(),[&](const auto& sh){
                return sh.w>=32&&std::abs(sh.cy-a.foot)<=8&&std::abs(sh.cx-(a.left+a.art.w*.5f))<=6;});
            if(broad&&air<1){
                bool own=false;
                for(const auto& sh:s.gbaShadows){
                    if(sh.cx<a.left||sh.cx>a.left+a.art.w||sh.cy<a.top+a.art.h*.4f||sh.cy>a.foot+6)continue;
                    own=true;
                    const std::array<float,4> spot{std::round(sh.cx+a.dx),std::round(sh.cy+a.dy),sh.w*.5f+.4f,std::max(2.f,std::round(sh.w*.18f))+.4f};
                    bool drawn=feet.size()>=48*4;
                    for(size_t i=0;i+3<feet.size();i+=4)drawn|=std::abs(feet[i]-spot[0])<4&&std::abs(feet[i+1]-spot[1])<4;
                    if(!drawn)feet.insert(feet.end(),spot.begin(),spot.end());
                }
                if(own)continue;
            }
            // Whatever floats above somebody's head has no shade of its own. Who only stands behind their shoulder has.
            const bool aloft=!s.grounded(a)&&std::any_of(s.actors.begin(),s.actors.end(),[&](const Surface& b){
                return &b!=&a&&b.foot>a.foot+6&&b.top<=a.foot+4&&std::abs(2*(a.left-b.left)+a.art.w-b.art.w)<=a.art.w*.7f+6;});
            // Steam, smoke and sparks are drawn without a dark outline, and leave no shade.
            int dim=765,bright=0;
            for(Color c:a.art.pixel)if(c){const int v=(c>>16&255)+(c>>8&255)+(c&255);dim=std::min(dim,v);bright=std::max(bright,v);}
            if(dim*2>bright)continue;
            if(aloft||a.art.w<7||a.art.h<8||feet.size()>=48*4)continue;
            // Whoever climbs a rock face stands on nothing: there the game draws no shadow either.
            const int footX=a.left+a.art.w/2,footY=a.foot-3;
            if(s.stage.cliffs.any()&&footX>=0&&footY>=0&&footX<s.stage.ground.w&&footY<s.stage.ground.h&&
               s.stage.cliffs.map[4*(size_t(footY)*s.stage.ground.w+footX)]>=128&&!s.grounded(a))continue;
            // Nor under somebody who sits in a hot spring up to the neck, amid its steam.
            if(footX>=0&&footY>=0&&footX<s.stage.original.w&&footY<s.stage.original.h&&!s.grounded(a)&&hd2d::isSpringColor(s.stage.original.get(footX,footY)))continue;
            // Two who touch are one picture, but stand on their own feet.
            std::vector<std::array<int,2>> stood;
            for(int x=0;x<a.art.w;x++){
                bool on=false;for(int y=std::max(0,a.art.h-8);y<a.art.h;y++)on|=a.art.get(x,y)!=0;
                if(!on)continue;
                if(!stood.empty()&&x-stood.back()[1]<=7)stood.back()[1]=x+1;else stood.push_back({x,x+1});
            }
            // One in front of something higher up, a sign or a table, has the only feet, well to one side.
            const bool aside=stood.size()==1&&std::abs(stood[0][0]+stood[0][1]-a.art.w)*5>a.art.w*2;
            if(aside&&a.art.w>=30)stood[0]={std::max(0,stood[0][0]-3),std::min(a.art.w,stood[0][1]+3)};
            else if(stood.size()<2||a.art.w<30)stood.assign(1,{0,a.art.w});
            // A boulder lies on the ground with all of its width. Only a little shade shows, on the side away from the light.
            int lying=0;
            for(int x=0;x<a.art.w;x++){bool on=false;for(int y=std::max(0,a.art.h-4);y<a.art.h;y++)on|=a.art.get(x,y)!=0;lying+=on;}
            if(air<=0&&a.art.w>=20&&lying*10>=a.art.w*7){
                for(float v:{std::round(a.left+a.dx+a.art.w*.5f)+2,std::round(a.foot+a.dy)-3,std::round(a.art.w*.5f)+.4f,3.4f})feet.push_back(v);
                continue;
            }
            for(auto [x0,x1]:stood)if(x1-x0>4&&feet.size()<48*4){
                const float wide=std::round(std::clamp((x1-x0)*.48f,5.f,40.f)*(air>0?.8f:1.f));
                for(float v:{std::round(a.left+a.dx+(x0+x1)*.5f),std::round(a.foot+a.dy+air)-1.5f,wide+.4f,std::max(2.f,std::round(wide*.3f))+.6f})feet.push_back(v);
            }
        }

        UseProgram(field);Uniform1i(loc(field,"uFeetCount"),int(feet.size()/4));
        if(!feet.empty())Uniform4fv(loc(field,"uFeet"),int(feet.size()/4),feet.data());
        Uniform1f(loc(field,"uBend"),s.windy?1.f:0.f);Uniform1f(loc(field,"uClay"),s.clay);
        std::vector<float> cloth,hang;
        if(s.windy)for(const auto& c:staging::kCloth)if(c.id==s.stage.id&&cloth.size()<16){
            for(float v:{c.x0,c.y0,c.x1,c.y1})cloth.push_back(v);
            for(float v:{c.piece,c.reach,c.flag?1.f:0.f,0.f})hang.push_back(v);
        }
        Uniform1i(loc(field,"uCloths"),int(cloth.size()/4));
        if(!cloth.empty()){Uniform4fv(loc(field,"uCloth"),int(cloth.size()/4),cloth.data());Uniform4fv(loc(field,"uHang"),int(hang.size()/4),hang.data());}
        Uniform1i(loc(field,"uFirst"),-1);Uniform1i(loc(field,"uPlants"),8);
        enum class Who {all,nobody,only};      // with the people, without them, or just them
        auto pass=[&](bool shade,const Mat& m,Who who=Who::all,bool flip=false){
            Uniform2f(loc(field,"uFlip"),flip?1.f:0.f,0);
            UniformMatrix4fv(loc(field,"uView"),1,GL_FALSE,m.data());
            Uniform1f(loc(field,"uDepthOnly"),shade?1.f:0.f);
            const int spanX=int((shade?reach*1.2f:.75f*s.width/s.zoom)+60),up=int((shade?reach*1.3f:1.0f*s.height/s.zoom/groundScale)+140),down=int((shade?reach:.62f*s.height/s.zoom/groundScale)+120);
            const bool mirror=!room&&!s.stage.relief.w;
            int x0=int(tx)-spanX,x1=int(tx)+spanX,y0=int(s.cy)-up,y1=int(s.cy)+down;
            if(view_.kind>horizon::open)y0=std::max(y0,0);
            if(!mirror){x0=std::max(x0,0);x1=std::min(x1,mapW);y0=std::max(y0,0);y1=std::min(y1,mapH);}
            bind(field,"uArt",0,groundBig);Uniform2f(loc(field,"uSizeOf"),float(mapW),float(mapH));bind(field,"uShape",1,groundShape);bind(field,"uAo",3,groundAo);bind(field,"uDetail",9,groundDetail);
            bind(field,"uClouds",11,cloudArt);Uniform3f(loc(field,"uAdrift"),s.cloudRel+s.cloudDx,s.cloudDown+s.cloudDy,!cloudArt?0.f:horizon::ridges(s.stage.id)||horizon::ledge(s.stage.id)?2.f:1.f);
            bind(field,"uCliff",6,groundCliff);Uniform1f(loc(field,"uCliffs"),groundCliff?1.f:0.f);Uniform2f(loc(field,"uMapSize"),float(mapW),float(mapH));
            bind(field,"uForms",12,groundForm);Uniform1f(loc(field,"uFormed"),groundForm?1.f:0.f);
            const auto& tier=s.stage.cliffs.tier;
            bind(field,"uTiers",13,groundTier);bind(field,"uWho",14,shade?0:shadowWho);Uniform1f(loc(field,"uTiered"),groundTier?1.f:0.f);Uniform1f(loc(field,"uTier"),0);
            Uniform1i(loc(field,"uMirror"),mirror);Uniform1f(loc(field,"uKind"),0);Uniform1f(loc(field,"uWater"),1.f);
            Uniform4f(loc(field,"uOrigin"),0,0,0,0);Uniform1f(loc(field,"uLay"),room?1.f:0.f);Uniform1f(loc(field,"uGround"),1);
            Uniform1i(loc(field,"uMirror"),0);Uniform1f(loc(field,"uGround"),0);Uniform1f(loc(field,"uWater"),0);
            auto one=[&](const Prop& p,float kind){
                if(shade&&p.unshaded)return;
                if(p.x>tx+spanX||p.x+p.w<tx-spanX||p.z<tz-up-100||p.z>tz+down+200)return;
                bind(field,"uArt",0,p.big);bind(field,"uPatch",4,p.patch);Uniform1f(loc(field,"uSort"),float(p.kind));Uniform2f(loc(field,"uSizeOf"),float(p.w),float(p.h));
                Uniform4f(loc(field,"uSpot"),p.x,p.z-p.y+1.f,float(p.h),0);
                Uniform1f(loc(field,"uKind"),kind);Uniform4f(loc(field,"uOrigin"),p.x,p.y,p.z,0);if(flip)Uniform2f(loc(field,"uFlip"),1,p.y-p.air);
                const int footX=int(p.x+p.w*.5f),footY=int(p.z-p.y+1.f);
                Uniform1f(loc(field,"uTier"),tier.empty()||footX<0||footY<0||footX>=mapW||footY>=mapH?0.f:float(tier[size_t(footY)*mapW+footX]));
                Uniform4f(loc(field,"uFold"),float(p.h),p.eave,p.pitch,float(p.w));
                const bool leans=look::own();            // its outline falls from its foot, as it is drawn
                const bool turned=shade&&p.round&&!leans;        // it stands around its middle, not on its front
                if(turned)Uniform4f(loc(field,"uOrigin"),p.x,p.y,p.z-p.w*.25f,0);
                // A tree is about as deep as it is wide, a building half as deep as high.
                const bool slim=p.kind==1||p.w*1.6f<p.h||(!room&&p.h<58&&p.w<p.h*1.2f);
                // A slender tower is open in many places: its outline falls on the ground, not a box.
                const bool sheet=(slim&&(p.kind!=2||(!room&&p.w*1.6f<p.h)))||(leans&&!room&&p.kind==0&&p.h<40);
                Uniform1f(loc(field,"uClear"),p.round||(sheet&&p.kind==2)?p.w*.5f+2.f:p.kind==2?3.f:std::min(26.f,p.w*.5f)+2.f);
                const float deep=p.kind==2?std::clamp(std::min(p.h*.45f,p.w*.6f),20.f,90.f):std::min(12.f,p.h*.4f);   // sheets half a texel apart let no light through
                const int steps=!shade||turned||p.kind==1||(sheet&&!room)?1:p.kind==2?std::max(40,int((deep*p.w*p.h>1e7f?1:2)*deep)):room?32:10;   // a whole texel apart in the largest house, or its shadow alone costs a frame
                Uniform3f(loc(field,"uSlab"),deep,float(steps),shade&&!room&&p.kind==0&&p.h>=40?deep*1.6f:0.f);   // a tall rock is no box
                if(turned||(shade&&sheet&&!leans))Uniform2f(loc(field,"uTurn"),r[0],r[2]);else Uniform2f(loc(field,"uTurn"),0,0);
                // Much of what is painted high indoors is a table top or a seat. A tall house must not put its whole street in the shade.
                Uniform1f(loc(field,"uTall"),!shade||kind>1.5f?0.f:room?std::min(.58f,24.f/p.h):p.h>80?(80+(p.h-80)*.25f)/p.h:0.f);
                DrawInstanced(GL_TRIANGLES,0,p.eave>0?12:6,steps);
            };
            // Props share a plane with the solid ground they were cut from.
            Uniform1f(loc(field,"uPull"),shade?0.f:5.f);
            Uniform1f(loc(field,"uLay"),room&&!shade?1.f:0.f);
            // What stands in front goes first and the ground last, so that hardly a pixel is lit only to be covered.
            if(who!=Who::only){
                std::vector<const Prop*> row;row.reserve(props.size());for(const auto& p:props)row.push_back(&p);
                if(!shade)std::stable_sort(row.begin(),row.end(),[](const Prop* a,const Prop* b){return a->z>b->z;});
                for(const Prop* p:row)one(*p,1);
            }
            if(!shade&&who!=Who::only){Uniform1f(loc(field,"uPull"),6.f);for(const auto& p:moving)one(p,1);}
            Uniform1f(loc(field,"uLay"),0);Uniform1f(loc(field,"uTier"),0);
            if(plantArt&&!flip&&who!=Who::only){
                const int from=int(std::lower_bound(plantZ.begin(),plantZ.end(),tz-up)-plantZ.begin()),to=int(std::upper_bound(plantZ.begin(),plantZ.end(),tz+down+60.f)-plantZ.begin());
                bind(field,"uPlants",8,plantAt);bind(field,"uArt",0,plantArt);Uniform2f(loc(field,"uSizeOf"),256,float(plantH));
                Uniform1f(loc(field,"uKind"),1);Uniform1f(loc(field,"uClear"),1);Uniform1f(loc(field,"uPull"),shade?0.f:5.f);
                Uniform4f(loc(field,"uFold"),0,0,1,0);if(!room)Uniform4f(loc(field,"uSpot"),-9999,-9999,0,0);      // fog and wind where the blade grows, not at the last thing drawn
                Uniform1i(loc(field,"uFirst"),from);Uniform1f(loc(field,"uCasts"),shade?1.f:0.f);
                if(to>from)DrawInstanced(GL_TRIANGLES,0,6,to-from);
                Uniform1i(loc(field,"uFirst"),-1);
            }
            Uniform1f(loc(field,"uPull"),shade?0.f:18.f);
            if(!shade&&who!=Who::nobody)for(const auto& p:people)one(p,2);
            Uniform4f(loc(field,"uFold"),0,0,1,0);Uniform2f(loc(field,"uTurn"),0,0);Uniform3f(loc(field,"uSlab"),0,1,0);
            Uniform1f(loc(field,"uPull"),0);
            if(!shade&&!flip&&who!=Who::only&&x1>x0&&y1>y0){
                bind(field,"uArt",0,groundBig);Uniform2f(loc(field,"uSizeOf"),float(mapW),float(mapH));
                Uniform1i(loc(field,"uMirror"),mirror);Uniform1f(loc(field,"uKind"),0);Uniform1f(loc(field,"uWater"),1.f);Uniform1f(loc(field,"uTier"),0);Uniform1f(loc(field,"uClear"),1);
                Uniform4f(loc(field,"uOrigin"),0,0,0,0);Uniform1f(loc(field,"uLay"),room?1.f:0.f);Uniform1f(loc(field,"uGround"),1);
                const int cols=x1-x0,lines=y1-y0;
                Uniform4i(loc(field,"uRect"),x0,y0,cols,1);
                glDrawArrays(GL_TRIANGLES,0,6*cols*lines);
                Uniform1i(loc(field,"uMirror"),0);Uniform1f(loc(field,"uGround"),0);Uniform1f(loc(field,"uWater"),0);Uniform1f(loc(field,"uLay"),0);
            }
        };
        // Blue changes fastest in the table, so it is the texture's x and the bytes are swapped to match.
        const bool toned=s.tint.on||s.tint.even;
        if(toned&&s.tint.table!=toneHeld){
            toneHeld=s.tint.table;
            if(!toneArt)glGenTextures(1,&toneArt);
            std::vector<Color> turned(toneHeld.size());
            for(int r=0;r<32;r++)for(int g=0;g<32;g++)for(int b=0;b<32;b++)turned[(b*32+g)*32+r]=toneHeld[(r*32+g)*32+b];
            ActiveTextureUnit(GL_TEXTURE10);glBindTexture(GL_TEXTURE_3D,toneArt);glPixelStorei(GL_UNPACK_ALIGNMENT,4);
            TexImage3D(GL_TEXTURE_3D,0,GL_RGBA8,32,32,32,0,GL_BGRA,GL_UNSIGNED_BYTE,turned.data());
            for(auto [k,v]:{std::pair<GLenum,GLint>{GL_TEXTURE_MIN_FILTER,GL_LINEAR},{GL_TEXTURE_MAG_FILTER,GL_LINEAR},{GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE},{GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE},{GL_TEXTURE_WRAP_R,GL_CLAMP_TO_EDGE}})glTexParameteri(GL_TEXTURE_3D,k,v);
        }
        auto tint=[&](GLuint to){
            ActiveTextureUnit(GL_TEXTURE10);glBindTexture(GL_TEXTURE_3D,toned?toneArt:0);
            Uniform1i(loc(to,"uTone"),10);Uniform1f(loc(to,"uToned"),toned?1.f:0.f);
        };
        {const auto only=s.shownRoom();const bool split=s.splitRoom();Uniform4f(loc(field,"uOnly"),split?only.x0-16.f:0.f,split?only.y0-16.f:0.f,split?only.x1+16.f:0.f,split?only.y1+40.f:0.f);}
        static const char* form=std::getenv("M3_HD2D_FORM");   // how strong the shading of form32 is, to compare
        const bool own=look::own();const float ease=look::ease(),bold=own?.5f*ease:sprite32::bold();
        Uniform1f(loc(field,"uTrue"),own?1.f:0.f);Uniform1f(loc(field,"uEase"),ease);
        Uniform1f(loc(field,"uForm"),form?float(std::atof(form)):own?ease:1.f+.35f*bold);Uniform1f(loc(field,"uBold"),bold);
        Uniform1f(loc(field,"uPale"),memory);Uniform1f(loc(field,"uFlat"),s.tint.flat);Uniform1f(loc(field,"uGray"),s.tint.gray);Uniform1f(loc(field,"uLevel"),s.tint.level);Uniform1f(loc(field,"uDay"),s.sunshine);
        Uniform3f(loc(field,"uTarget"),tx,ty,tz);Uniform2f(loc(field,"uStretch"),stretchY,stretchZ);
        UniformMatrix4fv(loc(field,"uSun"),1,GL_FALSE,sun.data());
        Uniform1f(loc(field,"uTime"),time);Uniform1f(loc(field,"uMelt"),room&&s.stage.look.melt?1.f:0.f);Uniform1f(loc(field,"uRoom"),!room?0.f:s.stage.look.cave?.7f:1.f);bind(field,"uRoomLight",7,roomLight);
        glEnable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);glDisable(GL_BLEND);
        ActiveTextureUnit(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,0);Uniform1i(loc(field,"uShade"),2);Uniform1i(loc(field,"uClouds"),11);
        ActiveTextureUnit(GL_TEXTURE5);glBindTexture(GL_TEXTURE_2D,0);Uniform1i(loc(field,"uDepth"),5);BindSampler(5,rawDepth);
        tint(field);
        if(castAnew){
            // Grass that gives way to feet keeps its shadow.
            Uniform1i(loc(field,"uFeetCount"),0);
            BindFramebuffer(GL_FRAMEBUFFER,shadowFbo);glViewport(0,0,shadowSize,shadowSize);glClearColor(0,0,0,0);glClear(GL_DEPTH_BUFFER_BIT|GL_COLOR_BUFFER_BIT);
            pass(true,sun);
            Uniform1i(loc(field,"uFeetCount"),int(feet.size()/4));
        }

        BindFramebuffer(GL_FRAMEBUFFER,msaa);glViewport(0,0,W,H);
        const Color haze=night?0xff283e68u:0xffceeaf6u;
        auto lin=[](int v){return v/255.f*v/255.f;};
        glClearColor(lin(haze>>16&255),lin(haze>>8&255),lin(haze&255),1);
        glClear(GL_DEPTH_BUFFER_BIT|GL_COLOR_BUFFER_BIT);
        // Mirrored ground fills the view unless the map itself has gaps.
        const bool open=holes||room||s.stage.relief.w||view_.kind;
        if(open&&view_.kind){
            // A high plateau looks over its rim; elsewhere the map shows the line itself.
            const float at=view_.kind==horizon::open?0.f:project(s,s.stage.relief.w?(s.stage.id==14?520.f:264.f):s.cx,s.stage.relief.w?float(s.stage.relief.at(s.stage.id==14?520:264,view_.y)):rise,
                                                                 float(view_.y)+(s.stage.relief.w?s.stage.relief.at(s.stage.id==14?520:264,view_.y):rise))[1]/s.res;
            glDisable(GL_DEPTH_TEST);UseProgram(farSky);bind(farSky,"uArt",0,farArt);
            Uniform2f(loc(farSky,"uSize"),float(W),float(H));Uniform1f(loc(farSky,"uPix"),float(s.res));Uniform1f(loc(farSky,"uHorizon"),at);Uniform1f(loc(farSky,"uTime"),time);
            Uniform2f(loc(farSky,"uCam"),s.cx*s.zoom/s.res,s.cy*s.zoom/s.res);Uniform1i(loc(farSky,"uKind"),view_.kind);
            for(auto [n,c]:{std::pair{"uTop",view_.top},{"uLow",view_.low}})Uniform3f(loc(farSky,n),(c>>16&255)/255.f,(c>>8&255)/255.f,(c&255)/255.f);
            tint(farSky);glDrawArrays(GL_TRIANGLES,0,3);
        }else if(open){
        const float line=project(s,s.stage.id==14?520.f:264.f,s.stage.relief.w?float(s.stage.relief.at(s.stage.id==14?520:264,s.stage.id==14?132:324)):0.f,
                               s.stage.id==14?132.f+s.stage.relief.at(520,132):324.f+s.stage.relief.at(264,324))[1]*540/s.height;
        if(!skyArt)skyArt=texture(GL_RGBA8,960,540,GL_BGRA,GL_UNSIGNED_BYTE,nullptr,GL_LINEAR);
        glBindTexture(GL_TEXTURE_2D,skyArt);
        // Painted anew only when it has moved, or for a room's dark once per frame.
        const bool distant=s.stage.relief.w!=0;
        const std::array<int,6> key{s.stage.id,s.light,distant?int(line):0,distant?int((s.cx-264)*.35f):0,distant?int((s.cx-264)*.45f):0,distant?0:int(s.turn)};
        if(other||skyFor!=&s||key!=skyKey||!s.turn)s.drawBackdrop(line),skyFor=&s,skyKey=key,glTexSubImage2D(GL_TEXTURE_2D,0,0,0,960,540,GL_BGRA,GL_UNSIGNED_BYTE,s.backdrop.pixel.data());
        glDisable(GL_DEPTH_TEST);UseProgram(sky);bind(sky,"uSky",0,skyArt);glDrawArrays(GL_TRIANGLES,0,3);
        }
        glEnable(GL_DEPTH_TEST);UseProgram(field);tint(field);
        ActiveTextureUnit(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,shadowMap);
        ActiveTextureUnit(GL_TEXTURE5);glBindTexture(GL_TEXTURE_2D,shadowMap);
        Uniform1f(loc(field,"uCloud"),room?0.f:.09f);
        Uniform3f(loc(field,"uEye"),0,D*sinE,D*cosE);Uniform3f(loc(field,"uL"),l[0],l[1],l[2]);
        // Lit ground keeps the game's exact colors; shadows lean a little blue.
        // Rain clouds leave a cool, even light with hardly a shadow in it.
        // By night the game's own colors are cool already, and gold would turn green.
        const std::array<float,3> under{.84f+.13f*dark,.91f+.06f*dark,1.f},shade{.94f*under[0],.95f*under[1],.97f*under[2]};
        // The scene as it is set: its sun turns golden or pale, its shade deeper.
        const float w=s.set.warm*(1-.5f*dark),gold=std::max(w,0.f),pale_=std::max(-w,0.f);
        const std::array<float,3> sunny{1+.12f*gold-.20f*pale_,1+.01f*gold-.07f*pale_,1-.30f*gold+.10f*pale_},
            shady{(1-.02f*gold-.18f*pale_)*(1-.60f*s.set.deep),(1-.04f*gold-.07f*pale_)*(1-.60f*s.set.deep),(1+.04f*gold+.08f*pale_)*(1-.50f*s.set.deep)};
        auto both=[&](const char* n,std::array<float,3> day,std::array<float,3> moon){for(int i=0;i<3;i++)day[i]+=(moon[i]-day[i])*dark,day[i]+=((n[1]=='S'?under[i]:shade[i])-day[i])*s.wet,day[i]*=n[1]=='S'?sunny[i]:shady[i];Uniform3f(loc(field,n),day[0],day[1],day[2]);};
        if(own){
            // White light and a shade that only cools: the colors stay those of the cartridge.
            const float e=std::min(1.f,2*ease);
            const auto set=[&](const char* n,std::array<float,3> c,const std::array<float,3>& mood){for(int i=0;i<3;i++)c[i]*=1+(mood[i]-1)*ease;Uniform3f(loc(field,n),c[0],c[1],c[2]);};
            set("uAmbient",{1-.42f*e,1-.36f*e,1-.20f*e},shady);set("uSunColor",{1,1,1},sunny);
        }
        else if(room){both("uAmbient",{.60f,.63f,.72f},{.56f,.62f,.80f});both("uSunColor",{1.02f,1.f,.95f+.06f*white},{.94f,1.f,1.08f});}
        else{both("uAmbient",{.42f,.50f,.66f},{.50f,.59f,.82f});both("uSunColor",{1.07f-.07f*cold,1.02f,.90f+.14f*cold},{.95f,1.01f,1.06f});}
        Uniform1f(loc(field,"uDeep"),s.set.deep);Uniform3f(loc(field,"uMood"),sunny[0],sunny[1],sunny[2]);
        std::vector<float> at,color;
        if(dark>.05f&&!room)for(const auto& e:windows){
            if(std::abs(e.x-tx)>.55f*s.width/s.zoom+30||std::abs(e.z-tz)>.8f*s.height/s.zoom+40||at.size()>=192)continue;
            for(float v:{e.x,e.y,e.z,54.f})at.push_back(v);
            for(float v:{lin(e.c>>16&255),lin(e.c>>8&255),lin(e.c&255),e.half})color.push_back(v);
        }
        Uniform1f(loc(field,"uPanes"),dark);Uniform1f(loc(field,"uFoam"),s.stage.id==65?0.f:1.f);
        const bool snowy=s.stage.id>=187&&s.stage.id<=189;      // what is white there lies on the ground
        Uniform1f(loc(field,"uAloft"),!snowy&&(view_.kind==horizon::open||view_.kind==horizon::sea)?1.f:0.f);
        for(const auto& e:lamps.emitters){
            float up=room?s.stage.look.up[size_t(e.y)*mapW+size_t(e.x)]:s.stage.heights.at(int(e.x),int(e.y)),z=e.y+up;
            // Only what reaches into the picture, or the feet of what stands below it.
            const float glow=e.radius*2.4f,tall=.8f*s.height/s.zoom+40+glow;
            if(std::abs(e.x-tx)>.55f*s.width/s.zoom+30+glow||z<tz-tall||z>tz+tall+140||at.size()>=256)continue;
            const float flicker=.9f+.1f*std::sin(time*6+e.x),k=e.strength/96.f*(night?2.2f:room?2.3f:.5f)*flicker;
            for(float v:{e.x,up+3.f,z+5.f,e.radius*2.4f})at.push_back(v);
            for(float v:{lin(e.color>>16&255)*k,lin(e.color>>8&255)*k,lin(e.color&255)*k,0.f})color.push_back(v);
        }
        Uniform1i(loc(field,"uLamps"),int(at.size()/4));
        if(!at.empty()){
            const float x0=tx-1024,z0=tz-1024;
            std::vector<std::array<uint32_t,2>> reaching(64*64);
            for(size_t i=0;i<at.size()/4;i++){
                const bool pane=color[4*i+3]>0;     // it shines onto the ground before the house as well
                const float* e=&at[4*i];const float w=e[3]+1,deep=w/stretchZ;
                const auto cell=[](float v){return std::clamp(int(v/32),0,63);};
                for(int y=cell(e[2]-deep-z0),y1=cell(e[2]+(pane?std::max(deep,16+46/stretchZ):deep)-z0);y<=y1;y++)
                    for(int x=cell(e[0]-w-x0),x1=cell(e[0]+w-x0);x<=x1;x++)reaching[y*64+x][i/32]|=1u<<(i&31);
            }
            if(!nearArt)nearArt=texture(GL_RG32UI,64,64,GL_RG_INTEGER,GL_UNSIGNED_INT,nullptr,GL_NEAREST);
            bind(field,"uNear",16,nearArt);glPixelStorei(GL_UNPACK_ALIGNMENT,4);
            glTexSubImage2D(GL_TEXTURE_2D,0,0,0,64,64,GL_RG_INTEGER,GL_UNSIGNED_INT,reaching.data());
            Uniform2f(loc(field,"uNearAt"),x0,z0);
        }else bind(field,"uNear",16,nearArt);
        if(!at.empty()){Uniform4fv(loc(field,"uLampAt"),int(at.size()/4),at.data());Uniform4fv(loc(field,"uLampColor"),int(at.size()/4),color.data());}
        Uniform1f(loc(field,"uDamp"),s.puddled());Uniform1f(loc(field,"uFog"),s.misty());
        Uniform3f(loc(field,"uFogTone"),.66f-.36f*dark,.74f-.36f*dark,.80f-.20f*dark);
        Uniform1f(loc(field,"uWet"),room?0.f:s.wet);
        // Water shows what stands around it, upside down: drawn into a picture of its own, which the ground looks up.
        const bool pool=s.wettable()&&(s.puddled()>.05f||wetNear(s));
        if(pool){
            const int w=W>960?W/2:W,h=W>960?H/2:H;
            if(!poolFbo)GenFramebuffers(1,&poolFbo);
            BindFramebuffer(GL_FRAMEBUFFER,poolFbo);
            if(!poolColor){
                poolColor=texture(GL_RGBA16F,w,h,GL_RGBA,GL_FLOAT,nullptr,GL_LINEAR);poolDepth=texture(GL_DEPTH_COMPONENT24,w,h,GL_DEPTH_COMPONENT,GL_FLOAT,nullptr,GL_NEAREST);
                FramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,poolColor,0);
                FramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,poolDepth,0);
            }
            glViewport(0,0,w,h);glClearColor(0,0,0,0);glClear(GL_DEPTH_BUFFER_BIT|GL_COLOR_BUFFER_BIT);
            bind(field,"uPool",15,0);
            pass(false,view,room?Who::only:Who::all,true);
            BindFramebuffer(GL_FRAMEBUFFER,msaa);glViewport(0,0,W,H);
        }
        bind(field,"uPool",15,pool?poolColor:0);
        Uniform4f(loc(field,"uPooled"),pool?.46f:0.f,s.zoom/W,1.f/W,1.f/H);
        std::vector<float> rings;
        if(s.wettable())for(const auto& q:s.world.rings)if(rings.size()<24*4)for(float v:{q.x,q.y,std::clamp((s.now-q.at)/life::ringTime,0.f,1.f),std::floor(q.half)+q.strong})rings.push_back(v);
        Uniform1i(loc(field,"uRingCount"),int(rings.size()/4));
        if(!rings.empty())Uniform4fv(loc(field,"uRings"),int(rings.size()/4),rings.data());
        glEnable(GL_MULTISAMPLE);glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
        const bool sways=!s.sway.empty();
        if(sways){
            pass(false,view,Who::nobody);
            if(!landFbo)GenFramebuffers(1,&landFbo);
            BindFramebuffer(GL_FRAMEBUFFER,landFbo);
            if(!landColor){
                landColor=texture(GL_RGBA16F,W,H,GL_RGBA,GL_FLOAT,nullptr,GL_LINEAR);
                FramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,landColor,0);
            }
            BindFramebuffer(GL_READ_FRAMEBUFFER,msaa);
            BlitFramebuffer(0,0,W,H,0,0,W,H,GL_COLOR_BUFFER_BIT,GL_NEAREST);
            BindFramebuffer(GL_FRAMEBUFFER,msaa);
            std::vector<float> aside(H);
            for(int y=0;y<H;y++)aside[y]=s.sway[size_t(int(std::floor((y-H*.5f)/s.zoom+s.cy-float(s.top)))&31)]*s.zoom/W;
            if(swayArt)glDeleteTextures(1,&swayArt);
            swayArt=texture(GL_R32F,1,H,GL_RED,GL_FLOAT,aside.data(),GL_NEAREST);
            pass(false,view,Who::only);
        }else pass(false,view);
        glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
        s.rainStands=true;
        if(s.raining()&&!s.stage.original.pixel.empty()){
            std::vector<const Prop*> made(s.stage.scenery.size());
            for(const auto& p:props)if(p.source>=0&&p.source<int(made.size()))made[p.source]=&p;
            const auto back=[](int v,int n){v%=2*n;if(v<0)v+=2*n;return v<n?v:2*n-1-v;};   // past its edge the ground goes on mirrored
            rain::fall(bars,{s.cx,s.cy,s.zoom},s.width/s.zoom,s.height/s.zoom,time,s.shower.tone,s.shower.amount,s.wet,[&](float x,float y){
                const int X=back(int(std::floor(x)),mapW),Y=back(int(std::floor(y)),mapH);const size_t i=size_t(Y)*mapW+X;
                const Color c=s.stage.original.pixel[i];
                if(X==int(std::floor(x))&&Y==int(std::floor(y))&&!s.stage.owner.empty())if(const int of=s.stage.owner[i];of>=0&&made[of]){
                    const Prop& p=*made[of];
                    const float row=y-(p.z-p.y-p.h),lean=std::max(0.f,p.eave-row)*(1-p.pitch);
                    return rain::Land{p.y+p.h-row-lean,p.z-lean,row<(p.eave>0?p.eave:p.h*(p.kind==2?.8f:.5f))?rain::roof:rain::wall,c};
                }
                const float up=float(s.stage.heights.at(X,Y));
                const bool steep=4*i<s.stage.cliffs.map.size()&&s.stage.cliffs.map[4*i]>96;
                return rain::Land{up,y+up,steep?rain::none:hd2d::isWaterColor(c)?rain::water:rain::land_,s.tint(c)};
            });
            if(!bars.empty()){
                constexpr int wide=1020;
                const int rows=int(bars.size()*3+wide-1)/wide;
                bars.resize(size_t(rows)*wide/3);
                ActiveTextureUnit(GL_TEXTURE0);
                if(!rainArt)rainArt=texture(GL_RGBA32F,wide,rows,GL_RGBA,GL_FLOAT,bars.data(),GL_NEAREST);
                else glBindTexture(GL_TEXTURE_2D,rainArt),glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA32F,wide,rows,0,GL_RGBA,GL_FLOAT,bars.data());
                UseProgram(rainfall);bind(rainfall,"uBars",0,rainArt);
                UniformMatrix4fv(loc(rainfall,"uView"),1,GL_FALSE,view.data());Uniform3f(loc(rainfall,"uTarget"),tx,ty,tz);Uniform2f(loc(rainfall,"uStretch"),stretchY,stretchZ);
                Uniform3f(loc(rainfall,"uEye"),0,D*sinE,D*cosE);Uniform2f(loc(rainfall,"uTexel"),2*s.zoom/W,-2*s.zoom/H);Uniform1f(loc(rainfall,"uPull"),6.5f);
                // The alpha of the picture says what is a character, and stays.
                glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDepthMask(GL_FALSE);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_FALSE);
                DrawInstanced(GL_TRIANGLES,0,6,int(bars.size()));
                glDisable(GL_BLEND);glDepthMask(GL_TRUE);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
            }
        }

        BindFramebuffer(GL_READ_FRAMEBUFFER,msaa);BindFramebuffer(GL_DRAW_FRAMEBUFFER,sceneFbo);
        BlitFramebuffer(0,0,W,H,0,0,W,H,GL_COLOR_BUFFER_BIT,GL_NEAREST);
        glDisable(GL_DEPTH_TEST);UseProgram(blur);
        glViewport(0,0,W/4,H/4);
        for(int i=0;i<4;i++){
            BindFramebuffer(GL_FRAMEBUFFER,glowFbo[i&1]);bind(blur,"uColor",0,i?glow[1-(i&1)]:sceneColor);
            Uniform1f(loc(blur,"uCut"),i?0.f:night?std::min(shine(s),1.05f):1.05f);
            const float k=i<2?1.f:2.2f;Uniform2f(loc(blur,"uStep"),i&1?0.f:k*4/W,i&1?k*4/H:0.f);
            glDrawArrays(GL_TRIANGLES,0,3);
        }
        BindFramebuffer(GL_FRAMEBUFFER,outFbo);glViewport(0,0,W,H);UseProgram(final);
        bind(final,"uColor",0,sceneColor);bind(final,"uBloom",2,glow[1]);
        bind(final,"uLand",3,sways?landColor:0);bind(final,"uSway",4,sways?swayArt:0);Uniform1f(loc(final,"uSways"),sways?1.f:0.f);
        Uniform1f(loc(final,"uTrue"),own?1.f:0.f);Uniform1f(loc(final,"uEase"),ease);
        Uniform1f(loc(final,"uGlow"),(night?.55f:.32f)*(1+2.f*s.set.glow)*(own?ease:1.f));Uniform1f(loc(final,"uFull"),1+s.set.full);Uniform1f(loc(final,"uBold"),bold);Uniform1f(loc(final,"uNight"),dark);Uniform1f(loc(final,"uCold"),white);Uniform1f(loc(final,"uFlat"),s.tint.flat);Uniform1f(loc(final,"uGray"),s.tint.gray);Uniform1f(loc(final,"uRich"),s.tint.rich);
        glDrawArrays(GL_TRIANGLES,0,3);
        glPixelStorei(GL_PACK_ALIGNMENT,4);
        // Through a buffer the card fills by itself, then copied by all workers.
        if(!pixelsBack)GenBuffers(1,&pixelsBack);
        BindBuffer(GL_PIXEL_PACK_BUFFER,pixelsBack);
        if(const size_t need=size_t(4)*W*H;need!=backSize)BufferData(GL_PIXEL_PACK_BUFFER,GLsizeiptr(backSize=need),nullptr,GL_STREAM_READ);
        glReadPixels(0,0,W,H,GL_BGRA,GL_UNSIGNED_BYTE,nullptr);
        if(s.sendOnly){BindBuffer(GL_PIXEL_PACK_BUFFER,0);glFlush();}      // fetch() takes it from there
        else if(const auto* from=static_cast<const Color*>(MapBufferRange(GL_PIXEL_PACK_BUFFER,0,GLsizeiptr(backSize),GL_MAP_READ_BIT))){
            Color* to=s.frame.pixel.data();
            parallel::rows(H,[&](int a,int b){std::copy(from+size_t(a)*W,from+size_t(b)*W,to+size_t(a)*W);});
            UnmapBuffer(GL_PIXEL_PACK_BUFFER);
            BindBuffer(GL_PIXEL_PACK_BUFFER,0);
        }else{
            BindBuffer(GL_PIXEL_PACK_BUFFER,0);
            glReadPixels(0,0,W,H,GL_BGRA,GL_UNSIGNED_BYTE,s.frame.pixel.data());
        }
        // Test aid: whoever the original screen shows has to be in this picture too.
        static const bool lost=std::getenv("M3_HD2D_LOST")!=nullptr;
        if(lost)for(const auto& p:people){
            float x0=1e9f,x1=-1e9f,y0=1e9f,y1=-1e9f;
            for(int k=0;k<2;k++){
                const float w[3]={p.x+k*p.w-(tx),(p.y+(1-k)*p.h-(ty))*(stretchY),(p.z-(tz))*(stretchZ)};
                float c[4];for(int r=0;r<4;r++)c[r]=view[r]*w[0]+view[4+r]*w[1]+view[8+r]*w[2]+view[12+r];
                const float x=(c[0]/c[3]*.5f+.5f)*W,y=(.5f-c[1]/c[3]*.5f)*H;
                x0=std::min(x0,x);x1=std::max(x1,x);y0=std::min(y0,y);y1=std::max(y1,y);
            }
            if(x0<0||y0<0||x1>=W||y1>=H||p.solid<40||p.x<s.left||p.x+p.w>s.left+240||p.z-p.y-p.h<s.top-2||p.z-p.y>s.top+160)continue;
            int seen=0;for(int y=int(y0);y<int(y1);y++)for(int x=int(x0);x<int(x1);x++)seen+=(s.frame.pixel[size_t(y)*W+x]>>24)==2;
            const float part=seen/std::max(1.f,(x1-x0)*(y1-y0)*p.solid/(p.w*p.h));
            if(part<.5f)std::fprintf(stderr,"[mother3:lost] map %d at %.0f,%.0f size %dx%d: %.0f%% in the picture\n",s.stage.id,p.x,p.z,p.w,p.h,part*100);
        }
        GLenum bad=glGetError();
        if(bad!=GL_NO_ERROR&&fromPack&&!failed){
            // Not this driver, then. The text always worked, and the next frame uses it.
            std::fprintf(stderr,"[mother3:3d] OpenGL error %x with the prepared shaders\n",bad);
            programs(false);bad=GL_NO_ERROR;shownId=-1;
        }
        SDL_GL_MakeCurrent(heldWindow,held);
        if(bad!=GL_NO_ERROR||failed){
            std::fprintf(stderr,"[mother3:3d] OpenGL error %x, using the CPU view\n",bad);
            s.rainStands=false;failed=true;return false;
        }
        return true;
    }
private:
    std::vector<uint8_t> wetBlocks;
    // Whether there is water in the picture.
    bool wetNear(const Scene& s)const{
        const int across=(mapW+31)/32,down=across?int(wetBlocks.size())/across:0;
        const float reachX=s.width*.5f/s.zoom+16,reachY=s.height*.6f/s.zoom+48;
        for(int y=std::max(0,int(s.cy-reachY)/32);y<down&&y*32<s.cy+reachY;y++)for(int x=std::max(0,int(s.cx-reachX)/32);x<across&&x*32<s.cx+reachX;x++)
            if(wetBlocks[size_t(y)*across+x])return true;
        return false;
    }
    GLuint poolFbo=0,poolColor=0,poolDepth=0;
};
}
