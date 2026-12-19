Repro files of the PR 271 review (reviews/pr-271.md).

- flow_quit_goals.txt: quit with the goals window on a Lean file that is not
  the first buffer. `build/san/flow build/san/homeros reviews/pr-271-repro/flow_quit_goals.txt`
  (after `make flows FLOWS=`, Lean on PATH): exit 1 at `end` on main, ok on the PR.
- mine.txt: the reviewer's two plants, with what caught them.
- plant.sh, one.mk: PR 269's rig; `bash reviews/pr-271-repro/plant.sh FILE` runs
  each plant of FILE in place against its one test.
