import sys,os,pickle,re
sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
q=sys.argv[1].lower()
hits={}
for p in order('Strings'):
    d,o=read_pak(p)
    for k,e in o.items():
        if not k.endswith('.ini'): continue
        b=get(d,e)
        t=b.decode('utf-16') if b[:2] in (b'\xff\xfe',b'\xfe\xff') else b.decode('utf8','replace')
        for line in t.splitlines():
            if '=' not in line: continue
            key,val=line.split('=',1); cols=val.split(';')
            ru=cols[16] if len(cols)>16 else ''
            if q in ru.lower(): hits[key]=ru
for k,v in sorted(hits.items()): print(k,'=',v)
