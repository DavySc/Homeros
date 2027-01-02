#!/bin/bash
# usage: rgargs.sh BINARY CWD KEYS: the arguments of the last rg the editor ran
strace -f -qq -e trace=execve -s 300 -o /tmp/st.$$ python3 "$(dirname "$0")/drive.py" "$1" "$2" "" "$3" >/dev/null 2>&1
grep 'execve("[^"]*rg"' /tmp/st.$$ | grep -v ENOENT | tail -1 | sed 's/^[0-9]* //; s/, 0x.*//'; rm -f /tmp/st.$$
