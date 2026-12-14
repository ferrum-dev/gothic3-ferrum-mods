import sys,os,pickle,re
sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
it=pickle.load(open('items.pkl','rb'))
byn={n:r for g,(n,r) in it.items()}
names=sys.argv[1].split(',')
pats={n:(bytes.fromhex(byn[n]['_g2']),bytes.fromhex([g for g,(nn,r) in it.items() if nn==n][0]),n.encode()) for n in names}
ident=re.compile(rb'[A-Za-z][A-Za-z0-9_\-]{4,60}')
for base in ['Templates','Projects_compiled','Infos']:
    final={}
    for p in order(base):
        d,o=read_pak(p)
        for k,e in o.items(): final[k]=(p,e)
    cur=None
    for k,(p,e) in sorted(final.items(),key=lambda x:x[1][0]):
        if p!=cur: cur=p; dd=read_pak(p)[0]
        b=get(dd,e)
        for n,(g2,g1,s) in pats.items():
            for pat,kind in ((g2,'g2'),(g1,'g1'),(s,'name')):
                i=b.find(pat)
                if i>=0 and not (base=='Templates' and n.lower() in k):
                    ctx=[x.decode() for x in ident.findall(b[max(0,i-400):i])][-4:]
                    print(n,'|',os.path.basename(p),e[0].split('/')[-1][:70],kind,b.count(pat),ctx,flush=True)
