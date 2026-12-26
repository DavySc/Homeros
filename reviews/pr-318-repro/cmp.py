import re,collections
def load(p):
    d={}
    for l in open(p,errors='replace'):
        m=re.match(r'caught +(.*?)   \(make (.*?)\): (.*)$',l.rstrip('\n'))
        if m: d[(m.group(1),m.group(2))]=m.group(3)
    return d
def norm(s):
    s=re.sub(r'/home/runner/\S*','PATH',s); s=re.sub(r'0x[0-9a-f]+','X',s); s=re.sub(r'\d+','N',s); return s[:60]
o,n=load('oldlogs/all.txt'),load('runlogs/all.txt')
both=set(o)&set(n); print(len(o),len(n),len(both),'only old',len(set(o)-set(n)),'only new',len(set(n)-set(o)))
diff=[(k,o[k],n[k]) for k in both if norm(o[k])!=norm(n[k])]
print('reason differs:',len(diff))
c=collections.Counter((norm(a),norm(b)) for k,a,b in diff)
for (a,b),v in c.most_common(60): print(v,'|',a,'=>',b)
import pickle; pickle.dump(diff,open('diff.pkl','wb'))
