import os, sys, tempfile, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from drive import run
H = sys.argv[1]; nm = eval(sys.argv[2]); keys = eval(sys.argv[3]) if len(sys.argv) > 3 else [b'ix\x1b']
d = tempfile.mkdtemp().encode()
env = dict(os.environ, HOME=d.decode(), XDG_STATE_HOME=d.decode(), XDG_DATA_HOME=d.decode(), XDG_CONFIG_HOME=d.decode(), TERM='xterm-256color')
out = run([H.encode(), b'-t', nm], keys, env=env, cwd=d, settle=0.3)
for m in re.finditer(rb'\x1b\]|\x1b[P_^X]', out): print(m.start(), out[max(0, m.start() - 40):m.start() + 60])
print(len(out))
