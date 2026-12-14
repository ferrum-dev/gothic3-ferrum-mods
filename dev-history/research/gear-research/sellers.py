"""Which placed traders (trade sets with 'trader' in the name) stock the given items. Uses header GUIDs only."""
import sys,os,pickle
sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
T=os.environ['TEMP']
D=pickle.load(open(os.path.join(T,'recipes_all.pkl'),'rb'))
tg,users,setfile,placed=D['tplguids'],D['users'],D['setfile'],D['placed']
short=lambda k:k[k.rfind('It_'):] if 'It_' in k else k
names=sys.argv[1].split(',')
want={n:set() for n in names}
for k,gs in tg.items():
    if short(k) in want: want[short(k)]|=gs
final={}
for p in order('Templates'):
    d,o=read_pak(p)
    for k,e in o.items():
        if k.endswith('.tple'): final[e[0].split('/')[-1][:-5]]=(d,e)
for n,gs in want.items():
    res=set()
    for sn,fl in setfile.items():
        if 'trader' not in sn: continue
        for f in fl:
            b=get(*final[f])
            if any(g in b for g in gs):
                for u,slot in users[sn]:
                    if tg.get(u,set())&placed: res.add(f"{u.split('_')[-1]}(TS{slot}:{sn})")
    print(n,':',', '.join(sorted(res)) or '— никто не продаёт')
