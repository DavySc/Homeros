import sys, os, types, tempfile, shutil
R = 'REPO'
src = open(R + '/tools/org_conform.py').read()
oc = types.ModuleType('oc'); oc.__file__ = R + '/tools/org_conform.py'
exec(compile(src[:src.rfind('\nmain()')], 'oc', 'exec'), oc.__dict__)
if os.environ.get('EL'): oc.HERE = os.environ['EL']
driver, cmds, texts = sys.argv[1], sys.argv[2], sys.argv[3:]
tmp = tempfile.mkdtemp(); files = []
for t in texts:
    b = open(t, 'rb').read(); base = os.path.basename(t)[:-4]
    for pos in range(len(b) + 1):
        if pos < len(b) and (b[pos] & 0xC0) == 0x80: continue
        for ci, c in enumerate(cmds):
            p = os.path.join(tmp, '%s_%d_%d.org' % (base, pos, ci))
            open(p, 'wb').write(b); open(p + '.cmd', 'w').write('%d %s\n' % (pos, c)); files.append((p, t, pos, c))
bad = noans = stale = staleeq = 0
for k in range(0, len(files), 500):
    part = files[k:k + 500]
    el, c = oc.run(driver, [f[0] for f in part], 't')
    for p, t, pos, cmd in part:
        n = os.path.basename(p); a, b = el.get(n), c.get(n)
        if any(l.startswith('!error') for l in a or []): noans += 1; print('NOANSWER', t, pos, cmd, [l for l in a if l.startswith('!error')][0][:100], flush=True); continue
        st = '!stale' in (a or []); a = [l for l in a or [] if l != '!stale'] if a is not None else a
        if a != b and st: stale += 1; print('STALEDIFF', os.path.basename(t), pos, cmd, flush=True); continue
        if st: staleeq += 1
        if a != b:
            bad += 1
            print('DIFF', os.path.basename(t), pos, cmd, '\n  org :', repr('\n'.join(a or ['(none)'])), '\n  ours:', repr('\n'.join(b or ['(none)'])), flush=True)
print('%d of %d differ, no answer %d, stale and differ %d, stale and equal %d' % (bad, len(files), noans, stale, staleeq))
shutil.rmtree(tmp)
