import sys,struct,pickle,os
raw=pickle.load(open(os.path.join(os.environ['TEMP'],'g3raw.pkl'),'rb'))
S=pickle.load(open(os.path.join(os.environ['TEMP'],'g3S.pkl'),'rb')) if os.path.exists(os.path.join(os.environ['TEMP'],'g3S.pkl')) else None
if S is None:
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
            if abs(q-L)<64 and all(s.isprintable() for s in out[:5]): S=out;break
    pickle.dump(S,open(os.path.join(os.environ['TEMP'],'g3S.pkl'),'wb'))
N=len(S)
a,b=int(sys.argv[1]),int(sys.argv[2])
p=a
while p<b:
    n,t,v=struct.unpack_from('<HHH',raw,p)
    if v==0x1e and n<N and t<N and n!=t and S[n] and S[t]:
        sz=struct.unpack_from('<I',raw,p+6)[0]
        d=raw[p+10:p+10+min(sz,40)]
        val=d.hex()
        if S[t] in('int','long') and sz==4: val=struct.unpack('<i',d)[0]
        elif S[t]=='bCString' and sz==2: val=S[struct.unpack('<H',d)[0]]
        print(p,S[n],S[t],sz,val); p+=10; continue
    p+=1
