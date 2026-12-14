import struct,tple
def proxies(b):
    off,m,s=tple.strtab(b); N=len(s); out={}
    p=0
    while p<off-10:
        n,t,v=struct.unpack_from('<HHH',b,p)
        if v==0x1e and n<N and t<N and s[t]=='eCTemplateEntityProxy':
            sz=struct.unpack_from('<I',b,p+6)[0]; d=b[p+10:p+10+sz]
            if sz>=19: out[s[n]]=d[3:19]
            p+=10+sz; continue
        p+=1
    return out
