# Repro files for the review of PR 280

- `t.txt`, `stale.c`: finding 1 without the sanitizers. Build as the Makefile's `homeros` target with `stale.c` in `src/main.c`'s place; `stale t.txt` prints the empty line's background after each of V j j $ CTRL-V.
- `drive.py`: the editor in a terminal, keys split by `|`: `python3 drive.py build/san/homeros 'Vjj$|\x16' t.txt` prints the full-draw check's message.
- `fuzz_memo.c`, `in_v`: a libFuzzer target that types keys and draws a frame after each; built as the Makefile's `fuzz` target builds one (with `-Itests`). `in_v` is finding 1's sequence.
- `bench.c`: the cost of a frame (`bench FILE page|line|same N`), built like `stale.c` with `-O2`.
- `mine.txt`, `mine2.txt`, `plants.py`, `plants2.py`: my plants and the loops that ran them in a built copy of the tree (`mine2.txt` holds the ones that passed the core's tests, with the four that did not compile in `mine.txt` written again).
