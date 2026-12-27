"""bench-texts.py: the texts of bench-all.sh and bench-search.sh (review of PR 297)."""
import random
r = random.Random(1)
words = [b"the", b"quick", b"brown", b"fox", b"jumps", b"over", b"lazy", b"dog", b"select", b"from", b"where", b"e12", b"Order", b"id", b"x1", b"kit"]
def line(n):
    out = []; l = 0
    while l < n:
        w = r.choice(words); out.append(w); l += len(w) + 1
    return b" ".join(out)
L = [line(78) for _ in range(5000)]
open('l40k.txt', 'wb').write(b"\n".join(L[i % 5000][:40] for i in range(40000)) + b"\n")
t = b"\n".join(L) + b"\n"
for name, mb in (('t11.txt', 11), ('t100.txt', 100)):
    with open(name, 'wb') as f:
        while f.tell() < mb * 2**20: f.write(t)
open('long.txt', 'wb').write((b" ".join(L) * 30)[:int(9.8 * 2**20)] + b"\n")
