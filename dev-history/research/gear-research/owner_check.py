import pickle,os,re,struct
T=os.environ['TEMP']
raw=pickle.load(open(os.path.join(T,'g3raw.pkl'),'rb'))
stacks,found=pickle.load(open(os.path.join(T,'herostacks.pkl'),'rb'))
hero=bytes.fromhex('054d6e4a5f059340bc5c2ca0cca66745')
# entity record headers: <16 GUID> 00000000 <u32 size> [40 00] 53 00 01
recs=[]
for m in re.finditer(rb'(?s)(.{16})\x00\x00\x00\x00(.{4})(?:\x40\x00)?\x53\x00\x01',raw[1250000:1600000]):
    st=1250000+m.start(); sz=struct.unpack('<I',m.group(2))[0]
    if 100<sz<5_000_000: recs.append((st,st+24+sz,m.group(1)))
def owner(i):
    c=[r for r in recs if r[0]<=i<r[1]]
    return min(c,key=lambda r:r[1]-r[0]) if c else None
from collections import Counter
own=Counter()
for i,a,q,g in stacks:
    o=owner(i); own[(o[2].hex() if o else None, o[0] if o else None, o[1] if o else None)]+=1
for k,v in own.most_common(): print(v,k, 'HERO' if k[0]==hero.hex() else '')
for i,a,q,g in stacks:
    if found[g][0].endswith('It_Gold'): o=owner(i); print('gold',a,'at',i,'owner',o[2].hex() if o else None)
