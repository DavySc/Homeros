#!/usr/bin/env python3
"""Review of PR 339: the editor binary in a terminal.  Each long command
runs for a second, then Ctrl-C is typed, then :wq; the editor must end
within 10 s and the file must be small.
usage: python3 e2e.py HOMEROS_BINARY"""
import os, sys, time, tempfile, select, signal
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../tests"))
from ptyrun import spawn
CASES = ["qq~0@qqu@q", "qa~0qu2000000000@a", "2000000000ix\x1b", "yy2000000000p", "yl2000000000p", "ix\x1bu2000000000.", "qaylpq2000000000@a",
         "qaAx\x1bq2000000000@a", "qa:s/a/b/\ruq2000000000@a", "qa/a\rq2000000000@a", "\x16jy2000000000p", "\x162000000000l"]
d = tempfile.mkdtemp(); bad = 0
for k in CASES:
    path = os.path.join(d, "f")
    open(path, "w").write("aa b\n" * 300)
    pid, fd = spawn([sys.argv[1], "-t", path])
    def send(data, t):
        i = 0; end = time.time() + t
        while time.time() < end:
            r, w, _ = select.select([fd], [fd] if i < len(data) else [], [], 0.05)
            if r:
                try: os.read(fd, 65536)
                except OSError: return
            if w: i += os.write(fd, data[i:i + 64])
    send(k.encode("latin1"), 1.0)
    send(b"\x03", 0.5)
    send(b"\x1b:wq\r", 0.5)
    t0 = time.time(); ended = False
    while time.time() - t0 < 10:
        p, st = os.waitpid(pid, os.WNOHANG)
        if p: ended = True; break
        send(b"", 0.1)
    if not ended: os.kill(pid, signal.SIGKILL); os.waitpid(pid, 0)
    size = os.path.getsize(path)
    ok = ended and size < 10_000_000
    bad += not ok
    print("%-40r %s, file %d bytes" % (k, "ended" if ended else "NOT STOPPED: killed after 10 s", size))
sys.exit(bad != 0)
