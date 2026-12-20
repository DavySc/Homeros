set -e
/tmp/trial/c/bin/lean --version
/tmp/trial/c/bin/lean /home/claude/Homeros/design/proofs/Undo.lean && echo undo ok
/tmp/trial/c/bin/lean /tmp/bv.lean && echo bv ok
rm -rf /tmp/lk4 && mkdir /tmp/lk4 && cd /tmp/lk4 && /tmp/trial/c/bin/lake new hello exe >/dev/null 2>&1 && cd hello && /tmp/trial/c/bin/lake build 2>&1 | tail -1 && ./.lake/build/bin/hello
