import sys, time
sys.path.insert(0, '.'); from clr import Clr
exe, gap = sys.argv[1], float(sys.argv[2])
c = Clr(exe, __import__('os').path.abspath('app/bin/Debug/net8.0/App.dll'), 'step'); c.stop(30); c.run(); time.sleep(1.5); same = 0; prev = None
for i in range(100):
    c.halt(); e = c.stop(20); c.ask(0, e['thread'], most=1); a = c.answer()['extra'][:8]
    same += a == prev; prev = a; c.run()
    if gap: time.sleep(gap)
print('gap %.2f s: %d of 99 halts at the very address of the halt before' % (gap, same)); c.end()
