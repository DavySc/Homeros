Repro files of the review of PR 389 (reviews/pr-389.md).

- `probe.c`, `link.mk`: the client against a live server, without the editor.
  `make -s -f reviews/pr-389-repro/link.mk probe-link IN=reviews/pr-389-repro/probe.c OUT=/tmp/probe`
  (after `make san-objs`), then `/tmp/probe HOST PORT USER PASS DB TRUST [-k MS] [-p PLAN] [-s SHELL] SQL...`:
  each SQL a run, `-k MS` cancels MS ms into the next runs, `-s` runs a shell command between two runs.
  `ASAN_OPTIONS=detect_leaks=0` keeps a failed open short.
- `session.flow`: finding 1 in the editor (a second server on 8124 named ch2, databases rv and default with a table t each).
- `backtick.flow`: finding 2.  `down.flow`: F5 with the server stopped and killed (passes).
- `flow-dump.patch`: tests/flow.c with a `dump [ms]` line that prints the screen; the .flow files use it.
- `lb.py`: two servers behind one address (8200), each new connection to the next: finding 3.
- `own-plants.txt`: the reviewer's planted bugs, tests/plants' format.  `rp.sh TREE LIST OUT` runs a list in a copy of the tree.
