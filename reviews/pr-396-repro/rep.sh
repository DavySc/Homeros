#!/bin/bash
# rep.sh TREE N OUT: plant the Lean goals plant, build, run test_lsp N times, restore
export PATH=/usr/bin:/bin:/root/tools-env/bin:$PATH; export XDG_STATE_HOME=$1/build/state
cd "$1" || exit 1
make -s san-objs > /dev/null 2>&1
cp -p src/lsp/lsp.c /tmp/rep.bak.$$
python3 -I - <<'PY' || exit 1
s=open('src/lsp/lsp.c').read(); o='\tif (fresh) { G.all.t.n = 0; commit(); }'
assert s.count(o)==1; open('src/lsp/lsp.c','w').write(s.replace(o,'\tif (fresh) G.all.t.n = 0;'))
PY
make -s san-objs > /tmp/rep.build.$$ 2>&1 || { echo "BUILD FAILED" >> $3; exit 1; }
cmd=$(make -n test TESTS=lsp 2>/dev/null | grep "^for t in lsp;")
for i in $(seq $2); do if timeout 900 bash -c "$cmd" > $3.run$i 2>&1; then echo "NOT CAUGHT" >> $3; else echo "caught: $(grep -m1 -i 'fail\|CHECK' $3.run$i | cut -c1-200)" >> $3; fi; done
cp -p /tmp/rep.bak.$$ src/lsp/lsp.c; touch src/lsp/lsp.c; echo END >> $3
