"""All recipes: profit (GoldValue) + how each recipe is obtainable in THIS mod setup.
Obtainable = in a treasure set referenced (TreasureSet1..5) by a template that is placed in the world,
or placed directly in the world, or given by an Info.  Output -> recipes_all.txt"""
import sys,os,pickle,re,struct,time
sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
import tple
from craft_profit_lib import proxies
t0=time.time()
def log(*a): print(f'[{time.time()-t0:5.0f}s]',*a,file=sys.stderr,flush=True)
it=pickle.load(open('items.pkl','rb'))
byg={}
for g,(n,r) in it.items(): byg[bytes.fromhex(r['_g2'])]=(n,r); byg.setdefault(bytes.fromhex(g),(n,r))
if os.path.exists('extra_g.pkl'): byg.update(pickle.load(open('extra_g.pkl','rb')))
def short(n): return n[n.rfind('It_'):] if 'It_' in n else n
# ---- winning templates
final={}
for p in order('Templates'):
    d,o=read_pak(p)
    for k,e in o.items():
        if k.endswith('.tple'): final[k]=(os.path.basename(p),d,e)
log('templates',len(final))
def hdr_guids(b):
    n_=int.from_bytes(b[0x1b:0x1f],'little'); st=0x1f+2*n_
    return {b[st+12:st+28],b[st+0x117:st+0x127]}
def treasure_sets(b):
    if b'TreasureSet' not in b: return []
    try: off,m,s=tple.strtab(b)
    except Exception: return []
    ix={x:i for i,x in enumerate(s)}
    if 'bCString' not in ix: return []
    out=[]
    for i in range(1,6):
        nm=f'TreasureSet{i}'
        if nm not in ix: continue
        pat=struct.pack('<HHHI',ix[nm],ix['bCString'],0x1e,2)
        j=b.find(pat)
        if j>=0:
            v=struct.unpack_from('<H',b,j+10)[0]
            if v<len(s) and s[v]: out.append((i,s[v]))
    return out
tpl={}      # file name -> (bytes, guids)
users={}    # set name lower -> [(template name, slot)]
recipes={}
for k,(p,d,e) in final.items():
    b=get(d,e); nm=e[0].split('/')[-1][:-5]
    tpl[nm]=(b,hdr_guids(b),p)
    for slot,sn in treasure_sets(b): users.setdefault(sn.lower(),[]).append((nm,slot))
    if 'recipe' in k and 'lrtpldatasc' not in k: recipes[nm]=b
log('sets referenced',len(users),'recipes',len(recipes))
# ---- placed templates (world)
placed=set()
mark=re.compile(rb'\x40\x00\x53\x00\x01(.{16})',re.S)
for p in order('Projects_compiled'):
    d,o=read_pak(p)
    for k,e in o.items():
        if not k.endswith('.lrentdat'): continue
        for m in mark.finditer(get(d,e)): placed.add(m.group(1))
log('placed template guids',len(placed))
def is_placed(nm): return bool(tpl[nm][1]&placed)
# set name -> set template file
setfile={}
lower={nm.lower():nm for nm in tpl}
for sn in users:
    c=[nm for l,nm in lower.items() if l==sn or l.endswith('_'+sn)]
    if c: setfile[sn]=c
# ---- infos: who gives which item by name
gives={}
idre=re.compile(rb'InfoScript_IDs\d+=([^\r\n\x00]+)')
own=re.compile(rb'Owner=([^\r\n\x00]+)')
finfo={}
for p in order('Infos'):
    d,o=read_pak(p)
    for k,e in o.items(): finfo[k]=(d,e)
for k,(d,e) in finfo.items():
    b=get(d,e)
    if b'Recipe' not in b: continue
    ow=own.search(b); ow=ow.group(1).decode('latin1') if ow else '?'
    for m in idre.finditer(b):
        for x in re.split(rb'[;,| ]',m.group(1)):
            if b'Recipe' in x: gives.setdefault(x.decode('latin1').strip(),set()).add(f"{ow} ({e[0].split('/')[-1].replace('_info_G3_World_01.info','')})")
log('infos giving recipes',len(gives))
# ---- for each recipe: sources
def sources_of(guids, iname):
    src=[]
    for sn,fl in setfile.items():
        for f in fl:
            if any(g in tpl[f][0] for g in guids):
                for u,slot in users[sn]:
                    if is_placed(u): src.append(f"{'торг' if (slot in (2,3) and 'trader' in sn) else 'сундук' if 'unique' in sn or 'chest' in u.lower() else 'лут' if slot==1 else 'TS%d'%slot}:{u.split('_')[-1]}<{sn}>")
    if guids&placed: src.append('лежит в мире')
    for g in gives.get(iname,()):
        if not g.startswith('World_MCP'): src.append('квест/диалог:'+g)
    return sorted(set(src))
byshort={}
for k_,v_ in tpl.items(): byshort.setdefault(short(k_),set()).update(v_[1])
rows=[]
for nm,b in recipes.items():
    try: s,r=tple.props(b); px=proxies(b)
    except Exception: continue
    if 'ResultItem' not in px: continue
    res=byg.get(px['ResultItem'],('?',{}))
    ra=r.get('ResultAmount',1) or 1; val=ra*(res[1].get('GoldValue') or 0)
    cost=0; ing=[]; ingg=[]
    for i in range(1,7):
        g=px.get(f'Ingredient{i}Item')
        if not g: continue
        x=byg.get(g,('?',{})); a=r.get(f'Ingredient{i}Amount',1) or 1
        cost+=a*(x[1].get('GoldValue') or 0); ing.append(f"{a}x{short(x[0])}({x[1].get('GoldValue')})"); ingg.append((g,a,short(x[0])))
    sk=px.get('ReqSkill1'); sk=byg.get(sk,('',))[0] if sk else ''
    gs=set(tpl[nm][1]); fs=byshort.get(short(nm)+'_ForSale')
    if fs: gs|=fs
    src=sources_of(gs,short(nm))
    rows.append(dict(name=short(nm),file=nm,res=short(res[0]),ra=ra,val=val,cost=cost,profit=val-cost,ing=ing,ingg=ingg,src=src,skill=short(sk),rgv=r.get('GoldValue')))
for x in rows:
    x['ingtr']=[]
    if not x['src']: continue
    for g,a,iname in x['ingg']:
        gg=byshort.get(iname,set())|{g}
        tr=sorted({t.split('<')[0][5:] for t in sources_of(gg,iname) if t.startswith('торг')})
        gv=(byg.get(g,('?',{}))[1].get('GoldValue') or 0)
        x['ingtr'].append((iname,a,gv,tr))
pickle.dump(dict(rows=rows,users=users,setfile=setfile,placed=placed,tplguids={k:v[1] for k,v in tpl.items()}),open(os.path.join(os.environ['TEMP'],'recipes_all.pkl'),'wb'))
# ingredient sources (only for obtainable top recipes)
rows.sort(key=lambda x:-x['profit'])
with open('recipes_all.txt','w',encoding='utf8') as f:
    for x in rows:
        ingsrc=[]
        if x['src'] and x['profit']>3000:
            for g,a,iname in x['ingg']:
                gg=byshort.get(iname,set())|{g}
                tr=[s_ for s_ in sources_of(gg,iname) if s_.startswith('торг')]
                ingsrc.append(f"{iname}: {', '.join(sorted({t.split('<')[0][5:] for t in tr})) or '-'}")
        f.write(f"{x['profit']:+7} val{x['val']:7} cost{x['cost']:6} {x['res']} x{x['ra']} <= {', '.join(x['ing'])} | {x['name']} skill:{x['skill']} recipeGV:{x['rgv']}\n      SRC: {'; '.join(x['src']) or '— НЕ НАЙДЕН'}\n"+(f"      ING: {' | '.join(ingsrc)}\n" if ingsrc else ''))
log('done')




