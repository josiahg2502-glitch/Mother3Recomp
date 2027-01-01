import numpy as np
from scipy import ndimage as ni
from collections import Counter
from obj import load,rgbof
_m={}
def M(i):
    if i not in _m:
        if len(_m)>40:_m.clear()
        m=load(i); m['rgb']=rgbof(m); m['col']=(m['rgb'].astype(int)*[65536,256,1]).sum(-1); _m[i]=m
    return _m[i]
E8=np.ones((3,3))
def cut(i,x0,y0,x1,y1,rule='',few=.006,gaps=(),comp=1):
    """True where the box shows the object. rule: w water ring, b no brown, c no cream, p no white, n night"""
    m=M(i);H,W=m['H'],m['W']; X0,Y0,X1,Y1=max(0,x0),max(0,y0),min(W,x1),min(H,y1)
    c=m['col']; a=c[Y0:Y1,X0:X1]; h,w=a.shape
    R=[c[max(0,Y0-3):Y0,max(0,X0-3):X1+3],c[Y1:Y1+3,max(0,X0-3):X1+3],c[Y0:Y1,max(0,X0-3):X0],c[Y0:Y1,X1:X1+3]]
    ring=Counter(np.concatenate([r.ravel() for r in R]).tolist()); n=sum(ring.values())
    r,g,b=a>>16&255,a>>8&255,a&255; ink=(r<72)&(g<72)&(b<72)
    ok=np.isin(a,[k for k,v in ring.items() if v>=max(4,int(n*few))])&~ink
    if 'w' in rule: ok|=(b>r+70)&(b>g+20)
    if 'b' in rule: ok&=~(r>g+25)
    if 'c' in rule: ok&=~((r>225)&(r>=g)&(g>b))
    if 'p' in rule: ok&=~((r>225)&(g>225)&(b>225))
    if 'n' in rule: ok&=b>r+135
    if 'g' in rule: ok&=~((g>r+20)&(g>=b))      # green objects on other ground
    seed=np.zeros((h,w),bool)
    for gx0,gy0,gx1,gy1,*only in gaps:
        q=np.s_[max(0,gy0-Y0):gy1-Y0,max(0,gx0-X0):gx1-X0]
        seed[q]=((g>r+10)|((abs(r-255)<8)&(abs(g-189)<10)&(abs(b-106)<16)))[q] if only else 1
    edge=np.zeros((h,w),bool)
    if Y0>0:edge[0]=1
    if Y1<H:edge[-1]=1
    if X0>0:edge[:,0]=1
    if X1<W:edge[:,-1]=1
    if 'k' in rule:                              # a broken outline still holds: only a 3 px wide opening lets ground in
        pad=np.pad(ok|seed,1,constant_values=False)
        for sl,e in (((0,slice(None)),Y0>0),((-1,slice(None)),Y1<H),((slice(None),0),X0>0),((slice(None),-1),X1<W)): pad[sl]=e
        core=ni.binary_erosion(pad,E8,border_value=1); st=np.zeros_like(pad); st[0]=st[-1]=1; st[:,0]=st[:,-1]=1
        got=ni.binary_propagation(st&core,mask=core); out=(ni.binary_dilation(got,E8)&pad)[1:-1,1:-1]|seed
    else: out=ni.binary_propagation(seed|(edge&ok),mask=ok|seed)|seed
    if 'h' in rule:
        out|=np.isin(a,[k for k,v in ring.items() if v>=n*.07])&~ink
    if 'f' in rule:                              # soft edges: whatever is not plain ground, closed and filled
        d=~np.isin(a,[k for k,v in ring.items() if v>=n*.10])
        d=ni.binary_fill_holes(ni.binary_closing(np.pad(d,4),np.ones((3,3)),iterations=2))[4:-4,4:-4]
        out=~ni.binary_opening(d,np.ones((3,3)))
    if 'S' in rule: out=~((a>0)&((np.maximum(np.maximum(r,g),b)-np.minimum(np.minimum(r,g),b)<46)|ink))
    if 'W' in rule: out=~((r>g+15)|ink)
    out|=seed
    s=~out; lit=s&~ink
    near=ni.binary_dilation(lit,np.ones((5,5)))
    thickink=ni.binary_opening(ink&s,np.ones((4,4)))
    solid=s&(lit|near|thickink)
    thick=ni.binary_opening(solid,np.ones((4,4)))
    e2=np.zeros((h,w),bool)
    if Y0>0:e2[0]=1
    if X0>0:e2[:,0]=1
    if X1<W:e2[:,-1]=1
    strip=ni.binary_propagation(e2&s&~thick,E8,mask=s&~thick)
    solid&=~strip
    if 'i' in rule: solid=s.copy()
    lab,k=ni.label(solid,E8)
    if k:
        sz=ni.sum(solid,lab,range(1,k+1)); keep=[int(j)+1 for j in np.argsort(-sz)[:comp] if sz[int(j)]>30]
        solid=np.isin(lab,keep)
    return solid,(X0,Y0)
def show(items,out,C=16,S=120):
    from PIL import Image,ImageDraw
    R=-(-len(items)//C); o=Image.new('RGB',(C*S,R*S),(200,60,200)); d=ImageDraw.Draw(o)
    for k,(name,i,box,mask,(X,Y)) in enumerate(items):
        h,w=mask.shape; im=M(i)['rgb'][Y:Y+h,X:X+w].copy(); im[~mask]=(200,60,200); im=Image.fromarray(im)
        r=min((S-4)/w,(S-14)/h,2); im=im.resize((max(1,int(w*r)),max(1,int(h*r))),Image.NEAREST)
        U,V=k%C*S,k//C*S; o.paste(im,(U+2,V+12)); d.text((U+1,V),str(name),fill=(255,255,255)); d.rectangle((U,V,U+S-1,V+S-1),outline=(90,20,90))
    o.save(out)
