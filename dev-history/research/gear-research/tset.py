import sys,pickle;sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
idx=pickle.load(open('allidx.pkl','rb'))
it=pickle.load(open('items.pkl','rb'))
stat={n:r for g,(n,r) in it.items()}
want=sys.argv[1].split(',')
final={}
for p in order('Templates'):
    d,o=read_pak(p)
    for k,e in o.items(): final[k]=(p,e)
for w in want:
    ks=[k for k in final if k.endswith('.tple') and w.lower() in k.split('/')[-1]]
    for k in ks:
        p,e=final[k]; b=get(read_pak(p)[0],e)
        n_=int.from_bytes(b[0x1b:0x1f],'little'); st=0x1f+2*n_; me=b[st+0x117:st+0x127]
        found=[]
        for i in range(len(b)-16):
            g=b[i:i+16]
            if g!=me and g in idx: found.append(idx[g][0])
        sel=[f for f in found if f in stat and (stat[f]['Category'] in (1,2,7) or 'ecipe' in f)]
        others=[f for f in found if f not in sel]
        print('##',e[0].split('/')[-1],'[',p.split('/')[-1],']'); print('   items:',sel[:40]); print('   refs:',others[:15])
