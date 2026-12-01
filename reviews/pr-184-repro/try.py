#!/usr/bin/env python3
"""Try one replacement for PR 184's -include line in the built copy w/.
usage: try.py NAME 'replacement line'   (deletes nothing)"""
import subprocess, sys, time, os, glob
S = os.path.dirname(os.path.abspath(__file__))
W = S + '/w2'
name = sys.argv[1]
repl = {'wildcard': '-include $$(wildcard build/$(1)/o/*/*.d)',
        'wild2': '-include $$(wildcard $$(patsubst %.c,build/$(1)/o/%.d,$$(SRCS)))', 'patsubst': '-include $$(patsubst %.c,build/$(1)/o/%.d,$$(SRCS))'}[name]
OLD = '-include $$(call o,$(1),$$(SRCS:.c=.d))'
s = open(S + '/Makefile.pr').read()
assert s.count(OLD) == 1
open(W + '/Makefile', 'w').write(s.replace(OLD, repl))
H = W + '/src/core/core_int.h'
good = subprocess.run(['git', '-C', '/home/claude/Homeros', 'show', 'pr184:src/core/core_int.h'],
                      capture_output=True, text=True, check=True).stdout
A = 'for (Tab *tp_ = (e)->tabs; tp_; tp_ = tp_->next)'
assert good.count(A) == 1

def mk(*a):
    t = time.time()
    r = subprocess.run(['make', '-s', *a], cwd=W, stdin=subprocess.DEVNULL, capture_output=True, text=True)
    return r.returncode, time.time() - t, r.stdout + r.stderr

def ddirs():
    return [p for p in glob.glob(W + '/build/san/o/**/*.d', recursive=True) if os.path.isdir(p)]

open(H, 'w').write(good)
for f in glob.glob(W + '/src/*/*.c') + glob.glob(W + '/ref/*.c'):
    os.utime(f)
rc, t, out = mk('test', 'TESTS=keys_map')
print(f'{name}: all sources recompiled: rc={rc} {t:.1f} s, .d directories: {len(ddirs())}')
if rc: print(out[-600:])
rc, t, out = mk('test', 'TESTS=keys_map')
print(f'{name}: again, nothing changed: rc={rc} {t:.1f} s, .d directories: {len(ddirs())}')
if rc: print(out[-600:])
time.sleep(1)
open(H, 'w').write(good.replace(A, 'for (Tab *tp_ = (e)->tab; tp_; tp_ = NULL)'))
rc, t, out = mk('test', 'TESTS=keys_map')
why = [l for l in out.splitlines() if 'CHECK' in l][:1]
print(f'{name}: header plant in the built tree: rc={rc} (non-zero = caught) {why}')
open(H, 'w').write(good)
rc, t, out = mk('san-objs')
print(f'{name}: san-objs after the header is restored: rc={rc} {t:.1f} s')
rc, t, out = mk('san-objs')
print(f'{name}: san-objs with nothing to do: rc={rc} {t:.2f} s')
