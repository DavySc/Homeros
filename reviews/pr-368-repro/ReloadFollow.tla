-------------------------- MODULE ReloadFollow --------------------------
(* What the real editor did with an open file under a random outside       *)
(* writer must be a path of FileReload, and the buffer's text and marks    *)
(* after each step must be the model's: T from tests/follow/reload.c.      *)
EXTENDS FileReload, Sequences, FileReloadT
VARIABLES h, n
\* loop_breakcheck read the watch before the key: a Wake, then the step
Seen == /\ pending /\ ~changed /\ pending' = FALSE /\ id # file /\ changed' = TRUE /\ armed' = TRUE
        /\ ops < MaxOps /\ ops' = ops + 1 /\ UNCHANGED <<file, id, partial, gone, ours>>
WEdit == Seen /\ ~modified /\ modified' = TRUE /\ text' = text + 100
WUndo == Seen /\ modified /\ modified' = FALSE /\ text' = text - 100
Act(e) ==
  CASE e = "OutsideTrunc" -> OutsideTrunc /\ UNCHANGED ours
    [] e = "OutsideData" -> OutsideData /\ UNCHANGED ours
    [] e = "OutsideDelete" -> OutsideDelete /\ UNCHANGED ours
    [] e = "Wake" -> Wake /\ UNCHANGED ours
    [] e = "Edit" -> (Edit /\ UNCHANGED ours) \/ WEdit
    [] e = "Undo" -> (Undo /\ UNCHANGED ours) \/ WUndo
    [] e = "Save" -> Save
    \* a turn of the loop: the timer may be due or not
    [] e = "Turn" -> (Settle /\ UNCHANGED ours) \/ (UNCHANGED vars)
    \* the timer is due and nothing is half written
    [] e = "Quiet" -> IF armed THEN Settle /\ UNCHANGED ours ELSE UNCHANGED vars
TInit == Init /\ h \in T /\ n = 0
TNext == /\ n < Len(h) /\ n' = n + 1 /\ h' = h /\ Act(h[n'][1])
         /\ h[n'][2] = text' /\ h[n'][3] = modified' /\ h[n'][4] = changed'
Follows == n < Len(h) => ENABLED TNext
=============================================================================
