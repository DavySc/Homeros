# Reproduction files for the review of PR 348

All of it was run on the PR's head 506687a5 with the tools of the PR's tools.nix (dotnet 10.0.404, its runtime 10.0.15, dbgshim 10.0.750501) and `HOMEROS_DBGSHIM` set as CI sets it.

- `cs/`: a C# solution of two projects (a program and a class library it calls). `Program.cs` takes a mode as its first argument (`:CMake debug <mode>`): `vals`, `ex`, `myex`, `long`, `nre`, `caught`, `flood`, `spin`, `read`.
- `flowshot.patch`: tests/flow.c with one more line, `shot [ms]`, which prints the screen once that time has passed. Build it as the Makefile builds build/san/flow, then `flowshot build/san/homeros reviews/pr-348-repro/flow_<name>.txt` from the repository's root.
- `flow_<name>.txt`: one flow per finding; the report names each. They end "ok" where the last line is reached; what they show is in their `shot`s and in the files their `$ ps` lines write to /tmp.
  - `flow_vals.txt` wants the -O2 editor and engine (build/gcc/homeros with build/gcc/homeros-clr beside it): the sanitizer build's engine stops at the first long string. With `ASAN_OPTIONS=log_path=/tmp/asan` the sanitizer build's report is kept (the engine's own stderr is the pipe it reads).
  - `flow_restart.txt` wants a copy of build/san/homeros in a folder of its own with `slow-homeros-clr.sh` beside it as `homeros-clr` (it names the real engine by its path in my tree: change it).
  - `flow_silent.txt` wants `silent-dotnet.sh` first on PATH as `dotnet` (it names the real dotnet by its path in my tree: change it).
- `terminate-log.patch`: clr.c writing what ICorDebugProcess::Terminate answers to /tmp/rv/terminate.log (finding 2).
- `own-plants.txt`: 18 bugs planted in src/debug/clr/clr.c, each as name~file~text~replacement, run one at a time against tests/flow_cs_debug.txt.
- `dupes-with-clr.py`: tools/dupes.py reading src/debug/clr/ too (finding 10).
- `ppdb_cli.c`: PR 335's reader printer with the locals added, to compare with tests/ppdb_oracle.
