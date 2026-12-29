--------------------------- MODULE JournalFollow ---------------------------
(* What the real journal did, step by step, with failing writes, cuts and  *)
(* syncs, must be a path of Journal, and what a kill would give back after *)
(* each step must be the model's mem: T from tests/follow/journal.c.        *)
EXTENDS Journal, Sequences, JournalT
VARIABLES h, n

\* the steps by name; one that failed says E297 and one that did not, does not
Act(e) ==
  CASE e = "Edit" -> Edit [] e = "Save" -> Save
    [] e = "Record" -> Record /\ written' = text' [] e = "RecordFail" -> Record /\ based' = FALSE
    [] e = "Trunc" -> Trunc /\ pc' = "fill" [] e = "TruncFail" -> Trunc /\ pc' = "idle"
    [] e = "Fill" -> Fill /\ based' [] e = "FillFail" -> Fill /\ pc' = "idle"
    [] e = "Sync" -> Sync /\ ~bad' [] e = "SyncFail" -> Sync /\ bad' /\ told' = text
TInit == Init /\ h \in T /\ n = 0
TNext == /\ n < Len(h) /\ n' = n + 1 /\ h' = h /\ Act(h[n'][1])
         /\ h[n'][2] \in {mem', 99}     \* 99: not looked at
Follows == n < Len(h) => ENABLED TNext
=============================================================================
