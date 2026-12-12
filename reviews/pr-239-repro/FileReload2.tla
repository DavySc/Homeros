------------------------------ MODULE FileReload2 ----------------------------
(***************************************************************************)
(* An open file changed by another program ('autoread', Davy 2026-12-04,  *)
(* Neovim's buf_check_timestamp() reload) on the one event loop.          *)
(* Properties, stated before the mechanism:                                *)
(*  Fresh   once activity stops, a buffer with no unsaved changes holds   *)
(*          the file as it is                                              *)
(*  Warned  a buffer with unsaved changes whose file changed is marked    *)
(*          for W11 once the loop has read the event                      *)
(* Mechanism ("ok"): the file is watched from its load; a watch event     *)
(* read by the loop compares the file with the identity the buffer was   *)
(* read or saved at; on a difference a buffer without changes is read     *)
(* again (identity updated), one with changes is marked; our own save     *)
(* updates the identity, so its event changes nothing.                    *)
(* Broken variants, each must fail:                                        *)
(*  "warnonly" every difference is only marked (Homeros before this)      *)
(*  "nowarn"   a buffer with changes is not marked                        *)
(*  "undo"     the ok mechanism, but an undo back to no changes reads     *)
(*             nothing: the text waits for the next event (Neovim waits   *)
(*             for its next check the same way); records the gap.        *)
(***************************************************************************)
EXTENDS Naturals
CONSTANTS MaxOps, Variant
VARIABLES file, text, id, modified, changed, pending, ops, partial
vars == <<file, text, id, modified, changed, pending, ops, partial>>

Init == /\ file = 0 /\ text = 0 /\ id = 0 /\ modified = FALSE
        /\ changed = FALSE /\ pending = FALSE /\ ops = 0 /\ partial = FALSE

\* Another program writes the file as open(O_TRUNC), write, close do: the
\* truncation is a change of its own with its own event (review of PR 239).
OutsideTrunc == /\ ops < MaxOps /\ ~partial
                /\ file' = file + 1 /\ partial' = TRUE /\ pending' = TRUE /\ ops' = ops + 1
                /\ UNCHANGED <<text, id, modified, changed>>
OutsideData == /\ partial
               /\ file' = file + 1 /\ partial' = FALSE /\ pending' = TRUE
               /\ UNCHANGED <<text, id, modified, changed, ops>>
Outside == OutsideTrunc \/ OutsideData

\* The loop reads the watch's fd (core_watch).
Wake == /\ pending /\ pending' = FALSE
        /\ IF id = file THEN UNCHANGED <<text, id, changed>>
           ELSE IF ~modified /\ Variant # "warnonly"
                THEN text' = file /\ id' = file /\ changed' = FALSE
                ELSE (changed' = (changed \/ Variant # "nowarn")) /\ UNCHANGED <<text, id>>
        /\ UNCHANGED <<file, modified, ops, partial>>

Edit == /\ ~modified /\ ops < MaxOps
        /\ modified' = TRUE /\ text' = text + 100 /\ ops' = ops + 1
        /\ UNCHANGED <<file, id, changed, pending, partial>>

\* :w! (a plain :w over a changed file is refused): our write, its event.
Save == /\ modified
        /\ file' = file + 1 /\ text' = file + 1 /\ id' = file + 1
        /\ modified' = FALSE /\ changed' = FALSE /\ pending' = TRUE
        /\ ~partial /\ UNCHANGED <<ops, partial>>

Undo == /\ Variant = "undo" /\ modified /\ ops < MaxOps
        /\ modified' = FALSE /\ text' = text - 100 /\ ops' = ops + 1
        /\ UNCHANGED <<file, id, changed, pending, partial>>

Next == Outside \/ Wake \/ Edit \/ Save \/ Undo
Spec == Init /\ [][Next]_vars /\ WF_vars(Wake) /\ WF_vars(Save) /\ WF_vars(OutsideData)

Fresh == <>[](~modified => text = file)
\* the buffer never shows a file a writer was still writing
Whole == [][partial' /\ ~modified' => text' = text]_vars
Warned == (modified /\ ~pending /\ id # file) => changed
=============================================================================
