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

   Mechanism: one look out at a time. look() with a look out only notes `again`; the answer of a
   look's last table, taken while the program stands still, sends the look noted meanwhile. The
   engine answers every ask, in order, before it handles what comes after it; an ask taken while
   the program runs is answered stale (empty). An answer is shown only while the editor thinks
   the program stands still. After Shift+F5 the editor sends nothing more and a stop the engine
   had already sent does not count.

   Variant: "ok", or a broken one that must fail: "noguard" sends every look at once; "noagain"
   forgets a look asked while one is out; "stopafterquit" takes a stop that comes after Shift+F5
   as a stop (PR 183's code: a key at that stop sends a look the engine, gone, never answers, and
   every later look of the next session waits for it). *)
EXTENDS Naturals, Sequences
CONSTANTS MaxKeys, MaxRuns, Variant

VARIABLES cmdq, evq,              \* the two queues
          target,                 \* the engine's view: "stopped", "running", "gone"
          state,                  \* the editor's: "stopped", "busy", "ending" (Shift+F5 sent), "none"
          looking, again,         \* answers awaited; a look asked meanwhile
          want, shown,            \* the version of the tables last asked for; per table, the version shown
          keys, runs              \* bounds
vars == <<cmdq, evq, target, state, looking, again, want, shown, keys, runs>>

Init == /\ cmdq = <<>> /\ evq = <<[k |-> "stopped"]>> /\ target = "stopped"
        /\ state = "busy" /\ looking = 0 /\ again = FALSE
        /\ want = 0 /\ shown = <<0, 0>> /\ keys = 0 /\ runs = 0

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
       /\ UNCHANGED <<evq, target, state, shown, runs>>
\* F10 and the like at a stop; Shift+F5 at any time: the session ends, and no stop counts any more
Run  == /\ state = "stopped" /\ runs < MaxRuns
        /\ runs' = runs + 1 /\ cmdq' = Append(cmdq, [k |-> "run"]) /\ state' = "busy"
        /\ UNCHANGED <<evq, target, looking, again, want, shown, keys>>
Quit == /\ state # "none" /\ ~\E i \in 1..Len(cmdq) : cmdq[i].k = "quit"
        /\ cmdq' = Append(cmdq, [k |-> "quit"]) /\ state' = "ending"
        /\ UNCHANGED <<evq, target, looking, again, want, shown, keys, runs>>
\* woke(): one event taken (all of it at once, as one turn of the loop's callback)
\* a stop (stopped()): the stack asked for; its frames (framed()), taken at a stop: the stop's own look
TakeStop == /\ evq # <<>> /\ Head(evq).k = "stopped" /\ evq' = Tail(evq)
            /\ IF state = "ending" /\ Variant # "stopafterquit" THEN UNCHANGED <<state, cmdq>>
               ELSE state' = "stopped" /\ cmdq' = Append(cmdq, [k |-> "stack"])
            /\ UNCHANGED <<target, looking, again, want, shown, keys, runs>>
TakeFrames == /\ evq # <<>> /\ Head(evq).k = "frames" /\ evq' = Tail(evq)
              /\ IF state = "stopped"
                 THEN want' = want + 1 /\ cmdq' = LookQ(want + 1) /\ looking' = LookL /\ again' = LookA
                 ELSE UNCHANGED <<cmdq, looking, again, want>>
              /\ UNCHANGED <<target, state, shown, keys, runs>>
TakeAnswer == /\ evq # <<>> /\ Head(evq).k = "answer" /\ evq' = Tail(evq)
              /\ LET a == Head(evq) IN
                 LET l == IF looking > 0 THEN looking - 1 ELSE 0 IN
                 /\ shown' = IF state = "stopped" THEN [shown EXCEPT ![a.t] = a.v] ELSE shown
                 /\ IF l = 0 /\ again /\ state = "stopped"
                    THEN cmdq' = cmdq \o Asks(want) /\ looking' = 2 /\ again' = FALSE
                    ELSE cmdq' = cmdq /\ looking' = l /\ UNCHANGED again
              /\ UNCHANGED <<target, state, want, keys, runs>>
TakeGone == /\ evq # <<>> /\ Head(evq).k = "gone" /\ evq' = Tail(evq) /\ state' = "none"
            /\ UNCHANGED <<cmdq, target, looking, again, want, shown, keys, runs>>
Take == TakeStop \/ TakeFrames \/ TakeAnswer \/ TakeGone
Editor == Key \/ Run \/ Quit \/ Take

\* ---- the engine thread (session.c): commands in order, one event each where it has one ----
Pop == /\ cmdq # <<>> /\ target # "gone" /\ cmdq' = Tail(cmdq)
       /\ LET c == Head(cmdq) IN
          CASE c.k = "ask"  -> evq' = Append(evq, [k |-> "answer", t |-> c.t, v |-> IF target = "stopped" THEN c.v ELSE 0])
                               /\ UNCHANGED target
            [] c.k = "stack" -> evq' = Append(evq, [k |-> "frames"]) /\ UNCHANGED target
            [] c.k = "run"  -> target' = "running" /\ UNCHANGED evq
            [] c.k = "quit" -> target' = "gone" /\ evq' = Append(evq, [k |-> "gone"])
       /\ UNCHANGED <<state, looking, again, want, shown, keys, runs>>
Stops == /\ target = "running" /\ target' = "stopped" /\ evq' = Append(evq, [k |-> "stopped"])
         /\ UNCHANGED <<cmdq, state, looking, again, want, shown, keys, runs>>
Engine == Pop \/ Stops

Next == Editor \/ Engine
Spec == Init /\ [][Next]_vars /\ WF_vars(Engine) /\ WF_vars(Take)

\* ---- properties ----
AsksIn(q) == Len(SelectSeq(q, LAMBDA c : c.k = "ask"))
OneLook   == AsksIn(cmdq) <= 2
Quiet     == cmdq = <<>> /\ evq = <<>> /\ state = "stopped" /\ target = "stopped"
Fresh     == Quiet => shown = <<want, want>>
EndsClean == state = "none" => looking = 0
Settles   == [](state = "stopped" /\ shown # <<want, want>> => <>(shown = <<want, want>> \/ state # "stopped"))
=============================================================================
