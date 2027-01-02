import sys, time, random
sys.path.insert(0, '.'); from clr import Clr
exe, what = sys.argv[1], sys.argv[2]
DLL = __import__('os').path.abspath('app/bin/Debug/net8.0/App.dll')
def k(e): return e if not isinstance(e, dict) else e['kind'][7:]
if what == 'start':      # Ctrl-C right after F5, before the runtime is up
    for d in [0, 0, 0.005, 0.02, 0.05, 0.1, 0.2, 0.3, 0.5, 0.8]:
        c = Clr(exe, DLL, 'spin'); c.stop(30); c.run(); time.sleep(d); c.halt(); e = c.stop(8)
        st = c.stack(e['thread']) if isinstance(e, dict) and e['thread'] else None
        c.run(); time.sleep(1.0); c.halt(); e2 = c.stop(8)
        st2 = c.stack(e2['thread']) if isinstance(e2, dict) and e2['thread'] else None
        print('halt %.3f s after the run:' % d, k(e), e and e.get('thread'), st, '| then at 1 s:', k(e2), st2, '| end:', repr(c.end()[-200:]))
if what == 'exit':       # Ctrl-C as the program ends
    for d in [0.0, 0.2, 0.28, 0.3, 0.32, 0.35, 0.4, 0.5]:
        for rep in range(3):
            c = Clr(exe, DLL, 'exit 100'); c.stop(30); c.run(); time.sleep(d); c.halt(); ev = []
            e = c.stop(8); ev.append(k(e))
            if isinstance(e, dict) and e['kind'] == 'TARGET_HALT': c.run(); e = c.stop(8); ev.append(k(e) + (' code %d' % e['code'] if isinstance(e, dict) else ''))
            print('halt %.2f s after the run:' % d, ev, repr(c.end()[-200:]))
if what == 'bp':         # Ctrl-C racing a breakpoint that is hit every millisecond
    c = Clr(exe, DLL, 'bp'); c.stop(30); at = c.places('Program.cs:50'); print('places', at)
    c.run(at=at); seen = {}; bad = 0
    for i in range(int(sys.argv[3])):
        time.sleep(random.random() * 0.004); c.halt(); e = c.stop(8)
        if not isinstance(e, dict): print(i, 'no event', e); bad += 1; break
        seen[e['kind']] = seen.get(e['kind'], 0) + 1
        st = c.stack(e['thread']) if e['thread'] else []
        if not st: bad += 1
        c.run(at=at)
    # the halt sent last may still be unread: one more event must come (the breakpoint), and the session must end
    e = c.stop(8); print('seen', seen, 'bad', bad, 'last', k(e)); print(repr(c.end()[-300:]))
if what == 'step':       # Ctrl-C during F10 over a long call, then F10, then F5
    c = Clr(exe, DLL, 'step'); c.stop(30); at = c.places('Program.cs:61'); c.run(at=at); e = c.stop(20); print(k(e), c.stack(e['thread'])); t = e['thread']
    c.run(how=4, thread=t); time.sleep(0.5); c.halt(); e = c.stop(8); print('halt in the step:', k(e), c.stack(e['thread']))
    which = sys.argv[3]
    if which == 'f5': c.run(); print('F5 then:', k(c.stop(4)))      # must run on: no stop
    if which == 'f10':
        c.run(how=4, thread=e['thread']); e = c.stop(8); print('F10 then:', k(e), c.stack(e['thread']) if isinstance(e, dict) and e['thread'] else None)
        c.run(how=4, thread=t); e = c.stop(8); print('F10 again:', k(e), c.stack(e['thread']) if isinstance(e, dict) and e['thread'] else None)
        c.run(); print('F5 then:', k(c.stop(4)))
    if which == 'out':
        c.run(how=5, thread=e['thread']); e = c.stop(60); print('Shift+F11 then:', k(e), c.stack(e['thread']) if isinstance(e, dict) and e['thread'] else None)
    print(repr(c.end()[-300:]))
