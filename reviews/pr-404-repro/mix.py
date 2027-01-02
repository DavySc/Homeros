# what build/follow/sql.log holds: events by kind, texts sent by kind
import collections,binascii,sys
c=collections.Counter()
for l in open(sys.argv[1] if len(sys.argv)>1 else 'build/follow/sql.log').read().splitlines():
    p=l.split(' '); c[p[0]]+=1
    if p[0]=='Q':
        t=b'' if p[2]=='-' else binascii.unhexlify(p[2])
        if t.startswith(b'DECLARE '): c['Q with DECLARE']+=1
        if t.startswith(b'SET SHOWPLAN') or t.startswith(b'SET STAT'): c['Q SET '+t.decode()[-3:].strip()]+=1
        c['Q to '+p[1]]+=1
    if p[0]=='F': c['F ok=%s plan=%s asks=%s'%(p[1],p[2],p[3])]+=1
    if p[0]=='=': c['= run=%s link=%s'%(p[1],p[2])]+=1
for k in sorted(c): print(k,c[k])
