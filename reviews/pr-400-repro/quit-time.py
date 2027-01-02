import sys, time
sys.path.insert(0, '.'); from clr import Clr
exe, mode = sys.argv[1], sys.argv[2]
c = Clr(exe, __import__('os').path.abspath('app/bin/Debug/net8.0/App.dll'), mode); c.stop(30); c.run(); time.sleep(1.5)
t0 = time.time(); c.quit(); e = c.stop(60); print(mode, 'Shift+F5 while it runs: %.2f s' % (time.time() - t0), e if not isinstance(e, dict) else e['kind']); c.p.kill()
