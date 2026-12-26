import sys; sys.path.insert(0, "/tmp/rv/drv")
from drv import *
w = fresh("gitslow"); os.environ["GIT_CONFIG_GLOBAL"] = "/dev/null"
real = shutil.which("git")
os.makedirs("/tmp/rv/run/gitslow/bin")
open("/tmp/rv/run/gitslow/bin/git", "w").write('#!/bin/sh\nfor a in "$@"; do case "$a" in fetch|push|pull) sleep 6;; esac; done\nexec %s "$@"\n' % real)
os.chmod("/tmp/rv/run/gitslow/bin/git", 0o755)
sh("git init -q --bare ../r.git && git init -q -b main && git config user.email t@t && git config user.name t && echo 1 > f.txt && git add f.txt && git commit -qm init && git remote add origin ../r.git && git push -q -u origin main && echo 2 >> f.txt && echo u > untracked.txt", w)
os.environ["PATH"] = "/tmp/rv/run/gitslow/bin:" + os.environ["PATH"]
e = Ed(["f.txt"], w); e.keys(" gs", 2.0)
if sys.argv[1] == "1": e.keys("fu", 0.5)
before = e.text()
t0 = time.time(); e.keys(sys.argv[2], 0.0)
dt = e.until(sys.argv[3], 12)
print("fetch running: %s; typed %r; %r seen after %s s" % (sys.argv[1], sys.argv[2], sys.argv[3], dt)); e.read(0.5)
e.kill()
