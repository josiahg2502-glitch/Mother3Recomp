# Last step: the few outlines that color alone cannot tell apart, put right by hand in the finished table.
#   python trim.py [--check]      needs idx/ from dump4; --check just reads and writes the table back
# Where a wing stands in front of a house, the house goes on behind it: seen from the side
# there must be a wall and no gap. props.hpp gives such hidden places the nearest color of their row.
import re,sys,numpy as np
from collections import Counter
F='../../src/hd2d/props_data.hpp'
EDGE=400   # things may hang over the edge of a map
def read(s):
    def body(n): i=s.index(n); return s[s.index('{',i)+1:s.index('};',i)]
    masks=bytes(map(int,re.findall(r'\d+',body('kMasks[]')))); shapes=[]
    for q in re.findall(r'\{([^,}]+),([^,]+),([^,]+),([^,]+),([^,]+),([^}]+)\}',body('kShapes[]')):
        w,h,p=int(q[0]),int(q[1]),int(q[5]); m=np.zeros((h,w),bool)
        for y in range(h):
            n=masks[p]; p+=1
            for _ in range(n): m[y,masks[p]|masks[p+1]<<8:masks[p+2]|masks[p+3]<<8]=1; p+=4
        shapes.append([m,q[2],q[3],int(q[4])])
    maps=[list(map(int,q)) for q in re.findall(r'\{(\d+),(\d+),(\d+)\}',body('kMaps[]'))]
    spots=[list(map(int,q)) for q in re.findall(r'\{(-?\d+),(-?\d+),(-?\d+),(-?\d+)\}',body('kSpots[]'))]
    return shapes,maps,spots
def write(s,shapes,maps,spots):
    def rows(it,n): it=list(it); return '\n'.join(','.join(it[i:i+n])+',' for i in range(0,len(it),n))
    def put(s,n,t): i=s.index('{',s.index(n)); return s[:i+1]+'\n'+t+'\n'+s[s.index('};',i):]
    masks=bytearray(); out=[]
    for m,eave,pitch,kind in shapes:
        out.append(f'{{{m.shape[1]},{m.shape[0]},{eave},{pitch},{kind},{len(masks)}}}')
        for row in m:
            d=np.flatnonzero(np.diff(np.concatenate(([0],row.astype(np.int8),[0])))); masks.append(len(d)//2)
            for a,b in zip(d[::2],d[1::2]): masks+=int(a).to_bytes(2,'little')+int(b).to_bytes(2,'little')
    s=put(s,'kShapes[]',rows(out,6)); s=put(s,'kMaps[]',rows(('{%d,%d,%d}'%tuple(q) for q in maps),10)); s=put(s,'kSpots[]',rows(('{%d,%d,%d,%d}'%tuple(q) for q in spots),12))
    return put(s,'kMasks[]',rows(map(str,masks),40))
class Piece:
    "one outline in the coordinates of a map where it stands"
    def __init__(p,t,i,x,y):
        shapes,maps,spots=t; a,n=next(m[1:] for m in maps if m[0]==i)
        p.k,p.x,p.y,_=next(q for q in spots[a:a+n] if q[1]==x and q[2]==y); p.t=t; p.m=shapes[p.k][0]
        p.Y,p.X=np.mgrid[y:y+p.m.shape[0],x:x+p.m.shape[1]]
    def left(p,n):
        "room for n more columns on the left"
        p.m=np.pad(p.m,((0,0),(n,0))); p.x-=n; p.Y,p.X=np.mgrid[p.y:p.y+p.m.shape[0],p.x:p.x+p.m.shape[1]]
        for q in p.t[2]:
            if q[0]==p.k: q[1]-=n
    def right(p,n):
        "and on the right"
        p.m=np.pad(p.m,((0,0),(0,n))); p.Y,p.X=np.mgrid[p.y:p.y+p.m.shape[0],p.x:p.x+p.m.shape[1]]
    def done(p): p.t[0][p.k][0]=p.m
def art(i,p):
    "the colors of map i under a piece"
    b=open(f'idx/{i}.idx','rb').read(); W,H=np.frombuffer(b,'<i4',2); n=W*H
    a,f=(np.frombuffer(b,np.uint8,n,16+k*n).reshape(H,W) for k in (0,1)); c=np.frombuffer(b,'<u4',256,16+2*n)&0xffffff
    return c[np.where(f>0,f,a)[p.Y,p.X]]
def grow(g,ok):
    "everything in ok that hangs together with g"
    g=g&ok
    while True:
        n=g.copy(); n[1:]|=g[:-1]; n[:-1]|=g[1:]; n[:,1:]|=g[:,:-1]; n[:,:-1]|=g[:,1:]; n&=ok
        if (n==g).all(): return g
        g=n
def lined(m,line):
    "m and the outline that touches it"
    n=np.pad(m,1); return m|line&(n[:-2,1:-1]|n[2:,1:-1]|n[1:-1,:-2]|n[1:-1,2:]|n[:-2,:-2]|n[:-2,2:]|n[2:,:-2]|n[2:,2:])
# What belongs to the ground or to a neighbor and stood up with a thing: a scrap beside the big fir of the forest (2252 of
# them), strips beside crates, bushes with a piece of the next one. Found by the rule in scraps(), each looked at by hand.
# Where the rule would also eat outlines or feet, only the part inside the box (y0,y1,x0,x1) goes, and all of it if '!'.
SCRAPS=[(11,-8,-48),(12,264,336),(12,376,528),(19,240,48),(207,408,640),(207,568,352),(207,280,608),(12,280,544),(7,483,336),
 (7,467,544),(7,355,1168),(180,417,256),(179,385,448),(180,129,352),(17,528,648),(47,598,201),(47,614,27),(31,448,112),
 (2,64,544),(46,976,48),(57,296,64),(9,586,176),(27,606,184),(12,496,65),(97,275,456),(66,277,68),(49,148,259),
 (17,320,318,'!',0,2,0,16),(17,320,318,'',2,6,0,16),(14,416,462,'!',0,2,0,16),(14,416,462,'',2,6,0,16),(16,552,238,'!',0,2,0,22),
 (16,552,238,'',2,6,0,22),(17,300,762,'',0,8,0,84),(326,64,101,'',0,6,0,10),(5,142,219,'!',0,19,0,2),(5,142,219,'!',0,19,18,19),
 (1,383,416,'!',0,16,0,1),(48,289,168,'!',0,23,14,15),(37,416,383,'!',0,30,16,17),(66,371,180,'',0,16,0,39),
 (326,308,489,'!',0,2,0,9),(326,308,489,'!',0,23,27,32)]
def pieces(m):
    "connected pieces, diagonals count, biggest first"
    left=set(zip(*(q.tolist() for q in np.nonzero(m)))); out=[]
    while left:
        todo=[left.pop()]; p=[]
        while todo:
            y,x=todo.pop(); p.append((y,x))
            for q in ((y+a,x+b) for a in (-1,0,1) for b in (-1,0,1)):
                if q in left: left.remove(q); todo.append(q)
        out.append(p)
    return sorted(out,key=len,reverse=True)
def scraps(t):
    """In every eighth copy or more, the color of the ground reaches these parts of an outline from outside. Then
    what no longer hangs together with the thing goes too."""
    shapes,maps,spots=t; want={}
    for i,x,y,*box in SCRAPS:
        try: want.setdefault(Piece(t,i,x,y).k,[]).append(box)
        except StopIteration: pass   # done before, and moved since
    bare={k:np.zeros(shapes[k][0].shape,int) for k in want}; seen={k:b.copy() for k,b in bare.items()}
    for i,a,n in maps:
        L=spots[a:a+n]
        if not any(q[0] in want for q in L): continue
        b=open(f'idx/{i}.idx','rb').read(); W,H=map(int,np.frombuffer(b,'<i4',2)); N=W*H
        base,front=(np.frombuffer(b,np.uint8,N,16+k*N).reshape(H,W) for k in (0,1)); c=np.frombuffer(b,'<u4',256,16+2*N)&0xffffff
        C=np.pad(c[np.where(front>0,front,base)],EDGE); own=np.full(C.shape,-2); own[EDGE:-EDGE,EDGE:-EDGE]=-1
        for j,(k,x,y,r) in enumerate(L):
            m=np.pad(shapes[k][0],1); o=own[y+EDGE-1:y+EDGE-1+m.shape[0],x+EDGE-1:x+EDGE-1+m.shape[1]]
            if r: m[r+1:]=0
            m=m[:o.shape[0],:o.shape[1]]
            o[m&(o>-2)]=j
        free=C[own==-1]; ground=[k for k,v in Counter(free.tolist()).most_common(8) if v>.03*free.size and max(k>>16,k>>8&255,k&255)>60]
        g=np.isin(C,ground)&(own>-2)
        for j,(k,x,y,r) in enumerate(L):
            if k not in want: continue
            m=np.pad(shapes[k][0],1); v=np.s_[y+EDGE-1:y+EDGE-1+m.shape[0],x+EDGE-1:x+EDGE-1+m.shape[1]]
            if own[v].shape!=m.shape: continue   # far over the edge
            mine=(own[v]==j)&m; f=grow(g[v]&~m,g[v]&(~m|mine))&mine; bare[k]+=f[1:-1,1:-1]; seen[k]+=mine[1:-1,1:-1]
    for k,boxes in want.items():
        rule=(bare[k]>0)&(bare[k]>=.12*seen[k]); off=np.zeros_like(rule); m=shapes[k][0]
        if boxes==[[]]:
            p=pieces(m&~rule); off|=m
            for q in p:
                if len(q)>=.2*len(p[0]): off[tuple(zip(*q))]=0
        else:
            for how,y0,y1,x0,x1 in boxes: v=np.s_[y0:y1,x0:x1]; off[v]|=True if how else rule[v]
        shapes[k][0]=m&~off
# Ground seen through a thing or beside it that stood up with it: between the strings of a balloon, under a sign, through
# a scaffold. Each looked at by hand; the number is how big a patch must be, smaller ones may be the thing's own color.
OPENINGS=[(49,546,144,40),(262,215,105,20),(254,360,127,20),(254,148,146,20),(52,198,0,40),(18,68,154,40),(37,761,320,40),
 (259,416,65,3),(255,0,176,40),(28,226,560,40),(473,420,272,40),(255,248,32,40),(46,720,29,40),(262,160,56,6)]
def openings(t):
    shapes,maps,spots=t
    for i,x,y,least in OPENINGS:
        try: p=Piece(t,i,x,y)
        except StopIteration: continue   # done before, and moved since
        b=open(f'idx/{i}.idx','rb').read(); W,H=map(int,np.frombuffer(b,'<i4',2)); N=W*H
        base,front=(np.frombuffer(b,np.uint8,N,16+k*N).reshape(H,W) for k in (0,1)); c=np.frombuffer(b,'<u4',256,16+2*N)&0xffffff
        C=c[np.where(front>0,front,base)]; own=np.full((H,W),-1); a,n=next(m[1:] for m in maps if m[0]==i)
        for j,(k,u,v,r) in enumerate(spots[a:a+n]):
            m=shapes[k][0].copy(); mine=j if (k,u,v)!=(p.k,x,y) else -2
            if r: m[r:]=0
            v0,u0=max(0,v),max(0,u); m=m[v0-v:,u0-u:]; o=own[v0:v0+m.shape[0],u0:u0+m.shape[1]]; o[m[:o.shape[0],:o.shape[1]]]=mine
        free=C[own==-1]; ground=[k for k,n in Counter(free.tolist()).most_common(5) if n>.06*free.size and max(k>>16,k>>8&255,k&255)>72]
        for q in pieces((own==-2)&np.isin(C,ground)):
            if len(q)>=least: v,u=map(np.array,zip(*q)); p.m[v-y,u-x]=0
        p.done()
def edges(t):
    """Trees that stand half or almost wholly outside a map. match.py wants to see more of a thing than that, so they lay flat
    in the ground, or only the foot or the tip of one stood there."""
    shapes,maps,spots=t; new=[]
    fir=Piece(t,11,-8,-48).k; foot=Piece(t,11,265,0).k
    try: tip=Piece(t,12,43,752).k
    except StopIteration: tip=-1   # done before
    def tree(k): return shapes[k][3]==1 and shapes[k][0].sum()>600
    for i,a,n in maps:
        L=[list(q) for q in spots[a:a+n]]; add=[]
        b=open(f'idx/{i}.idx','rb').read(); W,H=map(int,np.frombuffer(b,'<i4',2)); N=W*H
        base,front=(np.frombuffer(b,np.uint8,N,16+k*N).reshape(H,W) for k in (0,1)); c=np.frombuffer(b,'<u4',256,16+2*N)&0xffffff
        C=np.pad(c[np.where(front>0,front,base)].astype(np.int64),EDGE,constant_values=-1); own=np.full(C.shape,-2); own[EDGE:-EDGE,EDGE:-EDGE]=-1
        def at(k,x,y): h,w=shapes[k][0].shape; return np.s_[y+EDGE:y+EDGE+h,x+EDGE:x+EDGE+w]
        for j,(k,x,y,r) in enumerate(L):
            m=shapes[k][0].copy(); o=own[at(k,x,y)]
            if r: m[r:]=0
            o[m[:o.shape[0],:o.shape[1]]&(o>-2)]=j
        free=C[own==-1]; ground=[k for k,v in Counter(free.tolist()).items() if v>.03*free.size]
        for k in sorted({q[0] for q in L if tree(q[0])}):
            m=shapes[k][0]; h,w=m.shape; mine=[(j,q[1],q[2]) for j,q in enumerate(L) if q[0]==k]
            if len(mine)<2: continue
            P=np.array([np.where((own[at(k,x,y)]==j)&m,C[at(k,x,y)],-1) for j,x,y in mine]); pic=np.full((h,w),-1)
            for y,x in zip(*np.nonzero((P>=0).any(0))): z=P[:,y,x]; pic[y,x]=Counter(z[z>=0].tolist()).most_common(1)[0][0]
            for y in range(-h+6,H-5):
                if y%8 not in {q[2]%8 for q in mine}: continue
                for x in range(-w+6,W-5):
                    if x%8 not in {q[1]%8 for q in mine} or (0<=x<=W-w and 0<=y<=H-h): continue
                    if any(abs(q[1]-x)<9 and abs(q[2]-y)<9 and tree(q[0]) for q in L+add): continue
                    f=(pic>=0)&(own[at(k,x,y)]==-1)
                    if f.sum()<30: continue
                    same=C[at(k,x,y)][f]==pic[f]; own_=~np.isin(pic[f],ground)
                    if same.mean()>.9 and own_.sum()>=25 and same[own_].mean()>.9: add.append([k,x,y,0])
        # the foot of the forest tree without its crown, at the top; its tip without the rest, at the bottom
        for q in list(L):
            k,x,y,_=q
            if k==foot and y<8 and any(p[0]==fir for p in L): p=[fir,x-17,y-64,0]
            elif k==tip and y+shapes[k][0].shape[0]==H: p=[fir,x-19,y,0]
            else: continue
            if k==tip: L.remove(q)
            if not any(abs(o[1]-p[1])<9 and abs(o[2]-p[2])<9 and tree(o[0]) for o in L+add): add.append(p)
        for q in add:
            end=lambda q:q[2]+shapes[q[0]][0].shape[0]
            L.insert(next((j for j,o in enumerate(L) if end(o)>end(q)),len(L)),q)
        if add: print(i,add)
        new.append((i,L))
    n0=len(spots); spots.clear()
    for m,(i,L) in zip(maps,new): m[1:]=[len(spots),len(L)]; spots+=L
    return n0<len(spots)
def drop(t,k):
    "a thing that is none: gone from every map"
    shapes,maps,spots=t; new=[]
    for m in maps: L=[q for q in spots[m[1]:m[1]+m[2]] if q[0]!=k]; m[1:]=[len(new),len(L)]; new+=L
    spots[:]=new
def pillars(t):
    """Six tall rocks of the highland had taken the outline of the low heap that looks like their top: the upper half
    stood, the lower one lay in the ground."""
    shapes,maps,spots=t; at={14:((451,348),(275,460)),16:((67,444),(515,444)),465:((67,108),(195,172))}
    try: p=Piece(t,14,451,348)
    except StopIteration: return   # done before
    p.t=None; p.m=np.zeros((54,48),bool); x,y=p.X[0,0]-4,p.Y[0,0]; p.Y,p.X=np.mgrid[y:y+54,x:x+48]
    c=art(14,p); land=np.isin(c,(0xeeac62,0x8be69c,0xc58341,0x945a4a,0x9c624a)); e=np.ones_like(p.m); e[1:-1,1:-1]=0
    m=~grow(e,land); m=grow((p.X==x+24)&(p.Y==y+30),m)
    v,u=np.nonzero(m); shapes.append([m[v.min():v.max()+1,u.min():u.max()+1],'0','1',0]); dx,dy=u.min()-4,v.min()
    for i,a,n in maps:
        for q in spots[a:a+n]:
            if tuple(q[1:3]) in at.get(i,()): q[0]=len(shapes)-1; q[1]+=int(dx); q[2]+=int(dy); q[3]=0
def doubles(t):
    "The same thing cut out twice in one place. Of small ones the smaller is clean, the other has bits of the ground; of buildings and big trees the larger is whole."
    shapes,maps,spots=t; new=[]
    for m in maps:
        L=[tuple(q) for q in spots[m[1]:m[1]+m[2]]]; gone=set()
        for u,p in enumerate(L):
            for v,q in enumerate(L[:u]):
                A,B=shapes[p[0]][0],shapes[q[0]][0]; dx,dy=p[1]-q[1],p[2]-q[2]
                if p[0]==q[0] or max(abs(dx),abs(dy))>4 or {u,v}&gone: continue
                a,b=(np.zeros((max(A.shape[0],B.shape[0])+8,max(A.shape[1],B.shape[1])+8),bool) for _ in (0,1))
                a[4+dy:4+dy+A.shape[0],4+dx:4+dx+A.shape[1]]=A; b[4:4+B.shape[0],4:4+B.shape[1]]=B
                if (a&b).sum()*100<88*max(a.sum(),b.sum()): continue
                gone.add(u if (a.sum()>b.sum())!=(max(a.sum(),b.sum())>1700) else v)
        L=[list(q) for k,q in enumerate(L) if k not in gone]; m[1:]=[len(new),len(L)]; new+=L
    spots[:]=new
def rounds(t):
    "Shells, tents, domes and towers are as deep as they are wide, and cast the shadow of their outline: kind 4."
    at={13:(386,221),95:(398,125),42:(466,388),78:(258,304),79:(129,344),5:(512,163),7:((340,893),(324,1021)),26:(273,139),
        262:((257,314),(160,56)),49:(96,104),259:(85,18),256:(455,32)}
    for i,a,n in t[1]:
        for q in t[2][a:a+n]:
            if i in at and (tuple(q[1:3])==at[i] or tuple(q[1:3]) in at[i]) and t[0][q[0]][3]==2: t[0][q[0]][3]=4
# Trees, bushes and cacti that touch a cliff, a wall or the edge of their map: run.py had seen too little of them, so they
# lay flat in the ground. Known things first: maps, x, y, a map and place where the same one stands, and ground that is not to come along.
AGAIN=[((191,),273,368,191,417,256,0x6a5229,0x418362),((180,),273,368,191,417,256),((891,),289,192,891,289,224,0x6a5229,0x418362),((17,),628,698,17,292,762,0x299ca4,0x10838b,0x297339),((221,),133,630,9,133,630)]
# The rest is cut out by color: maps, box, smallest piece, its colors, the color of its outline.
BUSH=(0x31bd73,0x20a462,0x087b4a,0x29ac6a); BURNT=(0x52316a,0x29294a,0x623973,0x390818,0x4a0818,0x6a0818,0x731020,0xa42941,0xbd5273,0x7b1831)
CACTUS=(0x739c39,0x83c54a,0x396231,0x6a9452,0x83c56a,0x396239)
FLAT=[((57,72),(127,0,154,31),40,(0x6a41ac,0x522994,0x392062,0x6a52c5,0x202020),0x292929),
 ((15,),(294,144,384,190),200,BURNT,0x001818),((15,),(374,162,466,210),200,BURNT,0x001818),((15,),(384,126,476,174),200,BURNT,0x001818),
 ((15,),(750,426,768,472),20,BURNT,0x001818),((17,85,90),(752,762,768,796),12,(0x4a9c5a,0x297339,0xc58341,0xd59452,0x835a41),0x313131),
 ((74,),(494,164,512,192),20,(0x4a9c5a,0x297339,0x4ac573),0x313131),((87,),(66,316,146,362),200,BUSH,0x202020),((87,),(208,398,306,437),200,BUSH,0x202020),
 ((87,),(380,300,458,352),200,BUSH,0x202020),((87,),(334,370,372,420),200,BUSH,0x202020),((465,),(110,334,142,368),30,CACTUS,0x313131),
 ((465,),(402,366,434,392),8,CACTUS,0x313131),((21,406,407),(480,686,500,720),30,CACTUS,0x313131),((21,77,406,407),(634,464,652,500),30,CACTUS,0x313131)]
# Where the top of one burnt crown covers the next: first and last column in the rows from 162 on.
TOP=((413,417),(408,419),(408,421),(406,421),(406,420),(405,421),(405,425),(405,427),(403,428),(401,431))
def flat(t):
    shapes,maps,spots=t; here={i:[list(q) for q in spots[a:a+n]] for i,a,n in maps}; end=lambda q:q[2]+shapes[q[0]][0].shape[0]
    def stand(i,q):
        L=here[i]
        if any(abs(o[1]-q[1])<3 and abs(o[2]-q[2])<3 and shapes[o[0]][0].shape==shapes[q[0]][0].shape for o in L): return   # done before
        L.insert(next((j for j,o in enumerate(L) if end(o)>end(q)),len(L)),q); print('stands now',i,q[1:3])
    for ids,x,y,i,u,v,*soil in AGAIN:
        if any(abs(q[1]-x)<3 and abs(q[2]-y)<3 for q in here[ids[0]]): continue   # done before
        k=Piece(t,i,u,v).k
        if soil:
            m=shapes[k][0]; Y,X=np.mgrid[y:y+m.shape[0],x:x+m.shape[1]]; p=type('at',(),{'Y':Y,'X':X}); g=np.isin(art(ids[0],p),soil)
            if g[m].any(): e=np.pad(m,1); g=grow(np.pad(g,1)&~e|~e,~e|np.pad(g,1))[1:-1,1:-1]&m; shapes.append([m&~g,*shapes[k][1:]]); k=len(shapes)-1
        for i in ids: stand(i,[k,x,y,0])
    for q in here[891]:
        if q[1:]==[321,176,22]: q[3]=0   # the one between them showed its crown only
    for ids,(x0,y0,x1,y1),least,core,line in FLAT:
        i=ids[0]; b=open(f'idx/{i}.idx','rb').read(); W,H=map(int,np.frombuffer(b,'<i4',2)); N=W*H
        base,front=(np.frombuffer(b,np.uint8,N,16+k*N).reshape(H,W) for k in (0,1)); c=np.frombuffer(b,'<u4',256,16+2*N)&0xffffff
        C=c[np.where(front>0,front,base)][y0:y1,x0:x1]; free=np.ones(C.shape,bool)
        for k,x,y,r in here[i]:
            m=shapes[k][0]; Y,X=np.nonzero(m if not r else m&(np.arange(m.shape[0])[:,None]<r)); Y=Y+y-y0; X=X+x-x0; o=(Y>=0)&(X>=0)&(Y<y1-y0)&(X<x1-x0); free[Y[o],X[o]]=0
        if (x0,y0)==(374,162):
            for v,(a,b) in enumerate(TOP): free[v,:a-x0]=free[v,b+1-x0:]=0
        m=np.zeros(C.shape,bool)
        for q in pieces(np.isin(C,core)&free):
            if len(q)>=least: m[tuple(zip(*q))]=1
        if not m.any(): continue   # done before
        for _ in range(4 if core is BURNT else 1): m=lined(m,(C==line)&free)   # the burnt ones have black hollows
        v,u=np.nonzero(m); shapes.append([m[v.min():v.max()+1,u.min():u.max()+1],'0','1',0])
        for j in ids: stand(j,[len(shapes)-1,x0+int(u.min()),y0+int(v.min()),0])
    spots.clear()
    for m in maps: m[1:]=[len(spots),len(here[m[0]])]; spots+=here[m[0]]
def bare(t):
    """A tree that stands in the open has at its rim what elsewhere the next tree hides: there its outline held a piece of
    the ground, and that stood up with it. Each such place gets an outline of its own."""
    shapes,maps,spots=t; made={}; count=0
    for i,a,n in maps:
        L=spots[a:a+n]
        if not any(shapes[q[0]][3]==1 for q in L): continue
        b=open(f'idx/{i}.idx','rb').read(); W,H=map(int,np.frombuffer(b,'<i4',2)); N=W*H
        base,front=(np.frombuffer(b,np.uint8,N,16+k*N).reshape(H,W) for k in (0,1)); c=np.frombuffer(b,'<u4',256,16+2*N)&0xffffff
        C=np.pad(c[np.where(front>0,front,base)].astype(np.int64),EDGE,constant_values=-1); own=np.full(C.shape,-2); own[EDGE:-EDGE,EDGE:-EDGE]=-1
        at=lambda q:np.s_[q[2]+EDGE:q[2]+EDGE+shapes[q[0]][0].shape[0],q[1]+EDGE:q[1]+EDGE+shapes[q[0]][0].shape[1]]
        for j,q in enumerate(L):
            m=shapes[q[0]][0].copy(); o=own[at(q)]
            if q[3]: m[q[3]:]=0
            o[m[:o.shape[0],:o.shape[1]]&(o>-2)]=j
        mine=lambda j,q:own[at(q)].shape==shapes[q[0]][0].shape and shapes[q[0]][3]==1
        free=Counter(C[own==-1].tolist()); leaf=Counter()
        for j,q in enumerate(L):
            if mine(j,q): leaf.update(C[at(q)][own[at(q)]==j].tolist())
        land=np.isin(C,[k for k,v in free.items() if v>.01*sum(free.values()) and leaf[k]<.02*sum(leaf.values()) and max(k>>16,k>>8&255,k&255)>72])
        for j,q in enumerate(L):
            if not mine(j,q): continue
            m=shapes[q[0]][0]; rim=np.pad(~m,1,constant_values=True); off=grow(rim,rim|np.pad(land[at(q)]&(own[at(q)]==j)&m,1))[1:-1,1:-1]&m
            if off.sum()<6: continue
            left=m&~off; key=(q[0],left.tobytes()); count+=1
            if key not in made: made[key]=len(shapes); shapes.append([left,*shapes[q[0]][1:]])
            spots[a+j]=[made[key],*q[1:]]
    if count: print('ground taken out of',count,'trees,',len(made),'outlines')
def fix(t):
    pillars(t); rounds(t)
    scraps(t); openings(t)
    while edges(t): pass
    # The town house (maps 2, 80, 210) and its two wings, which had kept a strip of its roof and halves of the crates.
    w=Piece(t,2,112,147); X,Y=w.X,w.Y
    w.m&=(Y<176)|(Y>316)|((X>=np.maximum(298-Y,113))&(X<=np.minimum(Y+5,190)))
    w.m&=(Y<192)|(Y>308)|((X>=114)&(X<=189)); w.done()
    try: e=Piece(t,2,578,162); e.left(1)
    except StopIteration: e=Piece(t,2,577,162)   # done before
    X,Y=e.X,e.Y
    e.m|=(X==577)&(((Y>=201)&(Y<=207))|((Y>=325)&(Y<=332)))   # the tips of its eaves
    e.m&=(Y>=163)&((Y>207)|((X>=np.maximum(778-Y,577))&(X<=np.minimum(485+Y,686))))
    e.m&=(Y<=207)|(Y>=325)|((X>=578)&(X<=685)); e.done()
    h=Piece(t,2,128,67); X,Y=h.X,h.Y
    h.m|=(Y>=163)&(Y<272)&((X<190)|(X>=577))&(X<672)
    # Through its balcony one sees the meadow and the path, not a wall.
    c=art(2,h); o=(X>=351)&(X<=416)&(Y>=130)&(Y<=174)
    h.m=np.where(o,~np.isin(c,(0x83f6bd,0xffbd6a,0xd5d58b,0xffc573)),h.m); h.done()
    # The railway station had slits in its roof, and a strip of the road behind it.
    p=Piece(t,46,720,29); c=art(46,p); x,y=p.X-720,p.Y-29
    p.m|=(c!=0xe68b5a)&(((x>=79)&(x<=175)&(y>=83)&(y<=129))|((x>=1)&(x<=79)&(y>=90)&(y<=98)))
    for v,(a,b) in zip(range(13,17),((26,53),(23,56),(21,58),(19,60))): p.m&=(y!=v)|((x>=a)&(x<=b))
    p.done()
    # Flint's barn had the edge of the fence, the crate and the cliff beside it.
    for i in (1,150):
        b=Piece(t,i,270,375); b.m&=(b.X>=272)&(b.X<=383)&(b.Y>=376); b.done()
    # The hollow trunk in the forest had grass, cliff and two boulders on it, and a square hole.
    p=Piece(t,12,522,278); c=art(12,p); x,y=p.X-522,p.Y-278
    ok=np.isin(c,(0x835a94,0x52416a,0x202020,0x39294a,0xa47bb4,0x292041))
    ok&=(y<62)|(y>87)|(x<=np.interp(y,(62,66,71,74,76,78,80),(101,103,106,108,110,111,112)))
    ok&=((x>7)|(y>=104))&((x<122)|(c!=0x202020)); p.m=grow((x==60)&(y==40),ok); p.done()
    p=Piece(t,12,501,356); p.right(31-p.m.shape[1]); c=art(12,p); x,y=p.X,p.Y   # one of them was cut in half
    m=np.isin(c,(0x835a94,0xa47bb4,0x52416a,0x4a316a,0x10105a))&(y<382); p.m=grow((x==515)&(y==370),lined(m,(c==0x202020)&(y<382))); p.done()
    # The shell homes stood there twice, once with scraps of the lake, and lacked the tip or had two pale stones of the bank.
    # The one in the lake is whole, and all but two are like it. The snowy one had a strip of ice.
    k=Piece(t,13,386,221).k; homes=((258,304),(258,301),(398,125),(402,125),(510,125),(514,125),(386,221)); bad=set()
    for i,a,n in t[1]:
        if i in (13,78,95,98,173,174,176,181):
            for q in t[2][a:a+n]:
                if tuple(q[1:3]) in homes and q[0]!=k: bad.add(q[0])
    for i,a,n in t[1]:
        for q in t[2][a:a+n]:
            if q[0] in bad and tuple(q[1:3]) in ((258,304),(398,125),(510,125)): q[0]=k; q[1]+=4*(q[1]!=258); q[2]-=3*(q[1]==258)
    for o in bad: drop(t,o)
    p=Piece(t,79,129,344); c=art(79,p); p.m&=~((p.X>=190)&(p.Y<=391))&~(((c&255)>200)&(c>>16<48)); p.m=grow((p.X==170)&(p.Y==420),p.m); p.done()
    # The tall desert rock lacked its right shoulder.
    p=Piece(t,23,513,1070); c=art(23,p); e=np.ones_like(p.m); e[1:-1,1:-1]=0
    p.m=~grow(e,np.isin(c,(0xeeac62,0x8be69c))); p.done()
    # The elephant tower had pieces of the cliff behind it.
    p=Piece(t,49,96,104); c=art(49,p); m=lined(np.isin(c,(0x7b9494,0xcddede,0xa4c5bd,0x526a6a,0xf6f6ff)),c==0x292929)
    m=grow((p.X==128)&(p.Y==160),m); m[95:]|=p.m[95:]; p.m=m; p.done()
    # The shade painted around a foot lies on the ground: the forest trees, the burning ones and a sign had it standing.
    for i,x,y,top,shade in ((81,313,992,0,(0x831029,0x621020)),(15,704,7,60,(0x621020,)),(473,420,272,42,(0xbd7352,))):
        p=Piece(t,i,x,y); p.m&=(p.Y-y<top)|~np.isin(art(i,p),shade); p.done()
    # The stump of a fallen tree had been cut in half: seven of its columns lay on the ground.
    try:
        p=Piece(t,17,300,762); n=p.m.shape[1]; p.left(8); c=art(17,p); new=np.zeros_like(p.m); new[:,:8]=1
        p.m|=grow(np.pad(p.m[:,8:9],((0,0),(8,n-1))),np.isin(c,(0xc58341,0xd59452,0x835a41,0x313131))&(new|p.m)&(p.Y>=782)); p.done()
    except StopIteration: pass   # done before
    # Three legs of a root in the jungle stood up while the rest of it lies on the ground.
    try: drop(t,Piece(t,179,953,988).k)
    except StopIteration: pass
    # Crates had grass on their corners.
    p=Piece(t,6,623,112); c=art(6,p).astype(int); p.m&=~((c>>8&255)>(c>>16&255)+40); p.done()
    flat(t); doubles(t); bare(t); trunks(t); boxes(t); bench(t)
def trunks(t):
    "a burning tree stood up to its branches only and left its trunk on the ground: each gets what its own place shows of it"
    shapes,maps,spots=t; whole=Piece(t,82,368,183); good=art(82,whole); new={}
    for i,a,n in maps:
        if i not in (15,81,82,83): continue
        for q in spots[a:a+n]:
            m=shapes[q[0]][0]
            if q[0]==whole.k or m.shape!=whole.m.shape: continue
            b=open(f'idx/{i}.idx','rb').read(); W,H=np.frombuffer(b,'<i4',2)
            Y,X=np.mgrid[q[2]:q[2]+m.shape[0],q[1]:q[1]+m.shape[1]]; on=(Y>=0)&(Y<H)&(X>=0)&(X<W)
            p=Piece(t,i,q[1],q[2]); p.Y,p.X=Y.clip(0,H-1),X.clip(0,W-1)
            add=whole.m&(art(i,p)==good)&on; add[:57]=0; add=grow(m|add,m|add)&~m
            if add.sum()<20: continue
            n2=m|add; key=n2.tobytes()
            if key not in new: new[key]=len(shapes); shapes.append([n2]+shapes[q[0]][1:])
            q[0]=new[key]
def boxes(t):
    "the lower one of two flower boxes at the station lay on the ground while the upper one stood"
    shapes,maps,spots=t; up=Piece(t,37,688,383); m=np.tile(up.m[-1],(31,1)); e=np.flatnonzero(m[-1]); m[-1,e[[0,-1]]]=0; k=None
    def below(i,x,y): p=Piece(t,i,x,y); p.Y,p.X=np.mgrid[y+30:y+61,x:x+m.shape[1]]; return art(i,p)[:,1:-1]
    good=below(37,688,383)
    for at,(i,a,n) in enumerate(maps):
        for q in list(spots[a:a+n]):
            lower=[i2 for i2 in spots[a:a+n] if i2[1]==q[1] and i2[2]==q[2]+30]
            if q[0]!=up.k or lower or (below(i,q[1],q[2])!=good).mean()>.1: continue
            if k is None: k=len(shapes); shapes.append([m]+shapes[up.k][1:])
            spots.insert(maps[at][1]+maps[at][2],[k,q[1],q[2]+30,0]); maps[at][2]+=1
            for later in maps:
                if later[1]>a: later[1]+=1
def bench(t):
    "the underside and one leg of a bench with a sign belonged to the chimney of the house in front of it"
    shapes,maps,spots=t
    try: p=Piece(t,33,547,128)
    except StopIteration: return
    if p.m.shape[0]!=11: return   # done before
    house=Piece(t,33,545,139); c=art(33,house); X,Y=house.X,house.Y
    mine=house.m&((Y<140)|((X<551)&(Y<143))); house.m&=~((Y<140)|((X<563)&(Y<143))); house.done()
    m=np.zeros((15,p.m.shape[1]),bool); m[:11]=p.m
    for y,x in zip(Y[mine],X[mine]):
        if 0<=x-547<m.shape[1]: m[y-128,x-547]=1
    p.m=m; p.done()
if __name__=='__main__':
    s=open(F,encoding='utf-8',newline='').read(); nl='\r\n' if '\r\n' in s else '\n'; s=s.replace('\r\n','\n')
    t=read(s); check='--check' in sys.argv
    if not check: fix(t)
    o=write(s,*t)
    if check: print('same' if o==s else 'DIFFERENT')
    else: open(F,'w',encoding='utf-8',newline='').write(o.replace('\n',nl))
