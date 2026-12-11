# PR 235 review, final pass: mixed.py REPO REV OLD NEW
# Over the recording at REV: MixedCase words of each input that NEW's result
# no longer has but OLD's result kept (a name whose case NEW changed).
import collections, re, subprocess, sys
repo, rev, OLD, NEW = sys.argv[1:5]
b = subprocess.run(["git", "-C", repo, "show", rev + ":tests/test_sqlfmt.txt"], capture_output=True, check=True).stdout
p, cs = b.index(b"\n") + 1, []
while p < len(b):
    e = b.index(b"\n", p); i, o = map(int, b[p:e].split()); cs.append(b[e+1:e+1+i]); p = e+1+i+o
W = re.compile(rb"[A-Za-z_#@][A-Za-z0-9_#@$]*")
mixed = lambda t: collections.Counter(w for w in W.findall(t) if w.lower() != w and w.upper() != w)
run = lambda exe, t: subprocess.run([exe, "-q", "-"], input=t, capture_output=True).stdout
tot = collections.Counter(); ncase = 0
for k, c in enumerate(cs):
    lost = (mixed(c) - mixed(run(NEW, c))) - (mixed(c) - mixed(run(OLD, c)))
    if lost: ncase += 1; tot += lost
print(len(cs), "cases;", ncase, "where NEW drops a MixedCase word OLD kept:", tot.most_common(12))
