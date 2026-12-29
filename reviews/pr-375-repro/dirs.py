import os, sys, tempfile, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from drive import run
H = sys.argv[1]
d = tempfile.mkdtemp(); os.mkdir(d + '/sub'); open(d + '/sub/f.c', 'w').write('x\n'); os.symlink(d + '/sub', d + '/ln')
env = dict(os.environ, HOME=d, XDG_STATE_HOME=d, XDG_DATA_HOME=d, XDG_CONFIG_HOME=d, TERM='xterm-256color')
def t(args, keys, cwd=d, env=env):
    out = run([H, '-t'] + args, keys, env=env, cwd=cwd, settle=0.5)
    k = out.find(b'ERROR: ')
    print(args, keys, [x.decode('utf-8', 'replace')[:100] for x in re.findall(rb'\x1b\]2;(.*?)\x07', out)], out[k:k + 300] if k >= 0 else '')
t([d], [])
t([d + '/'], [])
t(['.'], [])
t([], [b' e', b':e ~\r', b':e sub/f.c\r', b':e ln/f.c\r', b':e ../' + os.path.basename(d).encode() + b'/sub/f.c\r', b':e /\r', b':e /etc/hostname\r', b':e sub/\r', b':e ..\r'])
t(['sub/f.c'], [b':cd sub\r', b'ix\x1b', b':e! \r', b'\x1a'], cwd=d)
t(['f.c'], [], cwd=d + '/sub', env=dict(env, HOME=d + '/'))
t(['f.c'], [], cwd=d + '/sub', env=dict(env, HOME=d + '/ln'))
e2 = dict(env); del e2['HOME']
t(['f.c'], [], cwd=d + '/sub', env=e2)
t(['f.c'], [], cwd=d + '/sub', env=dict(env, HOME=''))
t(['f.c'], [], cwd=d + '/sub', env=dict(env, HOME='/'))
