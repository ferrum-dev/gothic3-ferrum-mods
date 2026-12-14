import sys,os,pickle
sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
import tple
from craft_profit_lib import proxies
it=pickle.load(open('items.pkl','rb'))
byg2={}
for g,(n,r) in it.items(): byg2[bytes.fromhex(r['_g2'])]=n; byg2.setdefault(bytes.fromhex(g),n)
want=[w.lower() for w in sys.argv[1].split(',')]
final={}
for p in order('Templates'):
    d,o=read_pak(p)
    for k,e in o.items():
        if k.endswith('.tple') and any(k.endswith(w+'.tple') for w in want): final[k]=(os.path.basename(p),d,e)
for k,(p,d,e) in final.items():
    b=get(d,e); s,r=tple.props(b); px=proxies(b)
    print('##',e[0].split('/')[-1],'[',p,'] winner')
    for kk in sorted(r):
        if any(x in kk for x in ('Ingredient','Result','Craft','Skill','Req','Gold','Type','Learn')): print('   ',kk,r[kk])
    for kk,g in px.items(): print('   ',kk,'->',byg2.get(g,g))
