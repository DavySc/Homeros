# Records tests/test_sqlfmt.txt, which test_sqlfmt replays, from the bombus
# command of the commit bombus.nix pins (build/bombus/src, as build.mk
# fetches it): after a new commit in bombus.nix,
#   make build/bombus/libbombus.a && python3 -I src/sqlfmt/record.py > new && mv new tests/test_sqlfmt.txt
# and read `git diff tests/test_sqlfmt.txt`: what the new Bombus lays out
# differently.  The texts are the file's own (SQLDiff's rules, one or more
# cases each, then generated T-SQL and token soup; PR 60); each record is
# "len(in) len(out)\n", the text, then what `bombus -` prints for it.  A
# text whose result is over 64 KB is dropped: 1,000 nested BEGINs gave
# 1.6 MB, and Bombus's own tests cover depth.
import os, subprocess, sys, tempfile
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
S = os.path.join(R, "build", "bombus", "src")
rec = open(os.path.join(R, "tests", "test_sqlfmt.txt"), "rb").read()
p, cases = rec.index(b"\n") + 1, []
while p < len(rec):
    e = rec.index(b"\n", p)
    i, o = map(int, rec[p:e].split())
    cases.append(rec[e + 1:e + 1 + i])
    p = e + 1 + i + o
with tempfile.TemporaryDirectory() as d:
    B = os.path.join(d, "bombus")
    subprocess.run(["cc", "-std=c17", "-O2", "-I" + os.path.join(S, "include"), "-o", B, os.path.join(S, "tools", "bombus.c"), os.path.join(S, "tools", "config.c"),
                    os.path.join(R, "build", "bombus", "libbombus.a")], check=True)
    rev = subprocess.run(["nix", "eval", "--raw", "-f", os.path.join(R, "src", "sqlfmt", "bombus.nix"), "rev"],
                         capture_output=True, text=True, check=True).stdout[:12]
    w = sys.stdout.buffer
    out = []
    for c in cases:
        assert b"```" not in c   # the command formats only a Markdown text's SQL blocks; the library all of it
        o = subprocess.run([B, "-q", "--no-config", "-"], input=c, capture_output=True).stdout
        if len(o) <= 1 << 16: out.append(b"%d %d\n" % (len(c), len(o)) + c + o)
    w.write(b"bombus %s, %d cases\n" % (rev.encode(), len(out)) + b"".join(out))
