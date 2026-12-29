------------------------- MODULE InPlaceFollow ------------------------------
(* What the real save did, step by step, must be a path of SaveInPlace:     *)
(* save.py reads it from tests/test_file_save.c's log into T.               *)
EXTENDS SaveInPlace, Sequences, SaveInPlaceT
VARIABLES h, n

Same == UNCHANGED vars
\* how a save ended, as its caller sees it
Act(e) == CASE e = "Start" -> Start [] e = "Copy" -> Copy [] e = "Check" -> Check
            [] e = "Write" -> Write [] e = "Sync" -> Sync [] e = "Clean" -> Clean
            [] e = "ExtWrite" -> ExtWrite [] e = "ExtMove" -> ExtMove
            [] e = "Crash" -> IF pc = "idle" THEN Same ELSE Crash
            [] e = "Failed" -> Fail
            [] e = "Saved"  -> pc = "idle" /\ Same
            [] e = "Refuse" -> pc = "idle" /\ id /= seen /\ Same
TInit == Init /\ h \in T /\ n = 0
TNext == n < Len(h) /\ n' = n + 1 /\ h' = h /\ Act(h[n'])
Follows == n < Len(h) => ENABLED TNext
=============================================================================
