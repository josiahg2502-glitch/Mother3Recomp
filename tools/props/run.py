from temps import *
import time

def work(i):
    global temps
    if 'temps' not in globals(): temps=build()
    return i,place(i,temps)

# Windows starts every worker by importing this file again: only the first one goes on from here.
if __name__=='__main__':
    from multiprocessing import Pool
    temps=build(); ids=[int(x) for x in open('ids.txt').read().split() if int(x) not in(39,44,69,503)]
    t0=time.time()
    with Pool(12) as pool: found=dict(pool.imap_unordered(work,ids,chunksize=2))
    res={i:found[i] for i in ids}; pickle.dump(res,open('res.pkl','wb'))
    print(len(temps),'templates',sum(map(len,res.values())),'placed',round(time.time()-t0),'s')
    use=np.bincount([k for g in res.values() for k,*_ in g],minlength=len(temps)); print('unused',[temps[k].name for k in np.nonzero(use==0)[0]])
