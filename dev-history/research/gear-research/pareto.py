import pickle,re
it=pickle.load(open('items.pkl','rb'))
def reqs(r): return {r.get(f'ReqAttrib{i}Tag'):r.get(f'ReqAttrib{i}Value') for i in range(1,5) if r.get(f'ReqAttrib{i}Tag')}
def mods(r): return {r.get(f'ModAttrib{i}Tag'):r.get(f'ModAttrib{i}Value') for i in range(1,7) if r.get(f'ModAttrib{i}Tag')}
bad=re.compile(r'_NPC$|_Summon$|_ForSale|Skeleton|Cursed|_Fake$|Recipe')
Q={2:'worn',4:'sharp',8:'fire',16:'ice',32:'poison',64:'bless',128:'FORGED',256:'npc'}
def ql(q): return ','.join(v for k,v in Q.items() if q&k)
W=[]
for n,r in it.values():
    if r['Category']!=1 or bad.search(n) or r.get('DamageAmount',0)<300: continue
    q=reqs(r)
    if set(q)-{'STR'} or not q.get('STR') or q['STR']>=800: continue
    u=r.get('UseType'); grp={3:'2H',52:'2H',12:'HALB',2:'1H'}.get(u)
    if not grp: continue
    W.append(dict(n=n,g=grp,d=r['DamageAmount'],s=q['STR'],q=r.get('Quality',0),m=mods(r),t=r.get('DamageType'),f=r['_file'].split('/')[-1]))
def dom(a,b): # b dominates a
    return b['g']==a['g'] and b['s']<=a['s'] and b['d']>=a['d'] and (b['s'],b['d'])!=(a['s'],a['d'])
print('### WEAPONS (pareto within group, base dmg vs STR req)')
for grp in ['2H','HALB','1H']:
    L=[a for a in W if a['g']==grp]
    P=[a for a in L if not any(dom(a,b) for b in L)]
    # also keep near-ties
    P.sort(key=lambda a:a['s'])
    print('--',grp)
    for a in P: print(f"  STR{a['s']:4} dmg{a['d']:4} t{a['t']} {a['n']:36} {ql(a['q']):12} {a['m'] or ''} | {a['f'][:50]}")
A=[]
for n,r in it.values():
    if r['Category'] not in(2,) or bad.search(n): continue
    m=mods(r); q=reqs(r)
    if r.get('UseType')!=114: continue
    if set(q)-{'STR'}: continue
    s=q.get('STR',0)
    b,i,mi=m.get('PROT_BLADE',0),m.get('PROT_IMPACT',0),m.get('PROT_MISSILE',0)
    if b<=65 or i<=80 or mi<=30: continue
    A.append(dict(n=n,s=s,b=b,i=i,mi=mi,m=m,f=r['_file'].split('/')[-1]))
def domA(a,c): return c['s']<=a['s'] and c['b']>=a['b'] and c['i']>=a['i'] and c['mi']>=a['mi'] and c is not a and (c['s'],c['b'],c['i'],c['mi'])!=(a['s'],a['b'],a['i'],a['mi'])
print('### ARMOR (STR or no req, pareto)')
P=[a for a in A if not any(domA(a,c) for c in A)]
P.sort(key=lambda a:(a['s'],a['b']))
for a in P: print(f"  STR{a['s']:4} B{a['b']} I{a['i']} M{a['mi']} {a['n']:30} {dict((k,v) for k,v in a['m'].items() if not k.startswith('PROT_B') and not k.startswith('PROT_I') and k!='PROT_MISSILE')} | {a['f'][:50]}")
print('all armor count',len(A))
