"""Recipes whose every ingredient is sold by some placed trader (non-unique ingredients).
Groups recipe variants (X / X_Forged) by result+ingredients; marks owned if hero has any variant."""
import pickle,os,collections
T=os.environ['TEMP']
D=pickle.load(open(os.path.join(T,'recipes_all.pkl'),'rb'))
stacks,found=pickle.load(open(os.path.join(T,'herostacks.pkl'),'rb'))
inv=collections.Counter()
for i,a,q,g in stacks:
    n=found[g][0]; inv[n[n.rfind('It_'):] if 'It_' in n else n]+=a
    inv[n]+=a
grp={}
for x in D['rows']:
    key=(x['res'],tuple(x['ing']))
    g=grp.setdefault(key,dict(x=x,names=set(),src=set()))
    g['names'].add(x['name']); g['src'].update(x['src'])
out=[]
for key,g in grp.items():
    x=g['x']
    if not g['src'] or x['val']<1500: continue
    # ingtr is only filled for rows with src; take from any variant that has it
    ingtr=x.get('ingtr') or []
    if not ingtr or any(not tr for n,a,gv,tr in ingtr): continue
    owned=any(inv.get(n,0) or inv.get(n+'_ForSale',0) for n in g['names'])
    src=sorted(s for s in g['src'])
    buy=sum(a*gv for n,a,gv,tr in ingtr)
    out.append((x['val']/max(buy,1),x['val']-buy,owned,x,src,ingtr,g['names']))
out.sort(key=lambda t:(-t[2],-t[0]))
for ratio,prof,owned,x,src,ingtr,names in out:
    print(f"{'ЕСТЬ' if owned else '    '} x{ratio:4.1f} +{prof:6} val{x['val']:6} buy{x['val']-prof:6} {x['res']} x{x['ra']} [{x['skill']}] <- {min(names,key=len)}")
    print(f"      РЕЦЕПТ: {'; '.join(src)[:160]}")
    print("      ИНГР: "+" | ".join(f"{a}x{n}({gv}) @ {','.join(tr[:4])}" for n,a,gv,tr in ingtr))
