#!/usr/bin/env python3
"""term_bytes.py HOMEROS FILE: the bytes the editor writes to a terminal showing FILE, to stdout"""
import os, pty, sys, time, select
pid, fd = pty.fork()
if pid == 0:
    os.environ.update(TERM="xterm-256color", HOME=os.getcwd(), XDG_STATE_HOME=os.getcwd() + "/st")
    os.execv(sys.argv[1], [sys.argv[1], "-t", sys.argv[2]])
out = b""; end = time.time() + 3
while time.time() < end:
    if select.select([fd], [], [], 0.2)[0]:
        try: out += os.read(fd, 65536)
        except OSError: break
os.write(fd, b":q!\r"); time.sleep(0.5)
sys.stdout.buffer.write(out)
