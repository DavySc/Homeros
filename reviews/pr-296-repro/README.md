Repro files of the PR 296 review (reviews/pr-296.md).

- `build.sh NAME [DIR]`: links DIR/NAME.c as the Makefile links a test, into build/san/rev_NAME (after `make san-objs`).
- `dialect.c`: which dialect wins, the connection's or the bombus.toml's.
- `edge.c`, `edge.out`: every kind of mistake in a bombus.toml through the three calls, and the cost of the options; run with stderr to a file, which must stay empty.
- `wcfg.c`: Bombus's reader as sqlfmt.c calls it, for Windows: `zig cc -target x86_64-windows-gnu -Ibuild/bombus/src/include wcfg.c build/bombus-win/libbombus.a`, run under Wine with LC_ALL=C.UTF-8 (`wcfg.exe PATH`, `wcfg.exe U` for the UTF-8 folder, a second argument times 2,000 calls).
- `plants-mine.txt`: the reviewer's plants (4 of 8 caught); `plants-count.py`: every plant applies once.
- `recheck.c`, `plants-mine2.txt` (second merge check, a14a7468): a file under a bombus.toml with `dialect = "pg"` whose folder has a SQL Server dir line is checked again as T-SQL once the connection is found; the reviewer's five plants on `dialect()` (1 caught).
