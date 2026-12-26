# Repro files for the review of PR 335

- `fake-csharp-ls.py`: a stand-in csharp-ls; put it on PATH as `csharp-ls` and pick a fault with `CSLS_MODE` (err, evil, null, err2, die, die2, slow, two).
- `drv.py MODE STEP...`: runs `build/san/homeros -t p/A.cs` in a terminal of its own in a new folder, types each step (`sleepN` waits N seconds, `<CR>` is Enter) and prints the sanitizer's and the editor's error lines. Finding 2: `PATH=dir-with-the-stand-in:$PATH python3 drv.py err ' mn' sleep3`.
- `flow_evil.txt`: finding 4, with `CSLS_MODE=evil` (`build/san/flow build/san/homeros flow_evil.txt`); it leaves `pwned.cs` beside the flow's folder.
- `Filters.cs`, `Nest.cs`, `flow_real.txt`, `flow_real2.txt`: the xunit files and flows run with the real csharp-ls 0.28.0 and dotnet 10 (finding 5); the flows copy projects from /tmp/rv, made with `dotnet new xunit`.
- `ppdb_cli.c`: prints a PDB as tests/ppdb_oracle does; compared with the oracle on 197 PDBs.
- `own-plants.txt`: the reviewer's plants, in the format of tests/plants.
