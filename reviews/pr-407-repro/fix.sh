#!/bin/bash
# the new test with one more term at the cancel's check: the run must not have reached its end
. /tmp/rv/env.sh; cd /tmp/lane1; L=/tmp/lanestate.lane1
python3 -I - <<'PY'
s=open('tests/test_sql_editor.c').read()
o='CHECK(!strstr(results(), "late") && strstr(results(), "Query was cancelled by user.\\n") && sql_key(&e, KEY_CTRL_C) == 0);'
assert s.count(o)==1
open('tests/test_sql_editor_fix.c','w').write(s.replace(o, o[:-2] + ' && !strstr(e.wins->next->buf->status, "3000000 rows"));'))
PY
bt() { bash -c "$(sed "s/^for t in sql_editor;/for t in $1;/; s/; \.\/build\/san\/test_\$t .*$/; done/" /tmp/rv/cmd.txt)"; }
run() { for i in $(seq $2); do rm -rf build/state $L/home/.local $L/tmp/*; s=$(date +%s); HOME=$L/home TMPDIR=$L/tmp TEMP=$L/tmp ./build/san/test_$1 >$L/fix.$i 2>&1; echo "$3 test_$1 run $i rc=$? $(( $(date +%s) - s ))s $(grep -a -m1 'CHECK(' $L/fix.$i | cut -c1-60)"; done; }
bt sql_editor_fix; run sql_editor_fix 2 unplanted
pids=; for i in $(seq 12); do (while :; do :; done) & pids="$pids $!"; done
run sql_editor_fix 4 unplanted-load; kill $pids
cp -p src/sql/sql.c $L/sql.bak
python3 -I - <<'PY'
p='src/sql/sql.c'; s=open(p,encoding='utf-8',errors='surrogateescape').read(); o="if (db_state(&s->db) != DB_BUSY || db_cancel(&s->db)) drop(s);"; assert s.count(o)==1
open(p,'w',encoding='utf-8',errors='surrogateescape').write(s.replace(o,"if (db_state(&s->db) != DB_BUSY || (key == KEY_BREAK && db_cancel(&s->db))) drop(s);"))
PY
make -s san-objs; bt sql_editor_fix; bt sql_editor; run sql_editor_fix 2 planted; run sql_editor 2 planted
cp -p $L/sql.bak src/sql/sql.c; touch src/sql/sql.c; make -s san-objs; bt sql_editor
echo END
