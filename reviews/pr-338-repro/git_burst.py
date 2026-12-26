import sys; sys.path.insert(0, "/tmp/rv/drv")
from drv import *
slow = sys.argv[1]
okn = 0
for run in range(int(sys.argv[2])):
    w = fresh("gitburst"); os.environ["GIT_CONFIG_GLOBAL"] = "/dev/null"
    real = "/usr/bin/git"
    os.makedirs("/tmp/rv/run/gitburst/bin")
    open("/tmp/rv/run/gitburst/bin/git", "w").write('#!/bin/sh\nsleep %s\nexec %s "$@"\n' % (slow, real))
    os.chmod("/tmp/rv/run/gitburst/bin/git", 0o755)
    sh("git init -q -b main && git config user.email t@t && git config user.name t && echo 1 > f.txt && git add f.txt && git commit -qm init && for i in 1 2 3 4; do echo $i > u$i.txt; done", w)
    os.environ["PATH"] = "/tmp/rv/run/gitburst/bin:" + os.environ["PATH"].replace("/tmp/rv/run/gitburst/bin:", "")
    e = Ed(["f.txt"], w); e.keys(" gs", 2.5)
    e.keys("/untracked\r", 0.5)
    e.keys("sjsjsjs", 0.0)
    time.sleep(0.1); e.read(6)
    st = sh("%s status --porcelain" % real, w).stdout
    n = st.count("A  ")
    okn += n == 4
    if n != 4: print("run", run, "staged", n, "| last rows:", e.text().splitlines()[-1])
    e.kill()
print("slow %s: all four staged in %d of %s runs" % (slow, okn, sys.argv[2]))
