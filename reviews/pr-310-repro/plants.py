# usage: python3 plants.py TREE PLANTS.txt   each line: name~file~old~new (¶ a newline); old must occur once.
# Builds tests/test_debug_front.c of TREE with the plant and runs it: "caught" when it fails.
import subprocess, sys
tree, cc = sys.argv[1], open('/tmp/rv/cc.txt').read()
for ln in open(sys.argv[2], encoding='utf-8').read().splitlines():
    name, f, old, new = ln.split('~')
    old, new = old.replace('¶', '\n'), new.replace('¶', '\n')
    p = tree + '/' + f; s = open(p).read()
    if s.count(old) != 1: print('APPLIES %d TIMES: %s' % (s.count(old), name)); continue
    open(p, 'w').write(s.replace(old, new))
    try:
        if f == 'src/core/core.c': subprocess.run('cd %s && PATH=/home/claude/tools-env/bin:/usr/bin:/bin make -s build/san/homeros' % tree, shell=True, capture_output=True)
        c = subprocess.run('cd %s && %s' % (tree, cc), shell=True, capture_output=True, text=True, errors='replace')
        if c.returncode: print('NO BUILD: %s' % name); continue
        try: r = subprocess.run('cd %s && ./build/san/test_debug_front' % tree, shell=True, capture_output=True, text=True, errors='replace', timeout=400).returncode
        except subprocess.TimeoutExpired: r = 'timeout'
        print('%s: %s' % ('passed (NOT caught)' if r == 0 else 'caught', name), flush=True)
    finally:
        open(p, 'w').write(s)
        if f == 'src/core/core.c': subprocess.run('cd %s && PATH=/home/claude/tools-env/bin:/usr/bin:/bin make -s build/san/homeros' % tree, shell=True, capture_output=True)
