------------------------------ MODULE FileReload ----------------------------
(***************************************************************************)
(* An open file changed by another program ('autoread', Davy 2026-12-04,  *)
(* Neovim's buf_check_timestamp() reload) on the one event loop.          *)
(* Properties, stated before the mechanism:                                *)
(*  Fresh   once activity stops, a buffer with no unsaved changes holds   *)
(*          the file as it is                                              *)
(*  Warned  a buffer with unsaved changes whose file changed is marked    *)
(*          for W11 once the loop has read the event                      *)
(*  Whole   the buffer never takes a file its writer is still writing     *)
(*          (review of PR 239: open(O_TRUNC) has an event of its own)     *)
(* The writer: truncate, then data, each with its event.                   *)
(* Mechanism ("ok"): the file is watched from its load; a watch event     *)
(* read by the loop compares the file with the identity the buffer was   *)
(* read or saved at; on a difference the buffer is marked and a timer is  *)
(* set again (core_watch); when it fires, a marked buffer without changes *)
(* is read again (settle).  An undo back to no changes sets the timer     *)
(* too.  Our own save updates the identity, so its event changes nothing. *)
(* Hypothesis, not proved: the timer (100 ms) never fires between a       *)
(* writer's steps, so Settle needs ~partial; "slow" drops that, as a      *)
(* writer that pauses past 100 ms or writes for over a second does (the   *)
(* timer fires at least once a second, Davy 2026-12-12).                  *)
(* Broken variants, each must fail:                                        *)
(*  "warnonly" a marked buffer is never read again (Homeros before)       *)
(*  "nowarn"   a buffer with changes is not marked                        *)
(*  "undo"     an undo back to no changes sets no timer                   *)
(*  "nowait"   read at the event, no timer (PR 239's first version)       *)
(*  "slow"     a writer that pauses past the timer                        *)
(***************************************************************************)
EXTENDS Naturals
CONSTANTS MaxOps, Variant
VARIABLES file, text, id, modified, changed, pending, ops, partial, armed
vars == <<file, text, id, modified, changed, pending, ops, partial, armed>>

Init == /\ file = 0 /\ text = 0 /\ id = 0 /\ modified = FALSE /\ changed = FALSE
        /\ pending = FALSE /\ ops = 0 /\ partial = FALSE /\ armed = FALSE

Read == text' = file /\ id' = file /\ changed' = FALSE

\* Another program writes the file: open(O_TRUNC), then write and close.
OutsideTrunc == /\ ops < MaxOps /\ ~partial
                /\ file' = file + 1 /\ partial' = TRUE /\ pending' = TRUE /\ ops' = ops + 1
                /\ UNCHANGED <<text, id, modified, changed, armed>>
OutsideData == /\ partial
               /\ file' = file + 1 /\ partial' = FALSE /\ pending' = TRUE
               /\ UNCHANGED <<text, id, modified, changed, ops, armed>>

\* The loop reads the watch's fd (core_watch).
Wake == /\ pending /\ pending' = FALSE
        /\ IF id = file THEN UNCHANGED <<text, id, changed, armed>>
           ELSE IF Variant = "nowait" /\ ~modified THEN Read /\ UNCHANGED armed
           ELSE /\ changed' = (changed \/ ~modified \/ Variant # "nowarn")
                /\ armed' = TRUE /\ UNCHANGED <<text, id>>
        /\ UNCHANGED <<file, modified, ops, partial>>

\* The timer fires (settle).
Settle == /\ armed /\ (~partial \/ Variant = "slow") /\ armed' = FALSE
          /\ IF changed /\ ~modified /\ Variant # "warnonly" THEN Read
             ELSE UNCHANGED <<text, id, changed>>
          /\ UNCHANGED <<file, modified, pending, ops, partial>>

Edit == /\ ~modified /\ ops < MaxOps
        /\ modified' = TRUE /\ text' = text + 100 /\ ops' = ops + 1
        /\ UNCHANGED <<file, id, changed, pending, partial, armed>>

\* :w! (a plain :w over a changed file is refused): our write, its event.
Save == /\ modified /\ ~partial
        /\ file' = file + 1 /\ text' = file + 1 /\ id' = file + 1
        /\ modified' = FALSE /\ changed' = FALSE /\ pending' = TRUE
        /\ UNCHANGED <<ops, partial, armed>>

\* u back to the text before the edit (jdone sets the timer if marked).
Undo == /\ modified /\ ops < MaxOps
        /\ modified' = FALSE /\ text' = text - 100 /\ ops' = ops + 1
        /\ armed' = (armed \/ (changed /\ Variant # "undo"))
        /\ UNCHANGED <<file, id, changed, pending, partial>>

Next == OutsideTrunc \/ OutsideData \/ Wake \/ Settle \/ Edit \/ Save \/ Undo
Spec == Init /\ [][Next]_vars /\ WF_vars(Wake) /\ WF_vars(Settle) /\ WF_vars(Save)
        /\ WF_vars(OutsideData)

Fresh == <>[](~modified => text = file)
Warned == (modified /\ ~pending /\ id # file) => changed
Whole == [][id' # id => ~partial']_vars
=============================================================================
