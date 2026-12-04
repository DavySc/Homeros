Repro files of the third pass in reviews/pr-203.md (head 694f243c). Run from the repository root with tools-env/bin on PATH; the scripts hold my paths (/home/claude/w203, x203, p203), edit them.

- mk_stamps.py: one timestamp in 147 Org contexts, five stamps, three surroundings (2,205 cases, week agenda). mk_todo.py: the same contexts with a repeater under a WAIT entry, for `org_conform.py -t` (1,323 files, "0 r").
- mk_habit_tags_notes.py: habits around column 50 with links and tags, #+FILETAGS: forms, clock notes after headings ending in colon words, tag alignment on every kind of line (3,652 cases).
- crafted/: the cases that differ from Org on the head: h0464, h0478, z1 to z6 (a combining mark, a joiner, a variation selector in a habit's heading), nested (a link in a link's description), angle (an upper-case link type in angle brackets), clock-repeater.org (org-todo, Org rewrites the clock line).
- cache.py, cmp.py: Org's answers for every case once, then a driver against them (a planted build takes seconds, not a minute).
- own3.py: the PR's own plants built in place (NOBUILD told from caught). new3.py: my 25 plants; logs/plants-first-run.log is the first run (its "caught by agenda-conform" lines are my runner's mistake, a relative path), logs/plants.log the rerun of those.
- logs/: own.log (69 caught), generator.log (seeds 5101, 77, 31203, 31204 at 4,000), habit_tags_notes.log, todo.log, check-summary.txt (the local check, stage by stage; the two test_racket failures are a 30 s wait running out under four cores of load, 5 of 5 pass on an idle machine).
