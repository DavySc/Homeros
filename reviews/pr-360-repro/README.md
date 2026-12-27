# Repro files of the review of PR 360

- `org/*.org` with `*.org.cmd`: texts for `tools/org_babel.el` (Org 9.8.7) and
  `build/san/org_drv -b`; diff the two outputs.  c02, c03, d04: finding 1;
  d01, d17, d18, d25: finding 5; e01, e07: the same as Org, but no test
  holds them (finding 9).
- `results.el`: Org's own merge of `:results` (finding 2):
  `emacs -Q --batch -l results.el`.
- `flows/pNN.txt`: flow scripts (tests/flow.c's format) on the test servers
  of src/sql/README.md; `OUT` is a folder the note is copied to.  They are
  probes, not tests: most have no `end`.  p01, p12: finding 2; p03: 1;
  p04: 3; p13: 4; p17: 6.
- `plants/mine-org.txt`, `mine-sql.txt`: my planted bugs, in planted.sh's
  format; `rp2.sh TREE LIST OUT` ran them (paths are the review
  container's).
