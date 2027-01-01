from match import *
import copy
import manual
from blds import B,G
L=pickle.load(open('L.pkl','rb'))
def pc(k,**a):
    i,x,y,w,h,_=L[k][0]; return template(f'p{k}',i,(x-2,y-2,x+w+2,y+h+2),**a)
TREES='1 215 128'
PROPS='''371 376 590 592 0 21 24 40 41 44 45 312 319 368 370 372 378 439 485 491 522 549 550 569 707
30 32 54 195 316 348 355 516 913 915 38 39 42 4 333 607 361 5 6 80 204 380 508 573 581
105 310 99 117 123 100 173 203 122 154 962 161 266 512 580 571 340 349 350 336 359 358 382 383 386 389 390 392
478 481 566 577 578 579 598 632 633 656 704 705 709 711 712 714 716 718 729 733 746 749 751 757 792 814 817 851 854 859 862 866 873
911 912 916 917 924 205 332 237 318 327 328 329 202 293'''
# openings that show the ground behind
SEE={(8,240),(209,270),(150,270),(32,272),(255,218),(255,48),(256,224),(255,414),(262,262),(262,256),(259,80),(51,280)}
def grow(t,place,dy,dx,mask):
    """another outline for t, (dx,dy) from its corner"""
    e=t.eave; t.map,t.x,t.y=place; t.y+=dy; t.x+=dx; t.mask=mask; t.h,t.w=mask.shape; t.n=int(mask.sum()); m=M(t.map)
    t.nib=np.zeros(mask.shape,np.uint8); y0,x0=max(0,-t.y),max(0,-t.x); q=(m['comp'][t.y+y0:t.y+t.h,t.x+x0:t.x+t.w]&15); t.nib[y0:y0+q.shape[0],x0:x0+q.shape[1]]=q
    t.gx,t.gy=t.x%8,t.y%8; t.fixed={i:(x+dx,y+dy) for i,(x,y) in t.fixed.items()}; t.at=[(i,x+dx,y+dy) for i,x,y in t.at]; t.eave=e and e-dy
    ys,xs=np.nonzero(mask); k=np.random.default_rng(zlib.crc32(t.name.encode())).permutation(len(ys))[:32]; t.sy,t.sx=ys[k],xs[k]
def build(learned=1):
    t=[pc(int(k),tree=1) for k in TREES.split()]+[pc(int(k)) for k in PROPS.split()]
    t+=[template('purple2',48,(86,302,138,388),tree=1)]
    for n,(ids,b,ev,p,r) in enumerate(B):
        if ids[0]==24: ids=[228,24]
        if ids[0]==31 and b[1]==137: b=(b[0],141,b[2],b[3])
        if ids[0]==254 and b[0]==366: b=(356,126,430,238)
        g=[x[1:] for x in G if x[0]==ids[0]]
        if (ids[0],b[0]) in SEE: r+='h'
        if (ids[0],b[0])==(2,128): g=[(380,96,450,172,1)]
        if (ids[0],b[0])==(255,218): g=[(252,208,324,256)]
        if (ids[0],b[0])==(259,246): g=[(253,72,270,78),(256,66,270,72),(259,78,270,87),(246,80,272,87)]   # the projector
        if ids[0]==98: g=[(510,118,538,132),(546,118,600,132)]
        x=template(f'b{ids[0]}_{b[0]}',ids[0],b,rule=r,eave=ev,pitch=p,gaps=g)
        if x:
            x.house=1; t.append(x)
            if ids[0]!=30: x.fixed={j:(x.x,x.y) for j in ids}
    for name,i,box,a in manual.items(): t.append(template(name,i,box,**a))
    for n in t:
        if n and n.name=='rail4c': n.fixed={4:(n.x,n.y)}
        if n and n.name in('rail4l','rail4m'): n.fixed={4:(n.x,n.y),33:(n.x,n.y)}
        if n and n.name in('pink255','brown255'): n.fixed={255:(n.x,n.y)}      # half hidden there; the other one is b255_158
        if n and n.name in('signal37','switch37','board37'): n.fixed={37:(n.x,n.y),235:(n.x,n.y)}
    # Isolated pieces: their own outline, everywhere it was seen.
    for name,mask,at in pickle.load(open('picks.pkl','rb')):
        i,x,y=at[0]; w=template(name,i,None,mask=mask,off=(x,y))
        if w: w.at=[tuple(q) for q in at[1:]]; t.append(w)
    # Narrower than its kin, and half behind them: the map trims it (export.py).
    for x in t:
        if x and x.name=='trop': x.at+=[(180,417,256),(191,417,256)]
    # Parts in the colors of what lies behind them.
    for x in t:
        for a,b,c,d in manual.FILL.get(x.name if x else '',()):
            x.mask[max(0,b-x.y):d-x.y,max(0,a-x.x):c-x.x]=1
    # The castle: from the battlements of the upper layer down to the grass or the moat.
    m=M(10); r,g,b=[m['rgb'][...,j].astype(int) for j in range(3)]; soft=((g>r+12)|(b>r+40))
    def wall(name,x0,x1,ya,yb,za,zb):
        k=np.zeros((zb-ya,x1-x0),bool); last=None
        for x in range(x0,x1):
            q=np.nonzero(m['front'][ya:yb,x])[0]; top=ya+q[0] if len(q) else last
            q=np.nonzero(soft[za:zb,x])[0]; bot=za+q[0] if len(q) else zb
            if top is None: continue
            last=top; k[top-ya:bot-ya,x-x0]=1
        k&=~((g>r+30)&(g>b))[ya:zb,x0:x1]
        w=template(name,10,None,mask=k,off=(x0,ya)); w.fixed={j:(w.x,w.y) for j in(10,183,211,212)}; w.wall=1; t.append(w)
    wall('keep',134,640,82,152,225,292); wall('moatA',116,330,488,560,560,612); wall('moatB',440,655,488,560,560,612)
    t=[x for x in t if x]
    for x in t: x.house=getattr(x,'house',0)
    if learned and os.path.exists('learned.pkl'):
        know=pickle.load(open('learned.pkl','rb'))
        for x in t:
            q=know.get(x.name)
            if q: grow(x,*q)
    # The cartridge also mirrors its trees.
    for x in [x for x in t if x.tree and x.name in('cedar','trop','purple2','p215','p1')] if learned else []:
        y=copy.copy(x); y.name+='m'; y.mask=x.mask[:,::-1]; y.nib=x.nib[:,::-1]; y.gx=-(x.x+x.w)%8; y.sx=x.w-1-x.sx; y.map=-1; y.fixed={}; y.at=[]; t.append(y)
    return t
