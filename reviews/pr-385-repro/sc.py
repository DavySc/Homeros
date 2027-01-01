#!/usr/bin/env python3
"""usage: sc.py BINARY OUT: types 2000 keys one by one (5 ms apart), 20 resizes, then :q!, under strace"""
import os, sys, time, pty, select, tempfile, fcntl, termios, struct
d = tempfile.mkdtemp(); os.environ["XDG_STATE_HOME"] = d
os.environ["ASAN_OPTIONS"] = "detect_leaks=0"
pid, fd = pty.fork()
if pid == 0: os.execvp("strace", ["strace", "-o", sys.argv[2], "-e", "trace=poll,read", sys.argv[1], "-t", d + "/f"])
select.select([fd], [], [], 10); time.sleep(3)
def dr(t):
    end = time.time() + t
    while time.time() < end:
        if select.select([fd], [], [], 0.002)[0]: os.read(fd, 65536)
os.write(fd, b"i"); dr(0.1)
for i in range(2000): os.write(fd, b"a"); dr(0.005)
for i in range(20): fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 20 + i, 60 + i, 0, 0)); dr(0.05)
os.write(fd, b"\x1b:q!\r"); dr(1.5); os.waitpid(pid, 0)
