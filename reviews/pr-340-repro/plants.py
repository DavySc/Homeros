#!/usr/bin/env python3
"""Runs planted bugs fast: one scratch copy that keeps build/, so a plant
rebuilds only its own object.  A plant whose target is `test TESTS=<one unit
test>` on a file under src/ other than main.c is run by building that test
directly (seconds); every other plant runs its make target in the copy.
usage: plants.py CHECKOUT REGEX [extra-plants-file]   (after make san-objs)
The copy is /tmp/pr340-scratch; -I on python: nothing there is imported."""
import os, re, shutil, subprocess, sys
src, rx = os.path.abspath(sys.argv[1]), re.compile(sys.argv[2])
extra = sys.argv[3] if len(sys.argv) > 3 else None
tmp = "/tmp/pr340-scratch"
if not os.path.exists(tmp):
    subprocess.run(["cp", "-a", src, tmp], check=True)
env = dict(os.environ, PATH="/usr/bin:/bin:" + os.environ["PATH"])
def sh(cmd, t=1500):
    try:
        # into a file: a test's orphaned child would hold a pipe open for good
        with open("/tmp/pr340-plant.log", "wb") as f:
            rc = subprocess.run(cmd, shell=True, cwd=tmp, env=env, stdin=subprocess.DEVNULL, stdout=f, stderr=subprocess.STDOUT, timeout=t).returncode
    except subprocess.TimeoutExpired:
        rc = 124
        open("/tmp/pr340-plant.log", "a").write("\nTIMEOUT FAIL")
    return rc, open("/tmp/pr340-plant.log", errors="replace").read()
objs = sh("make -s --eval 'p: ; @echo $(call o,san,$(SRCS)) $(OBJS) $(LIBS)' p")[1].strip()
lines = []
if extra: lines = [l.rstrip("\n") for l in open(extra)]
else:
    for f in sorted(os.listdir(src + "/tests/plants")):
        lines += [l.rstrip("\n") for l in open(src + "/tests/plants/" + f)]
bad = n = 0
for l in lines:
    if not l or l.startswith("#") or not rx.search(l): continue
    name, target, prep, file, old, new = l.split("~", 5)
    old, new = old.replace("¶", "\n"), new.replace("¶", "\n")
    p = os.path.join(tmp, file)
    s = open(p).read()
    n += 1
    if s.count(old) != 1:
        print("BROKEN PLANT  %s (%d times)" % (name, s.count(old))); bad += 1; continue
    open(p, "w").write(s.replace(old, new))
    m = re.fullmatch(r"test TESTS=(file_journal)", target)   # others are caught by the scripts make test runs after
    if m and not prep and file.startswith("src/") and file != "src/main.c":
        t = m.group(1)
        rc, out = sh("make -s -j4 san-objs && gcc -std=c17 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -Iinclude -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all -o build/san/test_%s tests/test_%s.c %s && ./build/san/test_%s" % (t, t, objs, t))
    else:
        rc, out = sh((prep + " && " if prep else "") + "make -s " + target)
    why = [x for x in out.splitlines() if re.search(r"CHECK\(|FAIL|ERROR|deadly signal|[1-9][0-9]* differ|NOTHING|SPINS|WRONG", x) and not re.search(r"\.[ch]:\d+:\d+: error|^gcc |^make", x)]
    if rc == 0: print("NOT CAUGHT    %s" % name); bad += 1
    elif why: print("caught        %s: %s" % (name, why[0][:110]))
    else: print("FAILED OTHERWISE  %s: %s" % (name, out.strip().splitlines()[-1][:200] if out.strip() else "")); bad += 1
    # ALSO=file.c: a second test built and run on the same planted tree
    if os.environ.get("ALSO"):
        rc, out = sh("gcc -std=c17 -Iinclude -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -o /tmp/pr340-also %s %s && /tmp/pr340-also" % (os.environ["ALSO"], objs))
        print("    %s by %s: %s" % ("NOT CAUGHT" if rc == 0 else "caught", os.path.basename(os.environ["ALSO"]), out.strip().splitlines()[-1][:120] if rc and out.strip() else ""))
    open(p, "w").write(s)
    sys.stdout.flush()
sh("make -s -j4 san-objs")
print("%d plants, %d not caught" % (n, bad))
sys.exit(1 if bad else 0)
