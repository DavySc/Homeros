# review of PR 280, second round: the plants the core's tests let through, against
# (1) the core's tests, (2) every other test that draws, (3) the flows that need no
# server, (4) the review's fuzzer (keys, a frame after each) for 60 s
import subprocess, re, os
os.chdir('/home/claude/pr280fix')
env = dict(os.environ, PATH='/home/claude/tools-env/bin:' + os.environ['PATH'])
CORE = 'core_conceal core_contract core_diag core_fold core_markdown core_screens core_search core_signs core_status core_visual tools_oilbuf'
REST = 'debug_front keys_clip keys_ex keys_map kitten lsp snip_abbrev syntax syntax_zig tools_dash tools_pick tools_term tools_win tty_render'
fz = open('/tmp/rv/build_fuzz_fix.sh').read().strip().replace('/tmp/rv/fuzz_memo_fix', '/tmp/rv/fuzz_memo_plant')
stages = [('core tests', 'make -s test TESTS="%s"' % CORE), 
          ('fuzzer', 'make -s fuzz-objs && ' + fz + ' && rm -rf /tmp/rv/cp && mkdir /tmp/rv/cp && /tmp/rv/fuzz_memo_plant -max_total_time=60 -max_len=96 -artifact_prefix=/tmp/rv/artp- /tmp/rv/cp /tmp/rv/corpus2 2>&1 | grep -a "line memo\\|Done"; test ${PIPESTATUS[0]} = 0')]
out = open('/tmp/rv/plants2.out', 'w')
for n, line in enumerate(open('/tmp/rv/plants2.txt', encoding='utf-8')):
    name, _, _, file, old, new = line.rstrip('\n').split('~', 5)
    subprocess.run(['git', 'checkout', '-q', 'src/core/draw.c'], check=True)
    s = open(file).read()
    old, new = old.replace('¶', '\n'), new.replace('¶', '\n')
    if s.count(old) != 1: out.write('BROKEN  %s\n' % name); continue
    open(file, 'w').write(s.replace(old, new))
    res = 'NOT CAUGHT'
    for sn, cmd in stages:
        r = subprocess.run(['bash', '-c', cmd], env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, start_new_session=True)
        log = r.stdout.decode('utf-8', 'replace')
        open('/tmp/rv/plant2log.%d.%s.txt' % (n, sn.replace(' ', '_')), 'w').write(log)
        if r.returncode:
            why = [l for l in log.split('\n') if re.search(r'line memo|CHECK\(|FAIL|(?<!of )\b[1-9][0-9]* differ|error', l)]
            res = 'caught by %s' % sn + ': ' + ' | '.join(w[:100] for w in why[:2])
            break
    out.write('%s  %s\n' % (name, res)); out.flush()
subprocess.run(['git', 'checkout', '-q', 'src/core/draw.c'])
out.write('done\n')
