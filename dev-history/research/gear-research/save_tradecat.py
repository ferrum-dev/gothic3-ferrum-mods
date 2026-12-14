"""For every NPC with TradeCategory!=0 in templates: find its entity record in the save and read TradeCategory + DefeatedByPlayer there.
Also check the removed-entity list."""
import sys,os,struct,pickle,re
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from pak import read_pak,get
from merge import order
T=os.environ['TEMP']
D=pickle.load(open(os.path.join(T,'recipes_all.pkl'),'rb'))
tg=D['tplguids']
cat=pickle.load(open(os.path.join(T,'tradecat.pkl'),'rb'))
names=[n for v,n,p in cat if v==1]+sys.argv[1:]
raw=pickle.load(open(os.path.join(T,'g3raw.pkl'),'rb'))
S=None
L=len(raw)
for off in range(L-4,L-3_000_000,-1):
    n=struct.unpack_from('<I',raw,off)[0]
    if 30000<=n<=80000:
        q=off+4; out=[]
        try:
            for i in range(n):
                l=struct.unpack_from('<H',raw,q)[0]; q+=2; out.append(raw[q:q+l].decode('latin1')); q+=l
        except Exception: continue
        if abs(q-L)<64 and all(s.isprintable() for s in out[:5]): S=out;break
ix={s:i for i,s in enumerate(S)}
cnt=struct.unpack_from('<I',raw,27)[0]
removed={raw[31+i*20:47+i*20] for i in range(cnt)}
ents={}
for p in order('Projects_compiled'):
    d,o=read_pak(p)
    for k,e in o.items():
        if not k.endswith('.lrentdat'): continue
        b=get(d,e)
        for n in names:
            for g in tg.get(n,()):
                for m in re.finditer(re.escape(b'\x40\x00\x53\x00\x01'+g+b'\x00\x00\x00\x00\x53\x00\x01\x00'),b):
                    ents.setdefault(n,set()).add(b[m.end():m.end()+16])
def prop(rec,name,typ):
    if name not in ix or typ not in ix: return None
    j=rec.find(struct.pack('<HHH',ix[name],ix[typ],0x1e))
    if j<0: return None
    sz=struct.unpack_from('<I',rec,j+6)[0]; d=rec[j+10:j+10+sz]
    return struct.unpack_from('<I',d,2)[0] if sz==6 else (d[0] if sz==1 else d.hex())
for n in names:
    for g in ents.get(n,()):
        st=f"{n:32} removed={g in removed}"
        i=raw.find(g+b'\x00\x00\x00\x00'); found=False
        while i>=0:
            sz=struct.unpack_from('<I',raw,i+20)[0]
            if 50<sz<2_000_000 and raw[i+24:i+29] in (b'\x40\x00\x53\x00\x01',) or raw[i+24:i+27]==b'\x53\x00\x01':
                rec=raw[i:i+24+sz]
                tc=prop(rec,'TradeCategory','bTPropertyContainer<enum gETradeCategory>')
                dp=prop(rec,'DefeatedByPlayer','bool'); ts2=None
                j=rec.find(struct.pack('<HHH',ix['TreasureSet2'],ix['bCString'],0x1e))
                if j>=0: ts2=S[struct.unpack_from('<H',rec,j+10)[0]]
                st+=f" rec@{i} TradeCategory={tc} DefeatedByPlayer={dp} TS2={ts2}"; found=True; break
            i=raw.find(g+b'\x00\x00\x00\x00',i+1)
        if not found: st+=' NO RECORD IN SAVE'
        print(st)
