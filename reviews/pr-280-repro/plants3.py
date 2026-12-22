# second pass on PR 280: my plants (mine3.txt: name~file~old~new) against test_core_memo, then
# the core's other tests, then fuzz_core_memo for 60 s; the PR's changed plants against their own target
import subprocess, re, os
os.chdir('/home/claude/pr280fix')
env = dict(os.environ, PATH='/home/claude/tools-env/bin:' + os.environ['PATH'])
CORE = 'core_conceal core_contract core_diag core_fold core_markdown core_screens core_search core_signs core_status core_visual tools_oilbuf'
mine = [('memo test', 'make -s test TESTS=core_memo'), ('core tests', 'make -s test TESTS="%s"' % CORE), ('fuzzer', 'make -s fuzz FUZZERS=core_memo FUZZ_SECONDS=60')]
jobs = []
for line in open('/tmp/rv/mine3.txt', encoding='utf-8'):
    name, file, old, new = line.rstrip('\n').split('~', 3)
    jobs.append((name, file, old, new, mine))
for line in open('/tmp/rv/prplants3.txt', encoding='utf-8'):
    name, target, prep, file, old, new = line.rstrip('\n').split('~', 5)
    jobs.append((name, file, old, new, [('its target', 'make -s ' + target)]))
out = open('/tmp/rv/plants3.out', 'w')
for n, (name, file, old, new, stages) in enumerate(jobs):
    subprocess.run(['git', 'checkout', '-q', file], check=True)
    s = open(file).read()
    old, new = old.replace('¶', '\n'), new.replace('¶', '\n')
    if s.count(old) != 1: out.write('BROKEN  %s\n' % name); continue
    open(file, 'w').write(s.replace(old, new))
    res = 'NOT CAUGHT'
    for sn, cmd in stages:
        r = subprocess.run(['bash', '-c', cmd], env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, start_new_session=True)
        log = r.stdout.decode('utf-8', 'replace')
        open('/tmp/rv/plant3log.%d.%s.txt' % (n, sn.replace(' ', '_')), 'w').write(log)
        if r.returncode:
            why = [l for l in log.split('\n') if re.search(r'line memo|CHECK\(|FAIL|(?<!of )\b[1-9][0-9]* differ|error', l)]
            res = 'caught by %s: ' % sn + ' | '.join(w[:100] for w in why[:2])
            break
    out.write('%s  %s\n' % (name, res)); out.flush()
    subprocess.run(['git', 'checkout', '-q', file])
out.write('done\n')
