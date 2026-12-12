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

   Mechanism ("ok"): the callback copies its event into a locked queue,
   wakes the engine, and returns WITHOUT Continue.  The engine takes one
   event, decides (a breakpoint that stops: it tells the editor and waits
   for its Go; anything else: no wait), then calls Continue once, unless the
   event was ExitProcess.  Detach is only asked while the process is
   stopped and the queue is empty, and then ends the engine.
   Broken variants that must fail: "cbcontinue" (the callback continues as
   well as the engine), "early" (the engine continues as it takes an event,
   then decides), "exitcontinue" (Continue after ExitProcess). *)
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
          made       \* events the debuggee produced
vars == <<pending, rcet, q, stop, eng, cur, disp, done, conts, exited, made>>

Init == /\ pending = <<>> /\ rcet = "idle" /\ q = <<>> /\ stop = 0
        /\ eng = "wait" /\ cur = "none" /\ disp = <<>> /\ done = <<>>
        /\ conts = 0 /\ exited = FALSE /\ made = 0

\* ---- the debuggee and the runtime ----
\* running, the debuggee raises one event, or two at once (two threads):
\* the runtime holds them and dispatches one at a time
Raise == /\ stop = 0 /\ pending = <<>> /\ rcet = "idle" /\ ~exited /\ made < MaxEv
         /\ \E k \in Kinds, k2 \in Kinds \cup {"none"} :
              LET ev == IF k2 = "none" \/ k = "exit" THEN <<k>> ELSE <<k, k2>> IN
              /\ pending' = ev
              /\ made' = IF "exit" \in {ev[i] : i \in 1..Len(ev)} THEN MaxEv ELSE made + Len(ev)
         /\ UNCHANGED <<rcet, q, stop, eng, cur, disp, done, conts, exited>>
\* the RCET dispatches the first held event while the process is stopped by
\* nothing else (stop 0) or by the Continue that asked for it: stop + 2 (the holder)
Dispatch == /\ rcet = "idle" /\ pending # <<>> /\ stop = 0
            /\ rcet' = "in" /\ stop' = 2
            /\ disp' = Append(disp, Head(pending)) /\ pending' = Tail(pending)
            /\ exited' = (exited \/ Head(pending) = "exit")
            /\ UNCHANGED <<q, eng, cur, done, conts, made>>
\* the callback: copy into the queue (engine woken), maybe Continue (cbcontinue), return
Return == /\ rcet = "in"
          /\ q' = Append(q, disp[Len(disp)])
          /\ stop' = IF Variant = "cbcontinue" THEN stop - 2 ELSE stop - 1
          /\ conts' = IF Variant = "cbcontinue" THEN conts + 1 ELSE conts
          /\ rcet' = "idle"
          /\ UNCHANGED <<pending, eng, cur, disp, done, exited, made>>
Runtime == Raise \/ Dispatch \/ Return

\* ---- the engine thread ----
Take == /\ eng = "wait" /\ q # <<>>
        /\ cur' = Head(q) /\ q' = Tail(q) /\ done' = Append(done, Head(q))
        /\ eng' = IF Head(q) = "bp" THEN "user" ELSE "decide"
        /\ IF Variant = "early" /\ Head(q) # "exit"
             THEN conts' = conts + 1 /\ stop' = (IF stop > 0 THEN stop - 1 ELSE stop)
             ELSE UNCHANGED <<stop, conts>>
        /\ UNCHANGED <<pending, rcet, disp, exited, made>>
Go == /\ eng = "user" /\ eng' = "decide"     \* the editor's F5 (or a step) arrives
      /\ UNCHANGED <<pending, rcet, q, stop, cur, disp, done, conts, exited, made>>
Cont == /\ eng = "decide"
        /\ IF cur = "exit" /\ Variant # "exitcontinue"
             THEN eng' = "done" /\ UNCHANGED <<stop, conts>>
           ELSE IF Variant = "early"
             THEN eng' = "wait" /\ UNCHANGED <<stop, conts>>
           ELSE /\ conts' = conts + 1
                /\ stop' = IF stop > 0 THEN stop - 1 ELSE stop
                /\ eng' = IF cur = "exit" THEN "done" ELSE "wait"
        /\ cur' = "none"
        /\ UNCHANGED <<pending, rcet, q, disp, done, exited, made>>
\* the editor's Detach: only while stopped with nothing queued or held
Detach == /\ eng = "user" /\ q = <<>> /\ pending = <<>> /\ rcet = "idle"
          /\ eng' = "done" /\ cur' = "none"
          /\ UNCHANGED <<pending, rcet, q, stop, disp, done, conts, exited, made>>
Engine == Take \/ Go \/ Cont \/ Detach

Next == Runtime \/ Engine \/ (eng = "done" /\ UNCHANGED vars)
Spec == Init /\ [][Next]_vars /\ WF_vars(Dispatch \/ Return) /\ WF_vars(Take \/ Go \/ Cont)

\* ---- properties ----
TypeOK      == stop \in 0..2 /\ Len(q) <= MaxEv
OneContinue == /\ conts <= Len(done)
               /\ conts <= Len(disp) - (IF exited THEN 1 ELSE 0)
\* the debuggee runs: not stopped, nothing held back, no callback running
Runs        == stop = 0 /\ pending = <<>> /\ rcet = "idle" /\ ~exited
RunsDrained == Runs => q = <<>> /\ eng = "wait" /\ Len(done) = Len(disp)
Order       == done = SubSeq(disp, 1, Len(done))
Handled     == <>[](rcet = "idle" /\ q = <<>> /\ Len(done) = Len(disp)) \/ <>(eng = "done")
Ends        == [](exited => <>(eng = "done"))
=============================================================================
