import sys; sys.path.insert(0, "/tmp/rv/drv")
from drv import *
w = fresh("gitstep"); os.environ["GIT_CONFIG_GLOBAL"] = "/dev/null"
sh("git init -q -b main && git config user.email t@t && git config user.name t && echo 1 > f.txt && git add f.txt && git commit -qm init && for i in 1 2 3 4; do echo $i > u$i.txt; done", w)
e = Ed(["f.txt"], w); e.keys(" gs", 2.5)
e.keys("/untracked\r", 0.5)
def show(tag):
    rows = e.text().splitlines()
    print(tag, "cursor row", e.scr.cursor.y, "|", " / ".join(r.strip() for r in rows[4:11]), "|", rows[-1])
show("start")
for k in "sjsjsjs":
    e.keys(k, 1.2); show(k)
print(sh("git status --porcelain", w).stdout)
e.kill()
