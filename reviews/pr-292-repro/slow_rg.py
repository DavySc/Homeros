#!/usr/bin/env python3
# rg, its output held back: argv0's directory name says how.
# slowA: first 3 lines, 500 ms, rest.  slowB: 500 ms, all.  slowC: first line, 2 s, rest.
# slowD: one line every 400 ms.  Bytes pass through untouched (rg --null).
import os, sys, subprocess, time
mode = os.path.basename(os.path.dirname(os.path.abspath(sys.argv[0])))
p = subprocess.Popen(["/usr/bin/rg"] + sys.argv[1:], stdout=subprocess.PIPE)
out = os.fdopen(1, "wb", buffering=0)
n, pause = {"slowA": (3, .5), "slowB": (0, .5), "slowC": (1, 2), "slowD": (-1, .4)}[mode]
i = 0
if n == 0: time.sleep(pause)
for l in p.stdout:
    out.write(l); i += 1
    if i == n or n < 0: time.sleep(pause)
sys.exit(p.wait())
