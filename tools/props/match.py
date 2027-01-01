import numpy as np, pickle, sys, glob, os, zlib
from cut import *
class T: pass
def template(name,i,box,rule='',eave=None,pitch=1.,gaps=(),comp=1,few=.006,tree=0,mask=None,off=None,split='',own=0):
    t=T(); t.name=name; t.map=i; t.box=box; t.eave=eave; t.pitch=pitch; t.tree=tree; t.split=split; t.own=own
    if mask is None: mask,(X,Y)=cut(i,*box,rule=rule,gaps=gaps,comp=comp,few=few)
    else: X,Y=off
    ys,xs=np.nonzero(mask)
    if not len(ys): print('EMPTY',name,i,box); return None
    y0,y1,x0,x1=ys.min(),ys.max()+1,xs.min(),xs.max()+1
    t.mask=mask[y0:y1,x0:x1]; t.x=X+x0; t.y=Y+y0; t.h,t.w=t.mask.shape; t.n=int(t.mask.sum())
    t.nib=(M(i)['comp'][t.y:t.y+t.h,t.x:t.x+t.w]&15).copy(); t.gx=t.x%8; t.gy=t.y%8
    if eave: t.eave=eave-t.y if eave-t.y>2 else None    # a flat front
    v=np.bincount(t.nib[t.mask],minlength=16)
    if v.max()>.62*t.n: t.own=1                   # too plain to be recognized elsewhere
    t.fixed={}; t.at=[]                           # at: more places, (map,x,y)
    rng=np.random.default_rng(zlib.crc32(name.encode())); ys,xs=np.nonzero(t.mask); k=rng.permutation(len(ys))[:32]; t.sy,t.sx=ys[k],xs[k]
    return t
P=96
def place(i,temps,verbose=0):
    if i==260: return []                  # the tower up in the clouds stands on nothing
    """[(template index,x,y)] on map i, back to front"""
    m=M(i);H,W=m['H'],m['W']; nib=np.full((H+2*P*3,W+2*P*3),255,np.uint8); Q=3*P; nib[Q:Q+H,Q:Q+W]=m['comp']&15; nib[Q:Q+H,Q:Q+W][m['comp']==0]=254
    cand=[]
    for k,t in enumerate(temps):
        if t.h>Q or t.w>Q or t.own or i in t.fixed: continue
        ys=np.arange(t.gy-t.h//8*8,H,8); xs=np.arange(t.gx-t.w//8*8,W,8); hit=np.zeros((len(ys),len(xs)),np.uint8); inside=np.zeros_like(hit)
        want=t.nib[t.sy,t.sx]
        for sy,sx,v in zip(t.sy,t.sx,want):
            g=nib[np.ix_(ys+sy+Q,xs+sx+Q)]; hit+=g==v; inside+=g!=255
        ok=(inside>=6)&(hit>=np.maximum(5,inside*(.30 if t.tree else .72)))
        for a,b in zip(*np.nonzero(ok)): cand.append((ys[a]+t.h,k,int(xs[b]),int(ys[a])))
    cand.sort(key=lambda c:(-c[0],-temps[c[1]].n))
    front=np.full((H,W),-10**6,int)   # foot of the nearest accepted object
    if 0:                  # clouds painted over the forest
        r,g,b=[m['rgb'][...,j].astype(int) for j in range(3)]; front[(r>130)&(b>170)&(g>110)&(g<200)&(r>g)]=10**6
    clip={}
    got=[]; left=cand
    def view(c):
        f,k,x,y=c;t=temps[k]; X0,Y0,X1,Y1=max(0,x),max(0,y),min(W,x+t.w),min(H,y+t.h)
        s=(slice(Y0-y,Y1-y),slice(X0-x,X1-x)); d=(slice(Y0,Y1),slice(X0,X1)); return t,s,d
    for turn in range(30):
        rest=[];new=0;soft=turn>=6
        for c in left:
            t,s,d=view(c); mk=t.mask[s]; tot=mk.sum()
            if tot<max(24,t.n*(.08 if t.tree else .3)): continue
            free=mk&(front[d]<c[0]); n=free.sum()
            if n<max(20,t.n*(.07 if t.tree else .55)): continue
            same=(t.nib[s]==(m['comp'][d]&15))&free; r=same.sum()/n
            if r>=((.80 if soft and n>150 else .955) if t.tree else (.84 if soft else .93)):
                got.append(c); q=front[d]; q[free]=c[0]; front[d]=q; new+=1
            elif soft and t.tree and t.h>40:
                # Something nearer hides its foot: keep what shows of the crown.
                a=(same.sum(1),free.sum(1)); ca,cb=np.cumsum(a[0]),np.cumsum(a[1]); y0=s[0].start
                good=[j for j in range(int(t.h*.3)-y0,len(ca)) if j>=0 and cb[j]>90 and ca[j]>=.96*cb[j]]
                if good and good[-1]>=8:
                    j=good[-1]+1; got.append(c); clip[c]=y0+j; q=front[d]; u=free.copy(); u[j:]=0; q[u]=c[0]; front[d]=q; new+=1
            elif r>.3 or t.tree: rest.append(c)
        left=rest
        if not new and soft: break
    # Trees half behind a wall: some of their columns are whole.
    for c in left:
        t,s,d=view(c)
        if not t.tree: continue
        free=t.mask[s]&(front[d]<c[0]); same=(t.nib[s]==(m['comp'][d]&15))&free
        a,b=free.sum(0),same.sum(0); good=(a>=12)&(b>=.93*a)
        if a[good].sum()<220 or good.sum()<9: continue
        run=ni.label(good)[0]
        if np.bincount(run[run>0]).max()<9: continue
        got.append(c); f=front[d]; f[same]=c[0]; front[d]=f
    # Objects named on this map stand even where little of them shows.
    up=front>-10**6
    for k,t in enumerate(temps):
        for at in {*([t.fixed[i]] if i in t.fixed else [(t.x,t.y)] if t.map==i else []),*((x,y) for j,x,y in t.at if j==i)}:
            c=(at[1]+t.h,k,*at)
            if c in got: continue
            _,s_,d=view(c); mk=t.mask[s_]
            if i in t.fixed or (up[d]&mk).sum()<.6*mk.sum(): got.append(c); up[d]|=mk
    got=[c for c in got if not(temps[c[1]].name=='rail4b' and c[2:4]==(404,196))]     # rail4c has this corner whole
    got.sort(key=lambda c:c[0]); return [(c[1],c[2],c[3])+((clip[c],) if c in clip else ()) for c in got]
def paint(i,temps,got):
    m=M(i); a=m['rgb'].astype(float); H,W=m['H'],m['W']; l=np.zeros((H,W),bool)
    for n,(k,x,y,*c) in enumerate(got):
        t=temps[k]; X0,Y0,X1,Y1=max(0,x),max(0,y),min(W,x+t.w),min(H,y+t.h); mk=t.mask[Y0-y:Y1-y,X0-x:X1-x]
        col=np.array([(255,60,60),(60,90,255),(255,200,0),(200,60,255),(255,130,0)][k%5]); q=a[Y0:Y1,X0:X1]; q[mk]=m['rgb'][Y0:Y1,X0:X1][mk]*.55+col*.45; l[Y0:Y1,X0:X1]|=mk
    return a.clip(0,255).astype(np.uint8),l
