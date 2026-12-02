import glob,sys
for f in sorted(glob.glob('tests/plants/*.txt')):
    for ln in open(f,encoding='utf-8').read().split('\n'):
        if not ln or ln.startswith('#'): continue
        p=ln.split('~',5)
        try: src=open(p[3],encoding='utf-8',errors='surrogateescape').read()
        except Exception as e: print('nofile',f,p[3]); continue
        c=src.count(p[4].replace('¶','\n'))
        if c!=1: print(c,f,p[0],'|',p[2][:50],'|',p[3],'|',p[4][:80])
