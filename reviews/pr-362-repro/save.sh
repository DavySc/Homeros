#!/bin/bash
# usage: save.sh HOMEROS_BINARY ; :w under a .clang-format in a repository, case by case (git from /usr/bin)
export PATH=/usr/bin:/bin:$PATH PYTHONWARNINGS=ignore
H=$1; D=$(dirname "$0")/drive.py; T=$(mktemp -d)
mk() { rm -rf $T/r && mkdir -p $T/r/sub && cd $T/r && git init -q . && git config user.name t && git config user.email t@e && echo 'BasedOnStyle: LLVM' > .clang-format; }
mk; printf 'int  a;\nint  b;\nint  c;\n' > sub/m.c; printf 'int  a;\nint  b;\nint  c;' > noeol.c; git add .; git commit -qm c
echo "A: sub/m.c by a relative path, line 2 changed (want only line 2 laid out)"; python3 $D $H $T/r sub/m.c 'jA  \x1b' ':w\r'; cat -A sub/m.c
echo "B: no final newline, :w with no edit (want no change; finding 2)"; python3 $D $H $T/r noeol.c ':w\r'; cat -A noeol.c; echo
echo "C: through a symlink, line 1 changed (want only line 1; finding 3)"; git checkout -q .; ln -s sub/m.c link.c; python3 $D $H $T/r link.c 'A  \x1b' ':w\r'; cat -A sub/m.c
mk; printf 'int  a;\nint  b;\n' > u.c; echo "D: no commit yet (whole file)"; python3 $D $H $T/r u.c 'A  \x1b' ':w\r'; cat -A u.c
mk; git config core.autocrlf true; printf 'int  a;\nint  b;\nint  c;\n' > m.c; git add . 2>/dev/null; git commit -qm c; echo "E: core.autocrlf true (only line 1)"; python3 $D $H $T/r m.c 'A  \x1b' ':w\r'; cat -A m.c
mk; printf 'int  a;\r\nint  b;\r\nint  c;\r\n' > m.c; git add .; git commit -qm c; git config core.autocrlf input; echo "F: CR LF committed, autocrlf input (only line 1)"; python3 $D $H $T/r m.c 'A  \x1b' ':w\r'; cat -A m.c
rm -rf $T
