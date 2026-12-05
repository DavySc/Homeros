Repro files of reviews/pr-203.md. Run from the repository root with tools-env/bin on PATH.

- test_lead.c, test_view.c: copy to tests/test_zz_lead.c and tests/test_zz_view.c, build with t.sh (edit its cd), run `build/san/test_zz_view N` (N 0 to 6; `5 x` is item 2).
- agenda.el, agenda.py, agenda_drv.c: the PR's oracle with a day offset (third word of cmd for a and d), the whole rest of the line as the match, exact-size buffers, the fixed stamps on 2025-11-15 and counts of Org's errors. Copy to tools/zz_agenda.el, tools/zz3_agenda.py, tests/zz_agenda_drv.c; `ZZ_OFF=1 ZZ_BLANK=1 python3 tools/zz3_agenda.py build/san/zz_agenda_drv 2000 SEED`.
- fuzz_agenda.c, agenda.dict: copy to tests/fuzz_zz_agenda.c; `-max_len=400 -dict=agenda.dict`.
- mine.txt: 61 plants (file a = src/org/agenda.c, v = src/org/view.c | name | text | replacement); plants.py runs them against the PR's checks, surv.py asks Org with 8,000 random cases, craft.py with crafted/.
- logs/: what they printed. In surv.log and craft.log the head's own differences are the baseline (1 at seed 77; 2 in crafted/: c40 and eof).
