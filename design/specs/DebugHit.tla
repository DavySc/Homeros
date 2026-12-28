-------------------------------- MODULE DebugHit --------------------------------
(* Threads that come to a breakpoint while the debugger can report one stop at a time
   (dbg/engine.c on dbg/win/target.c).

   Property, stated before the mechanism:
     Told   no thread runs the instruction under a breakpoint without a stop having been
            reported for it there since it came: no hit is lost (told in the model is
            taken back when the thread comes to the breakpoint again; the engine takes it
            back when all threads run, which is before)
     Again  a thread the user moved onto the breakpoint (Set Next Statement) does not stop
            there before it has run on: it stands where the user put it, as at a stop
            reported there (Visual Studio and gdb step over a breakpoint where they resume)

   What makes it hard. To let a thread go on from a breakpoint the debugger takes the trap
   out and runs that thread's instruction alone; it must do so for every thread whose stop
   has been reported, or the thread hits the same breakpoint again without having moved.
   But a thread can stand on the breakpoint's address in three ways: its stop there was
   reported; it ran the trap while another thread's stop was reported, and was put back
   (its own event is still on the way, and is dropped if it comes while the trap is out);
   or it was frozen by another thread's stop just as it arrived, the trap not yet run.
   Its registers are the same in all three.

   Mechanism. The engine keeps, per thread, whether a stop at the place it stands on has
   been reported (told), and steps off only those threads. The others run into the planted
   trap, and their stop comes.

   Variants that must fail:
     "position"  every thread that stands on the breakpoint is stepped off (RAD's rule; RAD
                 does not put threads back, so the second way reports there, the third is lost)
     "owed"      every thread but those put back is stepped off: the third way is lost
     "kept"      told is not taken back when the thread runs on: it comes again, is frozen
                 before the trap, and counts as told
     "untold"    a thread moved is not counted told where it now stands: moved onto the
                 breakpoint, it runs into the trap there and stops at once *)
CONSTANTS Threads, Variant

VARIABLES pos,      \* per thread: "away", "on" the breakpoint's address, or "behind" the trap byte it has run
          pending,  \* per thread: its trap event has not been handed to the debugger yet (it runs nothing meanwhile)
          told,     \* per thread: what the engine keeps: a stop where it stands has been reported
          seen,     \* per thread: what is true: a stop has been reported for it since it came to the breakpoint
          owed,     \* per thread: it was put back onto the trap
          mode,     \* "stopped", "run", or the thread that runs one instruction alone
          missed,   \* a thread has run the breakpoint's instruction untold
          put       \* per thread: the user moved it onto the breakpoint, and it has not run on
vars == <<pos, pending, told, seen, owed, mode, missed, put>>

All(v) == [t \in Threads |-> v]
Init == pos = All("away") /\ pending = All(FALSE) /\ told = All(FALSE) /\ seen = All(FALSE) /\ owed = All(FALSE) /\ mode = "run" /\ missed = FALSE /\ put = All(FALSE)

\* running with the trap planted: a thread comes to the breakpoint; then it runs the trap byte
Arrive(t) == mode = "run" /\ pos[t] = "away" /\ pos' = [pos EXCEPT ![t] = "on"] /\ told' = [told EXCEPT ![t] = told[t] /\ Variant = "kept"]
             /\ seen' = [seen EXCEPT ![t] = FALSE] /\ UNCHANGED <<pending, owed, mode, missed, put>>
Trap(t) == mode = "run" /\ pos[t] = "on" /\ ~pending[t] /\ pos' = [pos EXCEPT ![t] = "behind"]
           /\ pending' = [pending EXCEPT ![t] = TRUE] /\ UNCHANGED <<told, seen, owed, mode, missed, put>>

\* Windows hands over one event. With the trap planted it is this thread's stop: reported, and every other thread
\* that has run the trap is put back. With the trap out (another thread's step) it is late and dropped.
Event(t) == /\ pending[t] /\ mode # "stopped" /\ pending' = [pending EXCEPT ![t] = FALSE]
            /\ IF mode = "run"
               THEN /\ mode' = "stopped" /\ told' = [told EXCEPT ![t] = TRUE] /\ seen' = [seen EXCEPT ![t] = TRUE]
                    /\ pos' = [u \in Threads |-> IF pos[u] = "behind" THEN "on" ELSE pos[u]]
                    /\ owed' = [u \in Threads |-> IF u = t THEN FALSE ELSE owed[u] \/ pos[u] = "behind"]
               ELSE UNCHANGED <<mode, told, seen, pos, owed>>
            /\ UNCHANGED <<missed, put>>

Stuck(t) == pos[t] = "on" /\ CASE Variant = "position" -> TRUE
                               [] Variant = "owed" -> ~owed[t]
                               [] OTHER -> told[t]
\* the user goes on: a stuck thread runs its instruction alone, the trap out; with none stuck all run, the trap planted
Resume == /\ mode = "stopped"
          /\ \/ \E t \in Threads : Stuck(t) /\ mode' = t
             \/ (\A t \in Threads : ~Stuck(t)) /\ mode' = "run"
          /\ UNCHANGED <<pos, pending, told, seen, owed, missed, put>>
Step(t) == /\ mode = t /\ ~pending[t] /\ pos' = [pos EXCEPT ![t] = "away"] /\ mode' = "stopped"
           /\ missed' = (missed \/ ~seen[t]) /\ owed' = [owed EXCEPT ![t] = FALSE] /\ put' = [put EXCEPT ![t] = FALSE]
           /\ UNCHANGED <<pending, told, seen>>
\* Set Next Statement, while stopped: the user moves a thread whose event is not on the way (the one whose stop was
\* reported, ask.c's ASK_GOTO) onto the breakpoint's address or away from it; the engine counts it told where it now
\* stands, and the user sees it there
Goto(t) == /\ mode = "stopped" /\ ~pending[t]
           /\ \E p \in {"away", "on"} : pos' = [pos EXCEPT ![t] = p] /\ put' = [put EXCEPT ![t] = p = "on"]
           /\ told' = [told EXCEPT ![t] = Variant # "untold"] /\ seen' = [seen EXCEPT ![t] = TRUE]
           /\ owed' = [owed EXCEPT ![t] = FALSE] /\ UNCHANGED <<pending, mode, missed>>

Next == Resume \/ \E t \in Threads : Arrive(t) \/ Trap(t) \/ Event(t) \/ Step(t) \/ Goto(t)
\* Windows hands over every event in the end, the user goes on, a step runs
Spec == Init /\ [][Next]_vars /\ WF_vars(Resume) /\ \A t \in Threads : SF_vars(Event(t)) /\ WF_vars(Step(t))

\* no thread waits for good with its event unread, and no lone step goes on for good
Heard == \A t \in Threads : (pending[t] ~> ~pending[t]) /\ (mode = t ~> mode # t)
Told == ~missed
Again == \A t \in Threads : put[t] => ~pending[t]
\* while stopped every thread shows the program's own registers
Settled == mode = "stopped" => \A t \in Threads : pos[t] # "behind"
=============================================================================
