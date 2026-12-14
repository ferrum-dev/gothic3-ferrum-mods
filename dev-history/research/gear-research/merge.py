import sys,os,glob,pickle
sys.path.insert(0,os.path.dirname(__file__))
from pak import read_pak, get
def order(base):
    D='C:/Games/Gothic 3/Data/'
    fl=[base+'.pak']+sorted(glob.glob(D+base+'.p[0-9][0-9]'))+[base+'.mod']+sorted(glob.glob(D+base+'.m[0-9][0-9]'))+[base+'.nod']+sorted(glob.glob(D+base+'.n[0-9][0-9]'))
    return [os.path.join(D,os.path.basename(f)) for f in fl if os.path.exists(os.path.join(D,os.path.basename(f)))]
def merged(base):
    res={}
    for p in order(base):
        d,o=read_pak(p)
        for k,e in o.items(): res[k]=(os.path.basename(p),e[0],get(d,e))
    return res
if __name__=='__main__':
    base=sys.argv[1]
    r=merged(base); print(base,len(r))
    pickle.dump(r,open(os.path.join(os.path.dirname(__file__),base+'.pkl'),'wb'))
