import sys,struct,zlib,pickle,os
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
p=sys.argv[1]
d=open(p,'rb').read()
raw=zlib.decompress(d[16:])
pickle.dump(raw,open(os.path.join(os.environ.get('TEMP','.'),'g3raw.pkl'),'wb'))
# string table
def strtab(raw):
    L=len(raw)
    for off in range(L-4,L-3_000_000,-1):
        n=struct.unpack_from('<I',raw,off)[0]
        if 30000<=n<=80000:
            q=off+4; ok=True; out=[]
            try:
                for i in range(n):
                    l=struct.unpack_from('<H',raw,q)[0]; q+=2
                    s=raw[q:q+l]; q+=l
                    if i<5 and not all(32<=c<127 for c in s): ok=False;break
                    out.append(s.decode('latin1'))
            except Exception: ok=False
            if ok and abs(q-L)<64: return off,out
    raise SystemExit('no strtab')
off,S=strtab(raw)
print('strings',len(S))
idx={s:i for i,s in enumerate(S)}
hero=bytes.fromhex('054d6e4a5f059340bc5c2ca0cca66745')
h=raw.find(hero+b'\0\0\0\0')
size=struct.unpack_from('<I',raw,h+20)[0]
print('hero rec',h,size)
rec=raw[h:h+24+size]
it=pickle.load(open('items.pkl','rb'))
byg={}
for g,(n,r) in it.items():
    byg[bytes.fromhex(g)]=(n,r); byg.setdefault(bytes.fromhex(r['_g2']),(n,r))
A=idx.get('Amount')
pat=struct.pack('<HHH',A,idx['int'],0x1e)
inv=[]
i=0
while True:
    i=rec.find(pat,i)
    if i<0: break
    amt=struct.unpack_from('<i',rec,i+10)[0]
    j=rec.find(b'\x01\x00\x01',i+14,i+4000)
    # find first template proxy that maps to item
    k=i; name=None
    while True:
        k=rec.find(b'\x01\x00\x01',k+1,i+6000)
        if k<0: break
        g=rec[k+3:k+19]
        if g in byg: name=byg[g]; break
    inv.append((amt,name))
    i+=1
tot=0
for amt,nm in inv:
    if nm:
        n,r=nm; gv=r.get('GoldValue',0) or 0
        print(f"{amt:6} {n:40} gv{gv:6} cat{r['Category']}")
    else: print(amt,'?')
# attributes: look for strings
for key in ['STR','DEX','SMT','LP','HP','INT','ALC','THF','gold']:
    pass
