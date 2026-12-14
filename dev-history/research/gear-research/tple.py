import struct
def strtab(b):
    off=struct.unpack_from('<I',b,10)[0]
    p=off
    magic=b[p:p+4]; p+=5
    n=struct.unpack_from('<I',b,p)[0]; p+=4
    out=[]
    for i in range(n):
        l=struct.unpack_from('<H',b,p)[0]; p+=2
        out.append(b[p:p+l].decode('latin1')); p+=l
    return off,magic,out

def props(b):
    off,m,s=strtab(b)
    N=len(s); res={}
    p=0
    while p<off-10:
        n,t,v=struct.unpack_from('<HHH',b,p)
        if v==0x1e and n<N and t<N and n!=t:
            size=struct.unpack_from('<I',b,p+6)[0]
            ty=s[t]
            if size<=64 and p+10+size<=off and (ty in('int','long','float','bool','short','bCString','char') or ty.startswith('bTPropertyContainer')):
                d=b[p+10:p+10+size]; val=None
                if ty in('int','long') and size==4: val=struct.unpack('<i',d)[0]
                elif ty=='float' and size==4: val=round(struct.unpack('<f',d)[0],3)
                elif ty=='bool' and size==1: val=d[0]
                elif ty=='short' and size==2: val=struct.unpack('<h',d)[0]
                elif ty=='bCString' and size==2:
                    i=struct.unpack('<H',d)[0]; val=s[i] if i<N else None
                elif ty.startswith('bTPropertyContainer') and size==6: val=struct.unpack_from('<I',d,2)[0]
                if val is not None:
                    res.setdefault(s[n],val); p+=10+size; continue
        p+=1
    return s,res
