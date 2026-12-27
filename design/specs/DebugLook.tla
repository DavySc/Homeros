------------------------------ MODULE DebugLook ------------------------------
(* The editor's looks at a stopped program (src/debug/debug.c look(), woke()): the asks for the
   rows of Locals and Watch 1 and the bytes of Memory 1 and Disassembly that each stop, each Enter,
   each Delete, each :Watch, :Memory and :Disassembly sends to the engine thread through the commands queue (DebugQueue.tla), and their answers.

   Properties, stated before the mechanism:
     OneLook    the commands queue never holds the asks of more than one look, so keys faster
                than the engine answers cannot fill it (push() aborts on a full queue)
     Fresh      whenever nothing is on the way and the program stands still, all four tables show
                what was last asked for (the last key's open rows and watches)
     EndsClean  when the session is gone no answer is still awaited (so woke() need not reset
                `looking` at the end: review of PR 204, plant R4)
     Settles    a look asked for at a stop is answered and shown, unless the program runs on
     QuitLast   nothing is sent after Shift+F5 (the engine, gone, would never take it)
     OneRun     no run is sent while the engine still runs the one before (session.h: a run is sent
                only after the stop event of the run before has been taken)
     QuitTaken  Shift+F5 ends the session, even while the program runs round a loop through a
                breakpoint it passes and never stops by itself (reviews of PR 243 and 244)
     TipNow     a value under the cursor (K at a stop, Visual Studio's DataTip) is shown only while
                the program stands still and the cursor is where K was typed
     Pauses     Ctrl-C while the program runs (Davy, 2026-12-23) ends in a stop the editor shows, also in such a loop
     OwnPause   it stops the run it was pressed in, never a later one: pressed just as the program stops by
                itself, it does nothing
     OnePause   the commands queue holds at most one
     OneTip     the commands queue holds at most one such ask

   Mechanism: one look out at a time. look() with a look out only notes `again`; the answer of a
   look's last table, taken while the program stands still, sends the look noted meanwhile. The
   engine answers every ask, in order, before it handles what comes after it; an ask taken while
   the program runs is answered stale (empty). An answer is shown only while the editor thinks
   the program stands still. After Shift+F5 the editor sends nothing more and a stop the engine
   had already sent does not count.
   Ctrl+F10 and Ctrl+Shift+F10 (Run To Cursor, Set Next Statement) ask where the cursor's line's
   code is, one such ask out at a time; the editor still thinks the program stands still, so keys
   and looks go on meanwhile. Its answer counts only while the program still stands still: then a
   run (Ctrl+F10), or the move (Ctrl+Shift+F10), whose answer, if it moved, asks for the stack
   again, as a stop does.
   A breakpoint with a message (:Break log, Visual Studio's tracepoint) does not stop: while the
   program runs the engine sends the message as an event of its own, any number of them before the
   run's stop; the editor writes it out and changes nothing else. A program can run round a loop
   through a breakpoint it passes (a message, a hit count not met, a condition that says no): then
   the target never waits long enough for the engine to look at its commands between the waits
   (engine.c run_on), so the engine looks after each breakpoint passed too.
   K at a stop asks for the value under the cursor, one such ask out at a time (a K meanwhile does
   nothing); its answer is shown, in a float at the cursor, only while the program stands still
   and the cursor has not moved since. A run, Shift+F5 and a stop's frames close the float, as a
   move of the cursor does (core_float).

   A run first asks where the breakpoints' code is and goes to the engine once the answers are in
   (go(), send_run()); the editor counts it as running from the key on. Ctrl-C in that time is kept and
   sent behind the run, for a halt that comes before its run is dropped (DebugHalt.tla); later it is sent
   at once, and a second one before the stop does nothing. After Shift+F5 the answers send no run.

   Variant: "ok", or a broken one that must fail: "noguard" sends every look at once; "noagain"
   forgets a look asked while one is out; "stopafterquit" takes a stop that comes after Shift+F5
   as a stop (PR 183's code: a key at that stop sends a look the engine, gone, never answers, and
   every later look of the next session waits for it); "busy" (PR 234 as first submitted) makes
   the editor busy while the cursor's ask is out and stopped again at its answer, whatever
   happened meanwhile; "logstop" takes a message as the run's stop (stopped() for every event
   that is no answer, as woke() was before messages); "tipnostate" shows a value whatever the
   program does; "tipnoplace" shows it wherever the cursor is; "tipkept" leaves it shown through a
   run; "starve" (PRs 243 and 244 as first submitted) looks at the
   commands only between the waits, so in such a loop it takes none; "nopause" sends no halt (debug.c
   before PR 310); "earlypause" sends it at once, also before the run; "latepause" keeps a Ctrl-C that came as
   the program stopped, for the next run; "runafterquit" sends the run after Shift+F5. *)
EXTENDS Integers, Sequences
CONSTANTS MaxKeys, MaxRuns, MaxLogs, Variant

VARIABLES cmdq, evq,              \* the two queues
          target,                 \* the engine's view: "stopped", "running", "gone"
          state,                  \* the editor's: "stopped", "busy", "ending" (Shift+F5 sent), "none"
          looking, again,         \* answers awaited; a look asked meanwhile
          want, shown,            \* the version of the tables last asked for; per table, the version shown
          keys, runs,             \* bounds
          placing,                \* the cursor's line asked for (Ctrl+F10, Ctrl+Shift+F10), its answer not in
          logs,                   \* messages sent (a bound)
          hot,                    \* the program runs round a loop through a breakpoint it passes
          sending,                \* a run's breakpoints asked for, the run not sent yet
          pausing,                \* Ctrl-C pressed in this run
          erun, wrong,            \* the run the engine is in; a halt stopped another run than its own
          tipping, tip, cv        \* K's ask out; the float's cursor version (-1: none); the cursor's version
tv == <<tipping, tip, cv>>
pv == <<sending, pausing, erun, wrong>>
vars == <<cmdq, evq, target, state, looking, again, want, shown, keys, runs, placing, logs, hot, tv, pv>>

Init == /\ cmdq = <<>> /\ evq = <<[k |-> "stopped"]>> /\ target = "stopped"
        /\ state = "busy" /\ looking = 0 /\ again = FALSE
        /\ want = 0 /\ shown = <<0, 0, 0, 0>> /\ keys = 0 /\ runs = 0 /\ placing = FALSE /\ logs = 0 /\ hot = FALSE
        /\ tipping = FALSE /\ tip = -1 /\ cv = 0 /\ sending = FALSE /\ pausing = FALSE /\ erun = 0 /\ wrong = FALSE

Asks(v) == <<[k |-> "ask", t |-> 1, v |-> v], [k |-> "ask", t |-> 2, v |-> v], [k |-> "ask", t |-> 3, v |-> v], [k |-> "ask", t |-> 4, v |-> v]>>   \* Locals, Watch 1, Memory 1, Disassembly
\* look(): the new values of cmdq, looking and again, for version v
LookQ(v) == IF looking > 0 /\ Variant # "noguard" THEN cmdq ELSE cmdq \o Asks(v)
LookL    == IF looking > 0 /\ Variant # "noguard" THEN looking ELSE looking + 4
LookA    == IF looking > 0 /\ Variant # "noguard" THEN Variant # "noagain" ELSE FALSE

\* ---- the editor ----
\* Enter, Delete, :Watch, :Memory or :Disassembly in the windows at a stop: the tables wanted change, and a look is asked
Key == /\ state = "stopped" /\ keys < MaxKeys
       /\ keys' = keys + 1 /\ want' = want + 1
       /\ cmdq' = LookQ(want + 1) /\ looking' = LookL /\ again' = LookA
       /\ cv' = cv + 1 /\ tip' = -1
       /\ UNCHANGED <<evq, target, state, shown, runs, placing, logs, hot, tipping, pv>>
\* F10 and the like at a stop; Shift+F5 at any time: the session ends, and no stop counts any more
Run  == /\ state = "stopped" /\ runs < MaxRuns
        /\ runs' = runs + 1 /\ cmdq' = Append(cmdq, [k |-> "breaks"]) /\ state' = "busy" /\ sending' = TRUE
        /\ tip' = IF Variant = "tipkept" THEN tip ELSE -1
        /\ UNCHANGED <<evq, target, looking, again, want, shown, keys, placing, logs, hot, tipping, cv, pausing, erun, wrong>>
\* the breakpoints' addresses are in: the run, and the Ctrl-C pressed meanwhile behind it
TakeBreaks == /\ evq # <<>> /\ Head(evq).k = "breaks" /\ evq' = Tail(evq) /\ sending' = FALSE
              /\ cmdq' = IF state = "ending" /\ Variant # "runafterquit" THEN cmdq
                         ELSE cmdq \o <<[k |-> "run", n |-> runs]>> \o (IF pausing /\ Variant \notin {"nopause", "earlypause"} THEN <<[k |-> "halt", n |-> runs]>> ELSE <<>>)
              /\ UNCHANGED <<target, state, looking, again, want, shown, keys, runs, placing, logs, hot, tv, pausing, erun, wrong>>
\* Ctrl-C while it runs
Pause == /\ state = "busy" /\ runs > 0 /\ ~pausing /\ pausing' = TRUE
         /\ cmdq' = IF Variant = "nopause" \/ (sending /\ Variant # "earlypause") THEN cmdq ELSE Append(cmdq, [k |-> "halt", n |-> runs])
         /\ UNCHANGED <<evq, target, state, looking, again, want, shown, keys, runs, placing, logs, hot, tv, sending, erun, wrong>>
Quit == /\ state # "none" /\ ~\E i \in 1..Len(cmdq) : cmdq[i].k = "quit"
        /\ cmdq' = Append(cmdq, [k |-> "quit"]) /\ state' = "ending"
        /\ tip' = IF Variant = "tipkept" THEN tip ELSE -1
        /\ UNCHANGED <<evq, target, looking, again, want, shown, keys, runs, placing, logs, hot, tipping, cv, pv>>
\* woke(): one event taken (all of it at once, as one turn of the loop's callback)
\* a stop (stopped()): the stack asked for; its frames (framed()), taken at a stop: the stop's own look
TakeStop == /\ evq # <<>> /\ Head(evq).k = "stopped" /\ evq' = Tail(evq)
            /\ IF state = "ending" /\ Variant # "stopafterquit" THEN UNCHANGED <<state, cmdq, placing, tv>>
               ELSE state' = "stopped" /\ cmdq' = Append(cmdq, [k |-> "stack"])
            /\ pausing' = (pausing /\ Variant = "latepause")
            /\ UNCHANGED <<target, looking, again, want, shown, keys, runs, placing, logs, hot, tv, sending, erun, wrong>>
TakeFrames == /\ evq # <<>> /\ Head(evq).k = "frames" /\ evq' = Tail(evq)
              /\ IF state = "stopped"
                 THEN want' = want + 1 /\ cmdq' = LookQ(want + 1) /\ looking' = LookL /\ again' = LookA /\ cv' = cv + 1 /\ tip' = -1
                 ELSE UNCHANGED <<cmdq, looking, again, want, placing, cv, tip>>
              /\ UNCHANGED <<target, state, shown, keys, runs, placing, logs, hot, tipping, pv>>
TakeAnswer == /\ evq # <<>> /\ Head(evq).k = "answer" /\ evq' = Tail(evq)
              /\ LET a == Head(evq) IN
                 LET l == IF looking > 0 THEN looking - 1 ELSE 0 IN
                 /\ shown' = IF state = "stopped" THEN [shown EXCEPT ![a.t] = a.v] ELSE shown
                 /\ IF l = 0 /\ again /\ state = "stopped"
                    THEN cmdq' = cmdq \o Asks(want) /\ looking' = 4 /\ again' = FALSE
                    ELSE cmdq' = cmdq /\ looking' = l /\ UNCHANGED again
              /\ UNCHANGED <<target, state, want, keys, runs, placing, logs, hot, tv, pv>>
\* Ctrl+F10, Ctrl+Shift+F10 at a stop: the cursor's line asked for
Cursor == /\ state = "stopped" /\ ~placing /\ keys < MaxKeys /\ keys' = keys + 1
          /\ cmdq' = Append(cmdq, [k |-> "place"]) /\ placing' = TRUE
          /\ state' = IF Variant = "busy" THEN "busy" ELSE state
          /\ UNCHANGED <<evq, target, looking, again, want, shown, runs, logs, hot, tv, pv>>
\* its answer: a run, or the move, only while the program still stands still
TakePlaces == /\ evq # <<>> /\ Head(evq).k = "places" /\ evq' = Tail(evq) /\ placing' = FALSE
              /\ IF state = "stopped" \/ Variant = "busy"
                 THEN \/ runs < MaxRuns /\ runs' = runs + 1 /\ cmdq' = Append(cmdq, [k |-> "breaks"]) /\ state' = "busy" /\ sending' = TRUE /\ tip' = IF Variant = "tipkept" THEN tip ELSE -1
                      \/ cmdq' = Append(cmdq, [k |-> "goto"]) /\ state' = "stopped" /\ UNCHANGED <<runs, tip, sending>>
                 ELSE UNCHANGED <<cmdq, state, runs, tip, sending>>
              /\ UNCHANGED <<target, looking, again, want, shown, keys, logs, hot, tipping, cv, pausing, erun, wrong>>
\* the move's answer: moved, the stack again, as at a stop; not moved, nothing
TakeMoved == /\ evq # <<>> /\ Head(evq).k = "moved" /\ evq' = Tail(evq)
             /\ IF state = "stopped" /\ Head(evq).ok THEN cmdq' = Append(cmdq, [k |-> "stack"]) ELSE UNCHANGED cmdq
             /\ UNCHANGED <<target, state, looking, again, want, shown, keys, runs, placing, logs, hot, tv, pv>>
TakeGone == /\ evq # <<>> /\ Head(evq).k = "gone" /\ evq' = Tail(evq) /\ state' = "none"
            /\ UNCHANGED <<cmdq, target, looking, again, want, shown, keys, runs, placing, logs, hot, tv, pv>>
\* a breakpoint's message: written out, nothing else ("logstop": taken as a stop, as TakeStop)
TakeLog == /\ evq # <<>> /\ Head(evq).k = "logged" /\ evq' = Tail(evq)
           /\ IF Variant = "logstop" /\ state # "ending" THEN state' = "stopped" /\ cmdq' = Append(cmdq, [k |-> "stack"])
              ELSE UNCHANGED <<state, cmdq, tv>>
           /\ UNCHANGED <<target, looking, again, want, shown, keys, runs, placing, logs, hot, tv, pv>>
\* K at a stop: the value under the cursor asked for
Tip == /\ state = "stopped" /\ ~tipping /\ keys < MaxKeys /\ keys' = keys + 1
       /\ cmdq' = Append(cmdq, [k |-> "tip", at |-> cv]) /\ tipping' = TRUE
       /\ UNCHANGED <<evq, target, state, looking, again, want, shown, runs, placing, logs, hot, tip, cv, pv>>
\* its answer: shown while the program stands still and the cursor is where it was
TakeTip == /\ evq # <<>> /\ Head(evq).k = "tipped" /\ evq' = Tail(evq) /\ tipping' = FALSE
           /\ LET a == Head(evq) IN
              tip' = IF (state = "stopped" \/ Variant = "tipnostate") /\ (a.at = cv \/ Variant = "tipnoplace") THEN a.at ELSE tip
           /\ UNCHANGED <<cmdq, target, state, looking, again, want, shown, keys, runs, placing, logs, hot, cv, pv>>
Take == TakeBreaks \/ TakeTip \/ TakeStop \/ TakeFrames \/ TakeAnswer \/ TakePlaces \/ TakeMoved \/ TakeGone \/ TakeLog
Editor == Key \/ Run \/ Pause \/ Quit \/ Cursor \/ Tip \/ Take

\* ---- the engine thread (session.c): commands in order, one event each where it has one ----
Pop == /\ cmdq # <<>> /\ target # "gone" /\ cmdq' = Tail(cmdq)
       /\ ~(Variant = "starve" /\ target = "running" /\ hot)   \* "starve": looked at between the waits only
       /\ LET c == Head(cmdq) IN
          CASE c.k = "ask"  -> evq' = Append(evq, [k |-> "answer", t |-> c.t, v |-> IF target = "stopped" THEN c.v ELSE 0])
                               /\ UNCHANGED target
            [] c.k = "stack" -> evq' = Append(evq, [k |-> "frames"]) /\ UNCHANGED target
            [] c.k = "breaks" -> evq' = Append(evq, [k |-> "breaks"]) /\ UNCHANGED target
            [] c.k = "run"  -> target' = "running" /\ UNCHANGED evq
            [] c.k = "halt" -> IF target = "running" THEN target' = "stopped" /\ evq' = Append(evq, [k |-> "stopped"])
                               ELSE UNCHANGED <<target, evq>>
            [] c.k = "quit" -> target' = "gone" /\ evq' = Append(evq, [k |-> "gone"])
            [] c.k = "place" -> evq' = Append(evq, [k |-> "places"]) /\ UNCHANGED target
            [] c.k = "tip"  -> evq' = Append(evq, [k |-> "tipped", at |-> c.at]) /\ UNCHANGED target
            [] c.k = "goto" -> \E ok \in BOOLEAN : evq' = Append(evq, [k |-> "moved", ok |-> ok]) /\ UNCHANGED target
       /\ hot' = (hot /\ Head(cmdq).k # "run")
       /\ erun' = IF Head(cmdq).k = "run" THEN Head(cmdq).n ELSE erun
       /\ wrong' = (wrong \/ (Head(cmdq).k = "halt" /\ target = "running" /\ Head(cmdq).n # erun))
       /\ UNCHANGED <<state, looking, again, want, shown, keys, runs, placing, logs, tv, sending, pausing>>
\* a run stops by itself, unless it runs round a loop through a breakpoint it passes
Stops == /\ target = "running" /\ ~hot /\ target' = "stopped" /\ evq' = Append(evq, [k |-> "stopped"])
         /\ UNCHANGED <<cmdq, state, looking, again, want, shown, keys, runs, placing, logs, hot, tv, pv>>
\* a thread passes a breakpoint with a message: the message, and it runs on (session.c, pass)
Logs == /\ target = "running" /\ logs < MaxLogs /\ logs' = logs + 1 /\ evq' = Append(evq, [k |-> "logged"])
        /\ UNCHANGED <<cmdq, target, state, looking, again, want, shown, keys, runs, placing, hot, tv, pv>>
\* the program comes to such a loop
Loop == /\ target = "running" /\ ~hot /\ hot' = TRUE
        /\ UNCHANGED <<cmdq, evq, target, state, looking, again, want, shown, keys, runs, placing, logs, tv, pv>>
Engine == Pop \/ Stops \/ Logs \/ Loop

Next == Editor \/ Engine
Spec == Init /\ [][Next]_vars /\ WF_vars(Engine) /\ WF_vars(Pop) /\ WF_vars(Take)

\* ---- properties ----
AsksIn(q) == Len(SelectSeq(q, LAMBDA c : c.k = "ask"))
OneLook   == AsksIn(cmdq) <= 4
Quiet     == cmdq = <<>> /\ evq = <<>> /\ state = "stopped" /\ target = "stopped"
Fresh     == Quiet => shown = <<want, want, want, want>>
EndsClean == state = "none" => looking = 0
QuitLast  == \A i \in 1..Len(cmdq) : cmdq[i].k = "quit" => i = Len(cmdq)
OneRun    == target = "running" => \A i \in 1..Len(cmdq) : cmdq[i].k # "run"
TipNow    == tip # -1 => state = "stopped" /\ tip = cv
OneTip    == Len(SelectSeq(cmdq, LAMBDA c : c.k = "tip")) <= 1
OnePause  == Len(SelectSeq(cmdq, LAMBDA c : c.k = "halt")) <= 1
OwnPause  == ~wrong /\ (pausing => state # "stopped")
Pauses    == [](pausing => <>(state # "busy"))
QuitTaken == [](state = "ending" => <>(state = "none"))
Settles   == [](state = "stopped" /\ shown # <<want, want, want, want>> => <>(shown = <<want, want, want, want>> \/ state # "stopped"))
=============================================================================
