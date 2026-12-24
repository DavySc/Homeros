# review of PR 280: each plant applied to src/core/draw.c in a built copy, then its make target
import subprocess, re, sys, os
os.chdir('/home/claude/pr280fix')
env = dict(os.environ, PATH='/home/claude/tools-env/bin:' + os.environ['PATH'])
ALL = 'core_conceal core_contract core_diag core_fold core_markdown core_screens core_search core_signs core_status core_visual tools_oilbuf'
out = open('/tmp/rv/plants.out', 'w')
for n, line in enumerate(open('/tmp/rv/plants_all.txt', encoding='utf-8')):
    name, target, prep, file, old, new = line.rstrip('\n').split('~', 5)
    subprocess.run(['git', 'checkout', '-q', 'src/core/draw.c'], check=True)
    s = open(file).read()
    old, new = old.replace('¶', '\n'), new.replace('¶', '\n')
    if s.count(old) != 1: out.write('BROKEN  %s\n' % name); continue
    open(file, 'w').write(s.replace(old, new))
    target = target.replace('TESTS=ALL', 'TESTS="%s"' % ALL)
    r = subprocess.run('make -s ' + target, shell=True, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, start_new_session=True)
    log = r.stdout.decode('utf-8', 'replace')
    open('/tmp/rv/plantlog.%d.txt' % n, 'w').write(log)
    why = [l for l in log.split('\n') if re.search(r'line memo|CHECK\(|^FAIL|(?<!of )\b[1-9][0-9]* differ|error', l)]
    out.write('%s  %s: %s\n' % ('NOT CAUGHT' if r.returncode == 0 else 'caught', name, ' | '.join(w[:110] for w in why[:2])))
    out.flush()
subprocess.run(['git', 'checkout', '-q', 'src/core/draw.c'])
out.write('done\n')
