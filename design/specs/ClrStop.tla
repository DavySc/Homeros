------------------------------- MODULE ClrStop -------------------------------
(* The C# engine program (homeros-clr, Davy's choice 2026-11-21, raddbg-kb
   11e-csharp-engine.md) on the .NET runtime's ICorDebug.  The runtime calls
   our ICorDebugManagedCallback on a thread of its own (the RCET); every
   other ICorDebug call, Continue included, is made by the engine thread.

   The runtime's rules (process.cpp, DispatchRCEvent; HasQueuedCallbacks):
   the process is stopped while a callback runs; a callback may return
   without calling Continue, and the process stays stopped until Continue is
   called later from any thread ("delayed continues"); events may be queued,
   and each Continue dispatches the next queued one instead of running the
   process; after ExitProcess there is no process to continue.

   Properties, stated before the mechanism:
     OneContinue   the engine calls Continue at most once for each callback
                   dispatched, and never after ExitProcess
     RunsDrained   the debuggee runs only when every callback dispatched has
                   been handled by the engine (nothing is decided late)
     Handled       every callback dispatched is handled by the engine, once,
                   in the order dispatched
     Ends          after ExitProcess, or after the editor's Detach, the
                   engine ends
     Resumed       the engine waiting with nothing to handle, the process
                   is stopped by nothing (no Continue owed is forgotten)

   Mechanism ("ok"): the callback copies its event into a locked queue,
   wakes the engine, and returns WITHOUT Continue.  The engine takes one
   event, decides (a breakpoint that stops: it tells the editor and waits
   for its Go; anything else: no wait), then calls Continue once, unless the
   event was ExitProcess.  Detach is only asked while the process is
   stopped and the queue is empty, and then ends the engine.
   The editor's Stop Debugging (Shift+F5, SESSION_QUIT): the engine calls
   ICorDebugProcess::Terminate, which the runtime takes only from a stopped
   process (CORDBG_E_PROCESS_NOT_SYNCHRONIZED from a running one: measured
   in PR 348's review, 5 runs), so a process that runs is stopped first
   (Stop, which stops it once more and owes one Continue, as netcoredbg's
   Stop then Terminate); then Continue for the stop it owes (the runtime
   dispatches ExitProcess only to a process that runs: its documentation of
   Terminate); every event taken after is continued without a word to the
   editor, until ExitProcess ends the engine.
   The editor's Break All (Ctrl-C, or F9 while it runs: SESSION_HALT): while
   the process runs, Stop, told to the editor as a stop; its Go continues it
   once, as a stop's does (what the runtime dispatched meanwhile waits in the
   queue for the engine's next wait).
   Broken variants that must fail: "cbcontinue" (the callback continues as
   well as the engine), "early" (the engine continues as it takes an event,
   then decides), "exitcontinue" (Continue after ExitProcess), "haltowes"
   (the Stop before Terminate without its Continue), "quitowes" (Terminate at
   a stop without its Continue), "quitrunning" (Terminate on a running
   process, not stopped first: the runtime refuses it), "quitstops" (an
   event taken after Terminate waits for a Go that never comes), "breakowes"
   (Break All's Stop without its Continue at the Go). *)
EXTENDS Naturals, Sequences
CONSTANTS MaxEv, Variant

Kinds == {"bp", "load", "exit"}

VARIABLES pending,   \* events the runtime still holds back (dispatched by Continue)
          rcet,      \* "idle" or "in" (a callback is running)
          q,         \* the engine's queue: events copied by callbacks
          stop,      \* the runtime's stop count: the process runs only at 0
          eng,       \* engine: "wait", "decide", "user" (waits for Go), "done"
          cur,       \* the event the engine handles
          disp,      \* history: events dispatched, in order
          done,      \* history: events handled, in order
          conts,     \* Continue calls made
          exited,    \* ExitProcess dispatched
          made,      \* events the debuggee produced
          halts,     \* Stop calls (Break All's, or before a Terminate)
          quit       \* Terminate called
vars == <<pending, rcet, q, stop, eng, cur, disp, done, conts, exited, made, halts, quit>>

Init == /\ pending = <<>> /\ rcet = "idle" /\ q = <<>> /\ stop = 0
        /\ eng = "wait" /\ cur = "none" /\ disp = <<>> /\ done = <<>>
        /\ conts = 0 /\ exited = FALSE /\ made = 0 /\ halts = 0 /\ quit = FALSE

\* ---- the debuggee and the runtime ----
\* running, the debuggee raises one event, or two at once (two threads):
\* the runtime holds them and dispatches one at a time
Raise == /\ stop = 0 /\ pending = <<>> /\ rcet = "idle" /\ ~exited /\ made < MaxEv
         /\ \E k \in Kinds, k2 \in Kinds \cup {"none"} :
              LET ev == IF k2 = "none" \/ k = "exit" THEN <<k>> ELSE <<k, k2>> IN
              /\ pending' = ev
              /\ made' = IF "exit" \in {ev[i] : i \in 1..Len(ev)} THEN MaxEv ELSE made + Len(ev)
         /\ UNCHANGED <<rcet, q, stop, eng, cur, disp, done, conts, exited, halts, quit>>
\* the RCET dispatches the first held event while the process is stopped by
\* nothing else (stop 0) or by the Continue that asked for it: stop + 2 (the holder)
Dispatch == /\ rcet = "idle" /\ pending # <<>> /\ stop = 0
            /\ rcet' = "in" /\ stop' = 2
            /\ disp' = Append(disp, Head(pending)) /\ pending' = Tail(pending)
            /\ exited' = (exited \/ Head(pending) = "exit")
            /\ UNCHANGED <<q, eng, cur, done, conts, made, halts, quit>>
\* the callback: copy into the queue (engine woken), maybe Continue (cbcontinue), return
Return == /\ rcet = "in"
          /\ q' = Append(q, disp[Len(disp)])
          /\ stop' = IF Variant = "cbcontinue" THEN stop - 2 ELSE stop - 1
          /\ conts' = IF Variant = "cbcontinue" THEN conts + 1 ELSE conts
          /\ rcet' = "idle"
          /\ UNCHANGED <<pending, eng, cur, disp, done, exited, made, halts, quit>>
Runtime == Raise \/ Dispatch \/ Return

\* ---- the engine thread ----
Take == /\ eng = "wait" /\ q # <<>>
        /\ cur' = Head(q) /\ q' = Tail(q) /\ done' = Append(done, Head(q))
        /\ eng' = IF Head(q) = "bp" /\ (~quit \/ Variant = "quitstops") THEN "user" ELSE "decide"
        /\ IF Variant = "early" /\ Head(q) # "exit"
             THEN conts' = conts + 1 /\ stop' = (IF stop > 0 THEN stop - 1 ELSE stop)
             ELSE UNCHANGED <<stop, conts>>
        /\ UNCHANGED <<pending, rcet, disp, exited, made, halts, quit>>
Go == /\ eng = "user" /\ ~quit /\ eng' = "decide"     \* the editor's F5 (or a step) arrives
      /\ UNCHANGED <<pending, rcet, q, stop, cur, disp, done, conts, exited, made, halts, quit>>
Cont == /\ eng = "decide"
        /\ IF cur = "exit" /\ Variant # "exitcontinue"
             THEN eng' = "done" /\ UNCHANGED <<stop, conts>>
           ELSE IF Variant = "early"
             THEN eng' = "wait" /\ UNCHANGED <<stop, conts>>
           ELSE LET c == IF cur = "halt" /\ Variant = "breakowes" THEN 0 ELSE 1 IN
                /\ conts' = conts + c
                /\ stop' = IF stop > 0 THEN stop - c ELSE stop
                /\ eng' = IF cur = "exit" THEN "done" ELSE "wait"
        /\ cur' = "none"
        /\ UNCHANGED <<pending, rcet, q, disp, done, exited, made, halts, quit>>
\* the editor's Detach: only while stopped with nothing queued or held
Detach == /\ eng = "user" /\ ~quit /\ q = <<>> /\ pending = <<>> /\ rcet = "idle"
          /\ eng' = "done" /\ cur' = "none"
          /\ UNCHANGED <<pending, rcet, q, stop, disp, done, conts, exited, made, halts, quit>>
\* the editor's Stop Debugging, while the process is there: one that runs is stopped first (Stop: once more, a
\* Continue owed); Terminate on a stopped process ends it (its ExitProcess comes after what is held), on a running
\* one it fails (quitrunning: no Stop); then Continue for the stop the engine owes, at the editor's or its own
Quit == /\ eng \in {"wait", "user"} /\ ~quit /\ ~exited
        /\ LET halt == eng = "wait" /\ Variant # "quitrunning"
                held == stop + (IF halt THEN 1 ELSE 0) > 0
                owe  == (eng = "user" /\ Variant # "quitowes") \/ (halt /\ Variant # "haltowes") IN
           /\ quit' = TRUE
           /\ IF held THEN made' = MaxEv /\ pending' = Append(pending, "exit") ELSE UNCHANGED <<made, pending>>
           /\ halts' = halts + (IF halt THEN 1 ELSE 0)
           /\ conts' = conts + (IF owe THEN 1 ELSE 0)
           /\ stop' = stop + (IF halt THEN 1 ELSE 0) - (IF owe THEN 1 ELSE 0)
        /\ eng' = "wait" /\ cur' = "none"
        /\ UNCHANGED <<rcet, q, disp, done, exited>>
\* the editor's Break All while the engine waits and the process may run: Stop (once more, a Continue owed at the Go)
Halt == /\ eng = "wait" /\ ~quit /\ ~exited /\ halts < 2
        /\ stop' = stop + 1 /\ halts' = halts + 1 /\ eng' = "user" /\ cur' = "halt"
        /\ UNCHANGED <<pending, rcet, q, disp, done, conts, exited, made, quit>>
Engine == Take \/ Go \/ Cont \/ Detach \/ Quit \/ Halt

Next == Runtime \/ Engine \/ (eng = "done" /\ UNCHANGED vars)
Spec == Init /\ [][Next]_vars /\ WF_vars(Dispatch \/ Return) /\ WF_vars(Take \/ Go \/ Cont)

\* ---- properties ----
TypeOK      == stop \in 0..5 /\ Len(q) <= MaxEv
OneContinue == /\ conts <= Len(done) + halts
               /\ conts <= Len(disp) - (IF exited THEN 1 ELSE 0) + halts
\* the debuggee runs: not stopped, nothing held back, no callback running
Runs        == stop = 0 /\ pending = <<>> /\ rcet = "idle" /\ ~exited
RunsDrained == Runs => q = <<>> /\ eng = "wait" /\ Len(done) = Len(disp)
\* one event at a time: the runtime dispatches none while a stop is owed its Continue (a hypothesis
\* from its documentation: after Terminate its ExitProcess came without that Continue too, 3 runs), so the
\* queue (clr.c's noted) holds at most one, and the engine takes them in order with nothing to sort
OneQueued   == Len(q) <= 1
Handled     == <>[](rcet = "idle" /\ q = <<>> /\ Len(done) = Len(disp)) \/ <>(eng = "done")
Ends        == [](exited => <>(eng = "done"))
QuitEnds    == [](quit => <>(eng = "done"))
Resumed     == eng = "wait" /\ q = <<>> /\ rcet = "idle" => stop = 0
=============================================================================
