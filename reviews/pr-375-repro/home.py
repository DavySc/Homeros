# the file edited is $HOME itself (HOME names a file, or a path not made yet)
import os, sys, tempfile, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from drive import run
H = sys.argv[1]
d = tempfile.mkdtemp()
for home in (d + '/h', d + '/longer-name-of-home'):
    env = dict(os.environ, HOME=home, XDG_STATE_HOME=d, XDG_DATA_HOME=d, XDG_CONFIG_HOME=d, TERM='xterm-256color')
    out = run([H, '-t', home], [b'ix\x1b'], env=env, cwd=d, settle=0.5)
    print(home, re.findall(rb'\x1b\]2;(.{0,90})', out)[:2])
    k = out.find(b'ERROR: '); 
    if k >= 0: print(out[k:k + 700].decode('utf-8', 'replace'))
