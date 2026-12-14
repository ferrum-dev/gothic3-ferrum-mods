import sys,os,re
sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
want=sys.argv[1].lower()
for p in order('Infos'):
    d,o=read_pak(p)
    for k,e in o.items():
        if want in k:
            b=get(d,e)
            print('##',os.path.basename(p),e[0])
            for s in re.findall(rb'[\x20-\x7e]{4,}',b): print('  ',s.decode())
