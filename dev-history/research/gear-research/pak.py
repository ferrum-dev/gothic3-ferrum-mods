import struct, zlib, sys
def read_pak(path):
    f=open(path,'rb'); d=f.read()
    hdr=struct.unpack_from('<6I3Q',d,0)
    root=hdr[7]; pos=[root]; out={}
    def u32():
        v=struct.unpack_from('<I',d,pos[0])[0]; pos[0]+=4; return v
    def u64():
        v=struct.unpack_from('<Q',d,pos[0])[0]; pos[0]+=8; return v
    def name():
        n=u32()
        if n==0: return ''
        s=d[pos[0]:pos[0]+n].decode('latin1'); pos[0]+=n+1; return s
    def entry():
        pos[0]+=24; u64(); attr=u32()
        if attr&0x10:
            nm=name(); nd=u32()
            for _ in range(nd): entry()
            nf=u32()
            for _ in range(nf): entry()
        else:
            off=u64(); ps=u64(); us=u64(); enc=u32(); comp=u32(); nm=name(); name()
            out[nm.lower()]=(nm,off,ps,us,comp)
    entry()
    return d,out
def get(d,e):
    nm,off,ps,us,comp=e
    b=d[off:off+ps]
    if comp==2 or (comp and b[:1]==b'\x78'): b=zlib.decompress(b)
    return b
if __name__=='__main__':
    d,o=read_pak(sys.argv[1]); print(len(o)); 
    for k in list(o)[:5]: print(o[k])
