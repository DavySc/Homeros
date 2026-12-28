------------------------------ MODULE FileReload ----------------------------
(***************************************************************************)
(* An open file changed by another program ('autoread', Davy 2026-12-04,  *)
(* Neovim's buf_check_timestamp() reload) on the one event loop.          *)
(* Properties, stated before the mechanism:                                *)
(*  Fresh   once activity stops, a buffer with no unsaved changes holds   *)
(*          the file as it is, if there is one                             *)
(*  Kept    while the file is deleted, no read replaces the buffer's text, *)
(*          perhaps the last copy (Neovim's E211)                          *)
(*  Warned  a buffer with unsaved changes whose file changed is marked    *)
(*          for W11 once the loop has read the event                      *)
(*  Whole   the buffer never takes a file its writer is still writing     *)
(*          (review of PR 239: open(O_TRUNC) has an event of its own)     *)
(*  Own     our own save never marks the buffer or reads it again         *)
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
(*  "undonow"  that timer is due at once (Homeros before): the undo can   *)
(*             come between a writer's steps                                *)
(*  "nowait"   read at the event, no timer (PR 239's first version)       *)
(*  "slow"     a writer that pauses past the timer                        *)
(*  "empty"    a deleted file read as an empty one (Homeros before)       *)
(*  "ownsave"  our save leaves the identity as it was                     *)
(***************************************************************************)
EXTENDS Integers
CONSTANTS MaxOps, Variant
VARIABLES file, text, id, modified, changed, pending, ops, partial, armed, gone, ours
vars == <<file, text, id, modified, changed, pending, ops, partial, armed, gone, ours>>

Init == /\ file = 0 /\ text = 0 /\ id = 0 /\ modified = FALSE /\ changed = FALSE
        /\ pending = FALSE /\ ops = 0 /\ partial = FALSE /\ armed = FALSE /\ gone = FALSE
        /\ ours = 0   \* the file's version our last save (or load) left

\* The file's identity: every deleted file has the same one, so a file made
\* and deleted again unseen changes nothing.
Ident == IF gone THEN -1 ELSE file

\* settle: a deleted file keeps the text.
Read == /\ text' = (IF gone THEN (IF Variant = "empty" THEN 0 ELSE text) ELSE file)
        /\ id' = Ident /\ changed' = FALSE

\* Another program writes the file: open(O_TRUNC), then write and close.
OutsideTrunc == /\ ops < MaxOps /\ ~partial
                /\ file' = file + 1 /\ partial' = TRUE /\ pending' = TRUE /\ ops' = ops + 1 /\ gone' = FALSE
                /\ UNCHANGED <<text, id, modified, changed, armed>>
OutsideData == /\ partial
               /\ file' = file + 1 /\ partial' = FALSE /\ pending' = TRUE
               /\ UNCHANGED <<text, id, modified, changed, ops, armed, gone>>

\* Another program deletes the file.
OutsideDelete == /\ ops < MaxOps /\ ~partial /\ ~gone
                 /\ file' = file + 1 /\ gone' = TRUE /\ pending' = TRUE /\ ops' = ops + 1
                 /\ UNCHANGED <<text, id, modified, changed, partial, armed>>

\* The loop reads the watch's fd (core_watch).
Wake == /\ pending /\ pending' = FALSE
        /\ IF id = Ident THEN UNCHANGED <<text, id, changed, armed>>
           ELSE IF Variant = "nowait" /\ ~modified THEN Read /\ UNCHANGED armed
           ELSE /\ changed' = (changed \/ ~modified \/ Variant # "nowarn")
                /\ armed' = TRUE /\ UNCHANGED <<text, id>>
        /\ UNCHANGED <<file, modified, ops, partial, gone>>

\* The timer fires (settle).
Settle == /\ armed /\ (~partial \/ Variant = "slow") /\ armed' = FALSE
          /\ IF changed /\ ~modified /\ Variant # "warnonly" THEN Read
             ELSE UNCHANGED <<text, id, changed>>
          /\ UNCHANGED <<file, modified, pending, ops, partial, gone>>

Edit == /\ ~modified /\ ops < MaxOps
        /\ modified' = TRUE /\ text' = text + 100 /\ ops' = ops + 1
        /\ UNCHANGED <<file, id, changed, pending, partial, armed, gone>>

\* :w! (a plain :w over a changed file is refused): our write, its event.
Save == /\ modified /\ ~partial
        /\ file' = file + 1 /\ text' = file + 1 /\ id' = (IF Variant = "ownsave" THEN id ELSE file + 1)
        /\ ours' = file + 1
        /\ modified' = FALSE /\ changed' = FALSE /\ pending' = TRUE /\ gone' = FALSE
        /\ UNCHANGED <<ops, partial, armed>>

\* u back to the text before the edit (jdone sets the timer if marked).
Undo == /\ modified /\ ops < MaxOps
        /\ modified' = FALSE /\ ops' = ops + 1
        /\ armed' = (armed \/ (changed /\ Variant # "undo"))
        /\ IF Variant = "undonow" /\ changed THEN Read ELSE text' = text - 100 /\ UNCHANGED <<id, changed>>
        /\ UNCHANGED <<file, pending, partial, gone>>

Next == Save \/ (UNCHANGED ours /\ (OutsideTrunc \/ OutsideData \/ OutsideDelete \/ Wake \/ Settle \/ Edit \/ Undo))
Spec == Init /\ [][Next]_vars /\ WF_vars(UNCHANGED ours /\ Wake) /\ WF_vars(UNCHANGED ours /\ Settle)
        /\ WF_vars(Save) /\ WF_vars(UNCHANGED ours /\ OutsideData)

Fresh == <>[](~modified /\ ~gone => text = file)
Kept == [][gone /\ gone' /\ ~modified /\ ~modified' => text' = text]_vars
Warned == (modified /\ ~pending /\ id # Ident) => changed
Own == changed => file # ours
Whole == [][id' # id => ~partial']_vars
=============================================================================
