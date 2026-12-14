import sys,os
sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
import tple
want=sys.argv[1].split(',')
final={}
for p in order('Templates'):
    d,o=read_pak(p)
    for k,e in o.items():
        nm=e[0].split('/')[-1][:-5]
        if nm in want: final[nm]=(os.path.basename(p),d,e)
res={}
for nm in want:
    p,d,e=final[nm]; b=get(d,e); s,r=tple.props(b); res[nm]=r
    print('##',nm,p)
keys=sorted(set().union(*[set(r) for r in res.values()]))
for k in keys:
    vals=[res[n].get(k) for n in want]
    if len(set(map(str,vals)))>1: print(f"{k:35}",vals)
