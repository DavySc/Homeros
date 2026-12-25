#!/usr/bin/env python3
"""Review of PR 339: N "." keys written to the editor at once, after
ix<Esc>; each repeats the insert through stuffed keys.  Then :wq and count
the x in the file: N + 1 unless typed keys were lost.
usage: python3 dots.py HOMEROS_BINARY [-t] N   (from tests/, for ptyrun)"""
import os, sys, time, tempfile, select
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../tests"))
from ptyrun import spawn
argv = sys.argv[1:]
binary = argv[0]; n = int(argv[-1]); flags = argv[1:-1]
d = tempfile.mkdtemp(); path = os.path.join(d, "f")
open(path, "w").close()
pid, fd = spawn([binary] + flags + [path])
def send(data, quiet):
    i = 0; last = time.time()
    while i < len(data) or time.time() - last < quiet:
        r, w, _ = select.select([fd], [fd] if i < len(data) else [], [], 0.1)
        if r:
            try: os.read(fd, 65536); last = time.time()
            except OSError: return
        if w: i += os.write(fd, data[i:i + 256]); last = time.time()
send(b"ix\x1b", 0.5)
send(b"." * n, 1.5)
send(b":wq\r", 1.0)
got = open(path).read().count("x")
print("%d dots typed; the file has %d x, %d expected: %s" % (n, got, n + 1, "all there" if got == n + 1 else "KEYS LOST"))
sys.exit(got != n + 1)
