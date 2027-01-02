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
(* The file is read before it is watched: a look right after the watch     *)
(* starts (Look, buf_load) marks what came between.  The file manager      *)
(* looks (MoveLook, oil.c's answer) and then moves the file (Move): by a   *)
(* rename, or by a copy where that is another file system, and a copy has  *)
(* another identity.  core_buf_rename takes that one for ours when the     *)
(* buffer is not marked and the length is the same (~odd); else the old    *)
(* one stays, so that the look when the new name is watched marks it.      *)
(* Hypothesis, not proved: the timer (100 ms) never fires between a       *)
(* writer's steps, so Settle needs ~partial; "slow" drops that, as a      *)
(* writer that pauses past 100 ms or writes for over a second does (the   *)
(* timer fires at least once a second, Davy 2026-12-12).                  *)
(* Accepted, and left out of "ok": a change of the same length between the *)
(* look and the move is taken for the copy ("late").  Not modelled: a      *)
(* buffer without a watch, a stat that fails, a copy of a file its writer  *)
(* is still writing (what he writes then goes to the file that is gone).   *)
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
(*  "unarmed"  the look after the load marks, but sets no timer (Homeros    *)
(*             before PR 372)                                               *)
(*  "anymove"  a move takes the identity whatever the length, and without  *)
(*             a look (Homeros before PR 372)                               *)
(*  "nolook"   PR 372's rule on the length alone, no look before the move  *)
(*  "late"     the accepted case above                                     *)
(***************************************************************************)
EXTENDS Integers
CONSTANTS MaxOps, Variant
\* pc: "load" (read, not watched yet), "idle" (the loop) or "move" (looked, not
\* moved yet); odd: the file's length is not the one in id.
VARIABLES file, text, id, modified, changed, pending, ops, partial, armed, gone, ours, pc, odd
vars == <<file, text, id, modified, changed, pending, ops, partial, armed, gone, ours, pc, odd>>

Init == /\ file = 0 /\ text = 0 /\ id = 0 /\ modified = FALSE /\ changed = FALSE
        /\ pending = FALSE /\ ops = 0 /\ partial = FALSE /\ armed = FALSE /\ gone = FALSE
        /\ ours = 0   \* the file's version our last save (or load) left
        /\ pc = "load" /\ odd = FALSE

\* The file's identity: every deleted file has the same one, so a file made
\* and deleted again unseen changes nothing.
Ident == IF gone THEN -1 ELSE file

\* settle: a deleted file keeps the text.
Read == /\ text' = (IF gone THEN (IF Variant = "empty" THEN 0 ELSE text) ELSE file)
        /\ id' = Ident /\ changed' = FALSE /\ odd' = FALSE

\* What another program does has an event once the file is watched; its write
\* leaves any length.
Event == pending' = (pending \/ pc # "load") /\ UNCHANGED pc
Outside == Event /\ odd' \in BOOLEAN /\ (pc = "move" /\ Variant # "late" => odd')

\* Another program writes the file: open(O_TRUNC), then write and close.
OutsideTrunc == /\ ops < MaxOps /\ ~partial
                /\ file' = file + 1 /\ partial' = TRUE /\ Outside /\ ops' = ops + 1 /\ gone' = FALSE
                /\ UNCHANGED <<text, id, modified, changed, armed>>
OutsideData == /\ partial
               /\ file' = file + 1 /\ partial' = FALSE /\ Outside
               /\ UNCHANGED <<text, id, modified, changed, ops, armed, gone>>

\* Another program deletes the file.
OutsideDelete == /\ ops < MaxOps /\ ~partial /\ ~gone
                 /\ file' = file + 1 /\ gone' = TRUE /\ Event /\ odd' = (id # -1) /\ ops' = ops + 1
                 /\ UNCHANGED <<text, id, modified, changed, partial, armed>>

\* The file compared with the identity (core_watch).
Compare == IF id = Ident THEN UNCHANGED <<text, id, changed, armed, odd>>
           ELSE IF Variant = "nowait" /\ ~modified THEN Read /\ UNCHANGED armed
           ELSE /\ changed' = (changed \/ ~modified \/ Variant # "nowarn")
                /\ armed' = (armed \/ pc # "load" \/ Variant # "unarmed") /\ UNCHANGED <<text, id, odd>>

\* The loop reads the watch's fd.
Wake == /\ pc = "idle" /\ pending /\ pending' = FALSE /\ Compare
        /\ UNCHANGED <<file, modified, ops, partial, gone, pc>>

\* The watch starts, then one look.
Look == /\ pc = "load" /\ pc' = "idle" /\ Compare
        /\ UNCHANGED <<file, modified, pending, ops, partial, gone>>

MoveLook == /\ pc = "idle" /\ ops < MaxOps /\ pc' = "move" /\ ops' = ops + 1
            /\ IF Variant \in {"nolook", "anymove"} THEN UNCHANGED <<text, id, changed, armed, odd, pending>>
               ELSE pending' = FALSE /\ Compare
            /\ UNCHANGED <<file, modified, partial, gone>>

\* A copy is a new version with the same text, so that text's number moves
\* with it, in the buffer too.  A renamed file is its old self (one another
\* program put in its place before that looks like a copy, and is judged so).
Move(copy) ==
  LET to == IF copy THEN file + 1 ELSE file
      with(v) == IF v = file THEN to ELSE IF v = file + 100 THEN to + 100 ELSE v
      take == ~changed /\ (Variant = "anymove" \/ (~odd /\ copy))
      seen == (IF take THEN to ELSE id) # to IN
  /\ pc = "move" /\ pc' = "idle"
  /\ IF gone THEN UNCHANGED <<file, text, id, changed, pending, armed, ours, odd>>   \* nothing to move
     ELSE /\ (copy => ~partial)
          /\ file' = to /\ text' = with(text) /\ ours' = with(ours)
          /\ id' = (IF take THEN to ELSE id) /\ odd' = (odd /\ ~take)
          /\ pending' = FALSE /\ changed' = (changed \/ seen) /\ armed' = (armed \/ seen)
  /\ UNCHANGED <<modified, ops, partial, gone>>

\* The timer fires (settle).
Settle == /\ pc = "idle" /\ armed /\ (~partial \/ Variant = "slow") /\ armed' = FALSE
          /\ IF changed /\ ~modified /\ Variant # "warnonly" THEN Read
             ELSE UNCHANGED <<text, id, changed, odd>>
          /\ UNCHANGED <<file, modified, pending, ops, partial, gone, pc>>

Edit == /\ pc = "idle" /\ ~modified /\ ops < MaxOps
        /\ modified' = TRUE /\ text' = text + 100 /\ ops' = ops + 1
        /\ UNCHANGED <<file, id, changed, pending, partial, armed, gone, pc, odd>>

\* :w! (a plain :w over a changed file is refused): our write, its event.
Save == /\ pc = "idle" /\ modified /\ ~partial
        /\ file' = file + 1 /\ text' = file + 1 /\ id' = (IF Variant = "ownsave" THEN id ELSE file + 1)
        /\ ours' = file + 1
        /\ modified' = FALSE /\ changed' = FALSE /\ pending' = TRUE /\ gone' = FALSE
        /\ odd' = FALSE /\ UNCHANGED <<ops, partial, armed, pc>>

\* u back to the text before the edit (jdone sets the timer if marked).
Undo == /\ pc = "idle" /\ modified /\ ops < MaxOps
        /\ modified' = FALSE /\ ops' = ops + 1
        /\ armed' = (armed \/ (changed /\ Variant # "undo"))
        /\ IF Variant = "undonow" /\ changed THEN Read ELSE text' = text - 100 /\ UNCHANGED <<id, changed, odd>>
        /\ UNCHANGED <<file, pending, partial, gone, pc>>

Moved == \E copy \in BOOLEAN : Move(copy)
Next == Save \/ Moved
        \/ (UNCHANGED ours /\ (OutsideTrunc \/ OutsideData \/ OutsideDelete \/ Look \/ Wake \/ Settle \/ Edit \/ Undo \/ MoveLook))
Spec == Init /\ [][Next]_vars /\ WF_vars(UNCHANGED ours /\ Wake) /\ WF_vars(UNCHANGED ours /\ Settle)
        /\ WF_vars(UNCHANGED ours /\ Look) /\ WF_vars(Moved)
        /\ WF_vars(Save) /\ WF_vars(UNCHANGED ours /\ OutsideData)

Fresh == <>[](~modified /\ ~gone => text = file)
Kept == [][gone /\ gone' /\ ~modified /\ ~modified' => text' = text]_vars
Warned == (modified /\ ~pending /\ pc = "idle" /\ id # Ident) => changed
Own == changed => file # ours
Whole == [][id' # id => ~partial']_vars
=============================================================================
