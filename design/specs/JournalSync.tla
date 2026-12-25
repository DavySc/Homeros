---------------------------- MODULE JournalSync ----------------------------
(***************************************************************************)
(* When the journals are made durable (main.c journals, journal.c         *)
(* journal_due).  Property, stated before the mechanism (Davy was told    *)
(* this on 2026-12-23): after a power loss at most about a second of       *)
(* typing is gone, in every buffer, also one no longer on screen.          *)
(*  Second   no change waits longer than Limit ticks for its sync          *)
(*  Quiet    with nothing waiting, the loop sleeps without a timeout       *)
(* Mechanism ("ok"): each turn of the loop syncs every journal that is due *)
(* and sleeps until the next one is, or until a key comes.  A tick is a    *)
(* tenth of a second or so; a turn takes no time, so a command that runs   *)
(* for a while adds its own length to the bound.                           *)
(* Broken variants, each must fail:                                        *)
(*  "current"  only the buffer on screen is looked at (main.c until then)  *)
(*  "poll"     the loop always sleeps with a timeout (fails Quiet)         *)
(*  "restart"  each new change starts the wait again                       *)
(***************************************************************************)
EXTENDS Integers
CONSTANTS Bufs, Limit, Variant
\* age: ticks since the oldest change not synced yet, -1 for none
VARIABLES age, wait, cur, pc, sleep
vars == <<age, wait, cur, pc, sleep>>
None == -1
\* wait: what journal_due counts from; "restart" is the only one where it is not age
Init == /\ age = [b \in Bufs |-> None] /\ wait = age /\ cur \in Bufs /\ pc = "turn" /\ sleep = None

Seen == IF Variant = "current" THEN {cur} ELSE Bufs
Turn == /\ pc = "turn" /\ pc' = "sleep"
        /\ LET due  == {b \in Seen : wait[b] >= Limit}
               left == {b \in Seen \ due : wait[b] # None}
           IN /\ age'  = [b \in Bufs |-> IF b \in due THEN None ELSE age[b]]
              /\ wait' = [b \in Bufs |-> IF b \in due THEN None ELSE wait[b]]
              /\ sleep' = IF left = {} THEN IF Variant = "poll" THEN Limit ELSE None
                          ELSE CHOOSE d \in 1..Limit : /\ \E b \in left : d = Limit - wait[b]
                                                       /\ \A b \in left : d <= Limit - wait[b]
        /\ UNCHANGED cur
\* a key wakes the loop: a change in the current buffer, or another one shown
Type == /\ pc = "sleep" /\ pc' = "turn"
        /\ age'  = [age  EXCEPT ![cur] = IF @ = None THEN 0 ELSE @]
        /\ wait' = [wait EXCEPT ![cur] = IF @ = None \/ Variant = "restart" THEN 0 ELSE @]
        /\ UNCHANGED <<cur, sleep>>
Show == pc = "sleep" /\ pc' = "turn" /\ cur' \in Bufs /\ UNCHANGED <<age, wait, sleep>>
\* time passes only while the loop sleeps; the timeout ends the sleep
Tick == /\ pc = "sleep"
        /\ LET up(f) == [b \in Bufs |-> IF f[b] = None THEN None ELSE f[b] + 1]
           IN age' = up(age) /\ wait' = up(wait)
        /\ sleep' = IF sleep = None THEN None ELSE sleep - 1
        /\ pc' = IF sleep = 1 THEN "turn" ELSE "sleep"
        /\ UNCHANGED cur
Next == Turn \/ Type \/ Show \/ Tick
Spec == Init /\ [][Next]_vars
Bound  == \A b \in Bufs : age[b] <= Limit + 1
Second == \A b \in Bufs : age[b] <= Limit
Quiet  == pc = "sleep" /\ (\A b \in Bufs : age[b] = None) => sleep = None
=============================================================================
