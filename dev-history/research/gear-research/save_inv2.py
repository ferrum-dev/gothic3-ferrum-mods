import sys,struct,pickle,os
raw=pickle.load(open(os.path.join(os.environ['TEMP'],'g3raw.pkl'),'rb'))
def strtab(raw):
    L=len(raw)
    for off in range(L-4,L-3_000_000,-1):
        n=struct.unpack_from('<I',raw,off)[0]
        if 30000<=n<=80000:
            q=off+4; out=[]
            try:
                for i in range(n):
                    l=struct.unpack_from('<H',raw,q)[0]; q+=2
                    out.append(raw[q:q+l].decode('latin1')); q+=l
            except Exception: continue
            if abs(q-L)<64 and all(s.isprintable() for s in out[:5]): return out
S=strtab(raw); idx={s:i for i,s in enumerate(S)}
hero=bytes.fromhex('054d6e4a5f059340bc5c2ca0cca66745')
hs=[];i=0
while True:
    i=raw.find(hero,i)
    if i<0:break
    hs.append(i);i+=1
print('hero occurrences',hs[:20])
h=hs[0]
print(raw[h-8:h+64].hex(' '))
it=pickle.load(open('items.pkl','rb'))
byg={}
for g,(n,r) in it.items():
    byg[bytes.fromhex(g)]=(n,r); byg.setdefault(bytes.fromhex(r['_g2']),(n,r))
    byg.setdefault(r['_g2'].encode()[:16],(n,r))
A=idx['Amount']; pat=struct.pack('<HHH',A,idx['int'],0x1e)
lim=int(sys.argv[1]) if len(sys.argv)>1 else 400
i=h;c=0
while c<lim:
    i=raw.find(pat,i)
    if i<0:break
    amt=struct.unpack_from('<i',raw,i+10)[0]
    k=i;name=None
    while True:
        k=raw.find(b'\x01\x00\x01',k+1,i+6000)
        if k<0:break
        g=raw[k+3:k+19]
        if g in byg: name=byg[g][0]+' gv%s'%byg[g][1].get('GoldValue');break
    if name is None:
        k=raw.find(b'\x01\x00\x01',i,i+6000); name='?'+repr(raw[k+3:k+19]) if k>0 else '?'
    print(i,amt,name); i+=1;c+=1
