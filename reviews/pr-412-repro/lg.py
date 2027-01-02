# lg.py: "text | keys" on stdin; prints core_undo()'s range on the instrumented head (/tmp/lx)
import sys, re, subprocess, tempfile, os
sys.path.insert(0, '/tmp/l4/tools')
import conform as C
for ch in 'abcdefghijklmnopqrstuvwxyz': C.CODES.setdefault('<C-%s>' % ch, ord(ch) - 96)
for line in sys.stdin:
    p = line.rstrip('\n').split(' | ')
    t = p[0].encode().decode('unicode_escape')
    ks = re.findall('<[^<>]+>|g;|g,|.', p[1], re.S)
    with tempfile.NamedTemporaryFile('w', suffix='.txt', delete=False) as f: f.write(t)
    r = subprocess.run(['/tmp/lx/build/san/conform_drv', f.name], input=' '.join(C.codes(k) for k in ks).encode(), capture_output=True, env=dict(os.environ, RVLOG='1', PATH='/usr/bin:/bin'))
    os.unlink(f.name)
    print(line.strip(), '\n  ', r.stderr.decode().strip().replace('\n', '\n   '))
