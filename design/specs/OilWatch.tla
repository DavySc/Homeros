------------------------------ MODULE OilWatch ------------------------------
(***************************************************************************)
(* The file manager's buffer following its folder (PR 206, oil.nvim's     *)
(* watch_for_changes) on the one event loop.                               *)
(* Property, stated before the mechanism:                                  *)
(*  Truthful  once activity stops, a shown buffer with no unsaved edits    *)
(*            lists the folder as it is, changes from outside included     *)
(* Mechanism ("ok"): showing the buffer first adds the folder's watch,    *)
(* then reads the folder; a watch event read by the loop reads the folder *)
(* again unless the buffer has unsaved edits (their events are dropped,   *)
(* as oil.nvim drops them); a hidden buffer gives its watch back and is   *)
(* read again when shown; saving or :e! reads the folder, and so does an  *)
(* undo back to no unsaved edits (Davy, 2026-12-23), as a file's does     *)
(* (FileReload.tla).                                                       *)
(* Broken variants, each must fail:                                        *)
(*  "readfirst" the folder is read before the watch is added, so a change *)
(*              between the two has no event                              *)
(*  "noreread"  a buffer shown again keeps its old listing                *)
(*  "undo"      an undo back to no unsaved edits reads nothing: the       *)
(*              listing waits for the next event (oil.nvim, and Homeros   *)
(*              before)                                                    *)
(***************************************************************************)
EXTENDS Naturals
CONSTANTS MaxOps, Variant
VARIABLES dir, listed, shown, step, watched, pending, modified, ops
vars == <<dir, listed, shown, step, watched, pending, modified, ops>>

Init == /\ dir = 0 /\ listed = 0 /\ shown = FALSE /\ step = 0
        /\ watched = FALSE /\ pending = FALSE /\ modified = FALSE /\ ops = 0

\* Another program makes, deletes or renames a file in the folder.
Outside == /\ ops < MaxOps
           /\ dir' = dir + 1 /\ ops' = ops + 1
           /\ pending' = (pending \/ watched)
           /\ UNCHANGED <<listed, shown, step, watched, modified>>

\* SPC e, -, C-^ or :b: the buffer goes on screen in two steps.
Show == /\ ~shown /\ step = 0 /\ ops < MaxOps
        /\ shown' = TRUE /\ step' = 1 /\ ops' = ops + 1
        /\ UNCHANGED <<dir, listed, watched, pending, modified>>

First == /\ step = 1 /\ step' = 2
         /\ IF Variant = "readfirst"
            THEN (listed' = IF modified THEN listed ELSE dir) /\ UNCHANGED <<watched, pending>>
            ELSE watched' = TRUE /\ UNCHANGED <<listed, pending>>
         /\ UNCHANGED <<dir, shown, modified, ops>>

Second == /\ step = 2 /\ step' = 0
          /\ IF Variant = "readfirst"
             THEN watched' = TRUE /\ UNCHANGED listed
             ELSE (listed' = IF modified \/ Variant = "noreread" THEN listed ELSE dir) /\ UNCHANGED watched
          /\ UNCHANGED <<dir, shown, pending, modified, ops>>

\* Another buffer in its window: the watch goes back (file_unwatch).
Hide == /\ shown /\ step = 0 /\ ops < MaxOps
        /\ shown' = FALSE /\ watched' = FALSE /\ pending' = FALSE /\ ops' = ops + 1
        /\ UNCHANGED <<dir, listed, step, modified>>

\* The loop reads the watch's fd (core_watch, then tools_watch).
Wake == /\ pending
        /\ pending' = FALSE
        /\ listed' = IF modified THEN listed ELSE dir
        /\ UNCHANGED <<dir, shown, step, watched, modified, ops>>

Edit == /\ shown /\ step = 0 /\ ~modified /\ ops < MaxOps
        /\ modified' = TRUE /\ ops' = ops + 1
        /\ UNCHANGED <<dir, listed, shown, step, watched, pending>>

\* :w and y, or :e!: the folder is read.
Save == /\ modified
        /\ modified' = FALSE /\ listed' = dir
        /\ UNCHANGED <<dir, shown, step, watched, pending, ops>>

Undo == /\ shown /\ step = 0 /\ modified /\ ops < MaxOps
        /\ modified' = FALSE /\ ops' = ops + 1
        /\ listed' = IF Variant = "undo" THEN listed ELSE dir
        /\ UNCHANGED <<dir, shown, step, watched, pending>>

Next == Outside \/ Show \/ First \/ Second \/ Hide \/ Wake \/ Edit \/ Save \/ Undo
Spec == Init /\ [][Next]_vars /\ WF_vars(First) /\ WF_vars(Second) /\ WF_vars(Wake) /\ WF_vars(Save)

Truthful == <>[]((shown /\ step = 0 /\ ~modified) => listed = dir)
=============================================================================
