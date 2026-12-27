# reviewer's plant runner: pl.py ROOT JOBS TARGET_REGEX PLANTFILE... ; each plant in a copy of ROOT with its build (qN), only "test TESTS=x" plants
import subprocess as sp, sys, os, re, threading, queue
R, J, rx, files = sys.argv[1], int(sys.argv[2]), re.compile(sys.argv[3]), sys.argv[4:]
env = dict(os.environ, SQL_SA_PASSWORD='Homeros_Test1', SQL_PG_PASSWORD='Homeros_Test1', SQL_ORA_PASSWORD='Homeros_Test1', PATH='/usr/bin:/bin:' + R + '/tools-env/bin:' + os.environ['PATH'])
q = queue.Queue()
for f in files:
    for l in open(f, encoding='utf-8'):
        a = l.rstrip('\n').split('~', 5)
        if len(a) < 6 or l.startswith('#') or not a[1].startswith(('test TESTS=','flows ')) or not rx.search(a[1]): continue
        q.put(a)
print(q.qsize(), 'plants', flush=True)
lock = threading.Lock()
def work(k):
    d = '/home/claude/q%d' % k
    sp.run(['rsync', '-a', '--delete', '--exclude=.git', '--exclude=build/clang', '--exclude=build/gcc', '--exclude=build/state', '--exclude=build/win', '--exclude=build/fuzz', '--exclude=build/tsan', '--exclude=build/mcdc', '--exclude=tools-env', R + '/', d + '/'], check=True)
    while True:
        try: a = q.get_nowait()
        except queue.Empty: return
        p = os.path.join(d, a[3]); o = open(p, encoding='utf-8').read(); old = a[4].replace('¶', '\n')
        if o.count(old) != 1:
            print('BROKEN', a[0], flush=True); continue
        open(p, 'w', encoding='utf-8').write(o.replace(old, a[5].replace('¶', '\n')))
        try:
            b = sp.run(('%s make -s %s' % (a[2] + ' &&' if a[2].strip() else '', a[1])) if a[1].startswith('flows') else '%s make -s -f /home/claude/rv/one.mk one %s' % (a[2] + ' &&' if a[2].strip() else '', a[1].split(' ', 1)[1]), shell=True, cwd=d, capture_output=True, text=True, errors='replace', timeout=400, env=env); out = b.stdout + b.stderr; rc = b.returncode
        except sp.TimeoutExpired: out = 'TIMEOUT'; rc = 124
        open(p, 'w', encoding='utf-8').write(o)
        m = re.search(r'.*(CHECK\(|ERROR: AddressSanitizer|runtime error|[1-9]\d* of \d+ [^\n]*differ|FAIL).*', out)
        cc = re.search(r'\.[ch]:\d+(:\d+)?: (fatal )?(error|warning):|undefined reference|ld returned', out)
        c = 'NOBUILD' if cc else 'TIMEOUT' if rc == 124 else 'caught' if rc and m else 'NOT CAUGHT' if not rc else 'OTHER'
        with lock: print(c, '|', a[0], '|', (m[0] if m else out[-160:])[:120].replace('\n', ' '), flush=True)
T = [threading.Thread(target=work, args=(k,)) for k in range(J)]
[t.start() for t in T]; [t.join() for t in T]
