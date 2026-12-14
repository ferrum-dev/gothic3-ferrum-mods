import pickle;it=pickle.load(open('items.pkl','rb'))
def req(r): return ' '.join(f"{r.get(f'ReqAttrib{i}Tag')}{r.get(f'ReqAttrib{i}Value')}" for i in range(1,5) if r.get(f'ReqAttrib{i}Tag'))
def mods(r): return {r.get(f'ModAttrib{i}Tag'):r.get(f'ModAttrib{i}Value') for i in range(1,7) if r.get(f'ModAttrib{i}Tag')}
import sys
mode=sys.argv[1]
if mode=='w':
  W=[(n,r) for n,r in it.values() if r.get('DamageAmount',0)>=340 and r['Category']==1]
  W.sort(key=lambda x:-x[1]['DamageAmount'])
  for n,r in W: print(f"{n:34} {r['DamageAmount']:4} t{r.get('DamageType')} u{r.get('UseType'):<3} q{r.get('Quality'):<4} {req(r):14} {mods(r)} | {r['_file'].split('/')[-1][:-5][:45]} [{r['_arc']}]")
else:
  A=[]
  for n,r in it.values():
    m=mods(r)
    if m.get('PROT_BLADE',0)>=50 or m.get('PROT_IMPACT',0)>=60: A.append((n,r,m))
  A.sort(key=lambda x:-(x[2].get('PROT_BLADE',0)))
  for n,r,m in A: print(f"{n:34} c{r['Category']} u{r.get('UseType'):<3} q{r.get('Quality'):<4} {req(r):14} B{m.get('PROT_BLADE',0)} I{m.get('PROT_IMPACT',0)} M{m.get('PROT_MISSILE',0)} F{m.get('PROT_FIRE',0)} C{m.get('PROT_ICE',0)} L{m.get('PROT_LIGHTNING',0)} {[k+str(v) for k,v in m.items() if not k.startswith('PROT')]} g{r.get('GoldValue')} | {r['_file'].split('/')[-1][:-5][:45]}")
