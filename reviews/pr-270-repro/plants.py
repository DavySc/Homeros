# python3 reviews/pr-270-repro/plants.py LIST [names...], from the repository's root: applies each planted bug to a
# private copy of the engine (/tmp/pr270-plants), builds the DWARF and engine tests under ASan/UBSan as the Makefile's
# SAN does, and says whether a test fails (about 16 s a plant). LIST lines: name@@file@@old@@new (¶ is a newline),
# or tests/plants/debug.txt's own lines. A build that fails is a broken plant, not a catch.
import os, shutil, subprocess, sys
base = '/tmp/pr270-plants/base'; san = '-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all -Wall -Wextra -Werror'
caught = missed = 0
shutil.rmtree(base, ignore_errors=True); os.makedirs(base + '/tests'); shutil.copytree('src/debug/engine', base + '/src/debug/engine')
for t in ('check.h', 'test_debug_dwarf.c', 'test_debug_engine.c'): shutil.copy('tests/' + t, base + '/tests/')
shutil.copytree('tests/fuzz_debug_dwarf', base + '/tests/fuzz_debug_dwarf')   # the test builds its bad files from a seed
for line in open(sys.argv[1]):
    p = line.rstrip('\n').split('@@') if '@@' in line else line.rstrip('\n').split('~')
    if len(p) > 4: p = [p[0], p[3], p[4], '~'.join(p[5:])]
    elif len(p) == 4: pass
    else: p = [p[0], p[1], p[2], '~'.join(p[3:])]
    name, path, old, new = p[0], p[1], p[2].replace('¶', '\n'), p[3].replace('¶', '\n')
    if len(sys.argv) > 2 and not any(name.startswith(a) for a in sys.argv[2:]): continue
    if 'fuzz' in name: continue
    work = '/tmp/pr270-plants/work'
    shutil.rmtree(work, ignore_errors=True); shutil.copytree(base, work, ignore=shutil.ignore_patterns('t_*'))
    src = open(work + '/' + path).read()
    if src.count(old) != 1: print('%s: applies %d times' % (name, src.count(old))); continue
    open(work + '/' + path, 'w').write(src.replace(old, new))
    cmds = ['gcc %s -o t_dwarf tests/test_debug_dwarf.c src/debug/engine/dwarf.c src/debug/engine/dwconv.c src/debug/engine/rdimake.c src/debug/engine/rdi.c' % san,
            'gcc %s -o t_engine tests/test_debug_engine.c src/debug/engine/*.c -lpthread' % san, 'timeout 300 ./t_dwarf', 'timeout 300 ./t_engine']
    why = None
    for c in cmds:
        r = subprocess.run(c, shell=True, cwd=work, capture_output=True, text=True)
        if r.returncode:
            why = ('BUILD FAILS: ' if c.startswith('gcc') else c.split()[-1] + ': ') + ((r.stdout + r.stderr).strip().splitlines() or ['exit %d' % r.returncode])[-1][:150]
            break
    if why: caught += 1; print('%s: caught (%s)' % (name, why), flush=True)
    else: missed += 1; print('%s: MISSED' % name, flush=True)
print('%d caught, %d missed' % (caught, missed))
