# the title Homeros sends against Neovim 0.12's default 'titlestring', case by case
import os, sys, tempfile, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from drive import run
H = sys.argv[1]
def fresh():
  global d, env
  d = tempfile.mkdtemp(dir='/tmp'); os.makedirs(d + '/sub/deep')
  for f in ('a.txt', 'sub/b c.txt', 'sub/deep/é漢.txt', 'ro.txt'): open(d + '/' + f, 'w').write('x\n')
  os.chmod(d + '/ro.txt', 0o444)
  env = dict(os.environ, HOME=d, XDG_STATE_HOME=d + '/s', XDG_DATA_HOME=d + '/s', XDG_CONFIG_HOME=d + '/s', TERM='xterm-256color')
fresh(); D = d
cases = [(['a.txt'], [], d), (['a.txt'], [b'ix\x1b'], d), (['b c.txt'], [], d + '/sub'), (['sub/deep/é漢.txt'], [b'ix\x1b', b'u'], d), ([], [], d), ([], [b'ix\x1b'], d),
         (['/etc/hostname'], [], d), (['/new-in-root'], [], d), (['new.txt'], [], d), (['../a.txt'], [], d + '/sub'), (['ro.txt'], [], d),
         (['a.txt'], [b':e sub/b\\ c.txt\r'], d), (['a.txt'], [b':help\r'], d), (['a.txt', 'ro.txt'], [], d), (['a.txt'], [b':set ro\r', b':set noma\r'], d), (['a.txt'], [b':vsplit ro.txt\r'], d),
         (['a\tb'], [], d), (['-'], [], d)]
diff = 0
for args, keys, cwd in cases:
    fresh(); cwd = cwd.replace(D, d)
    ho = run([H, '-t'] + args, keys, env=env, cwd=cwd, settle=0.4)
    no = run(['/home/claude/tools-env/bin/nvim', '-u', 'NONE', '-i', 'NONE', '-n', '--cmd', 'set title'] + args, keys, env=env, cwd=cwd, settle=0.4)
    ht = [t.decode() for t in re.findall(rb'\x1b\]2;(.*?)\x07', ho)]
    nt = [t.decode('utf-8', 'replace') for t in re.findall(rb'\x1b\][02];(.*?)(?:\x07|\x1b\\)', no)]
    h = ht[-1].replace(' - homeros [a]', '').replace(d, D) if ht else None; n = nt[-1].replace(' - Nvim', '').replace(d, D) if nt else None
    same = h == n; diff += not same
    print('same' if same else 'DIFF', args, keys, '| homeros:', repr(h), '| nvim:', repr(n))
print(len(cases), 'cases,', diff, 'differ')
