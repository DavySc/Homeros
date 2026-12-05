# PR 204's review: what was run

- `probe.sh <this directory> [line]` (from the repository's root, tools on PATH): builds `probe.c` as
  `src/debug/check.sh`'s editor step builds `editor.c` (the whole editor below the window, the real engine thread)
  and `Kinds.c` as that step builds `tour.c`, and runs the probe under Wine. Line 17 (the default): each kind of
  local, Enter on each row through `keys_input`, `:Watch` typed, Delete on a watch (`kinds.out`). Line 4: 71
  calls of `deep()` on the stack (`deep.out`).
- `mine.txt`: the review's own planted bugs, in `tools/planted.sh`'s format, for `make test TESTS=debug_front`.
