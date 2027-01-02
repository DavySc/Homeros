# Repro files for the review of PR 405

Each `.c` file is a test: copy it to `tests/test_<name>.c` on the head reviewed and run
`make -s san-objs && make -s -f Makefile -f reviews/pr-405-repro/one.mk one T=<name>`.

| File | What it shows | Run |
|---|---|---|
| `frames.c` | Finding 1. `src/main.c` with the scripted backend of `tests/test_frames_main.c`, a key every 100 ms so the loop draws between them: two windows, a press on the left one's name, a drag over the right one, the release. | as `rv2`: two frames; `RV_ONE=1 build/san/test_rv2`: one frame |
| `held.c` | Finding 2. `d`, a click on a window's name, then a drag over text in the other window. | as `rv4` |
| `random.c` | Random presses on names, drags, keys and layout commands while held, releases; after each step the windows tile the frame, nothing is held, and the cells with ATTR_NAME are the ones `Win.name` and `Win.namew` say. | as `rv3`; `build/san/test_rv3 SEED STEPS [nocarry]`; `RV_TRACE=1` prints each step |
| `pane-column.c` | Finding 4 (older code). A column of a pane below and the side pane, then a second side pane. | as `rv5`; `build/san/test_rv5 7 0` without a drop, `0 0` with one |
| `own-plants.txt`, `own-plants.sh` | Finding 3. My planted bugs (name ~ file ~ text ~ replacement) and the loop that applies each in a copy of the tree (`/tmp/rv`) and runs test_core_drag and flow_browse. | |
| `pr-plants.result.txt` | The PR's 37 new or changed plants, each applied and its own test run (the one with a Wine target skipped). | |
| `double-click.c` | Second pass, finding 5. A double click beside and on a window's name; then a press on a name with no release and a drag in text. | as `rv6` |
| `second-pass-plants.txt`, `second-pass-older-plants.result.txt` | Second pass: the fix's plants and my 15 and 16 (tools/planted.sh's format); the 203 older plants run on e265a0ca. | |
| `third-pass-plants.result.txt` | Third pass: the 129 plants of test_core_drag and `src/keys/mouse.c` run on 4d78ad05. | |
