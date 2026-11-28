#!/bin/bash
# How fast, beside the debuggers its user knows: the same work timed in ours, in cdb, in RAD's converter and in Visual Studio
# (vs/speed.ps1), five rounds with the sides taking turns, the median and the range of each. Not a check: it prints numbers
# (knowledge base, 08, "Speed"). usage: speed.sh <hdbg> <pdb2rdi> <cdb> <raddbg or ''> <postgres.pdb or ''>
set -u
hdbg=$1 conv=$2 cdb=$3 rad=$4 pg=$5
here=$(cd "$(dirname "$0")/.." && pwd); work=$(mktemp -d); cp "$here"/rdi/sql.exe "$here"/rdi/sql.pdb "$work"/; cp "$hdbg" "$work/hdbg.exe"; cp "$conv" "$work/conv.exe"; cd "$work"
hdbg="${WINE:-wine} ./hdbg.exe" conv="${WINE:-wine} ./conv.exe"   # as check.sh: WINE=env on Windows itself
[ -n "$pg" ] && cp "$pg" pg.pdb
many() { for ((i = 0; i < $1; i += 1)); do printf "$2"; done; }
# SQLite to its first stop in main: the program started, its 8 MB of debug information read, one breakpoint
stop_ours() { printf 'c\nb main\nc\nq\n' | $hdbg sql.exe; }
stop_cdb() { "$cdb" -y . -c 'bp sql!main; g; q' sql.exe < /dev/null; }
# from the first stop in SQLite's interpreter (a function of 9000 lines): 300 lines stepped over, then 2000 instructions stepped
lines_ours() { { printf 'c\nb sqlite3VdbeExec\nc\n'; many 300 'n\n'; echo q; } | $hdbg sql.exe; }
lines_cdb() { "$cdb" -y . -lines -c 'bp sql!sqlite3VdbeExec; g; l+t; p 300; q' sql.exe < /dev/null; }
insts_ours() { { printf 'c\nb sqlite3VdbeExec\nc\n'; many 2000 'si\n'; echo q; } | $hdbg sql.exe; }
insts_cdb() { "$cdb" -y . -c 'bp sql!sqlite3VdbeExec; g; l-t; t 2000; q' sql.exe < /dev/null; }
# there, 100 times: the stack (17 frames) and the frame's variables
look_ours() { { printf 'c\nb sqlite3VdbeExec\nc\n'; many 100 'bt\nl\n'; echo q; } | $hdbg sql.exe; }
look_cdb() { "$cdb" -y . -c 'bp sql!sqlite3VdbeExec; g; .for (r $t0 = 0; @$t0 < 100; r $t0 = @$t0 + 1) { k; dv /t }; q' sql.exe < /dev/null; }
# to that stop and nothing more: what the three above cost without their work
base_ours() { printf 'c\nb sqlite3VdbeExec\nc\nq\n' | $hdbg sql.exe; }
base_cdb() { "$cdb" -y . -c 'bp sql!sqlite3VdbeExec; g; q' sql.exe < /dev/null; }
# debug information to the form the debugger reads: SQLite's, and PostgreSQL's 27 MB (RAD with all its threads, as it runs when a program is opened)
sql_ours() { $conv sql.pdb ours.rdi; }
sql_rad() { "$rad" --bin --rdi sql.pdb --out:rad.rdi; }
pg_ours() { $conv pg.pdb ours.rdi; }
pg_rad() { "$rad" --bin --rdi pg.pdb --out:rad.rdi; }
# each side once in the open, so that the log shows it did the work it is timed for
for side in stop_ours stop_cdb lines_ours lines_cdb insts_ours insts_cdb look_ours look_cdb; do echo "== $side"; $side 2>&1 | tr -d '\r' | tail -n 4 | cut -c1-200; done
ls -l sql.pdb pg.pdb 2>/dev/null
# The console finds a stop's line of the source by reading the file from its top (14 ms a stop in SQLite's 9 MB, measured), which the
# editor never does: the timed runs go without the file, so that they time the debugger. Visual Studio needs it back.
source="$here/subjects/sqlite/sqlite3.c"
ms() { local a=$(date +%s%N); "$@" > /dev/null 2>&1; echo $(( ($(date +%s%N) - a) / 1000000 )); }
turns() { local what=$1; shift; for round in 1 2 3 4 5; do for side in "$@"; do echo "$what ${side#*_} $(ms ${what}_$side)"; done; done; }
mv "$source" "$source.away"
{
  turns stop ours cdb; turns base ours cdb; turns lines ours cdb; turns insts ours cdb; turns look ours cdb
  [ -n "$rad" ] && turns sql ours rad
  [ -n "$rad" ] && [ -n "$pg" ] && turns pg ours rad
  [ -z "$rad" ] && turns sql ours
  # Visual Studio through its automation, which costs time of its own at every call: stop, lines
  mv "$source.away" "$source"
  powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$here/vs/speed.ps1")" "$(cygpath -w "$work/sql.exe")" | tr -d '\r' | grep '^[a-z]* vs [0-9]*$'
} > times.txt
echo "what side median min max (ms, 5 runs)"
sort -k1,1 -k2,2 -k3,3n times.txt | awk '{ k = $1 " " $2; if (k != was && was != "") print was, v[int((n + 1) / 2)], v[1], v[n]; if (k != was) n = 0; was = k; v[++n] = $3 } END { print was, v[int((n + 1) / 2)], v[1], v[n] }'
