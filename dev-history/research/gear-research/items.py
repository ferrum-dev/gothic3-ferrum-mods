import sys,os,pickle,json
sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
import tple
items={}
for p in order('Templates'):
    d,o=read_pak(p)
    for k,e in o.items():
        if not k.endswith('.tple'): continue
        b=get(d,e)
        try: s,r=tple.props(b)
        except Exception as ex: continue
        if 'Category' not in r: continue
        fn=e[0].split('/')[-1][:-5]; cand=[x for x in s if x and fn.endswith(x)]; name=max(cand,key=len) if cand else s[1]
        r['_arc']=os.path.basename(p); r['_path']=e[0]
        n_=int.from_bytes(b[0x1b:0x1f],'little'); st=0x1f+2*n_; r['_g1']=b[st+12:st+28].hex(); j=b.find(bytes.fromhex('3e000000'),st+28); r['_g2']=b[j+4:j+20].hex(); r['_file']=e[0]; items[r['_g1']]=(name,r)
pickle.dump(items,open('items.pkl','wb'))
print(len(items))
from collections import Counter
print(Counter(r['Category'] for n,r in items.values()))
tags=Counter()
for n,r in items.values():
    for i in range(1,7):
        t=r.get(f'ModAttrib{i}Tag')
        if t: tags[t]+=1
print(tags)
