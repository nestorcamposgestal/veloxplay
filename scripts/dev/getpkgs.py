# getpkgs.py <package...>: downloads MSYS2 (ucrt64) packages and all they need, and extracts them in ./root
# Needs the package index extracted in ./db (see README.md)
import os,re,sys,subprocess,concurrent.futures as cf
db={}; prov={}
for d in os.listdir('db'):
    t=open(f'db/{d}/desc').read(); f={}
    for b in re.split(r'\n\n+',t):
        l=b.strip().split('\n')
        if l and l[0].startswith('%'): f[l[0].strip('%')]=l[1:]
    n=f['NAME'][0]; db[n]=f
    for p in f.get('PROVIDES',[]): prov.setdefault(re.split('[<>=]',p)[0],n)
P='mingw-w64-ucrt-x86_64-'
want=[P+x for x in sys.argv[1:]]; seen=set(); st=want[:]
skip={P+'python',P+'qt6-tools',P+'qt6-doc'}
while st:
    n=re.split('[<>=]',st.pop())[0]
    if n not in db: n=prov.get(n,n)
    if n in seen or n in skip: continue
    if n not in db: print('missing',n); continue
    seen.add(n); st+=db[n].get('DEPENDS',[])
tot=sum(int(db[n]['CSIZE'][0]) for n in seen); print(len(seen),'pkgs',tot//2**20,'MiB')
os.makedirs('pk',exist_ok=True); os.makedirs('root',exist_ok=True)
def g(n):
    fn=db[n]['FILENAME'][0]; o='pk/'+fn
    if not os.path.exists(o):
        r=subprocess.run(['curl','-sfL','--retry','3','-m','300','-o',o+'.p','https://repo.msys2.org/mingw/ucrt64/'+fn.replace('~','%7E')])
        if r.returncode: return n+' FAIL'
        os.rename(o+'.p',o)
    return subprocess.run(['tar','--zstd','-xf',o,'-C','root','--exclude=.*INFO','--exclude=.MTREE','--exclude=.INSTALL'],capture_output=True,text=True).stderr or None
with cf.ThreadPoolExecutor(12) as ex:
    for r in ex.map(g,sorted(seen)):
        if r: print(r[:200])
