# Compares all copies of a thing: what every copy shows beside its outline belongs to
# it (roots, tips), what the copies disagree on is the ground of the first one.
# run.py first, then this, then run.py again: writes learned.pkl {name: (dy,dx,mask)}.
from temps import *
# trees, and the colors (low four bits) of the shade painted at their feet
SHADE={'p1':(),'p215':(1,3),'p128':(),'p205':(1,),'purple2':(1,2,3,4),'cedar':(2,),'trop':(3,6),'tree7':(1,)}
GROW={'p128':(1,4,5,6),'purple2':(5,11,12,13,14,15)}               # colors that may join: flames, roots
if __name__=='__main__':
    T=build(learned=0); res=pickle.load(open('res.pkl','rb')); R=10; acc={}; where={}
    for i,got in res.items():
        m=M(i); H,W=m['H'],m['W']; own=np.full((H+2*R+400,W+2*R+400),-1); Q=R+200; own[Q:Q+H,Q:Q+W]=-2
        nib=np.zeros(own.shape,np.uint8); nib[Q:Q+H,Q:Q+W]=m['comp']&15
        c=np.bincount(m['comp'].ravel(),minlength=256); pl=np.zeros(own.shape,bool); col=m['pal']; lit=np.maximum(np.maximum(col>>16&255,col>>8&255),col&255)>72
        pl[Q:Q+H,Q:Q+W]=((c>H*W*.02)&lit)[m['comp']]
        ok=[]
        for n,(k,x,y,*cl) in enumerate(got):
            t=T[k]
            if x<-190 or y<-190 or x+t.w>W+190 or y+t.h>H+190: continue
            mk=t.mask if not cl else t.mask&(np.arange(t.h)[:,None]<cl[0]); q=own[Q+y:Q+y+t.h,Q+x:Q+x+t.w]; q[mk&(q!=-1)]=n; ok.append((n,k,x,y))
        for n,k,x,y in ok:
            t=T[k]; s=np.s_[Q+y-R:Q+y+t.h+R,Q+x-R:Q+x+t.w+R]; o=own[s]; a=acc.setdefault(k,[np.zeros((16,t.h+2*R,t.w+2*R),np.int32),np.zeros((t.h+2*R,t.w+2*R),np.int32),set()])
            where.setdefault(k,[]).append((i,x,y))
            if (x,y) in a[2]: continue                       # the same place on a sister map
            v=(o==n)|(o==-2); u,w=np.nonzero(v); np.add.at(a[0],(nib[s][u,w],u,w),1); a[1]+=v&pl[s]; a[2].add((x,y))
    out={}; add=[];cutt=[]
    for k,(c,p,places) in acc.items():
        t=T[k]
        if len(sys.argv)>1 and t.name==sys.argv[1]:
            n=c.sum(0); print(t.name,t.map,t.x,t.y,t.w,t.h,'max copies',n.max())
            for yy in range(int(sys.argv[2])+R,t.h+2*R): print(''.join('.' if not n[yy,xx] else ('#' if R<=yy<t.h+R and R<=xx<t.w+R and t.mask[yy-R,xx-R] else '-' if p[yy,xx]>.5*n[yy,xx] else '0123456789'[min(9,int(10*c[:,yy,xx].max()/n[yy,xx]))]) for xx in range(t.w+2*R)))
        if t.split or t.house or getattr(t,'wall',0): continue
        n=c.sum(0); top=c.max(0); old=np.pad(t.mask,R); pal=np.bincount(t.nib[t.mask],minlength=16)>max(2,t.n*.01)
        share=top/np.maximum(n,1); 
        if t.name not in SHADE: continue
        nb=c.argmax(0); more=GROW.get(t.name)
        fit=(n>=4)&(share>=.8)&(p<.3*n)&np.isin(nb,more) if more else np.zeros_like(old)
        m=M(t.map); bank=np.full(old.shape,-1); y0,x0=max(0,-t.y),max(0,-t.x); q=m['comp'][t.y+y0:t.y+t.h,t.x+x0:t.x+t.w]>>4; bank[R+y0:R+y0+q.shape[0],R+x0:R+x0+q.shape[1]]=q
        same=(bank==np.bincount(bank[old&(bank>=0)]).argmax())|(bank<0)|(np.arange(old.shape[0])[:,None]>R+(.74*t.h if t.name=='trop' else 0))
        gone=old&(np.isin(np.pad(t.nib,R),SHADE[t.name])&~(n>=4)|(n>=4)&np.isin(nb,SHADE[t.name])|~same)
        gone&=ni.binary_propagation(~old,mask=~old|gone,structure=E8)     # only from the rim inward
        f=ni.binary_fill_holes(ni.binary_propagation(old&~gone,mask=(old&~gone)|fit,structure=E8)); few=old&~f; new=f&~old
        best=max(((int(((M(i)['comp'][y:y+t.h,x:x+t.w]&15)==nb[R:-R,R:-R])[t.mask].sum()),i,x,y) for i,x,y in where[k] if x>=0 and y>=0 and x+t.w<=M(i)['W'] and y+t.h<=M(i)['H']))
        if new.sum()>=3 or few.sum()>=3:
            add.append((int(new.sum()),t.name,len(places))); cutt.append((int(few.sum()),t.name,len(places)))
            ys,xs=np.nonzero(f); out[t.name]=(best[1:],ys.min()-R,xs.min()-R,f[ys.min():ys.max()+1,xs.min():xs.max()+1])
    pickle.dump(out,open('learned.pkl','wb')); print(len(out),'added',sorted(add,reverse=1)[:40],'cut',sorted(cutt,reverse=1)[:40])
