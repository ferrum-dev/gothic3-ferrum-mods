import sys,re;sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
items=set(sys.argv[1].split(','))
final={}
for p in order('Infos'):
    d,o=read_pak(p)
    for k,e in o.items(): final[k]=(p,e)
cache={}
for k,(p,e) in sorted(final.items()):
    if p not in cache: cache.clear(); cache[p]=read_pak(p)[0]
    t=get(cache[p],e).decode('latin1')
    if not any(i in t for i in items): continue
    f=dict(re.findall(r'^(\w+)=(.*)$',t,re.M))
    cmds=f.get('InfoScript_Commands','').split(';'); e1=f.get('InfoScript_Entities1','').split(';'); e2=f.get('InfoScript_Entities2','').split(';'); ids=f.get('InfoScript_IDs1','').split(';'); ids2=f.get('InfoScript_IDs2','').split(';')
    for i,c in enumerate(cmds):
        x=ids[i] if i<len(ids) else ''
        if x in items:
            print(f"{f.get('Name')}: {c} ent1={e1[i] if i<len(e1) else ''} ent2={e2[i] if i<len(e2) else ''} item={x} n={ids2[i] if i<len(ids2) else ''} owner={f.get('Owner')} folder={f.get('Folder','')}")
    if f.get('CondItems') and any(i in f['CondItems'] for i in items): print(f"{f.get('Name')}: COND items={f['CondItems']} amt={f.get('CondItemAmounts')} owner={f.get('Owner')}")
