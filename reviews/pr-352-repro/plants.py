#!/usr/bin/env python3
"""Runs planted bugs in one built copy of the tree (argv 1), which keeps
build/, so a plant rebuilds only its own object.  A plant whose target is
`test TESTS=file_journal` or `file_core` on a file under src/ other than
main.c builds and runs that one test (seconds); any other plant, and one the
short way did not catch, runs its own make target.
usage: plants.py COPY LIST OUT   (after make san-objs in COPY)"""
import os, re, subprocess, sys
tmp, lst, outp = os.path.abspath(sys.argv[1]), sys.argv[2], sys.argv[3]
env = dict(os.environ, PATH="/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:" + os.environ["PATH"], XDG_STATE_HOME=tmp + "/build/state")
LOG = "/tmp/pr352-plant.log"
def sh(cmd, t=1500):
    try:
        with open(LOG, "wb") as f:   # a file: an orphaned child would hold a pipe open for good
            rc = subprocess.run(cmd, shell=True, cwd=tmp, env=env, stdin=subprocess.DEVNULL, stdout=f, stderr=subprocess.STDOUT, timeout=t).returncode
    except subprocess.TimeoutExpired:
        rc = 124
        open(LOG, "a").write("\nTIMEOUT FAIL")
    return rc, open(LOG, errors="replace").read()
objs = sh("make -s --eval 'p: ; @echo $(call o,san,$(SRCS)) $(OBJS) $(LIBS)' p")[1].strip()
flags = sh("make -s --eval 'p: ; @echo $(WARN) $(CPPFLAGS) $(SAN)' p")[1].strip()
done = open(outp).read() if os.path.exists(outp) else ""
out = open(outp, "a")
for l in open(lst):
    l = l.rstrip("\n")
    if not l or l.startswith("#"): continue
    name, target, prep, file, old, new = l.split("~", 5)
    if name in done: continue
    old, new = old.replace("¶", "\n"), new.replace("¶", "\n")
    p = os.path.join(tmp, file)
    s = open(p).read()
    if s.count(old) != 1:
        print("BROKEN PLANT  %s (%d times)" % (name, s.count(old)), file=out, flush=True); continue
    open(p, "w").write(s.replace(old, new))
    m = re.fullmatch(r"test TESTS=(file_journal|file_core)", target)
    rc = 0
    if m and not prep and file.startswith("src/") and file != "src/main.c":
        t = m.group(1)
        rc, o = sh("rm -rf build/state; make -s -j4 san-objs && gcc %s -o build/san/test_%s tests/test_%s.c %s && ./build/san/test_%s" % (flags, t, t, objs, t))
        how = "its test"
    if rc == 0:
        rc, o = sh((prep + " && " if prep else "") + "make -s " + target)
        how = "make " + target
    why = [x for x in o.splitlines() if re.search(r"CHECK\(|FAIL|ERROR|deadly signal|[1-9][0-9]* differ|WRONG", x) and not re.search(r"\.[ch]:\d+:\d+: error|^gcc |^make", x)]
    if rc == 0: print("NOT CAUGHT    %s   (%s passed)" % (name, how), file=out, flush=True)
    elif why: print("caught        %s   (%s): %s" % (name, how, why[0][:120]), file=out, flush=True)
    else: print("FAILED OTHERWISE  %s   (%s): %s" % (name, how, o.strip().splitlines()[-1][:200] if o.strip() else ""), file=out, flush=True)
    open(p, "w").write(s)
sh("make -s -j4 san-objs")
print("plants done", file=out, flush=True)
