# fp.py: each plant applied to the tree, `make -s follow`, the tree put back.  Plants: the PR's new follow lines and my own.
import subprocess, sys, os, time
root = "."
mine = [
 ("control: nothing changed", "src/core/core.c", "", ""),
 ("mine: a move takes the identity of a buffer already marked", "src/core/core.c", "if (!b->changed && !file_id(path, &id) && id.size", "if (!file_id(path, &id) && id.size"),
 ("mine: no look after the load", "src/core/core.c", "file_watch_read(b->watch, path, &b->id) == 1 && !b->changed) {", "0) {"),
 ("mine: journal_saved keeps the old length", "src/file/journal.c", "	if (ftruncate(j->fd, 0)) {}\n	j->len = j->durable = 0;", "	if (ftruncate(j->fd, 0)) {}\n	j->durable = 0;"),
 ("mine: a lost record leaves the base counted", "src/file/journal.c", "	j->len = len;\n	j->based = 0;\n	return -1;", "	j->len = len;\n	return -1;"),
 ("mine: a failed sync is answered as a good one", "src/file/journal.c", "	else j->durable = j->len;\n	return r;", "	else j->durable = j->len;\n	return 0;"),
]
new = ["a change between the load and the watch", "a move takes a file of another length", "a copy onto another file system", "a new journal base goes behind", "a new journal base goes over", "a torn record stays", "a Journal that keeps"]
pr = []
for l in open(root + "/tests/plants/harness.txt"):
    f = l.rstrip("\n").split("~")
    if len(f) == 6 and any(n in f[0] for n in new): pr.append((f[0], f[3], f[4].replace("¶", "\n"), f[5].replace("¶", "\n")))
assert len(pr) == 7, len(pr)
env = dict(os.environ, PATH=root + "/tools-env/bin:" + os.environ["PATH"])
for i, (name, file, old, new_) in enumerate(mine + pr):
    p = f"{root}/{file}"; s = open(p).read()
    if old: assert s.count(old) == 1, name; open(p, "w").write(s.replace(old, new_))
    t = time.time()
    r = subprocess.run(["make", "-s", "follow"], cwd=root, env=env, capture_output=True, text=True, stdin=subprocess.DEVNULL)
    open(p, "w").write(s)
    out = r.stdout + r.stderr; open(f"/tmp/fp-{i}.log", "w").write(out)
    why = [x for x in out.splitlines() if "WRONG" in x or "CHECK(" in x or "differ" in x or "rror" in x][:1]
    print(("passed " if r.returncode == 0 else "FAILED ") + name + f" ({int(time.time() - t)} s)" + (": " + why[0][:150] if why else ""), flush=True)
