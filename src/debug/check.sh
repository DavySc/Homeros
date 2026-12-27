#!/usr/bin/env bash
# make win (WIN=debug): the Windows half of package 23, the engine on real
# programs, moved from the prototype's check.sh (branch
# claude/project-thread-l4spyq, never merged).  Under Wine here; on Windows
# itself (CI's windows job) with WINE=env WINCC=gcc.  STEP= runs one step:
#   oracle  the readers against llvm-pdbutil and RAD's own conversion of every recorded program
#   x64     the instruction decoder against llvm-objdump
#   win     process control and the unwinder under stress (windows: the same, the
#           plants only real Windows catches, knowledge base lesson L43)
#   engine  stepping against RAD's and Visual Studio's recordings; threads, breakpoints, exceptions
#   eval    names and expressions on a program that says what each is
#   editor  the editor's side (debug.c) with the real engine thread below the window (check/editor.c)
#   front   the console debugger (check/hdbg.c, the editor's side as text) through a scripted
#           session, and against Visual Studio's Locals window and returned values
# The recorded programs (500 MB with their PDBs and RAD's conversions) and
# their recordings stay on the prototype branch, pinned below, so a
# recording and the program it was made of cannot part: `data` fetches
# them once into DEBUG_DATA.  Exit 2 when a tool or the data is missing,
# which planted.sh does not count as a caught plant.
set -u
cd "$(dirname "$0")/../.."
PIN=dc0948f97e4a92e446455b9850962063284af55f
D=${DEBUG_DATA:-$HOME/.cache/homeros/debug-$PIN}
E=src/debug/engine C=src/debug/check
if [ "${1:-}" = data ] || [ ! -d "$D/rdi" ]; then
	[ -d "$D/rdi" ] && exit 0
	git rev-parse --git-dir >/dev/null 2>&1 || { echo "src/debug/check.sh: no recorded programs in $D, and no repository to fetch them from (run src/debug/check.sh data in one)"; exit 2; }
	mkdir -p "$D.part" && git fetch -q --depth=1 origin $PIN && git archive $PIN rdi traces traces-vs | tar -x -C "$D.part" && mv "$D.part" "$D" || { echo "src/debug/check.sh: cannot fetch $PIN"; exit 2; }
	[ "${1:-}" = data ] && exit 0
fi
for t in python3 clang lld-link llvm-objdump llvm-pdbutil ${WINE:-wine} ${WINCC:-x86_64-w64-mingw32-gcc}; do
	command -v $t >/dev/null || { echo "src/debug/check.sh: $t is not on PATH"; exit 2; }
done
export WINEDEBUG=-all WINEPREFIX=${WINEPREFIX:-$HOME/.cache/homeros/wine-debug}   # one for every copy planted.sh makes
[ "${WINE:-wine}" = env ] || [ -d "$WINEPREFIX" ] || { mkdir -p "${WINEPREFIX%/*}"; wine wineboot -i >/dev/null 2>&1; wineserver -w; }   # a prefix of its own, made once
# the readers: the engine files a program needs without a target (the
# others are linked where a step names them)
lib=$(ls $E/*.c | grep -v -E '/(engine|session|eval|view|ask|target|queue)\.c$')
win="$lib $E/engine.c $E/target.c"
CC="${WINCC:-x86_64-w64-mingw32-gcc} -std=c17 -O1 -g -Wall -Wextra -Werror"
FLAGS="-std=c17 -D_DEFAULT_SOURCE -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all"
step=${STEP:-all}
b=$PWD/build/debug-check/$step; rm -rf "$b"; mkdir -p "$b"   # one directory a step: two steps can run at once
on() { [ "$step" = all ] || [ "$step" = "$1" ]; }
fail() { echo "FAIL debug: $*"; exit 1; }
# a debugged program built here with clang for MSVC's ABI and lld-link: subject, options, out
msvc() {
	[ -f "$b/flt.obj" ] || { echo 'int _fltused;' > "$b/flt.c" && clang --target=x86_64-pc-windows-msvc -ffreestanding -c "$b/flt.c" -o "$b/flt.obj"; } || exit 2
	clang --target=x86_64-pc-windows-msvc -g -gcodeview $2 -funwind-tables -ffreestanding -mno-stack-arg-probe -c "$1" -o "$b/$3.obj" &&
	  lld-link -nologo -debug -nodefaultlib -entry:main -subsystem:console -dynamicbase:no -stack:1048576,1048576 "$b/$3.obj" "$b/flt.obj" -out:"$b/$3.exe" -pdb:"$b/$3.pdb" || exit 2
}
# the console debugger, for front and the steps after it
hdbg() { [ -f "$b/hdbg.exe" ] || $CC -static -pthread $lib $E/engine.c $E/session.c $E/eval.c $E/view.c $E/ask.c $E/target.c $E/queue.c $C/hdbg.c -o "$b/hdbg.exe" || exit 2; }
run() { (cd "$b" && timeout "$1" "${WINE:-wine}" "${@:2}" 2>/dev/null | tr -d '\r'); }   # on Windows git may give files CR LF ends
# each COMMAND...: COMMAND on every file named on stdin, one a processor; after one that fails no other starts, and none runs on when
# each returns (at a 255 xargs leaves them running once it has read all its input): under planted.sh they would slow the next plant's check
each() { rm -f "$b/failed"; xargs -d '\n' -P "$(nproc)" -n 1 sh -c '[ -e "$0" ] || "$@" || { touch "$0"; exit 1; }' "$b/failed" "$@"; }

if on oracle; then
	bash $C/make_pdbs.sh "$b/pdb" || exit 2
	printf '%s\n' rdiq msfq pdbq pdb2rdi | xargs -P "$(nproc)" -I{} gcc $FLAGS $lib $C/{}.c -o "$b/{}" || exit 2
	# two files llvm-pdbutil cannot read: a pointer to a later record is a pointer to no type, and type ids that do
	# not start at 0x1000 are no types (what is left is "none", the `int` of the locals and the file's two typedefs, names on no type)
	timeout 120 "$b/pdb2rdi" "$b/pdb/bad/later.pdb" "$b/odd.rdi" && [ "$(echo T 8 | timeout 60 "$b/rdiq" "$b/odd.rdi")" = "1001.0[0]:8 none" ] || fail "a pointer to a later record"
	timeout 120 "$b/pdb2rdi" "$b/pdb/bad/firstid.pdb" "$b/odd.rdi" && [ "$(printf 'N 19 T 1 T 2 T 3 T 4' | timeout 60 "$b/rdiq" "$b/odd.rdi" | tr '\n' ' ')" = "5 S32:4 2004 int:4 on S32:4 2004 Pair:0 2004 Op:0 " ] || fail "type ids that do not start at 0x1000"
	# what most plants break goes first, and the smallest files
	python3 -I $C/oracle_pdb.py "$b/pdbq" "$b"/pdb/*.pdb "$D"/rdi/*.pdb || fail "the PDB reader differs from llvm-pdbutil"
	{ python3 -I $C/oracle_conv.py "$b/pdb2rdi" "$b/rdiq" "$b"/pdb/*.pdb && ls -Sr "$D"/rdi/*.pdb | each python3 -I $C/oracle_conv.py "$b/pdb2rdi" "$b/rdiq"; } || fail "the converter differs from llvm-pdbutil"
	ls -Sr "$D"/rdi/*.rdi | each python3 -I $C/oracle_rdi.py "$b/rdiq" || fail "the reader differs from RAD's dump"
	ls -Sr "$b"/pdb/*.pdb "$D"/rdi/*.pdb | each bash $C/oracle_msf.sh "$b/msfq" || fail "the container reader differs from llvm-pdbutil"
fi
if on x64; then
	gcc $FLAGS $E/x64.c $C/x64q.c -o "$b/x64q" || exit 2
	{ echo sweep; echo random:1:100; ls -Sr "$D"/rdi/*.exe; } | each python3 -I $C/oracle_x64.py "$b/x64q" || fail "the instruction decoder differs from llvm-objdump"
fi
if on win || on windows; then
	$CC $C/spin.c -o "$b/spin.exe" && $CC $E/target.c $C/stress_target.c -o "$b/stress_target.exe" -ldbghelp &&
	  $CC $E/target.c $E/unwind.c $E/dwarf.c $C/stress_unwind.c -o "$b/stress_unwind.exe" -ldbghelp || exit 2
	for mode in "" attach; do
		run 600 ./stress_target.exe spin.exe "${STRESS_ROUNDS:-2000}" "${SEED:-1}" $mode | grep "^stress_target" | tee "$b/stress.out"
		grep -q "rounds:" "$b/stress.out" || fail "process control under stress${mode:+, attached}"
	done
	# the unwinder against the system's stack walker, single-stepping three recorded programs: in the loader, from the entry point, from main
	for p in steps deep frames_o2; do
		cp "$D/rdi/$p.exe" "$D/rdi/$p.pdb" "$b/"
		run 900 ./stress_unwind.exe $p.exe "${UNWIND_STEPS:-2000}" "$(sed -n '1s/.* +0x\([0-9a-f]*\) .*/\1/p' "$D/traces/$p.over.txt")" | grep "^stress_unwind" | tee "$b/unwind.out"
		grep -q "frames agree" "$b/unwind.out" || fail "the unwinder differs from the system's on $p"
	done
fi
if on engine; then
	# the engine's stepping against RAD's recorded traces (oracle/rad-trace.ps1 on the pin): every step of each must end where RAD's did
	$CC $win $C/trace.c -o "$D/rdi/trace_$$.exe" || exit 2
	python3 -I $C/oracle_trace.py ./trace_$$.exe "$D/traces" "$D/rdi" $([ "${WINE:-wine}" = env ] || echo "${WINE:-wine}") 2>&1 | tail -n 12; t=${PIPESTATUS[0]}
	rm -f "$D/rdi/trace_$$.exe"; [ "$t" = 0 ] || fail "stepping differs from the recordings"
	# and where the traces do not reach: threads in the same code, breakpoints, exceptions
	# 5,000 stops, as the prototype ran on Windows (6 runs pass): in 300 the third thread once never came to the
	# breakpoint on the Windows runner (hypothesis: it got no time slice while two others ran; a lost hit fails the count per thread instead)
	$CC $C/scene.c -o "$b/scene.exe" && $CC $win $C/stress_engine.c -o "$b/stress_engine.exe" || exit 2
	at=$(for s in caller shared handled go; do nm "$b/scene.exe" | sed -n "s/^\([0-9a-f]*\) [TtBbCcDd] $s\$/\1/p"; done)
	run 600 ./stress_engine.exe scene.exe "${ENGINE_ROUNDS:-5000}" $at | grep "^stress_engine" | tee "$b/engine.out"
	grep -q "as they should be" "$b/engine.out" || fail "the engine under stress"
fi
if on eval; then
	# names, where their variables are and expressions of them, on a program that says what each is itself: built here
	# with clang, plain and optimised (each with the number of texts the program shows, the least that must be right,
	# the least variables in a register, and the least rows of the tables of variables), and as MSVC built it on the recorder
	$CC $lib $E/engine.c $E/eval.c $E/ask.c $E/target.c $C/zoo_check.c -o "$b/zoo_check.exe" || exit 2
	for o in O0:400:400:0:5000:4 O2:400:250:15:3000:0; do
		msvc $C/subjects/zoo.c -${o%%:*} zoo-${o%%:*}
		for seed in 1 2 3; do   # of the rows opened and closed in the tables
			run 300 ./zoo_check.exe zoo-${o%%:*}.exe $(tr : ' ' <<<"${o#*:}") $seed | grep "^zoo_check" | tee "$b/zoo.out"
			grep -q "what the program says" "$b/zoo.out" || fail "the evaluator on zoo -${o%%:*}, seed $seed"
		done
	done
	# MSVC gives !x the size of a char and lets an unsigned bit field stay unsigned in arithmetic, where C makes both int:
	# the evaluator follows C. Optimised, it drops np, pp and made, and puts the variables of all blocks of a function into
	# one scope, each alive throughout: nothing says which x is meant where (the first is taken)
	msvc='!wide;!pointer;nest.bits.low > -1;nest.bits.low - 6;-nest.bits.low < 0'
	cp "$D"/rdi/zoo.exe "$D"/rdi/zoo.pdb "$D"/rdi/zoo_o2.exe "$D"/rdi/zoo_o2.pdb "$b/"
	for seed in 1 2 3; do
		run 300 ./zoo_check.exe zoo.exe 400 395 0 5000 4 $seed "" "$msvc" | grep "^zoo_check" | tee "$b/zoo.out"
		grep -q "what the program says" "$b/zoo.out" && grep -q "zoo_check: 16[0-9][0-9] parameters right" "$b/zoo.out" || fail "the evaluator on MSVC's zoo, seed $seed"
		run 300 ./zoo_check.exe zoo_o2.exe 400 342 15 3000 4 $seed "np pp made" "$msvc;x;x n" | grep "^zoo_check" | tee "$b/zoo.out"
		grep -q "what the program says" "$b/zoo.out" || fail "the evaluator on MSVC's optimised zoo, seed $seed"
	done
fi
if on editor; then
	# debug.c, its wake and the engine thread together, as a person drives them: built as the other checks that link the
	# editor below the window (tools/winpass.sh), on tour.c in a directory that also holds another Tour.c; on Windows
	# itself CI's winexe job builds it (EDITOR_EXE), as winlink needs zig and the grammars
	. tools/winpass.sh
	if [ -n "${EDITOR_EXE:-}" ]; then cp "$EDITOR_EXE" "$b/editor.exe"; else winlink "$b/editor.exe" $C/editor.c; fi || exit 2
	mkdir -p "$b/Other" && cp $C/subjects/tour.c "$b/Tour.c" && sed 's/twice/thrice/g' $C/subjects/tour.c > "$b/Other/Tour.c" &&
	  msvc "$b/Tour.c" -O0 tour && cp $C/subjects/tmpl.cpp "$b/Tmpl.cpp" && msvc "$b/Tmpl.cpp" -O0 tmpl &&
	  cp $C/subjects/loop.c "$b/Loop.c" && msvc "$b/Loop.c" -O0 loop
	(cd "$b" && pass 300 ./editor.exe "${WINE:-wine}") || fail "the editor's side with the engine thread"
fi
if on front; then
	# the whole of it as a person meets it: the console debugger taken through check/hdbg.txt on subjects/tour.c must
	# write check/hdbg.expect, but for the addresses, where the files are, and the frames outside the program
	hdbg; msvc $C/subjects/tour.c -O0 tour
	run 120 ./hdbg.exe tour.exe < $C/hdbg.txt | sed -E '/^ended with/!s/0x[0-9a-f]+/0x_/g; s/ [^ ]*[\\/]([^\\/ ]*:[0-9]+)$/ \1/; /#[0-9]/{/tour\.c:/!d}' > "$b/front.out"
	tr -d '\r' < $C/hdbg.expect | diff - "$b/front.out" | head -70; tr -d '\r' < $C/hdbg.expect | cmp -s - "$b/front.out" || fail "the console's session differs from check/hdbg.expect"
	(cd "$b" && ! timeout 120 "${WINE:-wine}" ./hdbg.exe nothing.exe < /dev/null >/dev/null 2>&1) || fail "a program that is not there starts"
	# a block with a variable of its own begins a scope inside the function: at its first instruction a parameter is in
	# the frame, not where the caller put it (MSVC's unoptimised build of subjects/recur.c)
	cp "$D"/rdi/recur.exe "$D"/rdi/recur.pdb "$b/"
	[ "$(printf 'c\nb recur.c:14\nb recur.c:10\nc\np n\nc\np n\nq\n' | run 120 ./hdbg.exe recur.exe | grep -c '^n = 0 ')" = 2 ] || fail "a parameter at a scope's first instruction"
	# what a function returned, after a step out of it: as Visual Studio says at each stop of its recordings
	# (traces-vs/*.outs.txt: from main, a breakpoint on each function named, then run and step out in turn): a number
	# where it is an int, something where it is of another type, nothing where the step ended elsewhere or the function
	# returns nothing, anything where Visual Studio gave its recorder no answer ("RET  =": now and then at one stop of a
	# recording, and where the program has ended)
	for f in "$D"/traces-vs/*.outs.txt; do
		p=$(basename "$f" .outs.txt) want=$(tr -d '\r' < "$f" | sed -n 's/.* RET False .*/none/p; s/.* RET True int=\(.*\)/\1/p; s/.* RET True .*/some/p; s/.* RET  =.*/any/p')
		case $p in mine*) continue;; esac   # its breakpoints lie in code without names
		[ -z "$want" ] && continue
		cp "$D/rdi/$p.exe" "$D/rdi/$p.pdb" "$b/"
		got=$( { printf 'c\nb main\nc\nb main\n'; tr -d '\r' < "$f" | sed -n 's/^BREAK /b /p'; for w in $want; do printf 'c\no\nl\np $ReturnValue\n'; done; } | run 120 ./hdbg.exe $p.exe | tee "$b/outs.txt" | sed -n 's/^\$ReturnValue = no such name.*/none/p; s/^\$ReturnValue = \(.*\)  (int)$/\1/p; s/^\$ReturnValue = .*/some/p')
		[ -z "$(paste -d' ' <(echo "$want") <(echo "$got") | awk '$1 != "any" && $1 != $2')" ] || fail "$p: what a step out says the function returned differs from Visual Studio"
		# and the variables at each of those stops, as its Locals window has them (the LOCALS lines: name, type, value):
		# the whole numbers, the characters (by number), true and false, and that one is optimised away. Rows of its own
		# making (the compiler's $S.., "f returned") are not variables of ours, nor is what it lists at a stop in no
		# function; now and then the recorder got an empty answer for one name or one function, and that row or stop is left out
		tr -d '\r' < "$f" | awk -F'\t' '/ RET /{n++; ok = !/^STEP outs  :/} /^LOCALS/ && ok{for (k = 2; k + 2 <= NF; k += 3) { v = $(k+2); if ($k ~ /[ $]/ || $k == "") continue; if (v ~ /^-?[0-9]+( .*)?$/) sub(/ .*/, "", v); else if (v ~ /^Variable is optimized away/) v = "away"; else if (v != "true" && v != "false") continue; print "#" n, $k, v }}' | sort > "$b/vs.loc"
		awk '/^\$ReturnValue = /{n++; split("", seen); next} /^[A-Za-z_][A-Za-z_0-9]* = /{if (seen[$1]++) next; v = $0; sub(/^[^=]*= /, "", v); sub(/  \(.*\)$/, "", v); if (v ~ /\(-?[0-9]+\)$/) { sub(/^.*\(/, "", v); sub(/\)$/, "", v) } else if (v ~ /no place here/) v = "away"; print "#" n + 1, $1, v}' "$b/outs.txt" | sort > "$b/our.loc"
		# at the first instruction of clang's unoptimised code a parameter has no place yet, and ours says so; Visual
		# Studio shows a number there, which is not always the parameter (traces-vs/recur_clang.outs.txt: 0 at the
		# second stop, where its own stops.txt says n=1)
		[ $p = recur_clang ] && sed -n 's/ n away$/ n /p' "$b/our.loc" | grep -v -F -f - "$b/vs.loc" > "$b/vs.loc2" && mv "$b/vs.loc2" "$b/vs.loc"
		[ -z "$(comm -23 "$b/vs.loc" "$b/our.loc")" ] || { comm -23 "$b/vs.loc" "$b/our.loc" | head -5; fail "$p: variables differ from Visual Studio's Locals window (stop, name, its value)"; }
	done
	# and after a step over: what each call of the line returned, in turn, and at its closing brace the function itself
	# ("f returned" among the LOCALS of traces-vs/*.overs.txt, sixty steps over from main; ours by Visual Studio's names
	# $ReturnValue1 on). A number where it shows a whole number, something where another value, and anything at a stop
	# where its recorder got no variables at all
	for f in "$D"/traces-vs/*.overs.txt; do
		p=$(basename "$f" .overs.txt) want=$(tr -d '\r' < "$f" | awk -F'\t' '/^LOCALS/{r = ""; for (k = 2; k + 2 <= NF; k += 3) if ($k ~ / returned$/) r = r " " ($(k+2) ~ /^-?[0-9]+$/ ? $(k+2) : "some"); print $2 == "" ? "any" : r == "" ? "-" : substr(r, 2)}')
		cp "$D/rdi/$p.exe" "$D/rdi/$p.pdb" "$b/"
		got=$( { printf 'c\nb main\nc\n'; for w in $(echo "$want" | tr ' ' _); do printf 'n\np $ReturnValue1\np $ReturnValue2\np $ReturnValue3\np $ReturnValue4\np $ReturnValue5\np $ReturnValue6\np $ReturnValue7\np $ReturnValue8\np $ReturnValue9\np 424242\n'; done; } | run 300 ./hdbg.exe $p.exe |
		  awk '/^\$ReturnValue[1-9] = /{ if ($0 ~ /no such name/) next; v = $0; sub(/^[^=]*= /, "", v); sub(/  \(.*\)$/, "", v); r = r " " (v ~ /^-?[0-9]+$/ ? v : "some") } /^424242 = /{ print r == "" ? "-" : substr(r, 2); r = "" }')
		[ -z "$(paste <(echo "$want") <(echo "$got") | awk -F'\t' '$1 != "any" && $1 != $2')" ] || { paste <(echo "$want") <(echo "$got") | awk -F'\t' '$1 != "any" && $1 != $2' | head -3; fail "$p: what a step over says the line's calls returned differs from Visual Studio"; }
	done
	# a struct that fits no register comes back as its address: Visual Studio shows only "{...}" for it; subjects/frames.c says what shift(t, 2) is ({1, 2, 3} two more)
	cp "$D"/rdi/frames.exe "$D"/rdi/frames.pdb "$b/"
	printf 'c\nb shift\nc\no\np $ReturnValue\nq\n' | run 120 ./hdbg.exe frames.exe | grep -q -x '\$ReturnValue = {3, 4, 5}  (Triple)' || fail "a returned struct that fits no register"
	# a program that runs already (check/stay.c says its process id): the debugger comes, stops it twice (the system's own
	# breakpoint for a debugger that attaches, then a halt), and goes; the program runs on to its own end
	$CC $C/stay.c -o "$b/stay.exe" || exit 2
	(cd "$b" && { timeout 60 "${WINE:-wine}" ./stay.exe > stay.txt 2>/dev/null & } && for n in 1 2 3 4 5 6 7 8 9 10; do [ -s stay.txt ] || sleep 0.3; done
	 [ "$(printf 'c\nc 300\nq\n' | timeout 60 "${WINE:-wine}" ./hdbg.exe -p "$(tr -d '\r' < stay.txt)" 2>/dev/null | tr -d '\r' | grep -c -x "the program's own breakpoint\|halted")" = 2 ] && wait $!; [ $? = 5 ]) || fail "attach, halt and detach"
	# the halt key: Ctrl+C on the console the two share (check/key.c presses it; check/console.c keeps it from this check)
	# stops the program, which then runs on to its end without having seen it
	$CC $C/key.c -o "$b/key.exe" && $CC $C/console.c -o "$b/console.exe" || exit 2
	[ "$(printf 'c\nc\nc\n' | run 120 ./console.exe ./hdbg.exe key.exe | grep -c -x 'exception 0x40010005\|ended with 0x3')" = 2 ] || fail "the halt key"
fi
echo "debug: the Windows half passes ($step)"
