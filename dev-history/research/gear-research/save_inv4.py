import sys,struct,pickle,os,re
sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
import tple
T=os.environ['TEMP']
raw=pickle.load(open(os.path.join(T,'g3raw.pkl'),'rb'))
S=pickle.load(open(os.path.join(T,'g3S.pkl'),'rb'))
idx={s:i for i,s in enumerate(S)}
amt=re.escape(struct.pack('<HHH',idx['Amount'],idx['int'],0x1e))
tpl=struct.pack('<HHH',idx['Template'],idx['eCTemplateEntityProxy'],0x1e)
start,end=int(sys.argv[1]),int(sys.argv[2])
stacks=[]
for m in re.finditer(amt,raw[start:end]):
    i=start+m.start()
    a=struct.unpack_from('<i',raw,i+10)[0]; q=struct.unpack_from('<i',raw,i+24)[0]
    j=raw.find(tpl,i,i+300); stacks.append((i,a,q,raw[j+13:j+29]))
want={g for *_,g in stacks}
found={}
for p in order('Templates'):
    d,o=read_pak(p)
    for k,e in o.items():
        if not k.endswith('.tple'): continue
        b=get(d,e)
        n_=int.from_bytes(b[0x1b:0x1f],'little'); st=0x1f+2*n_
        hdr=b[st:st+0x140]
        for g in want:
            if g in hdr:
                try: s,r=tple.props(b)
                except Exception: r={}
                found[g]=(e[0].split('/')[-1][:-5],r)
print('mapped',len(found),'of',len(want),file=sys.stderr)
pickle.dump((stacks,found),open(os.path.join(T,'herostacks.pkl'),'wb'))
for i,a,q,g in stacks:
    n,r=found.get(g,('?'+g.hex(),{}))
    gv=r.get('GoldValue') or 0
    print(f"{a:6} {n:45} q{q:<4} gv{gv:6} sum{a*gv:8} cat{r.get('Category')}")
