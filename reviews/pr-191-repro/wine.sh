set -eu
cd /home/claude/wt191
. tools/winpass.sh
. src/sql/openssl-win.sh
mkdir -p build/win
[ -n "${XDG_RUNTIME_DIR:-}" ] || { export XDG_RUNTIME_DIR=$PWD/build/win/run; mkdir -p -m 700 "$XDG_RUNTIME_DIR"; }
export WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" WINEPREFIX=$PWD/build/win/prefix-sql
cp /home/claude/probe/reviews/pr-191-repro/test_sql_wake_old.c tests/
sed 's/if (woke(c) || net_flush(c)) return -1;/if (woke(c)) return -1;/' src/sql/net.c > build/win/net_plant.c
cp build/win/net_plant.c src/sql/net_plant.c.tmp
b() { zig cc -target x86_64-windows-gnu -std=c17 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -Iinclude -Isrc/sql -O1 -g -fsanitize=undefined -fsanitize-trap=undefined -o build/win/$1.exe $2 $3 src/sql/tds.c src/sql/pg.c src/sql/db.c src/str/*.c src/uni/*.c src/date/*.c src/tools/match.c $SQL_WIN; }
mv src/sql/net_plant.c.tmp src/sql/net_plant.c
b wake_new tests/test_sql_wake.c src/sql/net.c
b wake_old tests/test_sql_wake_old.c src/sql/net.c
b wake_new_plant tests/test_sql_wake.c src/sql/net_plant.c
b wake_old_plant tests/test_sql_wake_old.c src/sql/net_plant.c
rm src/sql/net_plant.c tests/test_sql_wake_old.c
for i in 1 2 3 4 5; do for e in wake_new wake_old wake_new_plant wake_old_plant; do
  r=0; timeout 120 wine build/win/$e.exe > build/win/$e.out 2>&1 || r=$?
  echo "$e run $i status $r: $(tail -n 2 build/win/$e.out | tr '\n' '|')"
done; done
