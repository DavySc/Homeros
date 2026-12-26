-------------------------------- MODULE Drag --------------------------------
(***************************************************************************)
(* The mouse holds a line between windows while the layout may change      *)
(* under it: a query's results open their window, a command or a finished *)
(* program closes one, the OS window changes size, another frame's tab    *)
(* page becomes current.  Those come from the loop between two mouse       *)
(* events, and any of them may free the window whose line is held (found  *)
(* on main 3002ae5f: a heap-use-after-free in jump_to_mouse(), 3 of 3     *)
(* runs under ASan).                                                       *)
(*                                                                         *)
(* Properties, stated before the mechanism:                               *)
(*  Live    a drag never moves the line of a window that is gone          *)
(*  Fresh   a drag never puts back sizes older than the last change of    *)
(*          the layout (it would undo that change)                        *)
(*  Back    with the pointer back where it was pressed, the line is where *)
(*          it was pressed, however far past the last window it went; so  *)
(*          is it after Esc                                                *)
(*  Done    the line is let go of in the end, though a release may be     *)
(*          lost (the compositor hides the window while the button is     *)
(*          down), as long as a key or a press follows                    *)
(*                                                                         *)
(* Mechanism (Variant "ok"): the press keeps the sizes of every window    *)
(* and which line it holds; every change of the layout that is not the    *)
(* drag's own clears what is held; so do the release, any key and a new   *)
(* press.  Sizes are one number here, where: how far the line is from     *)
(* where it was after the last other change.                              *)
(* Broken variants, each must fail TLC:                                    *)
(*  "keep"    a change of the layout clears nothing (main's: fails Live)  *)
(*  "closed"  only closing the held window clears it (fails Fresh)        *)
(*  "last"    a drag starts from the last drag's sizes (Neovim's: fails   *)
(*            Back, since what a neighbour's minimum stopped is lost)     *)
(*  "nokey"   a key does not let go (fails Done)                          *)
(***************************************************************************)
EXTENDS Integers
CONSTANTS Max, Budget, Variant

VARIABLES down, held, live, epoch, press, where, start, ptr, bad, used
vars == <<down, held, live, epoch, press, where, start, ptr, bad, used>>
\* live: the held line's window exists; epoch: layout changes so far, press
\* the one the held sizes are from; where: the line; start: where it was at
\* the press; ptr: the pointer, from the press

Init == /\ down = FALSE /\ held = FALSE /\ live = TRUE /\ epoch = 0 /\ press = 0
        /\ where = 0 /\ start = 0 /\ ptr = 0 /\ bad = {} /\ used = 0

Act == used < Budget /\ used' = used + 1
Clamp(x) == IF x > Max THEN Max ELSE IF x < -Max THEN -Max ELSE x

Press == /\ Act /\ ~down /\ down' = TRUE /\ held' = TRUE /\ live' = TRUE
         /\ press' = epoch /\ start' = where /\ ptr' = 0
         /\ UNCHANGED <<epoch, where, bad>>
\* the pointer is by cells from the press, maybe past what there is room for
Move == /\ Act /\ down
        /\ \E by \in -(Max + 1)..(Max + 1) :
             /\ ptr' = by
             /\ IF held
                THEN /\ bad' = bad \cup (IF live THEN {} ELSE {"gone"}) \cup (IF press = epoch THEN {} ELSE {"stale"})
                     /\ where' = IF Variant = "last" THEN Clamp(where + by - ptr) ELSE Clamp(start + by)
                ELSE UNCHANGED <<bad, where>>
        /\ UNCHANGED <<down, held, live, epoch, press, start>>
Release == /\ Act /\ down /\ down' = FALSE /\ held' = FALSE
           /\ UNCHANGED <<live, epoch, press, where, start, ptr, bad>>
\* the button's release never arrives
Lost == /\ Act /\ down /\ down' = FALSE
        /\ UNCHANGED <<held, live, epoch, press, where, start, ptr, bad>>
Esc == /\ held /\ held' = FALSE
       /\ where' = start
       /\ bad' = bad \cup (IF live THEN {} ELSE {"gone"}) \cup (IF press = epoch THEN {} ELSE {"stale"})
       /\ UNCHANGED <<down, live, epoch, press, start, ptr, used>>
Key == /\ held /\ held' = (Variant = "nokey")
       /\ UNCHANGED <<down, live, epoch, press, where, start, ptr, bad, used>>
Change == /\ Act /\ epoch' = epoch + 1 /\ where' = 0
          /\ \E closes \in BOOLEAN :
               /\ live' = (live /\ ~closes)
               /\ held' = (held /\ (Variant = "keep" \/ (Variant = "closed" /\ ~closes)))
          /\ UNCHANGED <<down, press, start, ptr, bad>>

Keys == IF Variant = "nokey" THEN Key ELSE Esc \/ Key
Next == Press \/ Move \/ Release \/ Lost \/ Keys \/ Change
Spec == Init /\ [][Next]_vars /\ WF_vars(Keys)

Live == "gone" \notin bad
Fresh == "stale" \notin bad
Back == held /\ ptr = 0 => where = start
Done == []<>~held
=============================================================================
