-------------------------- MODULE ReloadFollow --------------------------
(* What the real editor did with an open file under a random outside       *)
(* writer must be a path of FileReload, and the buffer's text and marks    *)
(* after each step must be the model's: T from tests/follow/reload.c.      *)
EXTENDS FileReload, Sequences, FileReloadT
VARIABLES h, n
Act(e) ==
  CASE e = "Look" -> Look /\ UNCHANGED ours
    [] e = "MoveLook" -> MoveLook /\ UNCHANGED ours
    [] e = "Rename" -> Move(FALSE)
    [] e = "Copy" -> Move(TRUE)
    [] e = "OutsideTrunc" -> OutsideTrunc /\ UNCHANGED ours
    [] e = "OutsideData" -> OutsideData /\ UNCHANGED ours
    [] e = "OutsideDelete" -> OutsideDelete /\ UNCHANGED ours
    [] e = "Wake" -> Wake /\ UNCHANGED ours
    [] e = "Edit" -> Edit /\ UNCHANGED ours
    [] e = "Undo" -> Undo /\ UNCHANGED ours
    [] e = "Save" -> Save
    \* a turn of the loop: the timer may be due or not
    [] e = "Turn" -> (Settle /\ UNCHANGED ours) \/ (UNCHANGED vars)
    \* the timer is due and nothing is half written
    [] e = "Quiet" -> IF armed THEN Settle /\ UNCHANGED ours ELSE UNCHANGED vars
TInit == Init /\ h \in T /\ n = 0
TNext == /\ n < Len(h) /\ n' = n + 1 /\ h' = h /\ Act(h[n'][1])
         /\ h[n'][2] = text' /\ h[n'][3] = modified' /\ h[n'][4] = changed'
         /\ h[n'][5] = odd'
\* every branch must go on, so this holds only while a step's outcome is fixed by what is seen
Follows == n < Len(h) => ENABLED TNext
=============================================================================
