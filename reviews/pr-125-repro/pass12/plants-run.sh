#!/usr/bin/env bash
# planted.sh's loop with build/ copied; args: tree, plant file, log; 3 at a time
tree=$1; list=$2; log=$3
export PATH=/home/claude/tools-env/bin:$PATH SQL_SA_PASSWORD=Homeros_Test1 SQL_PG_PASSWORD=Homeros_Test1
one() {
	IFS='~' read -r name target prep file old new <<< "$1"
	tmp=$(mktemp -d)
	(cd "$tree" && tar cf - --exclude=./build/win --exclude="./build/san/test_*" --exclude="./build/san/homeros*" --exclude=./build/debug-check --exclude=./.git .) | tar xf - -C "$tmp"
	if ! python3 /tmp/claude-0/-home-claude/71f8c832-470f-53f4-a5ad-a748990b287f/scratchpad/apply.py "$tmp/$file" "$old" "$new"
	then echo "BROKEN PLANT  $name"; rm -rf "$tmp"; return; fi
	if (cd "$tmp" && eval "$prep" && eval make -s $target) </dev/null >"$tmp.log" 2>&1
	then echo "NOT CAUGHT    $name"
	else why=$(grep -P 'CHECK\(|(?<!of )\b[1-9][0-9]* differ|\b[1-9][0-9]* of [0-9]+ [^.;]*?differ|FAIL' "$tmp.log" | grep -v -E '(\.[ch]|<stdin>):[0-9]+(:[0-9]+)?: (fatal )?(error|warning):' | head -1)
		if [ -n "$why" ]; then echo "caught        $name: ${why:0:120}"; else echo "FAILED OTHERWISE  $name: $(tail -1 "$tmp.log")"; fi
	fi
	rm -rf "$tmp" "$tmp.log"
}
export -f one; export tree
grep -v -e '^#' -e '^$' "$list" | tr '\n' '\0' | xargs -0 -P 3 -I{} bash -c 'one "$1"' _ {} > "$log" 2>&1
echo "plants: $(grep -c '^caught' "$log") caught of $(grep -vc -e '^#' -e '^$' "$list")"
grep -v '^caught' "$log" | head -20
