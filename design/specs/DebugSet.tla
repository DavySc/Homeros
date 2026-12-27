---- MODULE DebugSet ----
\* A breakpoint set, cleared or given a condition while the program runs
\* (Davy, 2026-12-23: "as in Visual Studio", F9 while it runs works at
\* once): from the key to the engine, through the command queue
\* (DebugQueue.tla).  How the engine writes the target's memory then is
\* DebugRun.tla's Change.
\* Properties, stated before the mechanism:
\*   Now     while the program runs on, the breakpoints the engine stops at
\*           become the ones the editor shows, without a stop between
\*   Unseen  setting one never stops the program, nor starts a stopped one
\*   Count   a breakpoint's hits so far are not lost by a change (its hit
\*           count goes on, Visual Studio's)
\* Mechanism.  F5 asks where each breakpoint's code is, and when all answers
\* are in sends the run with all of them (go, send_run).  A change made
\* while the editor believes the target runs, or while those answers are
\* still out, sends the whole set again, behind the run.  To place it the
\* engine must answer where a line's code is while the target runs too: that
\* is in the debug information, and does not look at the program
\* (DebugHalt.tla, Untouched).  Running, the engine takes a set over and
\* keeps its own hits; stopped, it drops it: the target stopped by itself a
\* moment before, and the next run brings the whole set.
\* Variants that must fail: "nextrun" sends no set (debug.c before PR 310);
\* "snapshot" loses a change made while the run's answers are out (go()'s
\* took[]); "haltrun" halts and runs on, which the editor shows as a stop;
\* "recount" takes the hits the editor last heard of with the set.
\* debug.c since PR 310 has another mechanism (DebugPlace.tla): it halts the
\* program, unseen, and runs on with the set, so Now does not hold there: a
\* breakpoint passed between the key and that halt is missed.
EXTENDS Naturals, Sequences
CONSTANTS Changes, Runs, Hits, Variant

VARIABLES want,   \* the editor's breakpoints, as a version
          placing,\* the run's answers are out
          snap,   \* the version the run's asks were made for
          sent, taken,   \* runs sent, stops taken
          known,  \* the hits the editor last heard of
          cmds, evs,     \* the queues: <<kind, version, hits>>; <<hits>>
          running, has, count,   \* the engine's: the target runs, its set's version, its hits
          real,   \* the hits there have been
          bad
vars == <<want, placing, snap, sent, taken, known, cmds, evs, running, has, count, real, bad>>
engine == <<running, has, count, real, bad>>

Init == want = 0 /\ placing = FALSE /\ snap = 0 /\ sent = 0 /\ taken = 0 /\ known = 0 /\ cmds = <<>> /\ evs = <<>>
        /\ running = FALSE /\ has = 0 /\ count = 0 /\ real = 0 /\ bad = ""

Go == /\ ~placing /\ taken = sent /\ sent < Runs /\ placing' = TRUE /\ snap' = want
      /\ UNCHANGED <<want, sent, taken, known, cmds, evs, engine>>
SendRun == /\ placing /\ placing' = FALSE /\ sent' = sent + 1
           /\ cmds' = cmds \o <<<<"run", snap, known>>>> \o (IF want # snap /\ Variant \notin {"snapshot", "nextrun"} THEN <<<<"set", want, known>>>> ELSE <<>>)
           /\ UNCHANGED <<want, snap, taken, known, evs, engine>>
\* F9, :Break
Change == /\ want < Changes /\ want' = want + 1
          /\ cmds' = (IF sent > taken /\ Variant # "nextrun" THEN Append(cmds, <<"set", want + 1, known>>) ELSE cmds)
          /\ UNCHANGED <<placing, snap, sent, taken, known, evs, engine>>
Take == /\ evs # <<>> /\ evs' = Tail(evs) /\ taken' = taken + 1 /\ known' = Head(evs)[1]
        /\ UNCHANGED <<want, placing, snap, sent, cmds, engine>>

Command == /\ cmds # <<>> /\ cmds' = Tail(cmds)
           /\ LET c == Head(cmds) IN
              CASE c[1] = "run" -> running' = TRUE /\ has' = c[2] /\ count' = c[3] /\ UNCHANGED <<evs, bad>>
                [] c[1] = "set" /\ running /\ Variant = "haltrun" ->
                     running' = FALSE /\ evs' = Append(evs, <<count>>) /\ bad' = "Unseen" /\ UNCHANGED <<has, count>>
                [] c[1] = "set" /\ running /\ Variant # "haltrun" ->
                     has' = c[2] /\ count' = (IF Variant = "recount" THEN c[3] ELSE count) /\ UNCHANGED <<running, evs, bad>>
                [] OTHER -> UNCHANGED <<running, has, count, evs, bad>>
           /\ UNCHANGED <<want, placing, snap, sent, taken, known, real>>
\* a thread comes to a breakpoint whose hit count is not met yet
Hit == /\ running /\ real < Hits /\ real' = real + 1 /\ count' = count + 1
       /\ UNCHANGED <<want, placing, snap, sent, taken, known, cmds, evs, running, has, bad>>
Stop == /\ running /\ running' = FALSE /\ evs' = Append(evs, <<count>>)
        /\ UNCHANGED <<want, placing, snap, sent, taken, known, cmds, has, count, real, bad>>

Next == Go \/ SendRun \/ Change \/ Take \/ Command \/ Hit \/ Stop
Spec == Init /\ [][Next]_vars /\ WF_vars(Command) /\ WF_vars(SendRun) /\ WF_vars(Take)

Unseen == bad = ""
Count == count = real
Now == (running /\ has # want) ~> (has = want \/ ~running)
====
