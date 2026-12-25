import subprocess, time, sys, statistics
def t(n, tail, runs=3):
    open('/tmp/perf.txt','w').write('foo bar baz\n'*n)
    keys = [81,106]*(n-1) + tail
    inp = ' '.join(map(str,keys)).encode()
    r=[]
    for _ in range(runs):
        a=time.perf_counter(); p=subprocess.run(['build/gcc/conform_drv','/tmp/perf.txt'],input=inp,capture_output=True); r.append(time.perf_counter()-a)
        assert p.returncode==0, p.stderr[-300:]
    return statistics.median(r), min(r), max(r)
for n in (1000, 4000, 16000, 30000):
    base=t(n,[])
    x=t(n,[120])
    a=t(n,[65,59,27])
    xu=t(n,[120,117])
    print(n,'place %.3f  +x %.3f  +A;Esc %.3f  +x,u %.3f' % (base[0], x[0]-base[0], a[0]-base[0], xu[0]-x[0]), 'ranges', base[1:], x[1:], flush=True)
