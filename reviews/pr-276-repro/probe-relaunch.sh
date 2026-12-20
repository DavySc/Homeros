#!/usr/bin/env bash
# builds relaunch.c with main.c's relaunch lines and runs it from bash and
# from cmd, then with -t: the times and the marks say who ran where
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/win
sed -n '/^\tDWORD pid;$/,/^\tif (!tty) FreeConsole();$/p' src/main.c > build/win/relaunch_body.h
cat build/win/relaunch_body.h
zig cc -target x86_64-windows-gnu -std=c17 -Wall -Wextra -Werror -Iinclude -Ibuild/win -O1 -o build/win/relaunch.exe reviews/pr-276-repro/relaunch.c src/loop/*.c -lshell32 -lws2_32
cd build/win
for how in bash cmd tty; do
	rm -f m-$how.txt
	s=$(date +%s%N)
	case $how in
	bash) ./relaunch.exe m-$how.txt ;;
	cmd) cmd //c "relaunch.exe m-$how.txt" ;;
	tty) ./relaunch.exe -t m-$how.txt ;;
	esac
	e=$(date +%s%N)
	echo "$how: returned after $(( (e - s) / 1000000 )) ms"
	sleep 5
	cat m-$how.txt
done
