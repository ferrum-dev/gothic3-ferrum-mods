import sys,os,pickle
sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
import tple
from craft_profit_lib import proxies
T=os.environ['TEMP']
stacks,found=pickle.load(open(os.path.join(T,'herostacks.pkl'),'rb'))
it=pickle.load(open('items.pkl','rb'))
byg2={}
for g,(n,r) in it.items(): byg2[bytes.fromhex(r['_g2'])]=(n,r); byg2.setdefault(bytes.fromhex(g),(n,r))
# items whose GUID items.py could not extract (mod ASCII GUIDs): search tple headers once, cache
if os.path.exists('extra_g.pkl'): byg2.update(pickle.load(open('extra_g.pkl','rb')))
else:
    need=set(); recs={}
    for p in order('Templates'):
        d,o=read_pak(p)
        for k,e in o.items():
            if 'recipe' in k and k.endswith('.tple'):
                for g in proxies(get(d,e)).values():
                    if g not in byg2: need.add(g)
    X={}
    for p in order('Templates'):
        d,o=read_pak(p)
        for k,e in o.items():
            if not k.endswith('.tple'): continue
            b=get(d,e); n_=int.from_bytes(b[0x1b:0x1f],'little'); st=0x1f+2*n_; hdr=b[st:st+0x140]
            for g in need:
                if g in hdr:
                    try: s,r=tple.props(b)
                    except Exception: r={}
                    nm=e[0].split('/')[-1][:-5]; X[g]=(nm[nm.rfind('It_'):] if 'It_' in nm else nm,r)
    pickle.dump(X,open('extra_g.pkl','wb')); byg2.update(X)
    print('resolved',len(X),'of',len(need),file=sys.stderr)
inv={}
for i,a,q,g in stacks:
    n,r=found[g]; inv[n]=inv.get(n,0)+a
short={n[n.rfind('It_'):]:a for n,a in inv.items()}
owned={n for n,a in inv.items() if 'Recipe' in n}
final={}
for p in order('Templates'):
    d,o=read_pak(p)
    for k,e in o.items():
        nm=e[0].split('/')[-1][:-5]
        if nm in owned: final[nm]=(d,e)
for nm in sorted(owned):
    if nm not in final: print('?? no tple',nm); continue
    d,e=final[nm]; b=get(d,e); s,r=tple.props(b); px=proxies(b)
    res=byg2.get(px.get('ResultItem'),('?',{}))
    ra=r.get('ResultAmount',1); val=ra*(res[1].get('GoldValue') or 0)
    cost=0; ing=[]; maxn=10**9
    for i in range(1,7):
        g=px.get(f'Ingredient{i}Item')
        if not g: continue
        x=byg2.get(g,('?',{})); amt=r.get(f'Ingredient{i}Amount',1) or 1
        cost+=amt*(x[1].get('GoldValue') or 0); h=short.get(x[0],0); maxn=min(maxn,h//amt)
        ing.append(f"{amt}x{x[0]}[есть {h}]")
    sk=byg2.get(px.get('ReqSkill1'),(None,))[0] if px.get('ReqSkill1') else ''
    print(f"{val-cost:+7} val{val:6} cost{cost:6} можно {maxn if maxn<10**9 else 0:3}  {res[0]} x{ra} <= {', '.join(ing)}  | {nm[nm.rfind('It_Recipe'):]}")

