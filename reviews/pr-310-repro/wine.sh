# usage: bash wine.sh TREE PART   builds step.c as src/debug/check.sh builds check/editor.c and runs it under Wine
set -u
R=$(cd "$(dirname "$0")" && pwd); cd "$1"
export PATH=/home/claude/tools-env/bin:/usr/bin:/bin:$PATH XDG_RUNTIME_DIR=/tmp WINEDEBUG=-all WINEPREFIX=$HOME/.cache/homeros/wine-debug
[ -d "$WINEPREFIX" ] || { mkdir -p "${WINEPREFIX%/*}"; wine wineboot -i >/dev/null 2>&1; wineserver -w; }
b=$PWD/build/debug-check/review; mkdir -p "$b"
. tools/winpass.sh
[ -f "$b/step.exe" ] && [ "$b/step.exe" -nt "$R/step.c" ] || winlink "$b/step.exe" "$R/step.c" || exit 2
echo 'int _fltused;' > "$b/flt.c" && clang --target=x86_64-pc-windows-msvc -ffreestanding -c "$b/flt.c" -o "$b/flt.obj" && cp "$R/Work.c" "$b/Work.c" &&
clang --target=x86_64-pc-windows-msvc -g -gcodeview -O0 -funwind-tables -ffreestanding -mno-stack-arg-probe -c "$b/Work.c" -o "$b/work.obj" &&
lld-link -nologo -debug -nodefaultlib -entry:main -subsystem:console -dynamicbase:no -stack:1048576,1048576 "$b/work.obj" "$b/flt.obj" -out:"$b/work.exe" -pdb:"$b/work.pdb" || exit 2
(cd "$b" && timeout 300 wine ./step.exe "$2" 2>/dev/null | tr -d '\r')
