import sys,os,pickle
sys.path.insert(0,'.')
from pak import read_pak,get
from merge import order
# usage: find_refs.py <base> <substr-in-filename|-> <bytes-needle,...>
base=sys.argv[1]; fn=sys.argv[2].lower(); needles=[n.encode() for n in sys.argv[3].split(',')]
final={}
for p in order(base):
    d,o=read_pak(p)
    for k,e in o.items(): final[k]=(p,d,e)
for k,(p,d,e) in final.items():
    if fn!='-' and fn not in k: continue
    b=get(d,e)
    hit=[n.decode() for n in needles if n in b]
    if hit: print(os.path.basename(p),e[0],hit)
