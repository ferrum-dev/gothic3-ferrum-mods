import sys,os,pickle,re
sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
it=pickle.load(open('items.pkl','rb'))
byn={n:(g,r) for g,(n,r) in it.items()}
W=['It_2H_Sword_BloodDragonSword','It_Hammer_Destiny','It_Axe_Diminisher','It_2H_Sword_Mahmud','It_2H_Sword_MahmudGhost','It_Axe_BerserkerRageAxe_01','It_Axe_BarbarianAxe_01','It_Axe_Halderam','It_Hammer_Great','It_Axe_Barbarian','It_Axe_TrollFist','It_Axe_BerserkerAxe_01','It_Axe_Winged','It_2H_Sword_FireCup','It_1H_Sword_GhostZuben','It_Axe_Lee','It_Axe_Kan','Sword_2H_Risen_SoulRipper','It_Axe_MinersPride','It_Axe_DoubleDecker']
A=['Body_Lares_Body__01','Body_Arcania_Stuark','Body_SpellswordCuirass','Body_Lord','Body_Arcania_Merc_4','Body_Arcania_Merc_5','Body_NordOrcSlayer','Body_Arcania_Tushoo','Body_Risen_Titan','Body_Arcania_Merc_6','Body_NrdElite','Body_Merc_Orcish','Body_KingGuard','Body_Knight_Unique','Body_MercOrc_Hero']
names=set(W+A)
for n in list(names):
    base=n
    for k in byn:
        if k.startswith(base+'_') and ('Selfforged' in k) : names.add(k)
for k,(g,r) in byn.items():
    if r['Category']==7 or 'Recipe' in k:
        pass
# recipes: items whose name contains Recipe and the base item's name
rec={}
for k in byn:
    if 'ecipe' in k: rec[k]=1
pats={}
for n in names|set(rec):
    g,r=byn[n]; pats[n]=(bytes.fromhex(r['_g2']),n.encode())
ident=re.compile(rb'[A-Za-z][A-Za-z0-9_\-]{4,60}')
out={}
for base in ['Projects_compiled','Infos']:
    final={}
    for p in order(base):
        d,o=read_pak(p)
        for k,e in o.items(): final[k]=(p,e)
    cur=None;dd=None
    for k,(p,e) in sorted(final.items(),key=lambda x:x[1][0]):
        if p!=cur: cur=p; dd=read_pak(p)[0]
        b=get(dd,e)
        for n,(g2,s) in pats.items():
            for pat,kind in ((g2,'guid'),(s,'name')):
                i=b.find(pat)
                while i>=0:
                    if kind=='name' and i+len(pat)<len(b) and re.match(rb'[A-Za-z0-9_]',b[i+len(pat):i+len(pat)+1]): pass
                    else:
                        ctx=[x.decode() for x in ident.findall(b[max(0,i-3000):i])][-6:]
                        out.setdefault(n,[]).append((os.path.basename(p),e[0],kind,ctx))
                    i=b.find(pat,i+1)
pickle.dump(out,open('sources.pkl','wb'))
for n in sorted(out):
    print('==',n,len(out[n]))
    for x in out[n][:8]: print('   ',x[0],x[1].split('/')[-1][:60],x[2],x[3])
