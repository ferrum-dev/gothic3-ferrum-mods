import sys,os,pickle,re
sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
idx=pickle.load(open('allidx.pkl','rb'))
want=set(sys.argv[1].split(','))
pats={}
for g,(n,fn,a) in idx.items():
    if n in want or fn in want: pats[g]=n
for w in want: pats.setdefault(w.encode(),w)
res={}
for base in ['Infos','Projects_compiled','Templates']:
    final={}
    for p in order(base):
        d,o=read_pak(p)
        for k,e in o.items(): final[k]=(p,e)
    cur=None
    for k,(p,e) in sorted(final.items(),key=lambda x:x[1][0]):
        if p!=cur: cur=p; dd=read_pak(p)[0]
        b=get(dd,e)
        for pat,n in pats.items():
            if pat in b:
                f=e[0].split('/')[-1]
                if n.lower() in f.lower() and base=='Templates': continue
                if 'Smelt' in f or 'IncreaseSMT' in f: continue
                res.setdefault(n,set()).add(f'{os.path.basename(p)}:{f[:75]}')
for n in sorted(res):
    print('==',n); [print('   ',x) for x in sorted(res[n],key=lambda x:(not x.startswith('Templates'),x))[:14]]
