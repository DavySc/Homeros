#!/bin/bash
. /tmp/rv/env.sh; cd /tmp/lane3; L=/tmp/lanestate.lane3
NS="nsenter -t $(docker inspect -f '{{.State.Pid}}' pg3) -n"
cp -p src/sql/sql.c $L/sql.bak
python3 -I - <<'PY'
p='src/sql/sql.c'; s=open(p,encoding='utf-8',errors='surrogateescape').read(); o="if (db_state(&s->db) != DB_BUSY || db_cancel(&s->db)) drop(s);"; assert s.count(o)==1
open(p,'w',encoding='utf-8',errors='surrogateescape').write(s.replace(o,"if (db_state(&s->db) != DB_BUSY || (key == KEY_BREAK && db_cancel(&s->db))) drop(s);"))
PY
rm -rf build/state $L/home/.local $L/tmp/*
HOME=$L/home TMPDIR=$L/tmp TEMP=$L/tmp $NS make -s test > /tmp/rv/m5-test.log 2>&1; echo "make test rc=$?" > /tmp/rv/m5all.out
HOME=$L/home TMPDIR=$L/tmp TEMP=$L/tmp $NS make -s flows > /tmp/rv/m5-flows.log 2>&1; echo "make flows rc=$?" >> /tmp/rv/m5all.out
cp -p $L/sql.bak src/sql/sql.c; touch src/sql/sql.c; make -s san-objs
echo END >> /tmp/rv/m5all.out
