#!/usr/bin/env python3
"""githold.py BINARY: a paste and the keys the git window holds (src/main.c ready(), git_hold()), through a pty.
Each case is sent twice, in one burst and key by key with waits; the repository must end the same, and as expected."""
import os, sys, time, select, pty, tempfile, fcntl, termios, struct, subprocess
P = lambda s: b"\x1b[200~" + s + b"\x1b[201~"
def sh(d, c): return subprocess.run(c, shell=True, cwd=d, capture_output=True, text=True).stdout
def run(binary, parts, burst, sleep_s, probe=None):
    d = tempfile.mkdtemp(); p = d + '/p'; os.mkdir(p)
    sh(p, "git init -q -b main && git config user.email t@t && git config user.name t && seq 1 9 > f.txt && git add f.txt && git commit -qm init && sed -i 's/^2$/two/; s/^8$/eight/' f.txt"
          " && git config protocol.ext.allow always && git config remote.origin.url 'ext::sh -c sleep% " + str(sleep_s) + ";touch% " + d + "/fetched'"
          " && git config remote.origin.fetch '+refs/heads/*:refs/remotes/origin/*'")
    env = dict(os.environ, TERM='xterm-256color', XDG_STATE_HOME=d + '/state', XDG_DATA_HOME=d + '/data', HOME=d, PATH='/usr/bin:/bin')
    pid, fd = pty.fork()
    if pid == 0: os.chdir(p); os.execvpe(binary, [binary, '-t', 'f.txt'], env)
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH', 30, 100, 0, 0))
    out = b''
    def pump(t):
        nonlocal out
        z = time.time() + t
        while time.time() < z:
            if select.select([fd], [], [], 0.05)[0]:
                try: out += os.read(fd, 65536)
                except OSError: return
    pump(1.0); os.write(fd, b" gs"); pump(1.5)
    seen = None
    if burst: os.write(fd, b''.join(parts))
    else:
        for x in parts: os.write(fd, x); pump(sleep_s + 1.2 if x == b"fa" and False else 0.7)
    if probe: pump(probe); seen = sh(p, "git stash list")
    pump(sleep_s + 2.5)
    res = (sh(p, "git stash list | sed 's/^[^:]*: //'"), sh(p, "git diff --cached --stat | tail -1"), sh(p, "git status --short"), os.path.exists(d + '/fetched'))
    os.write(fd, b"\x1b\x1b:qa!\r"); pump(0.5)
    try: os.kill(pid, 9)
    except OSError: pass
    return res, seen, out
CASES = [
 ("s, then the stash prompt takes a paste", [b"/modified\r", b"s", b"z", b"z", P(b"hello"), b"\r"], 0, "hello"),
 ("s, a paste with no prompt open, then stash with a pasted message", [b"/modified\r", b"s", P(b"sux"), b"z", b"z", P(b"two words"), b"\r"], 0, "two words"),
 ("a paste split over the prompt: half before z z is no message", [b"/modified\r", b"s", b"z", b"z", P(b"a"), P(b"b\nc"), b"\r"], 0, "ab"),
 ("a long fetch runs: z z waits for it, the paste behind it too", [b"f", b"a", b"z", b"z", P(b"late"), b"\r"], 3, "late"),
 ("a long fetch runs: a pasted z z is text, not keys", [b"f", b"a", P(b"zz"), P(b"sss")], 3, ""),
]
bad = 0
for name, parts, sl, want in CASES:
    a, seen, _ = run(sys.argv[1], parts, 1, sl, 1.5 if sl else None)
    b, _, _ = run(sys.argv[1], parts, 0, sl)
    ok = a == b and (want in a[0] if want else a[0] == '') and (not sl or (seen == '' and a[3]))
    bad += not ok
    print('ok  ' if ok else 'FAIL', name, '' if ok else '\n   burst %r (stash at 1.5 s: %r)\n   slow  %r' % (a, seen, b))
print(len(CASES), 'cases:', bad, 'fail')
