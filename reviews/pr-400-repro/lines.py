import sys, time, random
sys.path.insert(0, '.'); from clr import Clr
exe, what, n = sys.argv[1], sys.argv[2], int(sys.argv[3])
DLL = __import__('os').path.abspath('app/bin/Debug/net8.0/App.dll')
if what == 'lines':
    c = Clr(exe, DLL, 'step'); c.stop(30); c.run(); time.sleep(1.5); tops = {}
    for i in range(n):
        c.halt(); e = c.stop(20); st = c.stack(e['thread']); tops[st[0]] = tops.get(st[0], 0) + 1; c.run(); time.sleep(random.random() * 0.01)
    print(tops); c.end()
if what == 'bp':
    c = Clr(exe, DLL, 'bp'); c.stop(30); at = c.places('Program.cs:50'); c.run(at=at); seen = {}
    for i in range(n):
        time.sleep(random.random() * 0.004); c.halt(); e = c.stop(8)
        st = c.stack(e['thread']) if e['thread'] else []
        key = (e['kind'][7:], 'thread' if e['thread'] else 'no thread', st[0] if st else 'no frames')
        seen[key] = seen.get(key, 0) + 1
        if not st: print(i, key, 'threads', c.threads(), [len(c.stack(t)) for t in c.threads()])
        c.run(at=at)
    print(seen); c.end()
