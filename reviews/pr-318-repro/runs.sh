#!/bin/bash
cd /home/claude/exp
export PATH=/home/claude/Homeros/tools-env/bin:/usr/bin:/bin:/nix/var/nix/profiles/default/bin:$PATH
D=/home/claude/rv/debug-plants.log
drun() { local s=$(date +%s); env "$@" bash src/debug/check.sh > /tmp/dd.out 2>&1; echo "$* rc=$? $(( $(date +%s) - s )) s: $(grep -E 'FAIL|planted|agree|x64:|traces:|differ|Timeout' /tmp/dd.out | tail -4 | cut -c1-200 | tr '\n' ';')" >> $D; }
echo "== old head 9974d7f0, engine step, nothing planted" > $D
for i in 1 2 3; do drun STEP=engine; done
# to the new head
git checkout -q -- src/debug/check && git checkout -q --detach pr318b || { echo "checkout failed" >> $D; exit 1; }
python3 /home/claude/rv/patch.py >> $D 2>&1 || exit 1
echo "== new head $(git rev-parse --short HEAD)" >> $D
for i in 1 2 3 4 5; do drun STEP=engine; done
drun STEP=engine PLANT_TRACE=zoo_o2.over.txt
drun STEP=engine PLANT_TRACE=blocks.back.txt
drun STEP=engine PLANT_TRACE=long.mix2.txt
drun STEP=oracle
drun STEP=oracle PLANT_RDI=sql_o2.rdi
drun STEP=oracle PLANT_RDI=blocks_o2.rdi
drun STEP=oracle PLANT_MSF=mine_jmc.pdb
drun STEP=oracle PLANT_CONV=sql_o2.pdb
drun STEP=x64
drun STEP=x64 PLANT_X64=sql_jmc.exe
drun STEP=x64 PLANT_X64=threads_o2.exe
echo done >> $D
L=/home/claude/rv/lsp_locs-plants2.log
make -s test TESTS="lsp_locs_pl" > /home/claude/rv/lsp-build.log 2>&1; echo "built rc=$?" > $L
run() { local s=$(date +%s); "$@" > /tmp/ll.out 2>&1; echo "rc=$? $(( $(date +%s) - s )) s: $(grep -E 'differ|CHECK|test_lsp_locs:|ERROR' /tmp/ll.out | head -5 | cut -c1-330)" >> $L; }
for i in 1 2 3 4 5; do echo "new, no plant, run $i:" >> $L; run ./build/san/test_lsp_locs_pl; done
for p in 0 8 16 616 915 1285 1283; do echo "new, line $p spoiled:" >> $L; PLANT=$p run ./build/san/test_lsp_locs_pl; done
echo "new, line 8 aborts:" >> $L; PLANT=8 ABORT=1 run ./build/san/test_lsp_locs_pl
echo "new, line 915 aborts:" >> $L; PLANT=915 ABORT=1 run ./build/san/test_lsp_locs_pl
echo "new, line 8 exits 0 early:" >> $L; PLANT=8 EXIT0=1 run ./build/san/test_lsp_locs_pl
echo "new, no case is keyed:" >> $L; NOKEYED=1 run ./build/san/test_lsp_locs_pl
echo "left running: $(pgrep -fc 'test_lsp_locs')" >> $L
K=/home/claude/rv/keys_ex-repeat.log; : > $K
for i in 1 2 3; do s=$(date +%s); ./build/san/test_keys_ex_pl > /tmp/kx.out 2>&1; echo "run $i rc=$? $(( $(date +%s) - s )) s: $(grep -E 'differ|CHECK|test_keys_ex:' /tmp/kx.out | head -2 | cut -c1-120)" >> $K; done
echo done >> $K
