Repro files for reviews/pr-221.md.

- `pty_echo.py`: a key echoed by raw `cat` through a pty, with no pyte: the pty's real round trip.
- `flush-delay.diff`: reviewer's plant, `PLANT=<microseconds>` sleeps before every terminal flush of Homeros.
- `until-off-clock.diff`: the one-line change to tools/bench.py the report measures with.
- `slow_clangd.py`: `t_clangd` with a `clangd` on PATH that sleeps 0.3 s or 0.8 s before starting
  (`printf '#!/bin/sh\nsleep 0.3\nexec /usr/bin/clangd "$@"\n' > /tmp/rv/slow03/clangd`; paths in the script are the reviewer's).
