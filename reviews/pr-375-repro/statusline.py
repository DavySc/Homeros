# a file's name with an OSC 52 in it: does any part of the screen pass it on raw?
import os, sys, tempfile, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from drive import run
H = sys.argv[1]
d = tempfile.mkdtemp()
env = dict(os.environ, HOME=d, XDG_STATE_HOME=d, XDG_DATA_HOME=d, XDG_CONFIG_HOME=d, TERM='xterm-256color')
nm = b'a\x1b]52;c;ZXZpbA==\x07b'
out = run([H.encode(), b'-t', nm], [b':tabnew\r', b'gt'], env=env, cwd=d, settle=0.5)
for m in re.finditer(rb'\x1b\]52;c;ZXZpbA==\x07', out):
    row = re.findall(rb'\x1b\[(\d+);(\d+)H', out[:m.start()])[-1]
    print('raw OSC 52 written at screen row, column', row, ':', out[m.start() - 30:m.end() + 5])
print('titles', re.findall(rb'\x1b\]2;(.*?)\x07', out))
