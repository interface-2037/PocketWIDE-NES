import sys,re
# after each LOAD: frames black, then small-picture frames (blank=0 show=0) before the first wide frame, total to first wide
for fn in sys.argv[1:]:
    L=open(fn).read().split('\n'); res=[]
    for i,l in enumerate(L):
        if l.startswith('LOAD'):
            blk=small=0; first=None; flash=0
            for k,m in enumerate(L[i+1:i+200]):
                mm=re.match(r'(\d+) show=(\d) solid=(\d).*blank=(\d)',m)
                if not mm: continue
                sh,bl=int(mm[2]),int(mm[4])
                if bl: blk+=1; continue
                if sh: first=k; break
                small+=1
            res.append(f"{blk}b/{small}s")
    print(fn.split('/')[-1], ' '.join(res))
