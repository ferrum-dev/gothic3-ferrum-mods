import pickle,os,collections
T=os.environ['TEMP']
stacks,found=pickle.load(open(os.path.join(T,'herostacks.pkl'),'rb'))
agg=collections.defaultdict(lambda:[0,0,None])
for i,a,q,g in stacks:
    n,r=found[g]
    if 'Counter' in n or 'Perk' in n or 'Spell' in n or 'Bonus' in n or 'Fake' in n: continue
    gv=r.get('GoldValue') or 0
    x=agg[n]; x[0]+=a; x[1]=gv; x[2]=r.get('Category')
gold=[(n,v) for n,v in agg.items() if 'Gold' in n and v[2]==0]
print('GOLD-like:',gold)
L=sorted(agg.items(),key=lambda kv:-kv[1][0]*kv[1][1])
tot=collections.Counter()
for n,(a,gv,c) in L: tot[c]+=a*gv
print('total gv by cat',dict(tot),'all',sum(tot.values()))
for n,(a,gv,c) in L[:70]: print(f"{a:6} x{gv:6} = {a*gv:8}  cat{c} {n}")
