Review of PR 346: what each file is. The scripts expect the PR's worktree at
/home/claude/pr346, drivers built from the PR and its base (PR 344) as
/home/claude/r346/drv-pr346 and drv-pr344 (`make build/san/conform_drv`), and
nvim 0.12.7 on PATH.

- c1 to c6 (.json cases, .out answers): `python3 probe.py DRV... < cN.json`
  prints Neovim's answer beside each driver's. c1: the PR's cases and wide
  characters of other ranges; c2: two random cases key by key; c3: combining
  marks and joins; c4: plants 3 and 4 (drv-m3, drv-m4 from mut.sh); c5: the
  split without A (finding 3); c6: plant 6 on a 3-byte character.
- wide.py N SEED: random Tab, wide-character and block-insert cases, Neovim
  against the PR and its base; wide34.out is its summary for seeds 3 and 4.
  show.py lists a run's fixed and unknown cases; older.json the unknown ones
  of seeds 1 to 4 ("pr_equals_base": false is finding 3).
- width.py, width.out, width2.out: how many generated cases the new known
  entry covers, and a wider one.
- plants.txt, plants.sh, plants.out: the PR's two plants and seven of mine.
- c34601.json, chain-conform-SEED-34601.log: the case seed 34601 fails on.
- chain.sh, chain.ok: `make check` target by target.
