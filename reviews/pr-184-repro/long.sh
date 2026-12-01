# the plant sample on the PR's Makefile, then make test (without the three tests that need SQL servers),
# conform, org-conform, dupes on the PR head in a fresh copy
S=$S
export PATH=/home/claude/Homeros/tools-env/bin:$PATH
cd $S/w3
t0=$(date +%s)
bash tools/planted.sh > $S/plants.log 2>&1
echo "plants rc=$? $(( $(date +%s) - t0 )) s" >> $S/plants.log
mkdir -p $S/w4 && cd /home/claude/Homeros && cp -r Makefile assets include ref src tests tools design $S/w4/
cd $S/w4
T=$(ls tests/test_*.c | sed 's|tests/test_||; s|\.c$||' | grep -v -x -e snip_sql -e sql -e sql_editor | tr '\n' ' ')
for step in "compilers" "test TESTS=\"$T\"" "conform" "org-conform" "dupes"; do
	t0=$(date +%s)
	eval make -s $step </dev/null > "$S/check-${step%% *}.log" 2>&1
	echo "make ${step%% *} rc=$? $(( $(date +%s) - t0 )) s"
done > $S/check.log 2>&1
