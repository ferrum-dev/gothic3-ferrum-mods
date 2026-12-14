import pickle,os,sys
T=os.environ['TEMP']
D=pickle.load(open(os.path.join(T,'recipes_all.pkl'),'rb'))
stacks,found=pickle.load(open(os.path.join(T,'herostacks.pkl'),'rb'))
inv={}
for i,a,q,g in stacks:
    n=found[g][0]; n=n[n.rfind('It_'):] if 'It_' in n else n; inv[n]=inv.get(n,0)+a
def kind(s):
    if 'Chest' in s or 'chest' in s or 'unique' in s: return 'сундук'
    if s.startswith('торг'): return 'торговец'
    if s.startswith('квест'): return 'квест'
    if s.startswith('лежит'): return 'в мире'
    return 'лут'
seen=set(); out=[]
for x in D['rows']:
    if not x['src'] or x['val']<2000: continue
    key=(x['res'],tuple(x['ing']))
    if key in seen: continue
    seen.add(key)
    buy=0; hunt=[]; hunt_gv=0
    for iname,a,gv,tr in x['ingtr']:
        if tr: buy+=a*gv
        else: hunt.append(f"{a}x{iname}"); hunt_gv+=a*gv
    owned=inv.get(x['name'],0)>0 or inv.get(x['name']+'_ForSale',0)>0
    k=sorted({kind(s) for s in x['src']})
    ratio=x['val']/max(buy,1)
    out.append((ratio,x,buy,hunt,hunt_gv,owned,k))
mode=sys.argv[1] if len(sys.argv)>1 else 'all'
out.sort(key=lambda t:-t[0])
for ratio,x,buy,hunt,hunt_gv,owned,k in out:
    if mode=='rep' and hunt: continue
    if mode=='hunt' and not hunt: continue
    print(f"x{ratio:6.1f} val{x['val']:7} buy{buy:6} hunt{hunt_gv:6} {'ЕСТЬ ' if owned else '     '}{x['res']} x{x['ra']} | {x['name']} | {x['skill']} | {','.join(k)}: {'; '.join(x['src'])[:150]}")
    parts=[f"{a}x{n}({gv}) @ " + (",".join(tr[:4]) or "ДОБЫЧА") for n,a,gv,tr in x['ingtr']]
    print("        ING: " + " | ".join(parts))
