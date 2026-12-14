import sys,os
sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
import tple
# which NPC templates (winning version) reference given treasure-set names in TreasureSet1..5
sets=[s.lower() for s in sys.argv[1].split(',')]
final={}
for p in order('Templates'):
    d,o=read_pak(p)
    for k,e in o.items():
        if k.endswith('.tple'): final[k]=(os.path.basename(p),d,e)
for k,(p,d,e) in final.items():
    b=get(d,e)
    lb=b.lower()
    if not any(s.encode() in lb for s in sets): continue
    try: s,r=tple.props(b)
    except Exception: continue
    ts={f'TS{i}':r.get(f'TreasureSet{i}') for i in range(1,6) if r.get(f'TreasureSet{i}')}
    hit={kk:v for kk,v in ts.items() if any(x in v.lower() for x in sets)}
    if hit: print(p,e[0].split('/')[-1],hit)
