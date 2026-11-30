#!/usr/bin/env bash
# The review of PR 191 on Windows itself: runs EXE N times, J at a time,
# and counts the runs that do not end with the test's summary line.
# probe.sh EXE N J
exe=$1 n=$2 j=$3 d=$(mktemp -d)
one() { "$exe" > "$d/$1.out" 2>&1; echo $? > "$d/$1.rc"; }
t0=$(date +%s)
for ((i = 0; i < n; i += j)); do
	for ((k = i; k < i + j && k < n; k++)); do one $k & done
	wait
done
bad=0
for ((i = 0; i < n; i++)); do
	if [ "$(cat $d/$i.rc)" != 0 ] || ! tail -n 1 $d/$i.out | grep -q '^test_sql_wake:'; then
		bad=$((bad + 1)); echo "run $i (status $(cat $d/$i.rc)): $(tr '\n' '|' < $d/$i.out)"
	fi
done
echo "PROBE $(basename $exe) $j at a time: $bad of $n runs failed, $(( $(date +%s) - t0 )) s"
