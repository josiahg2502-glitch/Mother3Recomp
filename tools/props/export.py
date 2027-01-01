# Writes src/hd2d/props_data.hpp: outlines and places, no artwork.
from temps import *
temps=build(); res=pickle.load(open('res.pkl','rb'))
# The gable of the station has the gray of its platform: whole between its edges.
for t in temps:
    if t.name=='station46':
        for y in range(0,121-t.y):
            x=np.nonzero(t.mask[y,:801-t.x])[0]
            if len(x): t.mask[y,x.min():x.max()+1]=1
# Parts of these that no copy shows belong to the thing in front: leave them out.
from guess import hidden
for k,t in enumerate(temps):
    if getattr(t,'name','') in('rail4c','cact28','f1i','f1g') and k in hidden: t.mask=t.mask&~hidden[k]
art=[];shapes=[];masks=bytearray();index={}
def runs(mask):
    out=bytearray()
    for row in mask:
        d=np.flatnonzero(np.diff(np.concatenate(([0],row.astype(np.int8),[0])))); out.append(len(d)//2)
        for a,b in zip(d[::2],d[1::2]): out+=int(a).to_bytes(2,'little')+int(b).to_bytes(2,'little')
    return bytes(out)
def shape(mask,eave,pitch,kind):
    r=runs(mask); key=(r,mask.shape,eave,pitch,kind)
    if key not in index:
        index[key]=len(shapes); art.append(mask.copy()); shapes.append((mask.shape[1],mask.shape[0],eave,pitch,kind,len(masks))); masks.extend(r)
    return index[key]
parts={};sliced=set()
# Between two posts a rail still is as high above the ground as beside them.
TALL={t.map:t.h for t in temps if t.name in('rail4a','rail33a')}
for k,t in enumerate(temps):
    kind=3 if getattr(t,'wall',0) else 1 if t.tree else 2 if t.house or t.h>90 or t.w>120 else 0; e=t.eave or 0; ps=[]
    if t.split:
        n=int(t.split[1:]); H,W=t.mask.shape
        # A rail that runs into the picture is seen from above: it is as high as its posts.
        rail=t.name[:4]=='rail'; lift=22 if rail and t.split[0]=='y' else 0
        tall=TALL.get(t.map,0) if rail and t.split[0]=='x' else 0
        for j in range(0,H if t.split[0]=='y' else W,n):
            # one row more than its own: the next slice covers it, and no crack shows
            q=t.mask[j:j+n+1] if t.split[0]=='y' else t.mask[:,j:j+n]; ys,xs=np.nonzero(q)
            if len(ys)<4: continue
            y0,y1,x0,x1=ys.min(),ys.max()+1,xs.min(),xs.max()+1
            q=np.vstack([q[y0:y1,x0:x1],np.zeros((lift or max(0,tall-(y1-y0)),x1-x0),bool)])
            if t.split[0]=='x': sliced.add(len(shapes))
            ps.append((shape(q,0,1.,0),x0+(0 if t.split[0]=='y' else j),y0+(j if t.split[0]=='y' else 0)))
    else: ps=[(shape(t.mask,e,t.pitch,kind),0,0)]
    parts[k]=ps
spots=[];maps=[];seen={};dropped=[]
for i in sorted(res):
    if i in(39,44,67,68,69,503): continue
    L=[]
    m=M(i); H,W=m['H'],m['W']; nib=np.full((H+400,W+400),255,np.uint8); nib[200:200+H,200:200+W]=m['comp']&15; own=np.full(nib.shape,-1); comp=np.zeros(nib.shape,np.uint8); comp[200:200+H,200:200+W]=m['comp']
    fit=[]
    for n,(k,x,y,*c) in enumerate(res[i]):
        t=temps[k]
        if x<-190 or y<-190 or x+t.w>W+190 or y+t.h>H+190: fit.append(None); continue
        v=np.s_[200+y:200+y+t.h,200+x:200+x+t.w]; fit.append(v); r=c[0] if c else t.h; own[v][:r][t.mask[:r]]=n
    for n,(k,x,y,*c) in enumerate(res[i]):
        t=temps[k]
        if t.tree and fit[n] is not None:
            # A tree behind the edge of a cliff ends where the map says so.
            o,q=own[fit[n]],nib[fit[n]]; see=t.mask&((o==n)|(o==-1))&(q!=255); cp=comp[fit[n]]; hit=np.bincount(cp[see&(q==t.nib)],minlength=256)
            bad=see&(hit[cp]<4); bad=ni.binary_opening(bad,np.ones((3,3)))
            bad=ni.binary_dilation(bad,np.ones((3,3)),iterations=2)&see&(q!=t.nib)        # with the ink of the edge
            if bad.sum()>25:
                g=t.mask&~bad; lab,z=ni.label(g); sz=ni.sum(g,lab,range(1,z+1)); g=np.isin(lab,[j+1 for j in range(z) if sz[j]>24])
                if g.sum()>40: L.append((y+t.h,shape(g,0,1.,1),x,y,0))
                continue
        for s,dx,dy in parts[k]:
            if t.split and fit[n] is not None:
                # A copy of a fence may be shorter: no slice where the map shows none of it.
                w,h=art[s].shape[::-1]; part=np.zeros(t.mask.shape,bool); q=art[s][:t.h-dy,:t.w-dx]; part[dy:dy+q.shape[0],dx:dx+q.shape[1]]=q
                v=part&t.mask&(own[fit[n]]==n)&(nib[fit[n]]!=255)
                if v.sum()>9 and (nib[fit[n]]==t.nib)[v].mean()<.6: dropped.append((i,t.name,x+dx,y+dy)); continue
            L.append((y+dy+shapes[s][1],s,x+dx,y+dy,c[0] if c else 0))
    L.sort(key=lambda q:q[0])
    own={}
    for n,(_,s,x,y,r) in enumerate(L):
        for v,u in zip(*np.nonzero(art[s])): 
            if not r or v<r: own[x+u,y+v]=n
    for (u,v),n in own.items():
        _,s,x,y,r=L[n]
        if s in sliced: seen.setdefault(s,np.zeros(art[s].shape,bool))[v-y,u-x]=1
    if L or i==260: maps.append((i,len(spots),len(L))); spots+=[q[1:] for q in L]
# A slice of a fence that no copy shows belongs to the slice in front.
masks=bytearray()
for s,q in enumerate(shapes):
    m=art[s]&seen[s] if s in seen else art[s]
    shapes[s]=q[:5]+(len(masks),); masks.extend(runs(m))
def rows(it,n):
    it=list(it); return '\n'.join(','.join(it[i:i+n])+',' for i in range(0,len(it),n))
o='''#pragma once
// Generated by tools/props (see docs/HD-3D.md). The outline of everything that
// stands in a landscape and where it stands. No artwork: colors come from the
// cartridge. Masks: per row a count, then start and end of each run.
namespace props {
struct Shape{short w,h,eave;float pitch;unsigned char kind;unsigned at;}; // kind: 0 thing, 1 tree, 2 building, 3 wall, 4 round building
struct Spot{short shape,x,y,rows;};                                       // rows: how much shows above what stands in front, 0 = all
struct MapSpots{short id;unsigned from,count;};
inline const Shape kShapes[]={
'''+rows((f'{{{w},{h},{e},{p:g}{"" if p==1 else "f"},{k},{a}}}' for w,h,e,p,k,a in shapes),6)+'\n};\ninline const MapSpots kMaps[]={\n'+rows((f'{{{a},{b},{c}}}' for a,b,c in maps),10)+'\n};\ninline const Spot kSpots[]={\n'+rows((f'{{{a},{b},{c},{d}}}' for a,b,c,d in spots),12)+'\n};\ninline const unsigned char kMasks[]={\n'+rows(map(str,masks),40)+'\n};\n}\n'
open('../../src/hd2d/props_data.hpp','w').write(o)
print('dropped',dropped)
print(len(shapes),'shapes',len(spots),'spots',len(maps),'maps',len(masks),'mask bytes',len(o)//1024,'KB source')
