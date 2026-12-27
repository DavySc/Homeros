------------------------------- MODULE Every -------------------------------
(***************************************************************************)
(* A page of GitHub or Azure DevOps that changes by itself, a build that   *)
(* runs (src/git/page.c, tick): a timer reads it again while a window      *)
(* shows it.  Forge.tla has what a reading and a change do; here only when *)
(* the timer starts one.                                                   *)
(* Properties, stated before the mechanism:                                *)
(*  One     at most one timer runs                                         *)
(*  Alone   the timer starts no reading beside a reading or a change       *)
(*  Quiet   it starts none for a page in no window                         *)
(*  Fresh   a page that says its build runs and stays in a window is read  *)
(*          again and again                                                *)
(*  Ends    with no such page in a window the timer stops, so an editor    *)
(*          that waits does nothing                                        *)
(* Mechanism ("ok"): the timer fires once; if a window shows a page that   *)
(* changes it is set again, and reads the page unless it is being read or  *)
(* a change is out.  It is set when a page read comes on screen, and when  *)
(* the cursor comes to a page.                                             *)
(* Broken variants, each must fail:                                        *)
(*  "beside"  it reads while a change is out                               *)
(*  "hidden"  it reads a page that no window shows                         *)
(*  "cursor"  it is set only where the cursor is                           *)
(*  "lost"    a reading without an answer is the last                      *)
(*  "many"    each start sets another one                                  *)
(***************************************************************************)
EXTENDS Naturals
CONSTANT Variant
VARIABLES runs,     \* the build runs, at the site
          every,    \* the page on screen is to be read again
          said,     \* the last answer that came said that it runs
          shown,    \* a window shows the page
          cursor,   \* the cursor is in it
          timers, reading, sending,
          bad       \* the timer read a page beside something, or a hidden one
vars == <<runs, every, said, shown, cursor, timers, reading, sending, bad>>

Init == /\ runs = TRUE /\ every = FALSE /\ said = FALSE /\ shown = TRUE /\ cursor = TRUE /\ timers = 0
        /\ reading = TRUE /\ sending = FALSE /\ bad = "no"

Start(on, t) == IF on /\ (t = 0 \/ Variant = "many") THEN t + 1 ELSE t

\* the build ends, or its failed jobs run again
Site == runs' = ~runs /\ UNCHANGED <<every, said, shown, cursor, timers, reading, sending, bad>>
Hide == shown /\ shown' = FALSE /\ cursor' = FALSE /\ UNCHANGED <<runs, every, said, timers, reading, sending, bad>>
Leave == cursor /\ cursor' = FALSE /\ UNCHANGED <<runs, every, said, shown, timers, reading, sending, bad>>
Come == /\ ~cursor /\ cursor' = TRUE /\ shown' = TRUE /\ timers' = Start(every, timers)
        /\ UNCHANGED <<runs, every, said, reading, sending, bad>>
Again == cursor /\ ~reading /\ ~sending /\ reading' = TRUE /\ UNCHANGED <<runs, every, said, shown, cursor, timers, sending, bad>>
Send == cursor /\ ~reading /\ ~sending /\ sending' = TRUE /\ UNCHANGED <<runs, every, said, shown, cursor, timers, reading, bad>>
Sent == sending /\ sending' = FALSE /\ UNCHANGED <<runs, every, said, shown, cursor, timers, reading, bad>>
\* the site answers, or it does not and the page says so
Read == /\ reading /\ reading' = FALSE
        /\ \/ every' = runs /\ said' = runs
           \/ every' = (every /\ Variant # "lost") /\ said' = said
        /\ timers' = Start(every' /\ (cursor \/ Variant # "cursor"), timers)
        /\ UNCHANGED <<runs, shown, cursor, sending, bad>>
Tick == /\ timers > 0
        /\ LET on == every /\ (shown \/ Variant = "hidden")
               go == on /\ ~reading /\ (~sending \/ Variant = "beside")
           IN /\ timers' = IF on THEN timers ELSE timers - 1
              /\ reading' = (reading \/ go)
              /\ bad' = IF go /\ sending THEN "beside" ELSE IF go /\ ~shown THEN "hidden" ELSE bad
        /\ UNCHANGED <<runs, every, said, shown, cursor, sending>>

Next == Site \/ Hide \/ Leave \/ Come \/ Again \/ Send \/ Sent \/ Read \/ Tick
Spec == Init /\ [][Next]_vars /\ WF_vars(Tick) /\ WF_vars(Read) /\ WF_vars(Sent)

One == timers <= 1
Alone == bad # "beside"
Quiet == bad # "hidden"
Fresh == <>[](shown /\ said /\ ~sending) => []<>reading
Ends == <>[](~shown) => <>[](timers = 0)
=============================================================================
