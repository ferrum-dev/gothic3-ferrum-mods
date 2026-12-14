exec(open('pareto.py').read().split("def dom(a,b)")[0])
caps=[377,400,425,450,475,500,550,600,650]
for grp in ['2H','HALB','1H']:
  print('=====',grp)
  for c in caps:
    L=sorted([a for a in W if a['g']==grp and a['s']<=c and a['d']>=350],key=lambda a:(-a['d']+ (270 if a['q']&2 else 0), a['s']))
    print(f" cap {c}: "+' ; '.join(f"{a['n']}({a['d']},S{a['s']},{ql(a['q'])})" for a in L[:6]))
A=[]
for n,r in it.values():
    if r['Category']!=2 or bad.search(n) or r.get('UseType')!=114: continue
    m=mods(r); q=reqs(r)
    if set(q)-{'STR'}: continue
    b,i,mi=m.get('PROT_BLADE',0),m.get('PROT_IMPACT',0),m.get('PROT_MISSILE',0)
    if b<=65 or i<=80 or mi<=30: continue
    A.append((q.get('STR',0),b,i,mi,n,{k:v for k,v in m.items() if k not in('PROT_BLADE','PROT_IMPACT','PROT_MISSILE')},r['_file'].split('/')[-1][:-5]))
print('===== ARMOR all')
for a in sorted(A): print(' ',a)
