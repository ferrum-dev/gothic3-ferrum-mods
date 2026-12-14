import sys,struct,pickle,os,re
T=os.environ['TEMP']
raw=pickle.load(open(os.path.join(T,'g3raw.pkl'),'rb'))
S=pickle.load(open(os.path.join(T,'g3S.pkl'),'rb'))
idx={s:i for i,s in enumerate(S)}
it=pickle.load(open('items.pkl','rb'))
byg={}
for g,(n,r) in it.items():
    byg.setdefault(bytes.fromhex(r['_g2']),(n,r)); byg.setdefault(bytes.fromhex(g),(n,r))
amt=re.escape(struct.pack('<HHH',idx['Amount'],idx['int'],0x1e))
tpl=struct.pack('<HHH',idx['Template'],idx['eCTemplateEntityProxy'],0x1e)
start=int(sys.argv[1]); end=int(sys.argv[2])
prev=None; tot={}
for m in re.finditer(amt,raw[start:end]):
    i=start+m.start()
    if prev and i-prev>2000: print('--- gap',prev,i)
    prev=i
    a=struct.unpack_from('<i',raw,i+10)[0]; q=struct.unpack_from('<i',raw,i+24)[0]
    j=raw.find(tpl,i,i+300); g=raw[j+13:j+29]
    n,r=byg.get(g,('?'+g.hex(),{}))
    print(i,a,n,'q%d'%q,'gv',r.get('GoldValue'),'cat',r.get('Category'))
