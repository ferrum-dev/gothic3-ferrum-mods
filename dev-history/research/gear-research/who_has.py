import sys,os,pickle,glob
sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
it=pickle.load(open('items.pkl','rb'))
want={}
for g,(n,r) in it.items():
    for w in sys.argv[1].split(','):
        if n.lower()==w.lower(): want[bytes.fromhex(r['_g2'])]=n; want[bytes.fromhex(g)]=n
print('looking for',set(want.values()))
for base in ['Templates','Infos','Projects_compiled']:
    for p in order(base):
        d,o=read_pak(p)
        for k,e in o.items():
            if k.endswith('.tple') and 'recipe' in k: continue
            try: b=get(d,e)
            except Exception: continue
            hit={v for g,v in want.items() if g in b}
            if hit: print(base,os.path.basename(p),e[0].split('/')[-1],sorted(hit))
