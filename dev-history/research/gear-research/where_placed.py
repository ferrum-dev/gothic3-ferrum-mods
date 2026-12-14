import sys,os,pickle,re,struct
sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
T=os.environ['TEMP']
D=pickle.load(open(os.path.join(T,'recipes_all.pkl'),'rb'))
tg=D['tplguids']
names=sys.argv[1].split(',')
want={}
for k,gs in tg.items():
    s=k[k.rfind('It_'):] if 'It_' in k else k
    if s in names or s.replace('_ForSale','') in names:
        for g in gs: want[g]=s
for p in order('Projects_compiled'):
    d,o=read_pak(p)
    for k,e in o.items():
        if not k.endswith('.lrentdat'): continue
        b=get(d,e)
        for g,s in want.items():
            i=b.find(b'\x40\x00\x53\x00\x01'+g)
            while i>=0:
                # entity matrix follows the name header; print nearby floats that look like a position
                print(s,os.path.basename(p),e[0].split('/')[-1],'off',i)
                i=b.find(b'\x40\x00\x53\x00\x01'+g,i+1)
