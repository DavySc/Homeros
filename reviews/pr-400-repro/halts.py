import sys, time, random
sys.path.insert(0, '.'); from clr import Clr
exe, mode, n = sys.argv[1], sys.argv[2], int(sys.argv[3])
c = Clr(exe, __import__('os').path.abspath('app/bin/Debug/net8.0/App.dll'), mode)
print('open', c.stop(30))
c.run(); time.sleep(float(sys.argv[4]) if len(sys.argv) > 4 else 1.5)
bad = 0
for i in range(n):
    c.halt(); e = c.stop(10)
    if not isinstance(e, dict) or e['kind'] != 'TARGET_HALT': print(i, 'NO HALT', e); bad += 1; break
    st = c.stack(e['thread']) if e['thread'] else []
    if i < 3 or not st: print(i, e['thread'], st[:4], 'of', len(c.threads()))
    if not st: bad += 1
    c.run(); time.sleep(random.random() * 0.05)
print(mode, 'halts', n, 'bad', bad)
print(c.end()[-2000:])
