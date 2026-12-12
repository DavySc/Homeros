# plant-like runs: fresh copy as tools/planted.sh makes one, then make -s test TESTS=keys_map
S=$S
cd /home/claude/Homeros
export PATH=$PWD/tools-env/bin:$PATH
run() { # side
	tmp=$(mktemp -d -p $S)
	cp -r Makefile assets include ref src tests tools design "$tmp"/
	cp $S/Makefile.$1 "$tmp/Makefile"
	t0=$(date +%s.%N)
	(cd "$tmp" && make -s test TESTS=${T:-keys_map}) </dev/null >"$tmp.log" 2>&1; rc=$?
	t1=$(date +%s.%N)
	echo "$1 rc=$rc $(echo "$t1 - $t0" | bc)"
	rm -rf "$tmp"; [ $rc = 0 ] && rm -f "$tmp.log"
}
[ -n "$WARM" ] && run main
for i in 1 2 3 4 5; do run main; run pr; done
