#!/bin/sh
# usage: bt.sh EXE SYMBOL: our frames with names, then gdb's
a=$(nm "$1" | awk -v s="$2" '$3 == s { print $1 }')
./bt "$1" "$a" | while read n w addr rest; do
	case $w in prog) echo "$n $(addr2line -f -e "$1" "$addr" | head -1) +$addr $rest";; *) echo "$n $w $addr $rest";; esac
done
echo "--- gdb"
gdb -q -batch -ex "break $2" -ex "handle SIGSEGV nostop noprint pass" -ex run -ex bt "$1" 2>&1 | grep '^#'
