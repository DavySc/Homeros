# yanks of hostile and odd-length text: each OSC 52 must be base64 only, padded to
# groups of four, and decode to exactly the text yanked
import os, sys, tempfile, re, base64, random
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from drive import run
H = sys.argv[1]
d = tempfile.mkdtemp()
env = dict(os.environ, HOME=d, XDG_STATE_HOME=d, XDG_DATA_HOME=d, XDG_CONFIG_HOME=d, TERM='xterm-256color')
random.seed(2)
bad = n = 0
lines = [b'a\x1b]2;evil\x07b\x1b\\c\x9c\xff\xc2\x9b', b'', b'x', b'xy', b'xyz', 'é漢😀'.encode(), bytes(range(1, 10)) + bytes(range(11, 256))]
lines += [bytes(random.choice([27, 7, 92, 93, 0x9c, 65, 0xff, 0xc2, 61, 43, 47]) for _ in range(random.randint(0, 40))) for _ in range(30)]
open(d + '/f', 'wb').write(b'\n'.join(lines) + b'\n')
keys = []
for i in range(len(lines)): keys += [b'%dGyy' % (i + 1), b'0y$']
keys += [b'ggyG', b'gg0yl', b'2Gyl', b'ggvjy', b'gg\x16jly', b'3Gx', b'4GD', b'5Gdd']
out = run([H.encode(), b'-t', b'f'], keys, env=env, cwd=d, settle=0.12)
got = []
for m in re.finditer(rb'\x1b\]52;(.*?)(\x1b\\|\x07)', out, re.S):
    p = m.group(1); n += 1
    if not re.fullmatch(rb'c;[A-Za-z0-9+/]*={0,2}', p) or (len(p) - 2) % 4: bad += 1; print('BAD payload', p[:60]); continue
    got.append(base64.b64decode(p[2:], validate=True))
want = []
for l in lines: want += [l + b'\n', l]
whole = b'\n'.join(lines) + b'\n'
for i, w in enumerate(want):
    if i >= len(got) or got[i] != w: bad += 1; print('DIFF', i, w[:40], got[i][:40] if i < len(got) else None)
print('rest:', [g[:30] for g in got[len(want):]])
print(n, 'clipboard sets,', bad, 'bad; whole file yank ok:', got[len(want)] == whole if len(got) > len(want) else None)
# stray string sequences outside OSC 52 / OSC 2?
rest = re.sub(rb'\x1b\](52;c;[A-Za-z0-9+/=]*\x1b\\|2;[^\x07\x1b]*\x07)', b'', out)
print('other OSC/DCS/ST left in the output:', len(re.findall(rb'\x1b[\]P_^X\\]', rest)))
