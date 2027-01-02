import sys, time, random, subprocess, os
sys.path.insert(0, '.'); from clr import Clr
exe, mode, n, wait = sys.argv[1], sys.argv[2], int(sys.argv[3]), float(sys.argv[4])
c = Clr(exe, __import__('os').path.abspath('app/bin/Debug/net8.0/App.dll'), mode)
c.stop(30); c.run(); time.sleep(1.5)
ts = []
for i in range(n):
    t0 = time.time(); c.halt(); e = c.stop(wait); dt = time.time() - t0
    if not isinstance(e, dict) or e['kind'] != 'TARGET_HALT':
        print(i, 'NO HALT in %.0f s' % dt, e, 'after', ['%.3f' % t for t in ts][-5:])
        t0 = time.time(); c.quit(); e = c.stop(20); print('Shift+F5 then: %.1f s' % (time.time() - t0), e if not isinstance(e, dict) else e['kind'])
        kids = subprocess.run(['pgrep', '-P', str(c.p.pid)], capture_output=True, text=True).stdout.split()
        print('program still there:', kids); c.p.kill()
        for k in kids: os.kill(int(k), 9)
        sys.exit(1)
    ts.append(dt); c.run(); time.sleep(random.random() * 0.05)
ts.sort(); print(mode, 'halts', n, 'median %.3f max %.3f s' % (ts[len(ts) // 2], ts[-1])); c.end()
