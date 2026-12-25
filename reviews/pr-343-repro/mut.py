import subprocess, sys, os, time
os.chdir(os.environ.get('TREE', '.'))
INS = 'restart_edit arrow_used did_ai_flag ins_at_eol cmdchar_s did_restart_edit update_Insstart_orig ins_need_undo inserted_space lastc wait_for batch_len check_owed count_s ai_col new_insert_skip o_lnum Insstart Insstart_orig old_indent restart_save restore_restart reg_literally lit'.split()
M = [('ins_state without ' + v, 'src/keys/edit.c', ' X(%s)' % v if v != 'restart_edit' else 'X(restart_edit) ', '' ) for v in INS]
M += [
 ('nonliteral without Del', 'src/keys/mc.c', '	    || k == KEY_DEL || (k >= KEY_UP', '	    || (k >= KEY_UP'),
 ('nonliteral without CTRL-W', 'src/keys/mc.c', 'k == 23 || ', ''),
 ('nonliteral without CTRL-T', 'src/keys/mc.c', 'k == 20 || ', ''),
 ('nonliteral without CTRL-D', 'src/keys/mc.c', 'k == 4 || ', ''),
 ('nonliteral without CTRL-G', 'src/keys/mc.c', 'k == 7 || ', ''),
 ('nonliteral without CTRL-R', 'src/keys/mc.c', ' || k == 18\n', '\n'),
 ('nonliteral without arrows', 'src/keys/mc.c', '|| k == KEY_DEL || (k >= KEY_UP && k <= KEY_RIGHT);', '|| k == KEY_DEL;'),
 ('no-op drop without arrows', 'src/keys/mc.c', 'c == 21 || (c >= KEY_UP && c <= KEY_RIGHT))) nck--;', 'c == 21)) nck--;'),
 ('no-op drop without CTRL-W', 'src/keys/mc.c', 'c == 8 || c == 23 || c == 21', 'c == 8 || c == 21'),
 ('no-op drop without CTRL-U', 'src/keys/mc.c', 'c == 23 || c == 21 ||', 'c == 23 ||'),
 ('no-op drop ignores the cursor', 'src/keys/mc.c', 'B->tick == sp.tick && pos_byte(cur()) == sp.at', 'B->tick == sp.tick'),
 ('span checks the cursor', 'src/keys/mc.c', '	if (!span) check_cursor();', '	check_cursor();'),
 ('step back to the line before', 'src/keys/mc.c', '!= over && p.col > 0) dec(&p)', '!= over) dec(&p)'),
 ('step back the overlap too', 'src/keys/mc.c', 'if ((d = at()[j].id) != over && p.col > 0) dec(&p)', 'if ((d = at()[j].id) && p.col > 0) dec(&p)'),
 ('undo saved from the primary line only', 'src/keys/mc.c', '		core_u_save(E, lo);', '		core_u_save(E, W->line);'),
 ('joined not reset', 'src/keys/mc.c', '	sp.joined = 0;   /* the next span', '	/* the next span'),
 ('beeps of earlier replays lost', 'src/keys/mc.c', '	b = beeped, beeped |= b0;', '	b = beeped;'),
 ('flush keeps the previews', 'src/keys/mc.c', '	preview("", 0);\n	cascade(k, n + 1, 1);', '	cascade(k, n + 1, 1);'),
 ('preview with no other cursor', 'src/keys/mc.c', '	if (sp.k == 2) return;\n', ''),
 ('change_count kept from the last c', 'src/keys/edit.c', '	if (cmdchar) change_count = 0;\n', ''),
 ('BS at column 0 joins in a replay', 'src/keys/edit.c', ' || (W->col == 0 && !mc_join())', ''),
 ('Del joins in a replay', 'src/keys/edit.c', '< nlines() && mc_join()) {', '< nlines()) {'),
 ('Enter splices always', 'src/keys/edit.c', '		int splice = trunc || insert;', '		int splice = 1;'),
 ('leave keeps Normal mode', 'src/keys/mc.c', '	ins_state(0);\n	E->mode = s->mode;', '	ins_state(0);'),
 ('insert cascade after a register', 'src/keys/mc.c', '!mc_n() || mc_ran_reg || vis ||', '!mc_n() || vis ||'),
 ('insert cascade after Visual', 'src/keys/mc.c', 'mc_ran_reg || vis || !ins_plain()', 'mc_ran_reg || !ins_plain()'),
 ('insert cascade in another buffer', 'src/keys/mc.c', '		if (sp.dead || B != ob || !mc_n()', '		if (sp.dead || !mc_n()'),
 ('dead not reset', 'src/keys/mc.c', 'ins = vis = sp.dead = 0, tick0', 'ins = vis = 0, tick0'),
 ('dead never set', 'src/keys/mc.c', '|| !ins_plain()) { sp.dead = 1; return; }', '|| !ins_plain()) { return; }'),
 ('CTRL-C not made Esc', 'src/keys/mc.c', '		ck[nck - 1] = KEY_ESC;\n', ''),
 ('Replace mode in spans', 'src/keys/edit.c', 'change_count <= 1 && !replacing(); }', 'change_count <= 1; }'),
 ('counted insert in spans', 'src/keys/edit.c', 'return count_s <= 1 && change_count', 'return change_count'),
 ('cut on a beep even if text changed', 'src/keys/mc.c', 'sp.first && b && B->tick == t) {', 'sp.first && b) {'),
 ('cut on a beep in later spans', 'src/keys/mc.c', 'if (span && sp.first && b && B', 'if (span && b && B'),
 ('span cursor to the cursor, not the caret mark', 'src/keys/mc.c', 'move(i, span ? pos_byte((Pos){ (long)c.line, (long)c.col, 0 }) : pos_byte(cur()));', 'move(i, pos_byte(cur()));'),
 ('rebase after entry dropped', 'src/keys/mc.c', '		sp.first = 0;\n		rebase();\n		return;', '		sp.first = 0;\n		return;'),
 ('overlap synced in a span', 'src/keys/mc.c', '	if (!span) sync(pos_byte(cur()));', '	sync(pos_byte(cur()));'),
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
