#!/bin/bash
. /tmp/rv/env.sh; cd /tmp/lane1
L=/tmp/lanestate.lane1
run() { for i in $(seq $2); do rm -rf build/state $L/home/.local $L/tmp/*; s=$(date +%s); HOME=$L/home TMPDIR=$L/tmp TEMP=$L/tmp ./build/san/test_sql_editor$1 >$L/m2$1.$i 2>&1; echo "$3 test$1 run $i rc=$? $(( $(date +%s) - s ))s $(grep -a -m1 'CHECK(' $L/m2$1.$i | cut -c1-60)"; done; }
build() { make -s san-objs && for t in sql_editor sql_editor_old; do bash -c "$(sed "s/^for t in sql_editor;/for t in $t;/; s/; \.\/build\/san\/test_\$t .*$/; done/" /tmp/rv/cmd.txt)"; done; }
cp -p src/sql/tds.c $L/tds.bak
python3 -I - <<'PY'
p='src/sql/tds.c'; s=open(p).read(); o="\tif (t->state != TDS_BUSY) return 0;\n\tstatic const char h[8]"; assert s.count(o)==1
open(p,'w').write(s.replace(o,"\tif (1) return 0;\n\tstatic const char h[8]"))
PY
build; run _old 3 planted; run "" 3 planted
cp -p $L/tds.bak src/sql/tds.c; touch src/sql/tds.c; build; run _old 3 control; run "" 1 control
echo END
