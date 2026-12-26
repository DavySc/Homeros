#!/bin/bash
cd /home/claude/exp
export PATH=/home/claude/Homeros/tools-env/bin:/usr/bin:/bin:/nix/var/nix/profiles/default/bin:$PATH
while pgrep -f /home/claude/rv/orphans.sh >/dev/null; do sleep 5; done
D=/home/claude/rv/debug-plants3.log
git checkout -q -- src/debug/check && rm -f tests/test_lsp_locs_pl.c && git checkout -q --detach pr318c || { echo "checkout failed" > $D; exit 1; }
python3 /home/claude/rv/patch.py > $D 2>&1 || exit 1
python3 - >> $D 2>&1 <<'PY'
def sub(p,a,b):
    s=open(p).read(); assert s.count(a)==1,(p,a); open(p,'w').write(s.replace(a,b))
sub('src/debug/check/oracle_trace.py',"stderr=subprocess.DEVNULL, timeout=120)","stderr=subprocess.DEVNULL, timeout=float(os.environ.get('PLANT_TIMEOUT', 120)))")
sub('tests/test_lsp_locs_pl.c','if (getenv("EXIT0")) exit(0);','if (getenv("EXIT0")) exit(0); if (getenv("EXITN")) exit(atoi(getenv("EXITN")));')
print('switches 3')
PY
echo "== head $(git rev-parse --short HEAD)" >> $D
bash /home/claude/rv/orphans.sh > /home/claude/rv/orphans-36c059ea.log 2>&1
drun() { local s=$(date +%s); env "$@" bash src/debug/check.sh > /tmp/dd.out 2>&1; echo "$* rc=$? $(( $(date +%s) - s )) s: $(grep -E 'FAIL|planted|x64:|traces:|no end|Timeout' /tmp/dd.out | tail -3 | cut -c1-160 | tr '\n' ';') left: $(pgrep -fc 'oracle_|debug-check/')" >> $D; }
drun STEP=x64
drun STEP=x64 PLANT_X64=sql_jmc.exe
drun STEP=engine
drun STEP=engine
drun STEP=engine PLANT_TRACE=zoo_o2.over.txt
drun STEP=engine PLANT_TIMEOUT=0.3
drun STEP=oracle
echo done >> $D
L=/home/claude/rv/lsp_locs-plants3.log
make -s test TESTS="lsp_locs_pl" > /home/claude/rv/lsp-build.log 2>&1; echo "built rc=$?" > $L
run() { local s=$(date +%s); "$@" > /tmp/ll.out 2>&1; echo "rc=$? $(( $(date +%s) - s )) s: $(grep -E 'differ|CHECK|ERROR' /tmp/ll.out | head -3 | cut -c1-200)" >> $L; }
echo "no plant:" >> $L; run ./build/san/test_lsp_locs_pl
echo "line 8 spoiled:" >> $L; PLANT=8 run ./build/san/test_lsp_locs_pl
for n in 124 127 66 72 0; do echo "a part exits $n at line 8:" >> $L; PLANT=8 EXITN=$n run ./build/san/test_lsp_locs_pl; done
echo "no case is keyed:" >> $L; NOKEYED=1 run ./build/san/test_lsp_locs_pl
echo done >> $L
