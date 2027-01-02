# Repro files for the review of PR 400

Set up: tools-env on PATH (dotnet 10), `HOMEROS_DBGSHIM=<tree>/tools-env/lib/libdbgshim.so`,
`(cd app && dotnet build -nodeReuse:false -p:UseSharedCompilation=false)`. Run the scripts from this folder.
ENGINE is `build/gcc/homeros-clr` of the tree (or the sanitizer build's).

- `clr.py`: speaks the session messages (session.h, ask.h) to homeros-clr directly, so a halt costs milliseconds and no editor is in the way.
- `app/Program.cs`: one program, its first argument the way it runs: spin, sleep, wait, tasks, delays, fw, alloc, many, bp, step, exit N.
- `halts.py ENGINE MODE N`: N halts, each followed by a run; prints the thread and stack of the first three and any halt without frames.
- `lines.py ENGINE lines N`: N halts in a `for` loop, counted by the top frame's line (finding 2: line 0). `lines.py ENGINE bp N`: halts against a breakpoint hit every millisecond.
- `moments.py ENGINE start|exit|bp N|step f5|step f10|step out`: halts right after the start, as the program ends, against a breakpoint, inside F10.
- `halt-times.py ENGINE MODE N WAIT`: how long each halt takes (note c: alloc). `quit-time.py ENGINE MODE`: the same for Shift+F5.
- `netcoredbg.py MODE N`: the same halts with netcoredbg's -exec-interrupt.
- `flow_loop.txt`: Ctrl-C in a `for` loop in the editor; it ends in `see ZZZ`, so the flow fails and prints the screen.
- `hidden-line.patch`: one way to give a frame at a hidden point its line (150 of 150 halts then named line 56); not a request for this exact code.
- `myplants.txt`, `plants.py LIST OUT [TIMES]`: my plants, and the runner (one plant at a time in a kept tree, leftovers cleared before each, the reason line kept).
