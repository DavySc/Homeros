------------------------------ MODULE DebugLook ------------------------------
(* The editor's looks at a stopped program (src/debug/debug.c look(), woke()): the asks for the
   rows of Locals and Watch 1 that each stop, each Enter, each Delete and each :Watch sends to the
   engine thread through the commands queue (DebugQueue.tla), and their answers.

   Properties, stated before the mechanism:
     OneLook    the commands queue never holds the asks of more than one look, so keys faster
                than the engine answers cannot fill it (push() aborts on a full queue)
     Fresh      whenever nothing is on the way and the program stands still, both tables show
                what was last asked for (the last key's open rows and watches)
     EndsClean  when the session is gone no answer is still awaited (so woke() need not reset
                `looking` at the end: review of PR 204, plant R4)
     Settles    a look asked for at a stop is answered and shown, unless the program runs on
     QuitLast   nothing is sent after Shift+F5 (the engine, gone, would never take it)
     QuitTaken  Shift+F5 ends the session, even while the program runs round a loop through a
                breakpoint it passes and never stops by itself (reviews of PR 243 and 244)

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
   A program can run round a loop through a breakpoint it passes (its condition says no): then the
   target never waits long enough for the engine to look at its commands between the waits (engine.c
   run_on), so the engine looks after each breakpoint passed too.

   Variant: "ok", or a broken one that must fail: "noguard" sends every look at once; "noagain"
   forgets a look asked while one is out; "stopafterquit" takes a stop that comes after Shift+F5
   as a stop (PR 183's code: a key at that stop sends a look the engine, gone, never answers, and
   every later look of the next session waits for it); "busy" (PR 234 as first submitted) makes
   the editor busy while the cursor's ask is out and stopped again at its answer, whatever
   happened meanwhile; "starve" (PR 243 as first submitted) looks at the commands only between the
   waits, so in such a loop it takes none. *)
EXTENDS Naturals, Sequences
CONSTANTS MaxKeys, MaxRuns, Variant

VARIABLES cmdq, evq,              \* the two queues
          target,                 \* the engine's view: "stopped", "running", "gone"
          state,                  \* the editor's: "stopped", "busy", "ending" (Shift+F5 sent), "none"
          looking, again,         \* answers awaited; a look asked meanwhile
          want, shown,            \* the version of the tables last asked for; per table, the version shown
          keys, runs,             \* bounds
          placing,                \* the cursor's line asked for (Ctrl+F10, Ctrl+Shift+F10), its answer not in
          hot                     \* the program runs round a loop through a breakpoint it passes
vars == <<cmdq, evq, target, state, looking, again, want, shown, keys, runs, placing, hot>>

Init == /\ cmdq = <<>> /\ evq = <<[k |-> "stopped"]>> /\ target = "stopped"
        /\ state = "busy" /\ looking = 0 /\ again = FALSE
        /\ want = 0 /\ shown = <<0, 0>> /\ keys = 0 /\ runs = 0 /\ placing = FALSE /\ hot = FALSE

Asks(v) == <<[k |-> "ask", t |-> 1, v |-> v], [k |-> "ask", t |-> 2, v |-> v]>>
\* look(): the new values of cmdq, looking and again, for version v
LookQ(v) == IF looking > 0 /\ Variant # "noguard" THEN cmdq ELSE cmdq \o Asks(v)
LookL    == IF looking > 0 /\ Variant # "noguard" THEN looking ELSE looking + 2
LookA    == IF looking > 0 /\ Variant # "noguard" THEN Variant # "noagain" ELSE FALSE

\* ---- the editor ----
\* Enter, Delete or :Watch in the windows at a stop: the tables wanted change, and a look is asked
Key == /\ state = "stopped" /\ keys < MaxKeys
       /\ keys' = keys + 1 /\ want' = want + 1
       /\ cmdq' = LookQ(want + 1) /\ looking' = LookL /\ again' = LookA
       /\ UNCHANGED <<evq, target, state, shown, runs, placing, hot>>
\* F10 and the like at a stop; Shift+F5 at any time: the session ends, and no stop counts any more
Run  == /\ state = "stopped" /\ runs < MaxRuns
        /\ runs' = runs + 1 /\ cmdq' = Append(cmdq, [k |-> "run"]) /\ state' = "busy"
        /\ UNCHANGED <<evq, target, looking, again, want, shown, keys, placing, hot>>
Quit == /\ state # "none" /\ ~\E i \in 1..Len(cmdq) : cmdq[i].k = "quit"
        /\ cmdq' = Append(cmdq, [k |-> "quit"]) /\ state' = "ending"
        /\ UNCHANGED <<evq, target, looking, again, want, shown, keys, runs, placing, hot>>
\* woke(): one event taken (all of it at once, as one turn of the loop's callback)
\* a stop (stopped()): the stack asked for; its frames (framed()), taken at a stop: the stop's own look
TakeStop == /\ evq # <<>> /\ Head(evq).k = "stopped" /\ evq' = Tail(evq)
            /\ IF state = "ending" /\ Variant # "stopafterquit" THEN UNCHANGED <<state, cmdq, placing, hot>>
               ELSE state' = "stopped" /\ cmdq' = Append(cmdq, [k |-> "stack"])
            /\ UNCHANGED <<target, looking, again, want, shown, keys, runs, placing, hot>>
TakeFrames == /\ evq # <<>> /\ Head(evq).k = "frames" /\ evq' = Tail(evq)
              /\ IF state = "stopped"
                 THEN want' = want + 1 /\ cmdq' = LookQ(want + 1) /\ looking' = LookL /\ again' = LookA
                 ELSE UNCHANGED <<cmdq, looking, again, want, placing, hot>>
              /\ UNCHANGED <<target, state, shown, keys, runs, placing, hot>>
TakeAnswer == /\ evq # <<>> /\ Head(evq).k = "answer" /\ evq' = Tail(evq)
              /\ LET a == Head(evq) IN
                 LET l == IF looking > 0 THEN looking - 1 ELSE 0 IN
                 /\ shown' = IF state = "stopped" THEN [shown EXCEPT ![a.t] = a.v] ELSE shown
                 /\ IF l = 0 /\ again /\ state = "stopped"
                    THEN cmdq' = cmdq \o Asks(want) /\ looking' = 2 /\ again' = FALSE
                    ELSE cmdq' = cmdq /\ looking' = l /\ UNCHANGED again
              /\ UNCHANGED <<target, state, want, keys, runs, placing, hot>>
\* Ctrl+F10, Ctrl+Shift+F10 at a stop: the cursor's line asked for
Cursor == /\ state = "stopped" /\ ~placing /\ keys < MaxKeys /\ keys' = keys + 1
          /\ cmdq' = Append(cmdq, [k |-> "place"]) /\ placing' = TRUE
          /\ state' = IF Variant = "busy" THEN "busy" ELSE state
          /\ UNCHANGED <<evq, target, looking, again, want, shown, runs, hot>>
\* its answer: a run, or the move, only while the program still stands still
TakePlaces == /\ evq # <<>> /\ Head(evq).k = "places" /\ evq' = Tail(evq) /\ placing' = FALSE
              /\ IF state = "stopped" \/ Variant = "busy"
                 THEN \/ runs < MaxRuns /\ runs' = runs + 1 /\ cmdq' = Append(cmdq, [k |-> "run"]) /\ state' = "busy"
                      \/ cmdq' = Append(cmdq, [k |-> "goto"]) /\ state' = "stopped" /\ UNCHANGED runs
                 ELSE UNCHANGED <<cmdq, state, runs, hot>>
              /\ UNCHANGED <<target, looking, again, want, shown, keys, hot>>
\* the move's answer: moved, the stack again, as at a stop; not moved, nothing
TakeMoved == /\ evq # <<>> /\ Head(evq).k = "moved" /\ evq' = Tail(evq)
             /\ IF state = "stopped" /\ Head(evq).ok THEN cmdq' = Append(cmdq, [k |-> "stack"]) ELSE UNCHANGED cmdq
             /\ UNCHANGED <<target, state, looking, again, want, shown, keys, runs, placing, hot>>
TakeGone == /\ evq # <<>> /\ Head(evq).k = "gone" /\ evq' = Tail(evq) /\ state' = "none"
            /\ UNCHANGED <<cmdq, target, looking, again, want, shown, keys, runs, placing, hot>>
Take == TakeStop \/ TakeFrames \/ TakeAnswer \/ TakePlaces \/ TakeMoved \/ TakeGone
Editor == Key \/ Run \/ Quit \/ Cursor \/ Take

\* ---- the engine thread (session.c): commands in order, one event each where it has one ----
Pop == /\ cmdq # <<>> /\ target # "gone" /\ cmdq' = Tail(cmdq)
       /\ ~(Variant = "starve" /\ target = "running" /\ hot)   \* "starve": looked at between the waits only
       /\ LET c == Head(cmdq) IN
          CASE c.k = "ask"  -> evq' = Append(evq, [k |-> "answer", t |-> c.t, v |-> IF target = "stopped" THEN c.v ELSE 0])
                               /\ UNCHANGED target
            [] c.k = "stack" -> evq' = Append(evq, [k |-> "frames"]) /\ UNCHANGED target
            [] c.k = "run"  -> target' = "running" /\ UNCHANGED evq
            [] c.k = "quit" -> target' = "gone" /\ evq' = Append(evq, [k |-> "gone"])
            [] c.k = "place" -> evq' = Append(evq, [k |-> "places"]) /\ UNCHANGED target
            [] c.k = "goto" -> \E ok \in BOOLEAN : evq' = Append(evq, [k |-> "moved", ok |-> ok]) /\ UNCHANGED target
       /\ hot' = (hot /\ Head(cmdq).k # "run")
       /\ UNCHANGED <<state, looking, again, want, shown, keys, runs, placing>>
\* a run stops by itself, unless it runs round a loop through a breakpoint it passes
Stops == /\ target = "running" /\ ~hot /\ target' = "stopped" /\ evq' = Append(evq, [k |-> "stopped"])
         /\ UNCHANGED <<cmdq, state, looking, again, want, shown, keys, runs, placing, hot>>
\* the program comes to such a loop
Loop == /\ target = "running" /\ ~hot /\ hot' = TRUE
        /\ UNCHANGED <<cmdq, evq, target, state, looking, again, want, shown, keys, runs, placing>>
Engine == Pop \/ Stops \/ Loop

Next == Editor \/ Engine
Spec == Init /\ [][Next]_vars /\ WF_vars(Engine) /\ WF_vars(Pop) /\ WF_vars(Take)

\* ---- properties ----
AsksIn(q) == Len(SelectSeq(q, LAMBDA c : c.k = "ask"))
OneLook   == AsksIn(cmdq) <= 2
Quiet     == cmdq = <<>> /\ evq = <<>> /\ state = "stopped" /\ target = "stopped"
Fresh     == Quiet => shown = <<want, want>>
EndsClean == state = "none" => looking = 0
QuitLast  == \A i \in 1..Len(cmdq) : cmdq[i].k = "quit" => i = Len(cmdq)
QuitTaken == [](state = "ending" => <>(state = "none"))
Settles   == [](state = "stopped" /\ shown # <<want, want>> => <>(shown = <<want, want>> \/ state # "stopped"))
=============================================================================
