Repro files of the PR 273 review (reviews/pr-273.md).

- probe.c: the probes, on tests/test_sql_explore.c's helpers (build.sh cuts them out
  of it): `probe setup`, then `probe sysR|closedR|keepopen|nopass|newline|nogroup|
  version|hole|nx|far|slash|stale|f8time` (`hole` wants a listener on 127.0.0.1:9999
  that accepts and stays silent; `slash` wants `probe slashsetup` first). Needs the two
  test servers and their passwords (src/sql/README.md).
- build.sh: links a test file as the Makefile links tests (after `make test` built
  build/san/o); the paths are the review container's.
- drive.py: the editor in a pty with a screen dump after any step (needs pyte); t.sh
  makes its HOME. out/modes.out is its output.
- rv.txt: the reviewer's plants; fast.sh runs plants one at a time in a copy of the
  tree that keeps its build.
- out/: what each printed on 7cd634d1.

Second pass (ce6d500b): out2/ holds the same probes again, with `rcursor` (the cursor after R) added to probe.c and the terminal runs in out2/modes.out; rv2.txt is that pass's plants.

Third pass (444653a8): out3/ holds `rcursor` again, the new probes `xhere`, `xhere2`
(a saved place left behind) and `syskeep` (a system database open under its folder,
R on Databases), the terminal runs (terminal.out), the PR's 62 explorer and prompt
plants (pr-plants.out) and rv3.txt's plants (rv3.out).

Fourth pass (d7dbdcb3): out4/ holds the probes again with `sysname` (a database named
"System databases") and `anew` (a server made anew after an R on an object) added, the
terminal runs for C and D, the two logs of tests/test_sql_explore.c failing on a new
SQL Server (test-fresh-*.log), the PR's 68 plants and rv4.txt's.

Fifth pass (e59d2980): out5/ holds the explorer test alone on a new SQL Server
(test-new-server-explore-alone.log), every probe again, the PR's 67 explorer plants
run on that server before test_sql_editor touched it (pr-plants.out; 16 of them again
in pr-plants-again.out), the 2 prompt plants and rv5.txt's.
