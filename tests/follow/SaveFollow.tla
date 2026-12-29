----------------------------- MODULE SaveFollow -----------------------------
(* What the real save did, step by step, must be a path of Save: save.py   *)
(* reads it from tests/test_file_save.c's log into T.                       *)
EXTENDS Save, Sequences, SaveT
VARIABLES h, n

Same == UNCHANGED vars
\* The steps by name, then how the save ended, as its caller sees it.
Act(e) ==
  CASE e = "Start" -> Start /\ ~force' [] e = "Check" -> Check [] e = "WriteTmp" -> WriteTmp
    [] e = "Swap" -> Swap [] e = "SyncDir" -> SyncDir [] e = "Unsynced" -> SyncFail [] e \in {"ExtWrite", "ExtMove"} -> ExtWrite [] e = "ExtDelete" -> ExtDelete
    [] e = "Reload" -> Reload
    [] e = "Crash" -> IF pc = "idle" THEN Same ELSE Crash
    [] e = "Failed" -> IF pc = "idle" THEN told = "err" /\ Same ELSE Fail
    [] OTHER -> pc = "idle" /\ told = [Saved |-> "ok", Refuse |-> "changed", Kept |-> "kept"][e] /\ Same
TInit == Init /\ h \in T /\ n = 0
TNext == n < Len(h) /\ n' = n + 1 /\ h' = h /\ Act(h[n'])
Follows == n < Len(h) => ENABLED TNext
=============================================================================
