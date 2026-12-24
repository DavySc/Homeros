Repro files of the second pass in reviews/pr-203.md (head f352f291). Run from the repository root with tools-env/bin on PATH.

- crafted/: one directory per case (a.org and cmd, the oracle's format): `python3 tools/org_agenda.py build/san/org_agenda_drv reviews/pr-203-repro/pass2/crafted/*`. q* a timestamp inside an object (item 1), h* and seed* the habit graph (item 2), t3 u3 u8 w7 x2 FILETAGS (item 3), w1 w2 w3 w9 keywords (item 4), p* the cases that tell the surviving plants from the head (item 6; the head equals Org on them).
- new.txt: 18 plants for the code changed since the first pass, in ../mine.txt's format; plants.py (first pass) ran ../mine.txt followed by new.txt, so new.txt's line k is number 61 + k in logs/plants.log.
- craft2.py: a planted build against crafted cases (DIRS, OUT); own2.py: the PR's own plants.
- logs/: plants.log (my plants), own.log (the PR's), oracle.log (the PR's generator on seeds 5101, 5102, 77).
