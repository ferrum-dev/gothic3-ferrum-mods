import sys,struct,pickle,os
sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
import tple
T=os.environ['TEMP']
it=pickle.load(open('items.pkl','rb'))
stacks,found=pickle.load(open(os.path.join(T,'herostacks.pkl'),'rb'))
have={}
for i,a,q,g in stacks:
    n,r=found[g]; kk=n[n.rfind('It_')+3:]; have[kk]=have.get(kk,0)+a
# g2 -> item
byg2={}
for g,(n,r) in it.items(): byg2[bytes.fromhex(r['_g2'])]=(n,r); byg2.setdefault(bytes.fromhex(g),(n,r))
def proxies(b):
    off,m,s=tple.strtab(b); N=len(s); out={}
    p=0
    while p<off-10:
        n,t,v=struct.unpack_from('<HHH',b,p)
        if v==0x1e and n<N and t<N and s[t]=='eCTemplateEntityProxy':
            sz=struct.unpack_from('<I',b,p+6)[0]; d=b[p+10:p+10+sz]
            if sz>=19: out[s[n]]=d[3:19]
            p+=10+sz; continue
        p+=1
    return out
rows=[]
for p in order('Templates'):
    d,o=read_pak(p)
    for k,e in o.items():
        if not k.endswith('.tple') or 'recipe' not in k: continue
        b=get(d,e)
        try: s,r=tple.props(b); px=proxies(b)
        except Exception: continue
        if 'ResultItem' not in px: continue
        res=byg2.get(px['ResultItem'])
        if not res: continue
        cost=0; ing=[]; ok=True
        for i in range(1,7):
            g=px.get(f'Ingredient{i}Item')
            if not g: continue
            x=byg2.get(g); amt=r.get(f'Ingredient{i}Amount',1)
            if not x: ok=False; ing.append('?'); continue
            cost+=amt*(x[1].get('GoldValue') or 0); ing.append(f"{amt}x{x[0]}({x[1].get('GoldValue')})")
        ra=r.get('ResultAmount',1)
        val=ra*(res[1].get('GoldValue') or 0)
        rn=e[0].split('/')[-1][:-5]
        rows.append((val-cost,val,cost,rn,res[0],ra,ing,r.get('CraftType',r.get('Type')),have.get(rn[rn.rfind('It_')+3:],0)))
seen={}
for row in rows: seen[row[3]]=row
rows=sorted(seen.values(),key=lambda x:-x[0])
for pr,val,cost,rn,res,ra,ing,ct,h in rows[:80]:
    print(f"{'OWN' if h else '   '} +{pr:7} val{val:7} cost{cost:6} {res} x{ra} <= {', '.join(ing)}  [{rn}]")
print('--- owned recipes')
for pr,val,cost,rn,res,ra,ing,ct,h in rows:
    if h: print(f"+{pr:7} val{val:7} cost{cost:6} {res} x{ra} <= {', '.join(ing)}")


