# Objects of the outdoor maps: everything that is not ground, as connected pieces.
import numpy as np, glob, os, pickle, zlib
from scipy import ndimage as ni
from collections import Counter
def load(i):
    b=open(f'idx/{i}.idx','rb').read(); W,H,room,ill=np.frombuffer(b,'<i4',4); n=W*H; o=16
    base=np.frombuffer(b,np.uint8,n,o).reshape(H,W); front=np.frombuffer(b,np.uint8,n,o+n).reshape(H,W); o+=2*n
    pal=np.frombuffer(b,'<u4',256,o); o+=1024; m=n//256
    attr=np.frombuffer(b,'<u4',m,o).reshape(H//16,W//16); tiles=np.frombuffer(b,'<u4',m,o+4*m).reshape(H//16,W//16)
    comp=np.where(front,front,base)
    return dict(id=i,W=W,H=H,room=room,ill=ill,base=base,front=front,comp=comp,pal=pal,attr=attr,tiles=tiles)
def rgbof(m,idx=None):
    c=m['pal'][m['comp'] if idx is None else idx]; a=np.stack([c>>16&255,c>>8&255,c&255],-1).astype(np.uint8); return a
def ground(m):
    walk=np.kron(((m['attr']|m['attr']>>16)&1)==0,np.ones((16,16),bool)); c=m['comp']; n=max(1,walk.sum())
    k=Counter(c[walk].tolist()); a=rgbof(m).max(-1)
    return [i for i,v in k.items() if v>n*.004 and max(m['pal'][i]>>16&255,m['pal'][i]>>8&255,m['pal'][i]&255)>60]
def pieces(m):
    g=ground(m); solid=~np.isin(m['comp'],g)&(m['comp']>0)
    lab,n=ni.label(solid,np.ones((3,3))); out=[]
    for k,s in enumerate(ni.find_objects(lab),1):
        h,w=s[0].stop-s[0].start,s[1].stop-s[1].start; mask=lab[s]==k; a=int(mask.sum())
        if a<60 or h<12 or w<6 or h>230 or w>260: continue
        out.append((s[1].start,s[0].start,w,h,mask))
    return out
if __name__=='__main__':
    import sys
    seen={}
    ids=sorted(int(os.path.basename(f)[:-4]) for f in glob.glob('idx/*.idx'))
    for i in ids:
        m=load(i)
        if m['room'] or m['ill']: continue
        for x,y,w,h,mask in pieces(m):
            nib=(m['comp'][y:y+h,x:x+w]&15)*mask
            key=zlib.crc32(nib.tobytes()+bytes([w&255,h&255]))
            seen.setdefault(key,[]).append((i,x,y,w,h,int(mask.sum())))
    pickle.dump(seen,open('pieces.pkl','wb'))
    print(len(seen),sum(map(len,seen.values())), 'repeated',sum(len(v)>1 for v in seen.values()))
