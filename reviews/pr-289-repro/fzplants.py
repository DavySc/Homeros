"""fzplants.py FILE: each fuzz plant of FILE aimed at src/sql/ora.c: the
text replaced in a copy, the fuzzer built on it and run 60 s from the
seeds; caught when it ends in a fault."""
import os, shutil, subprocess, sys, glob
W = sys.argv[2] if len(sys.argv) > 2 else '.'
n = c = 0
for line in open(sys.argv[1], encoding='utf-8'):
    p = line.rstrip('\n').split('~')
    if len(p) < 6 or p[3] != 'src/sql/ora.c' or not p[1].startswith('fuzz FUZZERS=sql_ora'): continue
    T = '/tmp/pr289-fz'
    shutil.rmtree(T, ignore_errors=True); os.makedirs(T + '/corp')
    s = open(W + '/src/sql/ora.c').read()
    old, new = p[4].replace('¶', '\n'), p[5].replace('¶', '\n')
    assert s.count(old) == 1, p[0]
    open(T + '/ora.c', 'w').write(s.replace(old, new).replace('#include "ora.h"', '#include "%s/src/sql/ora.h"' % os.path.abspath(W)).replace('#include "run.h"', '#include "%s/src/sql/run.h"' % os.path.abspath(W)))
    for f in glob.glob(W + '/tests/fuzz_sql_ora/*'): shutil.copy(f, T + '/corp')
    src = [W + '/tests/fuzz_sql_ora.c', W + '/reviews/pr-289-repro/clock.c', T + '/ora.c', W + '/src/sql/net.c', W + '/src/sql/run.c', W + '/src/tools/match.c'] + sum((glob.glob(W + '/src/' + d + '/*.c') for d in ('str', 'uni', 'date', 'text')), []) + glob.glob(W + '/src/syntax/tsql*.c')
    subprocess.run(['clang', '-g', '-O1', '-fsanitize=fuzzer,address,undefined', '-fno-sanitize-recover=undefined', '-D_DEFAULT_SOURCE', '-std=c17', '-I' + W + '/include', '-I' + W + '/src/sql', '-o', T + '/fuzz'] + src + ['-lssl', '-lcrypto'], check=True, capture_output=True)
    r = subprocess.run([T + '/fuzz', '-max_total_time=60', '-artifact_prefix=' + T + '/', T + '/corp'], capture_output=True, text=True)
    n += 1; c += r.returncode != 0
    print(p[0], '->', 'caught' if r.returncode else 'NOT CAUGHT', flush=True)
print('%d fuzz plants, %d caught' % (n, c))
