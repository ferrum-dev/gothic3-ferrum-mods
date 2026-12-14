import sys,os,re,pickle
sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
it=pickle.load(open('items.pkl','rb'))
gv={}
for g,(n,r) in it.items(): gv[n[n.rfind('It_'):] if 'It_' in n else n]=(r.get('GoldValue') or 0,r.get('Category'))
X=pickle.load(open('extra_g.pkl','rb')) if os.path.exists('extra_g.pkl') else {}
for g,(n,r) in X.items(): gv.setdefault(n,(r.get('GoldValue') or 0,r.get('Category')))
final={}
for p in order('Infos'):
    d,o=read_pak(p)
    for k,e in o.items(): final[k]=(os.path.basename(p),d,e)
def f(b,key):
    m=re.search(rb'(?m)^'+key.encode()+rb'=([^\r\n]*)',b); return m.group(1).decode('latin1') if m else ''
for k,(p,d,e) in sorted(final.items()):
    if 'goldsmith' not in k: continue
    b=get(d,e)
    cmds=f(b,'InfoScript_Commands').split(';'); i1=f(b,'InfoScript_IDs1').split(';'); i2=f(b,'InfoScript_IDs2').split(';')
    ci=f(b,'CondItems').split(';'); ca=f(b,'CondItemAmounts').split(';')
    if not any(c in ('Give','Take','Grant','Erase') for c in cmds): continue
    take=[];give=[]
    for j,c in enumerate(cmds):
        a=i1[j] if j<len(i1) else ''; n=i2[j] if j<len(i2) else ''
        if c in ('Take','Erase'): take.append((a,n))
        if c in ('Give','Grant'): give.append((a,n))
    def val(lst):
        s=0
        for a,n in lst:
            try: s+=gv.get(a,(0,))[0]*int(n or 1)
            except: pass
        return s
    print(f"{e[0].split('/')[-1].replace('_info_G3_World_01.info','')} [{p}] skill:{f(b,'CondHasSkill')} cond:{list(zip(ci,ca))}")
    print(f"    TAKE {take} ={val(take)}   GIVE {give} ={val(give)}  gold:{f(b,'GoldCost')}")
