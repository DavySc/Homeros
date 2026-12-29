# every byte 1..255 but '/' in a file's name, plus hand-picked sequences:
# what stands between OSC 2 and its end must be UTF-8 without control characters
import os, sys, tempfile, random
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from drive import run
H = sys.argv[1]
d = tempfile.mkdtemp().encode()
env = dict(os.environ, HOME=d.decode(), XDG_STATE_HOME=d.decode(), XDG_DATA_HOME=d.decode(), XDG_CONFIG_HOME=d.decode(), TERM='xterm-256color')
names = [bytes([b]) + b'x' for b in range(1, 256) if b != 47]
names += [b'a\x1b]52;c;ZXZpbA==\x07b', b'a\x1b\\b', b'\xc2\x9c\xc2\x9b\xc2\x85', b'\xed\xa0\x80', b'\xc0\x9b', b'\xe0\x80\x9b', b'\xf0\x80\x80\x9b',
          b'\xe2\x80\xae' b'gpj.exe', b'\xf4\x90\x80\x80', b'x\x9c', b'\x9d0;evil\x9c', b'a\nb', b'a\rb', b'\x18\x1a', 'é漢😀'.encode()]
random.seed(1)
names += [b'r%d' % i + bytes(random.choice([27, 7, 0x9c, 0x9b, 0x90, 0xc2, 0xe2, 0x80, 65, 93, 92, 0xff, 0xf0, 0x9f, 0x98, 0x80]) for _ in range(random.randint(1, 12))) for i in range(200)]
bad = leak = 0
for nm in names:
    out = run([H.encode(), b'-t', nm], [b'ix\x1b'], env=env, cwd=d, settle=0.15)
    i = 0; seen = 0
    while True:
        a = out.find(b'\x1b]2;', i)
        if a < 0: break
        # the title's end as a terminal finds it: BEL, ESC, or a C1 ST byte
        j = a + 4
        while j < len(out) and out[j] not in (7, 27): j += 1
        t = out[a + 4:j]; seen += 1; i = j
        ok = out[j:j+1] == b'\x07'
        try: s = t.decode('utf-8')
        except UnicodeDecodeError: s = None; ok = False
        if s is not None and any(ord(c) < 32 or 127 <= ord(c) < 160 for c in s): ok = False
        if s is not None and not s.endswith(' - homeros [a]'): ok = False
        if not ok: bad += 1; print('BAD', nm, t[:80])
    if seen < 2: bad += 1; print('FEW titles', nm, seen)
    # nothing else that starts an OSC, DCS or APC anywhere
    import re
    if re.search(rb'\x1b[P_^X]|\x1b\](?!2;)', out): leak += 1   # the status line's (main's too): statusline.py
print(len(names), 'names,', bad, 'with a bad title;', leak, 'whose name reaches the screen raw outside the title')
