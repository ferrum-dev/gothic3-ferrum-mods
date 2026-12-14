import sys,os,struct,pickle
sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
import tple
T=os.environ['TEMP']
D=pickle.load(open(os.path.join(T,'recipes_all.pkl'),'rb'))
tg,placed=D['tplguids'],D['placed']
final={}
for p in order('Templates'):
    d,o=read_pak(p)
    for k,e in o.items():
        if k.endswith('.tple'): final[e[0].split('/')[-1][:-5]]=(d,e)
out=[]
for nm,(d,e) in final.items():
    b=get(d,e)
    if b'TradeCategory' not in b: continue
    try: off,m,s=tple.strtab(b)
    except Exception: continue
    ix={x:i for i,x in enumerate(s)}
    i=b.find(struct.pack('<H',ix['TradeCategory']))
    while i>=0:
        n,t,v=struct.unpack_from('<HHH',b,i)
        if n==ix['TradeCategory'] and v==0x1e:
            sz=struct.unpack_from('<I',b,i+6)[0]; val=struct.unpack_from('<I',b,i+12)[0] if sz==6 else None
            if val: out.append((val,nm,bool(tg.get(nm,set())&placed)))
            break
        i=b.find(struct.pack('<H',ix['TradeCategory']),i+1)
pickle.dump(out,open(os.path.join(T,'tradecat.pkl'),'wb'))
from collections import Counter
print(Counter(v for v,n,p in out))
for v,n,p in sorted(out): print(v,'PLACED' if p else '      ',n)
