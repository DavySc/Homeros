import sys, subprocess, os
# usage: plant.py FILE OLD NEW FLOW... ; applies in /home/claude/exp, runs make flows, restores
os.chdir('/home/claude/exp')
f, old, new = sys.argv[1], sys.argv[2].replace('¶','\n'), sys.argv[3].replace('¶','\n')
s = open(f).read()
assert s.count(old) == 1, 'applies %d times' % s.count(old)
open(f,'w').write(s.replace(old,new))
try:
    p = subprocess.run('make -s flows FLOWS="%s" 2>&1' % ' '.join(sys.argv[4:]), shell=True, capture_output=True, text=True)
    lines = p.stdout.splitlines()
    keep = [l for l in lines if 'FAIL' in l or 'error' in l.lower() or l.startswith('flow ')]
    print('exit', p.returncode, '|', ' || '.join(keep[:6]))
    if '-v' in os.environ.get('V',''): print(p.stdout[-3000:])
finally:
    open(f,'w').write(s)
