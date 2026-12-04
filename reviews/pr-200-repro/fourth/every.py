# Org at every character of each text for every command (third pass):
# as second/every.py, with the "!lost" mark told apart and checked:
# a step marked "!lost" must really lose non-blank bytes in Org and none in Homeros.
import sys, os, re, types, tempfile, shutil, collections
R = os.environ.get('REPO', '/home/claude/mrg')
src = open(R + '/tools/org_conform.py').read()
oc = types.ModuleType('oc'); oc.__file__ = R + '/tools/org_conform.py'
exec(compile(src[:src.rfind('\nmain()')].replace('emacs(files, 900)', 'emacs(files, int(os.environ.get("BATCH_SECS", "900")))'), 'oc', 'exec'), oc.__dict__)
if os.environ.get('EL'): oc.HERE = os.environ['EL']
driver, cmds, texts = sys.argv[1], sys.argv[2], sys.argv[3:]
tmp = tempfile.mkdtemp(); files = []
for t in texts:
    b = open(t, 'rb').read(); base = os.path.basename(t)[:-4]
    for pos in range(len(b) + 1):
        if pos < len(b) and (b[pos] & 0xC0) == 0x80: continue
        for ci, c in enumerate(cmds):
            p = os.path.join(tmp, '%s_%d_%d.org' % (base, pos, ci))
            open(p, 'wb').write(b); open(p + '.cmd', 'w').write('%d %s\n' % (pos, c)); files.append((p, t, pos, c, b))
def ink(s): return collections.Counter(ch for ch in s if not ch.isspace() and ch not in '0123456789-+*.)[]X/%:TODx')   # as conserve.c: bullets, boxes and cookies are rewritten
bad = noans = stale = staleeq = lost = lostfalse = lostours = errs = 0
for k in range(0, len(files), 500):
    part = files[k:k + 500]
    el, c = oc.run(driver, [f[0] for f in part], 't')
    for p, t, pos, cmd, raw in part:
        n = os.path.basename(p); a, b = el.get(n), c.get(n)
        if any(l.startswith('!error') for l in a or []): noans += 1; print('NOANSWER', t, pos, cmd, [l for l in a if l.startswith('!error')][0][:100], flush=True); continue
        st = '!stale' in (a or []); lo = '!lost' in (a or [])
        a = [l for l in a or [] if l not in ('!stale', '!lost')] if a is not None else a
        if b and b[-1] == '-- error' and not (a and a[-1] == '-- error'): errs += 1; print('OURERROR', os.path.basename(t), pos, cmd, flush=True)
        if lo:
            lost += 1
            src_ink = ink(raw.decode('utf-8', 'replace')); o = ink('\n'.join(a[:-1])); u = ink(re.sub(r'-- (\d+|error)$', '', '\n'.join(b or [''])))   # the cursor line may be glued to a last line without a newline
            if not (src_ink - o): lostfalse += 1; print('LOSTFALSE', os.path.basename(t), pos, cmd, '(Org lost nothing)', 'same' if a == b else 'DIFFER', flush=True)
            if (src_ink - u): lostours += 1; print('LOSTOURS', os.path.basename(t), pos, cmd, 'Homeros lost', dict(src_ink - u), flush=True)
            continue
        if a != b and st: stale += 1; print('STALEDIFF', os.path.basename(t), pos, cmd, flush=True); continue
        if st: staleeq += 1
        if a != b:
            bad += 1
            print('DIFF', os.path.basename(t), pos, cmd, '\n  org :', repr('\n'.join(a or ['(none)'])), '\n  ours:', repr('\n'.join(b or ['(none)'])), flush=True)
print('%d of %d differ, no answer %d, stale and differ %d, stale and equal %d, lost %d (Org lost nothing %d, Homeros lost ink %d), Homeros error where Org none %d' % (bad, len(files), noans, stale, staleeq, lost, lostfalse, lostours, errs))
shutil.rmtree(tmp)
