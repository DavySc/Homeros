Repro files of reviews/pr-186.md.

- probe.c: copy to tests/test_zzcs.c, `make test TESTS=zzcs`, then
  `ZF=<file> ZK=':Format\n' build/san/test_zzcs` feeds the keys to a real editor
  core and prints the text with its CRs, the message and the time.
- real.out: the cases through real `dotnet format` (SDK 10.0.404, nixpkgs
  dotnet-sdk_10) in a folder with `.editorconfig` (`indent_style = tab`).
- more.out: a fake dotnet that answers CR LF on a changed line of an LF file;
  a hanging dotnet (30 s); a stale copy.
- plants-own.txt / plants-own.out: my 8 planted bugs (5 not caught).
- plants-pr.txt / plants-pr.out: the PR's 6 new and 4 re-anchored plants (10 caught).
- plant.sh: applies each plant in the tree, runs its check, puts the tree back.
