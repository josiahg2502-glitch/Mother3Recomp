# objects whose picture must be guessed: hidden in every copy
from temps import *
import pickle,numpy as np
T=build(); hidden={}; res=pickle.load(open('res.pkl','rb')); out=[]
for i in res:
    if i in(39,44,67,68,69,503): continue
    L=sorted([(y+T[k].mask.shape[0],k,x,y,(c[0] if c else 0)) for k,x,y,*c in res[i]]); 
    if not L: continue
    W=max(x+T[k].mask.shape[1] for _,k,x,y,_ in L)+1; H=max(q[0] for q in L)+1; W=max(W,1);own=np.full((H,W),-1)
    def cells(k,x,y,r):
        m=T[k].mask; ys,xs=np.nonzero(m if not r else m*(np.arange(m.shape[0])[:,None]<r)); u=xs+x; v=ys+y; o=(u>=0)&(v>=0); return ys[o],xs[o],v[o],u[o]
    for n,(_,k,x,y,r) in enumerate(L):
        a=cells(k,x,y,r); own[a[2],a[3]]=n
    seen={}
    for n,(_,k,x,y,r) in enumerate(L):
        a=cells(k,x,y,r); s=seen.setdefault(k,[np.zeros(T[k].mask.shape,bool),x,y,0]); ok=own[a[2],a[3]]==n; s[0][a[0][ok],a[1][ok]]=1; s[3]+=1
    for k,(m,x,y,n) in seen.items():
        hidden[k]=hidden.get(k,True)&~m
        t=int((T[k].mask>0).sum()); h=t-int(m.sum())
        if h>150 and h*8>t and h<t*.95: out.append((h,round(h/t,2),getattr(T[k],'name',k),i,x,y,T[k].mask.shape[::-1],n))
if __name__=='__main__':
    out.sort(reverse=True,key=lambda q:q[0]); print(len(out)); [print(*q) for q in out[:60]]
