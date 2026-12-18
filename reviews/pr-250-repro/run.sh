#!/usr/bin/env bash
# Reviewer's plant runner for PR 250: tools/planted.sh's judging, but in a
# kept copy of the built tree, and running only the plant's own test (or the
# recorded-trace replay for TESTS=) instead of the whole `make test`.
# usage: run.sh WORKDIR PLANTFILE(lines)  -> one line per plant
W=$1; SRC=/home/claude/pr250
cd "$W" || exit 1
while IFS='~' read -r name target prep file old new; do
	[ -z "$name" ] && continue
	cp "$SRC/$file" "$file"; [ -n "$prep" ] && git -C "$SRC" ls-files src tests | while read f; do cmp -s "$SRC/$f" "$f" || cp "$SRC/$f" "$f"; done
	if ! python3 -I - "$file" "$old" "$new" <<'PY'
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r' % old)
open(p, 'w').write(s.replace(old, new))
PY
	then echo "BROKEN PLANT  $name"; continue; fi
	[ -n "$prep" ] && eval "$prep"
	t=${target#test TESTS=}
	log=$W.log
	{
	make -s san-objs &&
	if [ -n "$t" ]; then make -n test TESTS="$t" | grep -m1 '^for t in' > $W.cmd; else make -n test TESTS=zzz | grep -A1 'conform_drv tests/conform_drv.c' > $W.cmd; fi &&
	timeout 900 bash -e $W.cmd
	} </dev/null >$log 2>&1
	rc=$?
	if [ $rc = 0 ]; then echo "NOT CAUGHT    $name"
	else
		cc='(\.[ch]|<stdin>):[0-9]+(:[0-9]+)?: (fatal )?(error|warning):|^cc1|undefined reference|ld returned|^[0-9]+ errors? generated\.$'
		why=$(grep -P 'CHECK\(|(?<!of )\b[1-9][0-9]* differ|\b[1-9][0-9]* of [0-9]+ [^.;]*?differ|WRONG|error|ERROR|Proved goals|sorry|deadly signal|FAIL' "$log" | grep -v -E '^(gcc|clang|cc) |^make|No rule|got error|^error: |No space left' | grep -v -E "$cc" | head -1)
		if [ -n "$why" ]; then echo "caught        $name: ${why:0:110}"; else echo "FAILED OTHERWISE  $name: $(tail -1 $log | cut -c1-200)"; fi
	fi
	cp "$SRC/$file" "$file"; [ -n "$prep" ] && git -C "$SRC" ls-files src tests | while read f; do cmp -s "$SRC/$f" "$f" || cp "$SRC/$f" "$f"; done
done < "$2"
