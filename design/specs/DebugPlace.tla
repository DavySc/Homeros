-------------------------------- MODULE DebugPlace --------------------------------
(* Breakpoints set while the program runs, and Ctrl-C, from the editor's side (src/debug/debug.c);
   the engine's halt is DebugHalt.tla's, the queue Queue.tla's.  Davy, 2026-12-23: F9 while the
   program runs takes effect at once (Visual Studio), and Ctrl-C pauses it.  A step (F10, F11,
   Shift+F11) is not halted for F9: halted, it would end inside the call it steps over (review of
   PR 310, 2); the step's stop takes the new breakpoints at the next run.  A run here is F5's.

   Properties, stated before the mechanism:
     Fresh     the program never runs with breakpoints older than the editor's unless the editor
               has a halt for that on the way (so a breakpoint set while it runs is in force as
               soon as that halt is taken)
     Resolved  every halt the editor wants is done with: the run it meant stopped
     Quiet     a stop the user sees is never a halt the user did not ask for (F9's halt is not a stop)
     Answered  Ctrl-C while the program runs ends in a stop the user sees
     Bounded   the editor never has more than four commands out (push() aborts on a full queue)
     Clean     after Shift+F5 the editor sends no run (its breakpoints may have changed since the places
               were asked, review of PR 310, A)
     Count     a breakpoint's hits so far are not lost by F9's halt (its hit count goes on, Visual
               Studio's)

   What makes it hard: a run goes out only after the places of its breakpoints are answered (the
   asks phase), and the engine drops a halt that comes while nothing runs; so a halt sent in the
   asks phase is lost, and a program left alone may run for ever.  A halt the editor sent may also
   meet a run that stopped by itself.

   Mechanism. The editor wants a halt (want: "place" after F9, "user" after Ctrl-C, which wins).
   While the run is out it sends one, once a run.  Before that, the program stands still: when the
   last place is in, F9's wish asks the places again with the breakpoints now, and Ctrl-C's shows
   the stop where it stands, with no run.  At a halt's stop it wanted for F9 it runs on at once
   with the breakpoints it has now, saying nothing; any other stop is shown, and the wish ends
   with it.  Every stop brings the hits so far, F9's halt too, and a run takes them along.
   Shift+F5 ends the wish, and answers that come after it send nothing.  The run leaves
   room in the queue for two halts (a late one and this run's) and the quit.

   Variants that must fail:
     "nohalt"   F9 while it runs sends no halt: the breakpoint waits for a stop
     "early"    the halt goes out in the asks phase, before the run: the engine drops it
     "redoall"  every halt's stop runs on, the user's too
     "twice"    each key sends a halt of its own
     "afterquit" the last place answered after Shift+F5 still sends the run
     "recount"  F9's halt runs on with the hits of the last stop shown
   Not promised: a breakpoint passed between the key and the halt is missed. *)
EXTENDS Naturals, Sequences

CONSTANTS MaxVer, MaxRuns, MaxHits, Variant

VARIABLES phase,     \* the editor: "stopped", "asking" (the places asked, the run not out), "out" (the run out, its stop not
                     \* taken), "ending" (Shift+F5 sent)
          ver,       \* the editor's breakpoints: how often F9 changed them
          snap,      \* the breakpoints the run being asked for takes (go() copies them)
          want,      \* the halt the editor wants: "none", "place", "user"
          pushed,    \* that halt is in the commands
          shown,     \* stops shown
          pressed,   \* Ctrl-C pressed, no stop shown since
          bad,       \* a halt for F9 was shown as a stop
          runs,      \* runs the user started (F5)
          commands,  \* the queue to the engine: <<"run", v, hits>>, <<"halt">>, <<"quit">>
          unclean,   \* a run was sent after the quit
          events,    \* the queue to the editor: <<"stop", kind, hits>>, kind "halt" or "self"
          running, runver, ended,  \* the engine: the target runs, with breakpoints runver; it took the quit
          known, count, real   \* a breakpoint's hits: the editor's, the engine's, those there have been
vars == <<phase, ver, snap, want, pushed, shown, pressed, bad, runs, commands, unclean, events, running, runver, ended, known, count, real>>
eng == <<running, runver, ended, count, real>>

Init == /\ phase = "stopped" /\ ver = 0 /\ snap = 0 /\ want = "none" /\ pushed = FALSE /\ shown = 0
        /\ pressed = FALSE /\ bad = FALSE /\ runs = 0 /\ commands = <<>> /\ events = <<>>
        /\ running = FALSE /\ runver = 0 /\ ended = FALSE /\ unclean = FALSE
        /\ known = 0 /\ count = 0 /\ real = 0

\* the editor
Start == /\ phase = "stopped" /\ runs < MaxRuns /\ runs' = runs + 1
         /\ phase' = "asking" /\ snap' = ver
         /\ UNCHANGED <<ver, want, pushed, shown, pressed, bad, commands, unclean, events, known, eng>>
\* the last place answered: the run goes; wanted meanwhile, F9's asks again with the breakpoints now, Ctrl-C's
\* stops there, the program not run (it stands still while the places are asked)
Send == /\ (phase = "asking" \/ (phase = "ending" /\ Variant = "afterquit" /\ ~unclean))
        /\ IF want = "none" \/ Variant = "early" \/ phase = "ending"
           THEN /\ commands' = Append(commands, <<"run", snap, known>>) /\ phase' = (IF phase = "ending" THEN phase ELSE "out")
                /\ unclean' = (phase = "ending") /\ UNCHANGED <<snap, want, shown, pressed>>
           ELSE IF want = "place" THEN snap' = ver /\ want' = "none" /\ UNCHANGED <<phase, commands, shown, pressed, unclean>>
           ELSE phase' = "stopped" /\ want' = "none" /\ shown' = shown + 1 /\ pressed' = FALSE /\ UNCHANGED <<snap, commands, unclean>>
        /\ UNCHANGED <<ver, pushed, bad, runs, events, known, eng>>
Wish(w) == /\ want' = (IF want = "user" THEN "user" ELSE w)
           /\ IF (phase = "out" \/ Variant = "early") /\ (~pushed \/ Variant = "twice") /\ Len(commands) < 5
              THEN commands' = Append(commands, <<"halt">>) /\ pushed' = TRUE
              ELSE UNCHANGED <<commands, pushed>>
F9 == /\ ver < MaxVer /\ ver' = ver + 1
      /\ IF phase \in {"asking", "out"} /\ Variant # "nohalt" THEN Wish("place")
         ELSE UNCHANGED <<want, pushed, commands>>
      /\ UNCHANGED <<phase, snap, shown, pressed, bad, runs, unclean, events, known, eng>>
CtrlC == /\ phase \in {"asking", "out"} /\ pressed' = TRUE /\ Wish("user")
         /\ UNCHANGED <<phase, ver, snap, shown, bad, runs, unclean, events, known, eng>>
\* Shift+F5: the quit goes; what comes after it is let be (stopped(): ENDING)
Quit == /\ phase \in {"asking", "out"} /\ phase' = "ending" /\ want' = "none" /\ pressed' = FALSE
        /\ commands' = Append(commands, <<"quit">>)
        /\ UNCHANGED <<ver, snap, pushed, shown, bad, runs, unclean, events, known, eng>>
TakeEnding == /\ phase = "ending" /\ events # <<>> /\ events' = Tail(events)
              /\ UNCHANGED <<phase, ver, snap, want, pushed, shown, pressed, bad, runs, commands, unclean, known, eng>>
Take == /\ phase # "ending" /\ events # <<>> /\ events' = Tail(events) /\ pushed' = FALSE
        /\ IF Head(events)[2] = "halt" /\ (want = "place" \/ (Variant = "redoall" /\ want = "user"))
           THEN /\ phase' = "asking" /\ snap' = ver /\ want' = "none"   \* runs on, the stop not shown
                /\ known' = (IF Variant = "recount" THEN known ELSE Head(events)[3])
                /\ UNCHANGED <<shown, pressed, bad>>
           ELSE /\ phase' = "stopped" /\ want' = "none" /\ shown' = shown + 1 /\ pressed' = FALSE
                /\ bad' = (bad \/ (Head(events)[2] = "halt" /\ ~pressed))
                /\ known' = Head(events)[3] /\ UNCHANGED snap
        /\ UNCHANGED <<ver, runs, commands, unclean, eng>>

\* the engine (session.c): stopped it starts a run and drops a halt; running a halt stops it; a quit ends it all
Command == /\ commands # <<>> /\ commands' = Tail(commands)
           /\ LET c == Head(commands) IN
              IF ended THEN UNCHANGED <<events, running, runver, ended, count>>
              ELSE IF c[1] = "quit" THEN running' = FALSE /\ ended' = TRUE /\ UNCHANGED <<events, runver, count>>
              ELSE IF c[1] = "run" /\ ~running THEN running' = TRUE /\ runver' = c[2] /\ count' = c[3] /\ UNCHANGED <<events, ended>>
              ELSE IF c[1] = "halt" /\ running THEN running' = FALSE /\ events' = Append(events, <<"stop", "halt", count>>) /\ UNCHANGED <<runver, ended, count>>
              ELSE UNCHANGED <<events, running, runver, ended, count>>
           /\ UNCHANGED <<phase, ver, snap, want, pushed, shown, pressed, bad, runs, unclean, known, real>>
\* the program stops by itself (a breakpoint, a step's end, its exit), or never: no fairness
Self == /\ running /\ running' = FALSE /\ events' = Append(events, <<"stop", "self", count>>)
        /\ UNCHANGED <<phase, ver, snap, want, pushed, shown, pressed, bad, runs, commands, unclean, runver, ended, known, count, real>>
\* a thread comes to a breakpoint whose hit count is not met yet
Hit == /\ running /\ real < MaxHits /\ real' = real + 1 /\ count' = count + 1
       /\ UNCHANGED <<phase, ver, snap, want, pushed, shown, pressed, bad, runs, commands, unclean, events, running, runver, ended, known>>

Next == Start \/ Send \/ F9 \/ CtrlC \/ Quit \/ Take \/ TakeEnding \/ Command \/ Self \/ Hit
Spec == Init /\ [][Next]_vars /\ WF_vars(Send) /\ WF_vars(Take) /\ WF_vars(Command)

Fresh == running /\ runver < ver /\ phase # "ending" => want # "none"   \* ending: it goes
Quiet == ~bad
Bounded == Len(commands) <= 4
Clean == ~unclean
Count == running => count = real
Resolved == (want # "none") ~> (want = "none")
Answered == pressed ~> ~pressed
=============================================================================
