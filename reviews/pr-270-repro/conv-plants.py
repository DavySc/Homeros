# python3 reviews/pr-270-repro/conv-plants.py, from the root: every plant of tests/plants/debug.txt whose target is
# `test TESTS=debug_conv`, each in a private copy (/tmp/pr270-conv), tests/test_debug_conv.c built with the Makefile's SAN
# flags against the engine files it needs. A build that fails counts as broken, not caught.
import shutil, subprocess
base = '/tmp/pr270-conv'; san = '-std=c17 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all'
build = 'gcc %s -o t tests/test_debug_conv.c src/debug/engine/rdimake.c src/debug/engine/pdb.c src/debug/engine/msf.c src/debug/engine/rdi.c' % san
caught = missed = broken = 0
for line in open('tests/plants/debug.txt'):
    p = line.rstrip('\n').split('~', 5)
    if len(p) < 6 or p[1] != 'test TESTS=debug_conv': continue
    shutil.rmtree(base, ignore_errors=True); shutil.copytree('src/debug/engine', base + '/src/debug/engine'); shutil.copytree('tests', base + '/tests', ignore=shutil.ignore_patterns('fuzz_*', 'plants', '*.json', 'flow_*'))
    src = open(base + '/' + p[3]).read(); old = p[4].replace('¶', '\n')
    if src.count(old) != 1: broken += 1; print('%s: applies %d times' % (p[0][:70], src.count(old))); continue
    open(base + '/' + p[3], 'w').write(src.replace(old, p[5].replace('¶', '\n')))
    b = subprocess.run(build, shell=True, cwd=base, capture_output=True, text=True)
    if b.returncode: broken += 1; print('%s: BUILD FAILS %s' % (p[0][:70], b.stderr.strip().splitlines()[-1][:100]), flush=True); continue
    r = subprocess.run('timeout 320 ./t', shell=True, cwd=base, capture_output=True, text=True)
    if r.returncode: caught += 1
    else: missed += 1; print('%s: MISSED' % p[0][:90], flush=True)
print('%d caught, %d missed, %d broken' % (caught, missed, broken))
