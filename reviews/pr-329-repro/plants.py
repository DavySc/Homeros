import subprocess, sys, re, os
os.chdir('/home/claude/wt')
env = dict(os.environ, PATH='/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:' + os.environ['PATH'])
lines = []
for f in ['tests/plants/flows.txt', 'tests/plants/keys.txt', 'tests/plants/lsp.txt']:
    for l in open(f).read().split('\n'):
        if l and not l.startswith('#') and re.search(sys.argv[1], l): lines.append(l)
out = open('/tmp/plants.res', 'a')
for l in lines:
    name, target, prep, file, old, new = l.split('~', 5)
    old, new = old.replace('¶', '\n'), new.replace('¶', '\n')
    s = open(file).read()
    assert s.count(old) == 1
    open(file, 'w').write(s.replace(old, new))
    try:
        res = []
        for attempt in range(5):
            r = subprocess.run('make -s ' + target, shell=True, env=env, capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=1500)
            why = [x for x in (r.stderr + r.stdout).split('\n') if re.search(r'FAIL|CHECK\(|error', x)][:1]
            res.append('rc=%d %s' % (r.returncode, why[0][:150] if why else ''))
            if r.returncode == 0 or not (why and 'flow_lua.txt:16' in why[0]): break
        out.write(name + '\n    ' + ' | '.join(res) + '\n'); out.flush()
    finally:
        open(file, 'w').write(s)
out.write('done ' + sys.argv[1] + '\n'); out.close()
