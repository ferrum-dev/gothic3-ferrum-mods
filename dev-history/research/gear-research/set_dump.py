import sys,os,re
sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
import tple
want=[w.lower() for w in sys.argv[1].split(',')]
final={}
for p in order('Templates'):
    d,o=read_pak(p)
    for k,e in o.items():
        nm=e[0].split('/')[-1][:-5].lower()
        if k.endswith('.tple') and any(nm.endswith(w) for w in want): final[k]=(os.path.basename(p),d,e)
for k,(p,d,e) in final.items():
    b=get(d,e); s,r=tple.props(b)
    print('##',e[0],p,len(b))
    print('  strings:',[x for x in s if x][:80])
    print('  props:',{k_:v for k_,v in r.items()})
