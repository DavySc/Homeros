#!/usr/bin/env python3
# dates.py DRIVER SEED N: N timestamps with an offset near the ends of months, each as the client shows it and as TO_CHAR writes it
import random, subprocess, sys, os
drv, seed, N = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
rnd = random.Random(seed)
special = [1582, 1583, 1581, 1500, 1501, 1600, 1700, 1, -1, -4, -5, 4, 5, 100, 400, 1000, 1400, 2000, 2100, 1900, -100, -101, -4711, -4712, 9999]
diff = total = 0
for b in range(0, N, 250):
    rows = []
    for _ in range(250):
        y = rnd.choice(special) if rnd.random() < .7 else rnd.choice([i for i in range(-4712, 10000) if i])
        m = rnd.choice([1, 2, 3, 10, 12, rnd.randint(1, 12)])
        d = 15 if (y, m) == (1582, 10) and rnd.random() < .7 else 1
        mins = rnd.randint(-900, 900)
        if y == -4712 and m == 1 and mins < 0: mins = -mins
        if y == 9999 and m == 12: m = 11
        off = rnd.randint(-12 * 60, 14 * 60) if rnd.random() < .5 else rnd.choice([-720, -60, -1, 1, 60, 120, 840, 330, -210])
        offs = "%s%02d:%02d" % ("-" if off < 0 else "+", abs(off) // 60, abs(off) % 60)
        rows.append("select (to_timestamp_tz('%s%04d-%02d-%02d 00:00:00 +00:00', 'SYYYY-MM-DD HH24:MI:SS TZH:TZM') + numtodsinterval(%d, 'MINUTE')) at time zone '%s' x from dual" % ("-" if y < 0 else "", abs(y), m, d, mins, offs))
    sql = "select x, to_char(x, 'SYYYY-MM-DD HH24:MI:SS.FF9 TZH:TZM') w from (" + " union all ".join(rows) + ")"
    p = subprocess.run([drv, 'run', '-o', '-t'], input=sql.encode(), capture_output=True, timeout=120)
    for line in p.stdout.decode(errors='replace').split("\n"):
        f = line.split("\t")
        if len(f) != 2 or f[0] == 'X': continue
        total += 1
        if f[0].strip() != f[1].strip():
            diff += 1
            if diff <= 12: print("DIFF got [%s] want [%s]" % (f[0], f[1]))
    if p.returncode or b"ORA-" in p.stdout: print("driver:", p.returncode, p.stdout[-300:], p.stderr[-300:])
print("seed %d: %d values, %d differ" % (seed, total, diff))
