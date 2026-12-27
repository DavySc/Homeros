# usage: bash wine7.sh TREE LOOP.c N   builds check/editor.c with editor7.patch as src/debug/check.sh builds check/editor.c, runs it N times under Wine
set -u
R=$(cd "$(dirname "$0")" && pwd); L=$(readlink -f "$2"); cd "$1"
export PATH=/home/claude/tools-env/bin:/usr/bin:/bin:$PATH XDG_RUNTIME_DIR=/tmp WINEDEBUG=-all WINEPREFIX=$HOME/.cache/homeros/wine-debug
C=src/debug/check; b=$PWD/build/debug-check/review7; rm -rf "$b"; mkdir -p "$b"
. tools/winpass.sh
cp $C/editor.c "$b/editor7.c" && patch -s "$b/editor7.c" "$R/editor7.patch" && winlink "$b/editor.exe" "$b/editor7.c" || exit 2
msvc() {
	[ -f "$b/flt.obj" ] || { echo 'int _fltused;' > "$b/flt.c" && clang --target=x86_64-pc-windows-msvc -ffreestanding -c "$b/flt.c" -o "$b/flt.obj"; } || exit 2
	clang --target=x86_64-pc-windows-msvc -g -gcodeview $2 -funwind-tables -ffreestanding -mno-stack-arg-probe -c "$1" -o "$b/$3.obj" &&
	  lld-link -nologo -debug -nodefaultlib -entry:main -subsystem:console -dynamicbase:no -stack:1048576,1048576 "$b/$3.obj" "$b/flt.obj" -out:"$b/$3.exe" -pdb:"$b/$3.pdb" || exit 2
}
mkdir -p "$b/Other" && cp $C/subjects/tour.c "$b/Tour.c" && sed 's/twice/thrice/g' $C/subjects/tour.c > "$b/Other/Tour.c" &&
  msvc "$b/Tour.c" -O0 tour && cp $C/subjects/tmpl.cpp "$b/Tmpl.cpp" && msvc "$b/Tmpl.cpp" -O0 tmpl && cp "$L" "$b/Loop.c" && msvc "$b/Loop.c" -O0 loop
for i in $(seq "$3"); do s=$(date +%s); (cd "$b" && timeout 300 wine ./editor.exe 2>/dev/null | tr -d '\r' | cut -c1-200 | grep -o "^FAIL.*\|Ctrl-C halts it.*"); echo "  run $i: $(( $(date +%s) - s )) s"; done
