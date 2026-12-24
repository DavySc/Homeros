#!/usr/bin/env python3
# the real driver with one planted difference per text: WHICH=first|last step's cursor line
import sys, subprocess, os, re
out = subprocess.run(['/home/claude/logs/org_drv'] + sys.argv[1:], capture_output=True).stdout.decode('utf-8', 'surrogateescape')
if '-t' not in sys.argv: sys.stdout.write(out); sys.exit(0)
res = []
for part in out.split('== ')[1:]:
    ls = part.split('\n'); idx = [i for i, l in enumerate(ls) if re.search(r'--( \d+| error)?$', l)]
    if idx: i = idx[0] if os.environ['WHICH'] == 'first' else idx[-1]; ls[i] = re.sub(r'--( \d+| error)?$', '-- 99999', ls[i])
    res.append('== ' + '\n'.join(ls))
sys.stdout.buffer.write(''.join(res).encode('utf-8', 'surrogateescape'))
