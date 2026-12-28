------------------------------- MODULE DebugRun -------------------------------
(* One run of the target under process control on Windows (dbg/win/target.c), seen at one code
   address X where the debugger may plant a breakpoint instruction ("trap"), with several
   target threads.

   Properties, stated before the mechanism:
     Clean      while the target is stopped its memory holds the program's own bytes: a reader
                never sees a trap byte, and nothing has to remember which traps are "in"
     Whole      no thread ever goes on from X+1 after executing a trap byte: the instruction the
                trap byte replaced runs, whole, before the thread moves on
     Reported   a stop the debugger reports for a trap names a thread that stands at X with the
                program's instruction still to run
     Once       no thread is put back onto an instruction it has already run
     Frozen     while the target is stopped no thread executes anything
     Patched    the target's memory is written only while no thread can execute (Davy, 2026-12-23: F9
                while the program runs works at once, as in Visual Studio)
     Asked      a halt and a change suspend every thread, one that is still starting too
     Planted    while the target runs, the trap is in exactly when X is a breakpoint: one set during
                the run is there, one cleared is gone
     Ends       a halt ends in a stop, and a change of the breakpoints lets the threads go again (attached too)

   Given up: Settled, "while the target is stopped no thread stands behind a trap byte: every thread's
   registers are the program's". Windows hands over one debug event of a process at a time, and a
   thread that has executed a trap byte may not even have queued its event when another thread's
   event (or a halt) stops the target. Its event comes in some later run, and until then the thread
   is seen one byte behind the trap. The system can tell that a thread is inside an exception (Flag;
   GetThreadContext with CONTEXT_EXCEPTION_REQUEST), and the first mechanism put every such thread
   that stood one byte behind a trap back onto it at the stop. But a thread can be inside another
   exception there: when the instruction under the trap is one byte long, a thread that ran it
   before the trap was written stands at X+1, and its next instruction can fault (a page of code that
   the system has to bring in again after the trap byte was written into it). Put back, it runs the
   instruction at X a second time. On Windows this happened about once in 3,000 stops with three
   threads on one breakpoint; with Flag the model shows it (Run_flag_twice).

   Mechanism. Resume writes the trap bytes, then lets the threads go (ContinueDebugEvent for
   a stop that came from an event, ResumeThread after a halt). Every stop (an event for a trap
   of this run; a halt, which suspends every thread) takes the trap bytes out. Only an event puts
   its thread back on X, for only the event says that the thread ran the trap byte; when X is a
   trap of this run the target stops and the event is held, not continued, which keeps every
   thread still; when it is not (and the program's own byte there is no breakpoint) the event is
   from an earlier run and the target runs on. A thread whose event has not been answered executes
   nothing. SuspendThread only asks: a thread can run on for a moment after it returns, and
   GetThreadContext returns once the thread has stopped ("The SuspendThread function suspends a
   thread, but it does so asynchronously", The Old New Thing), so a halt suspends every thread,
   then waits for each before the stop (Run_nowait: the stop at once; CI's debug-windows job once
   saw the target move while stopped, in round 6,851 of 10,000).

   A breakpoint set or cleared during a run (Change) holds every thread as a halt does, waits for
   each, writes the byte and lets them go, and no stop is reported.  A thread that ran the trap byte
   just before it was taken out has its event still on the way: it is an event of a trap that is
   no longer one, and is answered as those are, by putting the thread back on X.
   Variants "livewrite" (written while the threads run), "leftin" (a cleared breakpoint's trap byte
   stays in), "changenowait" (written before every thread stands still) and "changeold" (a thread
   that is starting is not suspended) must fail.

   Attached (Attach), the target runs when the debugger comes, and a thread that one of its own
   threads had just made ("new") can be announced before it has started. Under Wine, GetThreadContext
   on such a thread does not return until its maker runs on, and a halt has suspended the maker
   (measured by the review of PR 334: 8 hangs of 240 attached runs, all on that thread; 24 of 24
   came back once the maker ran). The system's breakpoint event for the debugger ("brk",
   DbgUiRemoteBreakin) comes after that thread has started (BreakIn needs it: a hypothesis, 0 of 600
   runs saw otherwise; Run_latestart: without it a halt never ends). So no halt is done before that
   event (target_halt says it did none), nor a change of the breakpoints, and the event itself stops the target soon after
   (Run_attachhalt: a halt then never ends).

   Variant picks the mechanism: "ok", or one of the broken ones that must fail. *)
EXTENDS Naturals, Sequences
CONSTANTS Threads, Variant, Flag, Attach

VARIABLES pc,        \* per thread: "away", "atX" (X is next), "behind" (at X+1, ran the trap byte), "torn" (went on from there),
                     \* "after" (at X+1, ran the program's instruction at X), "twice" (put back from there)
          fault,     \* per thread: inside an exception that is no trap's (its next instruction faulted)
          ev,        \* per thread, its breakpoint event: "none", "flight" (raised, not queued yet), "queued"
          mem,       \* the byte at X: "own" or "trap"
          queue,     \* the events the system has for the debugger, oldest first
          run,       \* "running", "halting" (suspended, not yet waited for), "stopped", or "restoring" (only the broken halt passes through it)
          held,      \* the thread whose event the debugger holds, or "none"
          suspended, \* the debugger has suspended every thread (a halt)
          wanted,    \* X is a trap of this run
          told,      \* the thread the last stop was reported for, or "none"
          going,     \* the threads a halt has suspended whose suspension has not taken hold yet
          silent,    \* the threads are held for a change of the breakpoints, not for a halt
          early,     \* attached, the system's breakpoint event for the debugger not taken yet
          started    \* attached, the thread announced before it started (new) has started
vars == <<pc, fault, ev, mem, queue, run, held, suspended, wanted, told, going, silent, early, started>>

Init == pc = [t \in Threads |-> "away"] /\ fault = [t \in Threads |-> FALSE] /\ ev = [t \in Threads |-> "none"] /\ mem = "own"
        /\ queue = (IF Attach THEN <<"brk">> ELSE <<>>) /\ run = (IF Attach THEN "running" ELSE "stopped") /\ early = Attach /\ started = ~Attach
        /\ held = "none" /\ suspended = FALSE /\ wanted = FALSE /\ told = "none" /\ going = {} /\ silent = FALSE

\* a thread executes the program's code only while nothing holds it
Free(t) == ((run = "running" /\ ~suspended) \/ t \in going) /\ held = "none" /\ ev[t] = "none"
Still == UNCHANGED <<fault, ev, mem, queue, run, held, suspended, wanted, told, going, silent, early, started>>

Arrive(t) == Free(t) /\ pc[t] = "away" /\ pc' = [pc EXCEPT ![t] = "atX"] /\ Still
Execute(t) == Free(t) /\ pc[t] = "atX"
              /\ (IF mem = "trap" THEN pc' = [pc EXCEPT ![t] = "behind"] /\ ev' = [ev EXCEPT ![t] = "flight"]
                                  ELSE pc' = [pc EXCEPT ![t] = "after"] /\ ev' = ev)
              /\ UNCHANGED <<fault, mem, queue, run, held, suspended, wanted, told, going, silent, early, started>>
\* the instruction after X: it runs, or it first faults and the system mends that without the debugger
Leave(t) == Free(t) /\ pc[t] = "after" /\ ~fault[t] /\ pc' = [pc EXCEPT ![t] = "away"] /\ Still
Fault(t) == Free(t) /\ pc[t] = "after" /\ fault' = [fault EXCEPT ![t] = ~fault[t]]
            /\ UNCHANGED <<pc, ev, mem, queue, run, held, suspended, wanted, told, going, silent, early, started>>
\* a thread that stands behind a trap byte with no event to wait for goes on: torn
Tear(t) == Free(t) /\ pc[t] = "behind" /\ pc' = [pc EXCEPT ![t] = "torn"] /\ Still
\* the system queues the event of a thread that ran a trap byte: at any time, whoever is stopped
Queue(t) == ev[t] = "flight" /\ ev' = [ev EXCEPT ![t] = "queued"] /\ queue' = Append(queue, t)
            /\ UNCHANGED <<pc, fault, mem, run, held, suspended, wanted, told, going, silent, early, started>>

\* what a stop of the first mechanism did to the threads: those inside an exception one byte behind X go back onto it.
\* The system's answer is the same for a thread that ran the trap byte and for one whose next instruction faulted.
Settle(p) == IF ~Flag THEN p ELSE [t \in Threads |-> IF p[t] = "behind" /\ ev[t] # "none" THEN "atX"
                                                     ELSE IF p[t] = "after" /\ fault[t] THEN "twice" ELSE p[t]]

Resume == run = "stopped" /\ \E w \in BOOLEAN : wanted' = w /\ mem' = (IF w THEN "trap" ELSE "own")
          /\ run' = "running" /\ held' = "none" /\ suspended' = FALSE /\ told' = "none" /\ going' = {}
          /\ UNCHANGED <<pc, fault, ev, queue, silent, early, started>>
\* the debugger takes the oldest event (the system gives none while one is held)
Event == run = "running" /\ held = "none" /\ queue # <<>> /\ Head(queue) # "brk" /\
         LET t == Head(queue) IN
           /\ queue' = Tail(queue) /\ ev' = [ev EXCEPT ![t] = "none"]
           /\ (IF wanted
               THEN /\ pc' = Settle([pc EXCEPT ![t] = IF Variant = "hitnorollback" THEN pc[t] ELSE "atX"])
                    /\ mem' = "own" /\ run' = "stopped" /\ held' = t /\ told' = t
               ELSE /\ pc' = [pc EXCEPT ![t] = IF Variant = "latenorollback" THEN pc[t] ELSE "atX"]
                    /\ UNCHANGED <<mem, run, held, told>>)
           /\ UNCHANGED <<fault, suspended, wanted, going, silent, early, started>>
\* the system's breakpoint for the debugger: the target stops (the program's own breakpoint for the editor)
BreakIn == run = "running" /\ held = "none" /\ (started \/ Variant = "latestart") /\ queue # <<>> /\ Head(queue) = "brk" /\ queue' = Tail(queue)
           /\ early' = FALSE /\ mem' = "own" /\ run' = "stopped" /\ held' = "brk"
           /\ UNCHANGED <<pc, fault, ev, suspended, wanted, told, going, silent, started>>
\* the thread announced before it started starts, once its maker runs (it is not suspended)
Start == ~started /\ run = "running" /\ held = "none" /\ ~suspended /\ started' = TRUE
         /\ UNCHANGED <<pc, fault, ev, mem, queue, run, held, suspended, wanted, told, going, silent, early>>
All == Threads \cup (IF Attach THEN {"new"} ELSE {})
\* SuspendThread for every thread; each takes hold on its own (Take), and the stop waits for all
\* (GetThreadContext), but for the broken one
Halt == run = "running" /\ held = "none" /\ (~early \/ Variant = "attachhalt") /\ suspended' = TRUE /\ run' = "halting"
        /\ going' = All
        /\ silent' = FALSE /\ UNCHANGED <<pc, fault, ev, mem, queue, held, wanted, told, early, started>>
Take(t) == t \in going /\ (t # "new" \/ started) /\ going' = going \ {t} /\ UNCHANGED <<pc, fault, ev, mem, queue, run, held, suspended, wanted, told, silent, early, started>>
\* a breakpoint set or cleared while the target runs
Change == run = "running" /\ held = "none" /\ ~early /\
          IF Variant = "livewrite"
          THEN wanted' = ~wanted /\ mem' = (IF wanted THEN "own" ELSE "trap") /\ UNCHANGED <<pc, fault, ev, queue, run, held, suspended, told, going, silent, early, started>>
          ELSE /\ suspended' = TRUE /\ going' = (IF Variant = "changeold" THEN Threads ELSE All) /\ run' = "halting" /\ silent' = TRUE
               /\ UNCHANGED <<pc, fault, ev, mem, queue, held, wanted, told, early, started>>
Changed == /\ run = "halting" /\ silent /\ (going = {} \/ Variant = "changenowait")
           /\ wanted' = ~wanted /\ mem' = (IF wanted /\ Variant # "leftin" THEN "own" ELSE "trap")
           /\ run' = "running" /\ suspended' = FALSE /\ going' = {} /\ silent' = FALSE
           /\ UNCHANGED <<pc, fault, ev, queue, held, told, early, started>>
Halted == run = "halting" /\ ~silent /\ (going = {} \/ Variant = "nowait") /\ pc' = Settle(pc)
          /\ (IF Variant = "reportfirst" THEN run' = "restoring" /\ mem' = mem ELSE run' = "stopped" /\ mem' = "own")
          /\ UNCHANGED <<fault, ev, queue, held, suspended, wanted, told, going, silent, early, started>>
\* the broken halt tells the editor first; a read of memory can come before this step
Restore == run = "restoring" /\ mem' = "own" /\ run' = "stopped"
           /\ UNCHANGED <<pc, fault, ev, queue, held, suspended, wanted, told, going, silent, early, started>>

Next == Resume \/ Event \/ BreakIn \/ Halt \/ Halted \/ Change \/ Changed \/ Restore \/ Start \/ Take("new")
        \/ \E t \in Threads : Arrive(t) \/ Execute(t) \/ Leave(t) \/ Fault(t) \/ Tear(t) \/ Queue(t) \/ Take(t)
Spec == Init /\ [][Next]_vars /\ WF_vars(Halted) /\ WF_vars(Changed) /\ WF_vars(Restore) /\ WF_vars(Start) /\ \A t \in Threads \cup {"new"} : WF_vars(Take(t))

Clean == run \in {"stopped", "restoring"} => mem = "own"   \* told stopped (halting: not yet)
Whole == \A t \in Threads : pc[t] # "torn"
Reported == told # "none" => pc[told] = "atX"
Once == \A t \in Threads : pc[t] # "twice"
Frozen == [][run = "stopped" /\ run' = "stopped" => pc' = pc /\ fault' = fault]_vars
\* a debug event stops every thread before the debugger sees it, so the write at a stop is safe too
Patched == [][mem' # mem => going = {} /\ (run # "running" \/ run' = "stopped")]_vars
Asked == [][run = "running" /\ run' = "halting" => going' = All]_vars
Planted == run = "running" => (mem = "trap") = wanted
Ends == (run = "halting" /\ ~silent ~> run = "stopped") /\ (silent ~> ~silent)
Settled == run = "stopped" => \A t \in Threads : pc[t] # "behind"
==========================================================================
