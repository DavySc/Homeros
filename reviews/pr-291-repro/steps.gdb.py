# gdb -q -batch -ex "py N=20000; BASE=0x400000" -x steps.gdb.py EXE: the same chain by gdb, at each single step from main
import gdb
gdb.execute("set pagination off"); gdb.execute("set confirm off"); gdb.execute("set disable-randomization on")
gdb.execute("handle all nostop noprint pass"); gdb.execute("set backtrace past-main on")
gdb.execute("break *main"); gdb.execute("run > /dev/null")
out = open(OUT, "w")
for i in range(N):
    try:
        f = gdb.newest_frame(); pcs = []
        while f is not None and len(pcs) < 64:
            pcs.append("%x" % (f.pc() - BASE)); f = f.older()
    except gdb.error as e:
        pcs.append("ERR")
    out.write("%d: %s\n" % (i, " ".join(pcs)))
    try: gdb.execute("stepi", to_string=True)
    except gdb.error: break
out.close()
