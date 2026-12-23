#!/usr/bin/env python3
"""review of PR 299: the editor itself.  e2e.py WRITER_BINARY READER_BINARY
WRITER opens a file, types, and is killed (kill -9).  READER opens it again.
  plain:   READER does :wq; the file must hold the typed text
  changed: the file is changed on disk after the crash; READER must show the
           recovered text, say the file changed, refuse :w (the file keeps the
           outside change), and write the recovered text at :w!
  big:     a 3 MB file (many 64 kB blocks), as plain"""
import os, sys, time, tempfile, signal, re
sys.path.insert(0, "/home/claude/Homeros/tests")
from ptyrun import spawn, drain
W, R = sys.argv[1], sys.argv[2]
def crash(path, keys):
    pid, fd = spawn([W, "-t", path])
    os.write(fd, keys); drain(fd, 2.5)      # past the 1 s sync
    os.kill(pid, signal.SIGKILL); os.waitpid(pid, 0); os.close(fd)
def reopen(path, keys, t=1.5):
    pid, fd = spawn([R, "-t", path]); out = drain(fd, 1.0)
    for k in keys: os.write(fd, k); out += drain(fd, t)
    try: os.kill(pid, signal.SIGKILL)
    except ProcessLookupError: pass
    os.waitpid(pid, 0); os.close(fd)
    return re.sub(rb"\x1b\[[0-9;?]*[A-Za-z]", b" ", out).decode("utf8", "replace")
bad = 0
def check(name, ok, detail=""):
    global bad; bad += not ok
    print(("ok    " if ok else "FAIL  ") + name + (": " + detail if detail else ""))
def fresh(content):
    d = tempfile.mkdtemp(); os.environ["XDG_STATE_HOME"] = os.path.join(d, "state")
    p = os.path.join(d, "f.txt"); open(p, "wb").write(content); return p
def msg(out, word):
    m = re.search(r"[^\n\r]{0,60}" + word + r"[^\n\r]{0,60}", out); return m.group(0).strip() if m else "(no '%s' on screen)" % word

p = fresh(b"one\ntwo\n"); crash(p, b"Aunsaved\x1b")
out = reopen(p, [b":wq\r"])
check("plain: text typed before kill -9 is in the file after reopening and :wq", open(p, "rb").read() == b"oneunsaved\ntwo\n", repr(open(p, "rb").read()) + " | " + msg(out, "recovered"))

p = fresh(b"one\ntwo\n"); crash(p, b"Aunsaved\x1b")
time.sleep(0.05); open(p, "wb").write(b"changed outside\n")
out = reopen(p, [b":w\r"])
after_w = open(p, "rb").read()
check("changed: says the file changed since", "the file changed sinc" in out, msg(out, "recovered"))
check("changed: :w refused, the outside change kept", after_w == b"changed outside\n", repr(after_w) + " | " + msg(out, "E13"))
out = reopen(p, [b":w!\r", b":q\r"])
check("changed: :w! writes the recovered text", open(p, "rb").read() == b"oneunsaved\ntwo\n", repr(open(p, "rb").read()))

big = b"".join(b"line %07d of a big file, long enough to fill blocks\n" % i for i in range(60000))
p = fresh(big); crash(p, b"Gotail\x1bggOhead\x1b")
out = reopen(p, [b":wq\r"], 3)
got = open(p, "rb").read()
check("big: 3 MB file, edits at both ends recovered", got == b"head\n" + big + b"tail\n", "%d bytes | %s" % (len(got), msg(out, "recovered")))
sys.exit(bad != 0)
