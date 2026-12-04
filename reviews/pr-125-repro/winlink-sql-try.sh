set -eu
cd /home/claude/r125
. tools/winpass.sh
. src/sql/openssl-win.sh
[ -n "${XDG_RUNTIME_DIR:-}" ] || { export XDG_RUNTIME_DIR=$PWD/build/win/run; mkdir -p -m 700 "$XDG_RUNTIME_DIR"; }
export WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" WINEPREFIX=$PWD/build/win/prefix-sql
exe=build/win/test_sql_editor.exe
winlink "$exe" tests/test_sql_editor.c
pass 300 "$exe" wine || { echo "FAIL test_sql_editor (Windows)"; exit 1; }
