Review of PR 344: what each file is. The scripts expect the PR's worktree at
/home/claude/pr344, drivers built from the PR and its base as
/home/claude/r344/drv-pr and drv-base (`make build/san/conform_drv`), and
nvim 0.12.7 on PATH.

- cases.json: the cases the report names, by finding. `python3 probe.py
  drv-pr drv-base < list.json` prints Neovim's answer beside each driver's.
- tabs.py N SEED: Tab-heavy random cases, Neovim against PR and base (fixed,
  broken, differ on both). gen.py: the same over conform.py's gen_case.
- mini.py: shrinks a case that the PR gets wrong and the base right.
  broken1.json is finding 1 shrunk; older.json the differences on both.
- width.py, runw.py: how many generated cases each changed known entry
  covers, and how many of those differ from Neovim.
- seeds.py, seeds.out: the author's seeds 81201 to 81208 again, with the
  cases only the new list covers.
- plants.txt, plants.sh, plants.out: the PR's plants, two older ones and
  eleven of mine. mut.sh builds a driver per uncaught plant; mutfind.py
  looks for a case that tells it from the PR.
- conform-34410-pr.txt, conform-34410-base.txt: tools/conform.py DRV 2000 34410.
- chain.sh: `make check` target by target.
