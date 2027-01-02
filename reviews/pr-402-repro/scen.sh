#!/usr/bin/env bash
# scen.sh EXE HOW NAME [WAIT]: open a.txt, split b.txt, type xyz unsaved, wait WAIT s, end it HOW (end | end0 | kill), start again with no argument, report
export PATH=/home/claude/Homeros/tools-env/bin:/usr/bin:/bin:$PATH DISPLAY=:99 WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" WINEPREFIX=/tmp/rv/e2e/prefix
exe=$1 how=$2 name=$3 wait=${4:-2}
D=/tmp/rv/e2e; S=$WINEPREFIX/drive_c/users/root/AppData/Local/homeros-data
wineserver -k 2>/dev/null; sleep 1; rm -rf $S $D/work; mkdir -p $D/work; cd $D/work; printf 'alpha\nbeta\n' > a.txt; printf 'one\n' > b.txt
(setsid wine $D/$exe a.txt </dev/null >/dev/null 2>&1 &); sleep 8
wine $D/ender.exe keys ':vsplit b.txt\r'; sleep 1; [ -n "${NOTYPE:-}" ] || wine $D/ender.exe keys 'ixyz\e'; sleep $wait
echo "before: $(wine $D/ender.exe title)"
case $how in
end) wine $D/ender.exe end;;
end0) wine $D/ender.exe end 0;;
kill) pkill -9 -x "$exe" ; sleep 1; echo killed;;
esac
sleep 1; echo "then: $(wine $D/ender.exe title)"; echo "journal:"; ls -l $S/journal | tail -n +2 | awk '{print $5, $9}'
if wine $D/ender.exe title | grep -q title; then echo "(still running: no restart)"; import -window root $D/$name-still.png; exit; fi
cd $D; (setsid wine $D/$exe </dev/null >/dev/null 2>&1 &); sleep 8
wine $D/ender.exe fit; sleep 2; echo "again: $(wine $D/ender.exe title)"; import -window root $D/$name.png
echo "b.txt on disk: $(cat $D/work/b.txt)"
