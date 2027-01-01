import json,sys
T={}
for f in sys.argv[1:]:
    for r in json.load(open(f)):
        p=r['got'].index(r['want']) if r['want'] in r['got'] else (-2 if not r['got'] else -1)
        T.setdefault((r['kind'],r['k'],r['bin']),[]).append(p)
for k in sorted(T):
    v=T[k];n=len(v);print(k,'n',n,'first %d (%.0f%%) top5 %d (%.0f%%) no popup %d'%(sum(p==0 for p in v),100*sum(p==0 for p in v)/n,sum(0<=p<5 for p in v),100*sum(0<=p<5 for p in v)/n,sum(p==-2 for p in v)))
