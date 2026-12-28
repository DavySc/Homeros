Review of PR 353: what each file is. Paths in the scripts: the PR's worktree /home/claude/w353, main's
/home/claude/wbase, each with `make build/san/conform_drv`; nvim 0.12.7 on PATH.

- c1.json (94 cases by hand), c2 (the key that ends a short code), c3 and c4 (reductions), c6 (seed 35301's case);
  cN.out: Neovim's answer beside the driver's. `python3 run.py DRIVER cN.json` (no known rules) or
  `python3 probe.py CONFORM_PY DRIVER cN.json [DRIVER2]`.
- gen.py N SEED OUT: random r CTRL-V and block A cases; g1.json, g2.json: seeds 1 and 2, 600 each.
  why.py g1.json OUT: each difference with the known rule that covers it and whether main agrees; g1-diffs.json.
  fix.out: all 1,294 cases against trial-fix.patch.
- pty_nvim.py, pty2.py, pty.out, pty2.out: keys typed into a real Neovim in a terminal.
- prplants.txt/.out (the PR's key plants and two moved ones), myplants.txt/.out (mine), kp.sh runs them.
  sqlplants.txt/.out (the PR's SQL plants, then mine S1 to S3), sp.sh runs them with the servers up.
- once.py: every plant's text occurs once. chain.sh, chain.ok: `make check` target by target.
- trial-fix.patch: one way to fix finding 1 in Normal mode.

Second pass (p2/, on f03dde15 and 8a233998):
- d1.json, d1.out: 63 cases around the negative character, `.` and Backspace after CTRL-V (`run.py`).
- g.out: the first pass's 1,294 cases again. code-71.out, code-72.out: `probe.py CONFORM_PY DRIVER gen:code:800:SEED`.
- prplants, myplants (N1 to N8), sqlplants (.txt/.out): kp.sh and sp.sh as before.
- sqlwin.out: test_sql_editor on Linux and `make win WIN=sql` on 8a233998, then f03dde15's test under Wine.
  win-rest.out: `make win` for tools, tty, win. fuzz.out, chain.sh, chain.ok: the check, target by target.
