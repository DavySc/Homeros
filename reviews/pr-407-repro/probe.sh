#!/bin/bash
. /tmp/rv/env.sh; cd /tmp/lane1; L=/tmp/lanestate.lane1
python3 -I - <<'PY'
s=open('tests/test_sql_editor.c').read()
o='\tWAIT(strstr(results(), "cancelled"));\n'
assert s.count(o)==1
n='\tlong long t0 = loop_now();\n'+o+'\tfprintf(stderr, "PROBE waited %lld ms, status [%s], tail [%s]\\n", (loop_now() - t0) / 1000000, e.wins->next->buf->status, results() + (strlen(res) > 300 ? strlen(res) - 300 : 0)); exit(0);\n'
open('tests/test_sql_editor_probe.c','w').write(s.replace(o,n))
PY
bt() { bash -c "$(sed "s/^for t in sql_editor;/for t in sql_editor_probe;/; s/; \.\/build\/san\/test_\$t .*$/; done/" /tmp/rv/cmd.txt)"; }
run() { rm -rf build/state $L/home/.local $L/tmp/*; HOME=$L/home TMPDIR=$L/tmp TEMP=$L/tmp ./build/san/test_sql_editor_probe 2>&1 | grep -a -A12 PROBE; }
bt; echo "== unplanted"; run; run
cp -p src/sql/tds.c $L/tds.bak
python3 -I - <<'PY'
p='src/sql/tds.c'; s=open(p).read(); o="\tif (t->state != TDS_BUSY) return 0;\n\tstatic const char h[8]"; assert s.count(o)==1
open(p,'w').write(s.replace(o,"\tif (1) return 0;\n\tstatic const char h[8]"))
PY
make -s san-objs; bt; echo "== planted"; run; run
cp -p $L/tds.bak src/sql/tds.c; touch src/sql/tds.c; make -s san-objs; rm tests/test_sql_editor_probe.c
echo END
