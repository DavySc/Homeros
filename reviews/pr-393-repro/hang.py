import sys,re,subprocess,tempfile,os
sys.path.insert(0,'/home/claude/Homeros/tools'); import conform as C
t,k=sys.argv[2].split(' | ',1)
f=tempfile.NamedTemporaryFile('w',suffix='.txt',delete=False); f.write(t.replace('\\n','\n').replace('\\t','\t')); f.close()
keys=' '.join(C.codes(x) for x in re.findall('<[^<>]+>|.',k))
open('/tmp/rv/hang.keys','w').write(keys); print(f.name)
