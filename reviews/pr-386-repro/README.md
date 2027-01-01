Repro files of the review of PR 386 (reviews/pr-386.md).

- `a_dir.txt`, `a_dir_x.txt`: finding 1, as flows. Build the flow driver (`make -n flows`
  shows the line) and run from the repository's root:
  `./build/san/flow build/san/homeros reviews/pr-386-repro/a_dir.txt`. Each ends in a
  `see` that must fail, so the driver prints the screen. `*.head.out`: the PR merged with
  main; `*.main.out`: main fa394461.
- `b_pass8.txt`, `c_long.txt`: findings 4 and 5, the same way; `d_filter.txt`,
  `e_keys.txt`: probes that found nothing.
- `pass2/`: the second pass: my 10 plants, every plant run, the reruns of the one that slipped.
- `plants-mine.txt`: my 11 planted bugs, in the format of `tests/plants/`.
  `plants.out`: the result of every plant run (the PR's, mine, the older ones inside
  `lookup()`), by `/mnt/project-files/reviews/pr-361-repro/later/rp3.sh`.
