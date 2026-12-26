Repro files for reviews/pr-347.md. `HEAD` is a checkout of f47bd465 with `make san-objs` done, `MAIN` one of fc1487d1.

- `test_rv1.c`: copy to tests/, then `make test TESTS=rv1`. Output on the head and on main: `test_rv1.head.txt`, `test_rv1.main.txt` (findings 1 and 2; scene C is a double click and shows nothing).
- `enter-then-rows.txt`: finding 1 as a recorded case (main's recorder): `build/san/test_core_screens enter-then-rows.txt` differs on the head, matches on main.
- `across.py MAIN N SEED OUT`: random cases with splits on one axis and frame resizes on the other, recorded by main's recorder, which does not skip resizes. `across-seed1-case206.txt` is one that differs on the head only.
- `heavy.py HEAD N SEED OUT`: random cases heavy on sizes set by hand, splits, closes and tab pages, recorded by the head's recorder.
- `tok.py REPO OUT ROWS COLS TOKEN...`: one case from the tokens given, with REPO's recorder.
- `cmp.py OLD NEW`, `show.py OLD NEW CASE SCREEN...`: the recording before and after, case by case.
- `own-plants.txt`: my eight planted bugs (name ~ text in src/core/win.c ~ replacement, ¶ a newline).
- `plants-80.txt`: tools/planted.sh on the 80 plants in src/core/win.c or run by test_core_drag or test_core_screens.
