#!/usr/bin/env bash
# A check never seen to fail proves nothing (CLAUDE.md).  For each check this
# plants one bug in a scratch copy of the repo and runs that check, which must
# fail.  Prints one line per plant; exits 1 if any check passed with its bug.
#
# The plants are the lines of tests/plants/*.txt, one file per package
# (# starts a comment).  A plant is: name ~ make target (with arguments) ~
# shell command run first in the copy ~ file ~ text ~ replacement (¶ for a
# newline).  SHARD=k/n runs only every n-th plant from the k-th (k from 0),
# so CI can spread them over n runners.
#
# The tree without a plant is compiled once, and each plant starts from a copy
# of that: make rebuilds what includes the planted file (-MMD), where every
# plant once compiled all of it from nothing.  The copy keeps the old times
# and the plant goes in after it: that is what makes its file the newer one.
# An object left stale would hide its plant, which reads NOT CAUGHT.  Only
# objects whose rules name all they are made of go in; a plant in a rule
# itself (Makefile, build.mk, *.nix) starts from nothing, as nothing depends
# on those.
cd /home/claude/pr351
export PATH=$PATH:/home/claude/pr351/tools-env/bin
PLANTS=$1; OUT=$2
shard=${SHARD:-0/1}
# a shard that selects no plant would pass having checked nothing
[[ $shard =~ ^([0-9]+)/([1-9][0-9]*)$ ]] && (( BASH_REMATCH[1] < BASH_REMATCH[2] )) || { echo "SHARD=$shard is not k/n with k < n"; exit 1; }
tree() { mkdir -p "$1" && cp -r Makefile README.md nixpkgs.nix assets include ref src tests tools design "$1"/; }
base=/tmp/rv/base
if [ ! -e $base.ok ]; then rm -rf $base; tree "$base"; fi
[ -e $base.ok ] || (cd "$base" && make -s san-objs) </dev/null >"$base.log" 2>&1 && touch $base.ok || { tail -20 "$base.log"; echo "the tree without a plant does not build"; exit 1; }
rc=0
while IFS='~' read -r name target prep file old new; do
	[ -z "$name" ] && continue
	grep -qF -- "  $name   (make" "$OUT" 2>/dev/null && continue
	tmp=$(mktemp -d)
	case $file in Makefile|*.mk|*.nix) tree "$tmp";; *) cp -a "$base"/. "$tmp"/;; esac   # -a: make compares times
	if ! python3 - "$tmp/$file" "$old" "$new" <<'PY'
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r' % old)
open(p, 'w').write(s.replace(old, new))
PY
	then echo "BROKEN PLANT  $name   (make" >> "$OUT"; rc=1; rm -rf "$tmp"; continue; fi
	# make -s: an echoed recipe line that names FAIL or error is not a catch
	(cd "$tmp" && eval "$prep" && eval timeout 1800 make -s $target) </dev/null >"$tmp.log" 2>&1
	st=$?
	if [ $st = 0 ]; then echo >> "$OUT" "NOT CAUGHT    $name   (make $target passed)"; rc=1
	# one plant that made a test loop took its shard's 4 hours twice (train 76)
	elif [ $st = 124 ]; then echo >> "$OUT" "HANGS         $name   (make $target ran 30 minutes)"; rc=1
	else
		# a check that fails for another reason (a missing tool, a make error)
		# has not caught the plant: require the failure the check reports
		# (a C compile or link error catches only for the compilers check:
		# elsewhere it means the plant broke the build; clang's and zig's
		# summary "N errors generated." too, measured on PR 94; and code piped
		# in, as stb is: a missing header read as 185 false catches)
		cc='^$'
		case $target in compilers*|wincc*) ;; *) cc='(\.[ch]|<stdin>):[0-9]+(:[0-9]+)?: (fatal )?(error|warning):|^cc1|undefined reference|ld returned|^[0-9]+ errors? generated\.$';; esac
		# "N differ" or "N of M ... differ" with N > 0, not "0 of 2000 differ"
		# "got error WRONG" is a model TLC could not run (no tlc, a parse error)
		# nix's "error:" (its cause indented below) and a full disk are the
		# machine's failure, not the check's (measured: 12 false catches with
		# the disk full; 146 of 149 in train 68b's shard 29, nixpkgs.nix missing)
		why=$(grep -P 'CHECK\(|(?<!of )\b[1-9][0-9]* differ|\b[1-9][0-9]* of [0-9]+ [^.;]*?differ|WRONG|error|ERROR|Proved goals|sorry|deadly signal|FAIL' "$tmp.log" | grep -v -E '^(gcc|clang|cc) |^make|No rule|got error|^ *error:|No space left' | grep -v -E "$cc" | head -1)
		if [ -n "$why" ]; then echo "caught        $name   (make $target): ${why:0:150}" >> "$OUT"
		else echo "FAILED OTHERWISE  $name   (make $target): $(tail -1 "$tmp.log" | cut -c1-200)" >> "$OUT"; rc=1; fi
	fi
	rm -rf "$tmp" "$tmp.log"
done < <(cat "$PLANTS" | grep -v -e "^#" -e "^$" | awk -v k="${shard%/*}" -v n="${shard#*/}" '(NR - 1) % n == k')
exit $rc
