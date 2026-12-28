#!/usr/bin/env python3
"""bench.py N RUNS CMD_A... -- CMD_B...: alternating runs; each: 'i', a bracketed paste of N bytes of numbered lines,
'ZOK', Esc, ':wq' CR in one stream through a pty; time from the first byte written to exit, peak RSS, file check."""
import os, sys, time, select, pty, tempfile, statistics, resource, fcntl, termios, struct
n, runs = int(sys.argv[1]), int(sys.argv[2])
rest = sys.argv[3:]; i = rest.index('--'); cmds = [rest[:i], rest[i + 1:]]
text = "".join("%07d\n" % i if i % 3 else "\t%06d\n" % i for i in range(n // 8))
data = b"i\x1b[200~" + text.encode().replace(b"\n", b"\r") + b"\x1b[201~ZOK\x1b:wq\r"
want = text + "ZOK\n"
def run(cmd):
    d = tempfile.mkdtemp(); path = os.path.join(d, "f"); open(path, "w").close()
    env = dict(os.environ, TERM='xterm-256color', XDG_STATE_HOME=d + '/state', XDG_DATA_HOME=d + '/data')
    pid, fd = pty.fork()
    if pid == 0: os.execvpe(cmd[0], cmd + [path], env)
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH', 24, 80, 0, 0))
    select.select([fd], [], [], 5); time.sleep(0.5)
    t0 = time.time(); i = 0; done = False
    while not done and time.time() - t0 < 120:
        r, w, _ = select.select([fd], [fd] if i < len(data) else [], [], 0.05)
        if r:
            try:
                if not os.read(fd, 65536): done = True
            except OSError: done = True
        if w and i < len(data):
            try: i += os.write(fd, data[i:i + 4096])
            except OSError: done = True
        if not r and not w and os.waitpid(pid, os.WNOHANG)[0]: done = True; t = time.time() - t0; ru = None; break
    else:
        t = time.time() - t0
    try: _, st, ru = os.wait4(pid, 0)
    except ChildProcessError: ru = None
    got = open(path).read()
    return t, (ru.ru_maxrss / 1024 if ru else -1), got == want, len(got), i == len(data)
res = [[], []]
for k in range(runs):
    for s in (0, 1):
        r = run(cmds[s]); res[s].append(r)
        print('%s run %d: %.2f s, %d MB, file %s (%d bytes, all written: %s)' % (cmds[s][0].split('/')[-1], k + 1, r[0], r[1], 'correct' if r[2] else 'WRONG', r[3], r[4]), flush=True)
for s in (0, 1):
    t = [r[0] for r in res[s]]; m = [r[1] for r in res[s]]
    print('%s: median %.2f s (%.2f to %.2f), peak RSS median %d MB, correct %d of %d' % (' '.join(cmds[s]), statistics.median(t), min(t), max(t), statistics.median(m), sum(r[2] for r in res[s]), runs))
