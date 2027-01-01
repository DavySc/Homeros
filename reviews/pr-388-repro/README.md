# Repro files of the review of PR 388

All on bee19e7a, the PR's head 7c28bc9a merged with main fa394461.

- `test_rv1.c`, output `test_rv1.txt`: copy to `tests/test_rv388.c`, `make test TESTS=rv388` (about 12 minutes with the sanitizers). 3,000 random command sequences run with and without zooms between the commands; a fixed case of CTRL-W j from a zoomed window; double clicks on the upper window's status line.
- `test_rv2.c`: a double click that zooms, then the pointer dragged with the button down. Run as it is, and with `e->drag = NULL;` taken out of `core_zoom()`.
- `own-plants.txt`, `own-plants.result.txt`: 19 planted bugs in the plants' format, run with `rp.sh TREE LIST OUT` (PR 358's runner, a HOME of its own per tree).
- `pr-plants.result.txt`: the PR's 22 plants. `main-plants-core_drag.result.txt`: main's 60 other plants on test_core_drag and keys.txt:513, whose text moved from `keys_draw()` to `panel()`.
- `flows/`: scripts for `build/san/flow build/san/homeros FILE`. Each ends with the editor running, so the driver prints the last screen: they are for looking, not checks.
  - `zoom-and-mode.txt`, `mode-keys.txt`: zoom, window mode, `:` and Backspace in it, a click in it.
  - `make-twice.txt`: `:make` from a zoomed window, twice.
  - `session-zoomed.txt`, `session-plain.txt`: a session killed while zoomed and while not; the same layout comes back.
  - `mode-in-oil-and-git.txt`, `git-s.txt`: window mode in the file manager and the git screen.
  - `ctrl-o.txt`, `tabline.txt`: what two of the planted bugs look like.
