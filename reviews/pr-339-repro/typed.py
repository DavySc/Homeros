#!/usr/bin/env python3
"""Review of PR 339: Ctrl-C typed in a terminal, in Homeros and in Neovim
(a typed Ctrl-C is not what nvim --headless feeds).  Each case: keys on the
text "aa b\\naa b\\naa b\\n", then Esc :wq, and the two files compared.
usage: python3 typed.py HOMEROS_BINARY"""
import os, sys, time, tempfile, select, shutil
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../tests"))
from ptyrun import spawn
CASES = ["3ix\x03", "3Rx\x03", "\x16jIx\x03", "\x16jcx\x03", "3ox\x03", "3Ax\x03", "\x16jAx\x03", "\x16j$Ax\x03", "3ix\x03.", "3ix\x03j.",
         "cwx\x03w.", "3ix\x03u", "3ix\x03uu", "\x16jIx\x03j.", "3ix\x1bj.", "ix\x032.", "3ix\x03\x03", "2ix\x03gi\x03", "3sx\x03", "\x16jsx\x03",
         "qa3ix\x03q@a", "qa3ix\x03qj@a", "3ix\x0fl\x03", "3i\x12\x03", "d\x03x", "3\x03x", "\"a\x03x", "v\x03x", "rx", "r\x03x", "3r\x03", ":s/a/b\x03x", "/b\x03x",
         "3ixy\x03p", "yl3ix\x03p", "3a\x03", "3ix\x03:s/x/y/\r"]
def run(argv, keys, path):
    open(path, "w").write("aa b\naa b\naa b\n")
    pid, fd = spawn(argv + [path])
    def send(data, quiet):
        i = 0; last = time.time()
        while i < len(data) or time.time() - last < quiet:
            r, w, _ = select.select([fd], [fd] if i < len(data) else [], [], 0.05)
            if r:
                try: os.read(fd, 65536); last = time.time()
                except OSError: return
            if w: i += os.write(fd, data[i:i + 1]); last = time.time(); time.sleep(0.03)
    send(b"", 0.4)
    send(keys.encode("latin1"), 0.2)
    send(b"\x1b\x1b:wq\r", 0.4)
    try: os.kill(pid, 9)
    except OSError: pass
    try: os.waitpid(pid, 0)
    except OSError: pass
    return open(path).read()
d = tempfile.mkdtemp(); bad = 0
for k in CASES:
    a = run([sys.argv[1], "-t"], k, os.path.join(d, "h"))
    b = run([shutil.which("nvim"), "-u", "NONE", "-n", "-i", "NONE"], k, os.path.join(d, "n"))
    if a != b:
        bad += 1
        print("%r: Homeros %r, Neovim %r" % (k, a, b))
print("%d cases, %d differ" % (len(CASES), bad))
