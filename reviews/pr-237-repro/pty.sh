#!/bin/sh
# The pty runs of reviews/pr-237.md.  Needs: make build/san/homeros, pip install pyte.
# usage: sh reviews/pr-237-repro/pty.sh <finding>   (from the repository's top)
T() { sh reviews/pr-237-repro/repo.sh; HOMEROS=build/san/homeros python3 reviews/pr-29-repro/term.py /tmp/rv/r/f.txt ' gs' '~1' "$@"; }
case $1 in
1) T = ; (cd /tmp/rv/r && git status --short) ;;          # Commit: 1 file staged, git status has 4
2) T '/-10$\r' 'Vj' 'x' '~0.5' = 'y' '~1' = ; (cd /tmp/rv/r && git diff f.txt) ;;   # no question on screen, y discards
3) T '/ 11$\r' 'V' 'j' 's' '~0.5' = '\x1b' = ;;          # "No change here" only after Esc
4) T '/+two\r' 'x' = 'y' '~1' = ; (cd /tmp/rv/r && git status --short) ;;   # f.txt.rej
5) T '/+twentyfive\r' 'V' '/+more\r' 's' '~1' = ; (cd /tmp/rv/r && git status --short) ;;  # two whole files staged
6) T '/Changes\r' 'u' '~1' = ; (cd /tmp/rv/r && git status --short) ;;      # D old.txt stays staged
esac
