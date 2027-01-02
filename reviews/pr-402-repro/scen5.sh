#!/usr/bin/env bash
# as scen.sh kill, but the next start is given a file (c.txt), then SPC D s
export PATH=/home/claude/Homeros/tools-env/bin:/usr/bin:/bin:$PATH DISPLAY=:99 WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" WINEPREFIX=/tmp/rv/e2e/prefix
exe=$1 name=$2
D=/tmp/rv/e2e; S=$WINEPREFIX/drive_c/users/root/AppData/Local/homeros-data
wineserver -k 2>/dev/null; sleep 1; rm -rf $S $D/work; mkdir -p $D/work; cd $D/work; printf 'alpha\nbeta\n' > a.txt; printf 'one\n' > b.txt; printf 'sea\n' > c.txt
(setsid wine $D/$exe a.txt </dev/null >/dev/null 2>&1 &); sleep 8
wine $D/ender.exe keys ':vsplit b.txt\r'; sleep 1; wine $D/ender.exe keys 'ixyz\e'; sleep 2
pkill -9 -x "$exe"; sleep 2
(setsid wine $D/$exe c.txt </dev/null >/dev/null 2>&1 &); sleep 8
wine $D/ender.exe fit; sleep 2; echo "with c.txt: $(wine $D/ender.exe title)"; import -window root $D/$name-1.png
wine $D/ender.exe keys ' Ds'; sleep 3; echo "after SPC D s: $(wine $D/ender.exe title)"; import -window root $D/$name-2.png
wine $D/ender.exe keys ' ,'; sleep 2; import -window root $D/$name-3.png
for i in 1 2 3; do convert $D/$name-$i.png -crop 1200x740+0+0 $D/$name-${i}c.png; done
