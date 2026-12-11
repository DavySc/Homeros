# PR 235 review, final pass: names.py OLD NEW FILE...
# For each text: words with a capital that OLD's result has and NEW's has not,
# and the other way round (a name whose case one of them changed), and lines
# NEW leaves exactly as typed that OLD changed (an unformatted region).
import collections, re, subprocess, sys
OLD, NEW = sys.argv[1:3]
W = re.compile(rb"[A-Za-z_#@][A-Za-z0-9_#@$]*")
def caps(b): return collections.Counter(w for w in W.findall(b) if w.lower() != w)
def run(exe, text, a): return subprocess.run([exe, "-q", *a, "-"], input=text, capture_output=True).stdout
for f in sys.argv[3:]:
    a = []
    if ":" in f: f, d = f.split(":"); a = ["--dialect", d]
    src = open(f, "rb").read(); o, n = run(OLD, src, a), run(NEW, src, a)
    co, cn, ci = caps(o), caps(n), caps(src)
    lost, back = co - cn, cn - co
    mixed_lost = sum(v for w, v in (ci - cn).items() if w.upper() != w)
    sl = set(src.split(b"\n")); ol = set(o.split(b"\n"))
    asis = sum(1 for l in n.split(b"\n") if l.strip() and l in sl and l not in ol)
    print("%s: differ %s; capital words only in old %d %s; only in new %d %s; MixedCase words of the input missing in new %d; lines as typed in new but not old %d" % (
        f, o != n, sum(lost.values()), [w.decode() for w, _ in lost.most_common(6)], sum(back.values()), [w.decode() for w, _ in back.most_common(6)], mixed_lost, asis))
