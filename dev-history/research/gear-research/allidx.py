import sys,os,pickle
sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
import tple
idx={}
for p in order('Templates'):
    d,o=read_pak(p)
    for k,e in o.items():
        if not k.endswith('.tple'): continue
        b=get(d,e)
        try: off,m,s=tple.strtab(b)
        except: continue
        fn=e[0].split('/')[-1][:-5]
        cand=[x for x in s if x and fn.endswith(x)]; name=max(cand,key=len) if cand else fn
        n_=int.from_bytes(b[0x1b:0x1f],'little'); st=0x1f+2*n_
        idx[b[st+0x117:st+0x127]]=(name,fn,os.path.basename(p))
pickle.dump(idx,open('allidx.pkl','wb')); print(len(idx))
