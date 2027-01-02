Repro files for reviews/pr-357.md. Head 549c622f, main 1d319619. The servers of `.github/workflows/check.yml` were running for every run.

- `test_rv4.c`, `test_rv5.c`: scenes around a pane's kept size; copy to tests/, `make test TESTS=rv4` (or rv5). They print each window as width x height, the current one in brackets, and check nothing. Output on the head: `test_rv4.txt`, `test_rv5.txt`. Findings 1 (scenes A, B, C, L) and 2 (scenes I, L); notes D, H, J, K.
- `flow_rv_results.txt`: finding 1 in the editor itself: `build/san/flow build/san/homeros flow_rv_results.txt` (after `make flows`). Passes on main, fails at its last `see` on the head.
- `own-plants.txt`, `own-plants-b.txt`: my planted bugs (name ~ tests ~ file ~ text ~ replacement, ¶ a newline); `own-plants.sh TREE FILE` runs them in a built checkout; `*.result.txt` what each run said.
- `plants-181.txt`: tools/planted.sh on the 181 plants the PR changes, that are in src/core/win.c, or that test_core_drag, test_core_screens or test_core_contract run.
- `onecase.py RECORDING N OUT`: one case of a test_core_screens recording alone.

Second pass (be57fb22), in `second-pass/`:
- `test_rv4.c`, `test_rv5.c` without the field `shown`, and their output on be57fb22; `test_rv6.c`, `test_rv6.txt`: clicks without a drag on a squeezed pane's lines, a drag ended by a key, a drag in a shrunk frame.
- `own-plants-2.txt`, `own-plants-2.result.txt`: twelve planted bugs on the new code.
- `plants-224-second-pass.txt`: tools/planted.sh on the 224 plants the fix can affect.
- `rerec.py REPO CASEFILE OUT`: one recorded case recorded again from live nvim.
