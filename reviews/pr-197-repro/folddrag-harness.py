#!/usr/bin/env python3
"""Review of PR 197, fifth pass: makes tests/test_zz_folddrag.c, the replay
harness for folddrag.py's records, from tests/test_core_fold.c (tokens "s"
and ESC, a V line with the Visual start, rows counted without A lines; the
hand-made cases left out).
usage: folddrag-harness.py REPO; then make test TESTS=zz_folddrag (builds
it; its run without a file fails, that is expected), then
build/san/test_zz_folddrag OUT -v"""
import sys
repo = sys.argv[1]
s = open(repo + '/tests/test_core_fold.c').read()
def rep(a, b):
    global s
    assert s.count(a) == 1, a
    s = s.replace(a, b)
a = '\telse if (sscanf(t, "m %d %d %d"'
rep(a, '\telse if (!strcmp(t, "s")) { CHECK(!core_split(e, 0, 0)); for (Win *x = e->wins; x; x = x->next) if (x->y) e->win = x; return; }\n' + a)
a = "\t\t} else if (line[0] == 'R') {"
rep(a, """\t\t} else if (line[0] == 'V') {
\t\t\tchar m; long vl, vc;
\t\t\tCHECK(sscanf(line, "V %c %ld %ld", &m, &vl, &vc) == 3);
\t\t\tchar hm = !VIsual_active ? 'n' : VIsual_mode == 'V' ? 'V' : 'v';
\t\t\tif (hm != m || (m != 'n' && (VIsual.lnum != vl || (m == 'v' && VIsual.col != vc))))
\t\t\t\tif (!differ++ || verbose) fprintf(stderr, "case %d after %s: Visual %c %ld,%ld, nvim %c %ld,%ld\\n", ncase, tok, hm, (long)VIsual.lnum, (long)VIsual.col, m, vl, vc);
""" + a)
a = '\t\t\t\tfprintf(stderr, "case %d after %s row %d:\\n  nvim [%s]\\n  core [%s]\\n", ncase, tok, r, want, got);\n'
rep(a, a + '\t\t\tr++;\n')
for f in ['\twiring(file);\n', '\tfraction(file);\n', '\tmouse_drags(file);\n', '\tfiletypes(dir);\n', '\tedits(dir);\n']: rep(f, '')
a = '\tFILE *f = fopen(path, "r");'
rep(a, '\t(void)wiring, (void)fraction, (void)mouse_drags, (void)filetypes, (void)edits;\n' + a)
open(repo + '/tests/test_zz_folddrag.c', 'w').write(s)
