import subprocess, sys, os, time
os.chdir(os.environ.get('TREE', '.'))
M = [
 ('CTRL-@ without its Esc', 'src/keys/mc.c', '		esc = !k;', '		esc = 0;'),
 ('no last insert taken as keys', 'src/keys/mc.c', '		if (n < 0) n = 0;\n', ''),
 ('the key after CTRL-G recorded', 'src/keys/mc.c', 'if (w == 7 || (!w && k == 7)) n = 0;', 'if (!w && k == 7) n = 0;'),
 ('CTRL-G itself recorded', 'src/keys/mc.c', 'if (w == 7 || (!w && k == 7)) n = 0;', 'if (w == 7) n = 0;'),
 ('CTRL-A while a key waits', 'src/keys/mc.c', 'else if (!w && (k == 1 || k == 0)) {', 'else if (k == 1 || k == 0) {'),
 ('resumed insert keeps the CTRL-O keys', 'src/keys/mc.c', "			else ck[0] = 'i', nck = 1;\n", ''),
 ('resumed insert not dead', 'src/keys/mc.c', '			if (sp.ctrl_o) sp.dead = 1;\n			else', '			if (!sp.ctrl_o)'),
 ('click flushes nothing typed', 'src/keys/mc.c', '		if (--nck > sp.from) flush(1);', '		--nck, flush(1);'),
 ('click keeps the click key', 'src/keys/mc.c', '		if (--nck > sp.from) flush(1);', '		if (nck - 1 > sp.from) flush(1);'),
 ('click without rebase', 'src/keys/mc.c', '		if (--nck > sp.from) flush(1);\n		rebase();', '		if (--nck > sp.from) flush(1);'),
 ('live leaves k', 'src/keys/mc.c', 'sp.on = 0, sp.k = 0, sp.dead = 1;', 'sp.on = 0, sp.dead = 1;'),
 ('live not dead', 'src/keys/mc.c', 'sp.on = 0, sp.k = 0, sp.dead = 1;', 'sp.on = 0, sp.k = 0;'),
 ('live not asked at a command end', 'src/keys/mc.c', '	if (live() && commit() && !restart_edit) return;', '	if (sp.on && commit() && !restart_edit) return;'),
 ('live not asked in Insert mode', 'src/keys/mc.c', '	live();\n	int c = nck', '	int c = nck'),
 ('commit returns under CTRL-O', 'src/keys/mc.c', 'commit() && !restart_edit) return;', 'commit()) return;'),
 ('waiting ignores CTRL-V', 'src/keys/edit.c', 'return lit.on ? 22 : wait_for; }', 'return wait_for; }'),
 ('dedupe keeps the first duplicate order', 'src/keys/mc.c', '		if ((primary && *primary == at()[i].at && d != over)', '		if ((primary && *primary == at()[i].at)'),
 ('undo step not opened', 'src/keys/mc.c', '		core_u_save(E, W->line);', '		core_u_save(E, 0);'),
]
only = sys.argv[1:]
env = dict(os.environ, PATH='/usr/bin:/bin:' + os.environ['PATH'])
def sh(c, t=600):
    try: return subprocess.run(c, shell=True, capture_output=True, text=True, timeout=t, env=env)
    except subprocess.TimeoutExpired: return None
link = open('link.sh').read()
for name, f, old, new in M:
    if only and not any(o in name for o in only): continue
    s = open(f).read()
    if s.count(old) != 1: print('BROKEN', name, s.count(old), flush=True); continue
    open(f, 'w').write(s.replace(old, new))
    r = sh('make -s san-objs && ' + link)
    if r is None or r.returncode: res = 'BUILD FAILS ' + (r.stderr[-300:] if r else 'timeout')
    else:
        a = sh('./build/san/test_keys_mc', 120)
        b = sh('python3 tools/conform.py build/san/conform_drv --replay tests/conform-mc-recorded.json | tail -1', 300)
        c = sh('python3 tools/conform.py build/san/conform_drv --replay tests/conform-recorded.json | tail -1', 300)
        res = ('caught' if (a is None or a.returncode or ' 0 differ' not in (b.stdout if b else '') or ' 0 differ' not in (c.stdout if c else '')) else 'NOT CAUGHT') + ' | keys_mc %s | mc replay %s | plain replay %s' % (
            'hang' if a is None else 'fails' if a.returncode else 'passes', b.stdout.strip() if b else 'hang', c.stdout.strip() if c else 'hang')
    print(name, '::', res, flush=True)
    open(f, 'w').write(s)
    os.utime(f)
