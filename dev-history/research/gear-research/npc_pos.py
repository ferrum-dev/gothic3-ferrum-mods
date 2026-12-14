import sys,os,struct,pickle,re
sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
T=os.environ['TEMP']
D=pickle.load(open(os.path.join(T,'recipes_all.pkl'),'rb'))
tg=D['tplguids']
cat=pickle.load(open(os.path.join(T,'tradecat.pkl'),'rb'))
names=[n for v,n,p in cat if v==1 and p]+['Bakaresh_City_Aldo','MoraSul_City_Ismael']
raw=pickle.load(open(os.path.join(T,'g3raw.pkl'),'rb'))
ents={}
for p in order('Projects_compiled'):
    d,o=read_pak(p)
    for k,e in o.items():
        if not k.endswith('.lrentdat'): continue
        b=get(d,e)
        for n in names:
            for g in tg[n]:
                for m in re.finditer(re.escape(b'\x40\x00\x53\x00\x01'+g+b'\x00\x00\x00\x00\x53\x00\x01\x00'),b):
                    ents.setdefault(n,set()).add(b[m.end():m.end()+16])
def pos(eg):
    i=raw.find(eg)
    while i>=0:
        x,y,z=struct.unpack_from('<3f',raw,i+75)
        if all(abs(c)<300000 for c in (x,y,z)) and abs(x)>100 and abs(z)>100 and -5000<y<40000: return (x,y,z)
        i=raw.find(eg,i+1)
    return None
res={}
for n in names:
    ps=[pos(g) for g in ents.get(n,())]
    ps=[p for p in ps if p and all(abs(c)<400000 for c in p)]
    res[n]=ps
    print(n,len(ents.get(n,())),ps)
hero=bytes.fromhex('054d6e4a5f059340bc5c2ca0cca66745')
hp=pos(hero); print('HERO',hp)
pickle.dump((res,hp),open(os.path.join(T,'fence_pos.pkl'),'wb'))


