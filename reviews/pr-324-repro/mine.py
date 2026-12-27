#!/usr/bin/env python3
# My own planted bugs for PR 324: each applied to the worktree, the conform driver rebuilt, the recorded traces replayed
# (what `make test TESTS=` checks of the keys and the core), then reverted.   usage: mine.py WORKTREE [check] [names...]
import subprocess, sys, os
W = sys.argv[1]
M = [
 ('K1 a change 80 columns left of the last one is no new entry', 'src/core/core.c', 'z->col + 79 < m.col || m.col + 79 < z->col', 'z->col + 79 < m.col'),
 ('K2 79 columns off is already a new entry', 'src/core/core.c', 'z->col + 79 < m.col || m.col + 79 < z->col', 'z->col + 78 < m.col || m.col + 78 < z->col'),
 ('K3 the window stays where it was in the change list', 'src/core/core.c', '\te->win->changeidx = b->nchange;\n', ''),
 ('K4 a join leaves `. on the kept line', 'src/core/core.c', '\t\tif (join) change_mark(e, b, (Mark){ L + 1, 0, 1 });\n', ''),
 ('K5 a join marks where the edit began, not where the kept line ended', 'src/core/core.c', "c + (join && nins ? (size_t)((char *)memchr(del, '\\n', ndel) - del) : 0)", 'c'),
 ('K6 a full list does not move the other window back', 'src/core/core.c', ' - (full && w->changeidx);', ';'),
 ('N1 g; past the newest entry goes to it again without E663', 'src/keys/normal.c', 'if (!B->nchange || to == w->changeidx) {', 'if (!B->nchange || (to == w->changeidx && n < 0)) {'),
 ('N2 gi keeps a column past the line end', 'src/keys/normal.c', 'W->col = (long)m.col < ml_len((long)W->line) ? m.col : (size_t)ml_len((long)W->line);', 'W->col = m.col;'),
 ('N4 Home after A CTRL-O keeps the end-of-line flag', 'src/keys/normal.c', 'case KEY_HOME: cap->count0 = 1, ins_at_eol = 0;', 'case KEY_HOME: cap->count0 = 1;'),
 ('N6 ZZ runs after an operator and in Visual mode', 'src/keys/normal.c', "else if (!checkclearopq(cap->oap)) stuff_str", 'else if (clearop(cap->oap), 1) stuff_str'),
 ('N7 . after c2gn forgets the count', 'src/keys/normal.c', 'prep_redo(oap->regname, cap->count0, get_op_char(oap->op_type), get_extra_op_char(oap->op_type), 0, \'g\', cap->nchar);', 'prep_redo(oap->regname, 0, get_op_char(oap->op_type), get_extra_op_char(oap->op_type), 0, \'g\', cap->nchar);'),
 ('N8 Page Down pages up', 'src/keys/normal.c', 'cap->cmdchar == 6 || cap->cmdchar == KEY_PGDN ? 1 : -1', 'cap->cmdchar == 6 ? 1 : -1'),
 ('N9 Z then another key runs :x', 'src/keys/normal.c', "case 'Z': if (cap->nchar != 'Z') clearopbeep(cap->oap); else if", "case 'Z': if (0) clearopbeep(cap->oap); else if"),
 ('S1 gN treats every pattern as non-empty', 'src/keys/search.c', 'int empty = eq(top, match_other);', 'int empty = 0;'),
 ('S2 the count also goes to the first search', 'src/keys/search.c', 'i ? count : 1, dir == BACKWARD', 'count, dir == BACKWARD'),
 ('S3 gn in Visual mode does not step off the cursor', 'src/keys/search.c', '\tif (VIsual_active) { if (fwd) incl(&pos); else decl(&pos); }\n', ''),
 ('S4 gn before the selection start leaves the cursor at the match end', 'src/keys/search.c', '\t} else if (fwd && VIsual_active && lt(match_other, VIsual)) setcur(pos);\n', '\t}\n'),
 ('S5 gn keeps V or CTRL-V mode', 'src/keys/search.c', "\tVIsual_mode = 'v';\n\treturn 1;", '\treturn 1;'),
 ('S6 gN that finds nothing before starts over at the top', 'src/keys/search.c', 'pos = fwd ? (Pos){ -1, 0, 0 } : (Pos){ nlines() - 1, ml_len(nlines() - 1), 0 };', 'pos = (Pos){ -1, 0, 0 };'),
 ('S7 the first search wraps', 'src/keys/search.c', 'dir == BACKWARD && !empty, i ? &w : NULL', 'dir == BACKWARD && !empty, &w'),
 ('O2 ]p indents empty lines', 'src/keys/ops.c', "if (len && (*s != '#' || fmt_kind() != 4)) {", "if ((*s != '#' || fmt_kind() != 4)) {"),
 ('O3 ]p forgets the bytes the last line lost', 'src/keys/ops.c', '\t\tlost = len - ml_len(l);\n', ''),
 ('O5 ]p indents a charwise put from its first line', 'src/keys/ops.c', 'lnum + 1 - y_size + (y_type == MCHAR), lnum + 1, orig, &diff)', 'lnum + 1 - y_size, lnum + 1, orig, &diff)'),
 ('O6 End recorded as another key', 'src/keys/ops.c', "{ KEY_END, '@', '7' }", "{ KEY_END, '@', '8' }"),
 ('O8 CTRL-A marks the number, not column 0', 'src/keys/ops.c', 'if (do_addsub(oap->op_type, &pos, 0, amount, 0)) changed(pos.lnum, 0);', 'if (do_addsub(oap->op_type, &pos, 0, amount, 0)) changed(pos.lnum, pos.col);'),
 ('O9 a block delete leaves no change mark', 'src/keys/ops.c', '\t\tcheck_cursor_col();\n\t\tchanged((long)W->line, (long)W->col);', '\t\tcheck_cursor_col();\n\t\tcore_changing = 0;'),
 ('O10 a block put leaves no change mark', 'src/keys/ops.c', '\t\tchanged(lnum, 0);\n\t\tb_op_start = cur();', '\t\tcore_changing = 0;\n\t\tb_op_start = cur();'),
 ('O11 Visual r marks column 0', 'src/keys/ops.c', 'changed(oap->start.lnum, oap->start.col);\n\tb_op_start = oap->start;\n\tb_op_end = oap->end;\n\treturn 1;', 'changed(oap->start.lnum, 0);\n\tb_op_start = oap->start;\n\tb_op_end = oap->end;\n\treturn 1;'),
 ('O12 a shift marks its last line', 'src/keys/ops.c', '\tchanged(oap->start.lnum, 0);\n\tfold_open_cursor();', '\tchanged(oap->end.lnum, 0);\n\tfold_open_cursor();'),
 ('O13 the case operators hold the change list and never let go', 'src/keys/ops.c', "\tcore_changing = 0;\n\tif (did) changed(oap->start.lnum, oap->motion_type == MBLOCK ? 0 : oap->start.col);", "\tif (did) changed(oap->start.lnum, oap->motion_type == MBLOCK ? 0 : oap->start.col);"),
 ('O14 a linewise put marks the cursor line', 'src/keys/ops.c', '\t\t\tchanged(b_op_start.lnum, b_op_start.col);\n', '\t\t\tchanged((long)W->line, 0);\n'),
 ('E1 typed text marks only its first character', 'src/keys/edit.c', '\tif (batch_len > 1) changed((long)W->line, (long)W->col - batch_len);\n', ''),
 ('E2 a line break in Insert mode leaves `. on the new line', 'src/keys/edit.c', '\t\t\tif (rest != len || insert || trunc) changed(l, insert ? c : rest);   /* the line cut short */\n', ''),
 ('E3 Home and End in Insert mode keep the wanted column', 'src/keys/edit.c', '\t\tW->want = c == KEY_HOME ? 0 : WANT_EOL;\n', ''),
 ('E4 Home and End in Insert mode do not end the insert', 'src/keys/edit.c', '\t\tW->want = c == KEY_HOME ? 0 : WANT_EOL;\n\t\tstart_arrow(t);', '\t\tW->want = c == KEY_HOME ? 0 : WANT_EOL;\n\t\t(void)t;'),
 ('E5 Page keys in Insert mode do not end the insert', 'src/keys/edit.c', 'else coladvance((long)W->want), start_arrow(t);', 'else coladvance((long)W->want), (void)t;'),
 ('E7 End in Insert mode stops on the last character', 'src/keys/edit.c', 'coladvance(c == KEY_HOME ? 0 : MAXCOL);\n\t\tW->want', 'coladvance(c == KEY_HOME ? 0 : MAXCOL - 1);\n\t\tW->want'),
 ('B1 set_indent never says it changed', 'src/keys/buf.c', '\treturn r ? r : 1;', '\treturn r;'),
]
check = 'check' in sys.argv[2:]
only = [a for a in sys.argv[2:] if a != 'check']
env = dict(os.environ, PATH='/usr/bin:/bin:/home/claude/tools-env/bin:' + os.environ['PATH'])
for name, f, old, new in M:
    if only and name.split()[0] not in only: continue
    p = os.path.join(W, f); s = open(p).read()
    if s.count(old) != 1: print('DOES NOT APPLY (%d)' % s.count(old), name); continue
    if check: continue
    open(p, 'w').write(s.replace(old, new))
    try:
        b = subprocess.run('make -s -j4 build/san/conform_drv', shell=True, cwd=W, env=env, capture_output=True, text=True)
        if b.returncode: print(name, '| BUILD FAILED', (b.stdout + b.stderr)[-300:]); continue
        r = subprocess.run('python3 tools/conform.py build/san/conform_drv --replay tests/conform-recorded.json', shell=True, cwd=W, env=env, capture_output=True, text=True)
        print('%s | %s | recorded: %s' % ('caught    ' if r.returncode else 'NOT CAUGHT', name, r.stdout.strip().split('\n')[-1]), flush=True)
    finally:
        open(p, 'w').write(s)
