#pragma once
// Rock faces: faint broken strata, a lit rim, grass hanging over the rim, dark at the foot.
// Needs uArt, uSizeOf, uTone and hash() of the field shader; the map is cliffs::Cliffs.
inline const char* const kCliffs=R"(
uniform sampler2D uCliff; uniform float uCliffs; uniform vec2 uMapSize;
float cnoise(vec2 p){ vec2 i=floor(p),f=fract(p); f=f*f*(3.-2.*f);
    return mix(mix(hash(i),hash(i+vec2(1,0)),f.x),mix(hash(i+vec2(0,1)),hash(i+vec2(1,1)),f.x),f.y); }
// How much of the sun the cliffs leave to a spot, and to things "high" above it.
// Past the left and right edge the land is a mirror image, but its shadows fall the same way as here.
float cliffSun(vec2 at,float high){ if(uCliffs<.5) return 1.; vec2 q=at/uMapSize; return 1.-smoothstep(.6,2.2,(q.x==clamp(q.x,0.,1.)?texture(uCliff,q).a:texture(uForms,q).a)*63.75-high); }
// A tree or a stone stands in a cliff's shade as a whole, as people do. Only a building is broad enough for the edge of it.
float thingSun(){
    float z=uOrigin.z-uOrigin.y-1.,high=vWorld.y-uOrigin.y;
    if(uKind<1.5&&(uSort>1.5||uFold.w>110.)) return cliffSun(vec2(vWorld.x,z),high);
    float sun=0.; for(int i=0;i<5;i++) sun+=cliffSun(vec2(uOrigin.x+uFold.w*(.2+.15*float(i)),z),0.);
    return clamp(sun/5.,0.,1.);
}
// Changes the paint; the result is the light left in corners.
float cliffs(inout vec3 c,vec2 uv){
    vec4 m=texture(uCliff,(floor(uv)+.5)/uSizeOf); float kind=m.r*255.;
    if(kind<16.) return 1.;
    if(uTrue>.5){                                 // the rock as it is drawn: only shade, in whole pixels of the art
        float check=mod(floor(uv.x)+floor(uv.y),2.)*.5+.25, down=m.g*63.75, up=m.b*63.75;
        if(kind<48.) return mix(.62,1.,min(1.,floor(clamp(up/clamp(down*.35,3.,10.),0.,1.)*4.+check)/4.));
        if(kind<96.) return 1.;
        return mix(.62,1.,min(1.,floor(clamp(up/clamp((down+up)*.4,3.,13.),0.,1.)*5.+check)/5.));
    }
    vec2 g=floor(uv*2.)*.5+.25; float fine=g.y-floor(g.y)-.5;
    float check=mod(floor(uv.x*2.)+floor(uv.y*2.),2.)*.5+.25;
    if(kind<48.){                                 // ground at the foot
        float reach=clamp(m.g*63.75*.35,3.,10.), d=m.b*63.75+fine;
        return mix(.52,1.,min(1.,(floor(clamp(d/reach,0.,1.)*4.+check))/4.));
    }
    if(kind<96.){                                 // the lit edge of the plateau
        float d=m.g*63.75-fine; vec3 lit=min(c*vec3(1.16,1.13,1.04)+.02,1.);
        c=mix(c,lit,d<1.6?1.:d<3.&&hash(g)>.5?.6:0.); return 1.;
    }
    float plain=(kind-128.)/127., down=m.g*63.75+fine, up=m.b*63.75-fine, t=0.;
    // Layers of rock: uneven courses that come and go, never the even joints of masonry.
    vec2 w=g+vec2(cnoise(g*vec2(.05,.16)+7.)*13.,cnoise(g*vec2(.045,.035))*22.);
    float r=floor(w.y/8.), fy=w.y-r*8., W=11.+12.*hash(vec2(r,3.)), X=w.x+hash(vec2(r,5.))*50., b=floor(X/W), fx=X-b*W;
    t+=(floor(cnoise(g*vec2(.045,.06)+31.)*4.)-1.5)*.07;
    float gap=cnoise(g*vec2(.13,.2)+3.);
    if(gap>.60){ if(fy<.6) t-=.22; else if(fy<1.2) t+=.11; }
    t*=mix(.45,1.,plain);
    c=mix(vec3(dot(c,vec3(.3,.6,.1))),c,1.12);
    c=t<0.?c*mix(vec3(1),vec3(.50,.44,.50),min(1.,-t)):min(c*mix(vec3(1),vec3(1.34,1.27,1.12),min(1.,t)),1.);
    // What grows on the plateau hangs over its edge.
    float tuft=hash(vec2(floor(uv.x*2.),9.)), blade=cnoise(vec2(uv.x*.22,4.))>.45?tuft*4.:tuft*1.2;
    if(down<blade){ vec2 size=vec2(textureSize(uArt,0)); vec3 top=texelFetch(uArt,ivec2(clamp(vec2(uv.x,uv.y-down-3.5)/uSizeOf*size,vec2(0),size-1.)),0).rgb;
        if(top.g>top.r*1.04&&top.g>top.b*1.02){
            if(uToned>.5) top=texture(uTone,top*(31./32.)+.5/32.).rgb;      // in the colors of the hour
            c=top*(blade-down<.6?.42:.72); return .92; } }
    float shade=1.;
    float under=down<1.?.62:down<2.5?.80:1.;
    float reach=clamp((down+up)*.4,3.,13.);
    shade=mix(.50,1.,min(1.,floor(clamp(up/reach,0.,1.)*5.+check)/5.));
    return shade*under;
}
)";
