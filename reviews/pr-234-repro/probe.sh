#!/usr/bin/env bash
# PATH=tools-env/bin:$PATH XDG_RUNTIME_DIR=/tmp bash reviews/pr-234-repro/probe.sh   (from the repository's top)
# probe.c below the window with the real engine under Wine, as STEP=editor of src/debug/check.sh
set -u
C=src/debug/check R=reviews/pr-234-repro
export WINEDEBUG=-all WINEPREFIX=${WINEPREFIX:-$HOME/.cache/homeros/wine-debug}
b=$PWD/build/debug-check/pr234; mkdir -p "$b"
msvc() {
	[ -f "$b/flt.obj" ] || { echo 'int _fltused;' > "$b/flt.c" && clang --target=x86_64-pc-windows-msvc -ffreestanding -c "$b/flt.c" -o "$b/flt.obj"; } || exit 2
	clang --target=x86_64-pc-windows-msvc -g -gcodeview $2 -funwind-tables -ffreestanding -mno-stack-arg-probe -c "$1" -o "$b/$3.obj" &&
	  lld-link -nologo -debug -nodefaultlib -entry:main -subsystem:console -dynamicbase:no -stack:1048576,1048576 "$b/$3.obj" "$b/flt.obj" -out:"$b/$3.exe" -pdb:"$b/$3.pdb" || exit 2
}
. tools/winpass.sh
winlink "$b/probe.exe" $R/probe.c || exit 2
cp $C/subjects/tour.c "$b/Tour.c" && cp $R/Tmpl.cpp "$b/Tmpl.cpp" && msvc "$b/Tour.c" -O0 tour && msvc "$b/Tmpl.cpp" -O0 tmpl
cd "$b" && timeout 300 wine ./probe.exe 2>/dev/null | tr -d '\r'
