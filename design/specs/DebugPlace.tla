-------------------------------- MODULE DebugPlace --------------------------------
(* Breakpoints set while the program runs, and Ctrl-C, from the editor's side (src/debug/debug.c);
   the engine's halt is DebugHalt.tla's, the queue Queue.tla's.  Davy, 2026-12-23: F9 while the
   program runs takes effect at once (Visual Studio), and Ctrl-C pauses it.

   Properties, stated before the mechanism:
     Fresh     the program never runs with breakpoints older than the editor's unless the editor
               has a halt for that on the way (so a breakpoint set while it runs is in force as
               soon as that halt is taken)
     Resolved  every halt the editor wants is done with: the run it meant stopped
     Quiet     a stop the user sees is never a halt the user did not ask for (F9's halt is not a stop)
     Answered  Ctrl-C while the program runs ends in a stop the user sees
     Bounded   the editor never has more than three commands out (push() aborts on a full queue)

   What makes it hard: a run goes out only after the places of its breakpoints are answered (the
   asks phase), and the engine drops a halt that comes while nothing runs; so a halt sent in the
   asks phase is lost, and a program left alone may run for ever.  A halt the editor sent may also
   meet a run that stopped by itself.

   Mechanism. The editor wants a halt (want: "place" after F9, "user" after Ctrl-C, which wins).
   While the run is out it sends one, once a run.  Before that, the program stands still: when the
   last place is in, F9's wish asks the places again with the breakpoints now, and Ctrl-C's shows
   the stop where it stands, with no run.  At a halt's stop it wanted for F9 it runs on at once
   with the breakpoints it has now, saying nothing; any other stop is shown, and the wish ends
   with it.  The run leaves room in the queue for two halts (a late one and this run's).

   Variants that must fail:
     "nohalt"   F9 while it runs sends no halt: the breakpoint waits for a stop
     "early"    the halt goes out in the asks phase, before the run: the engine drops it
     "redoall"  every halt's stop runs on, the user's too
     "twice"    each key sends a halt of its own *)
EXTENDS Naturals, Sequences

CONSTANTS MaxVer, MaxRuns, Variant

VARIABLES phase,     \* the editor: "stopped", "asking" (the places asked, the run not out), "out" (the run out, its stop not taken)
          ver,       \* the editor's breakpoints: how often F9 changed them
          snap,      \* the breakpoints the run being asked for takes (go() copies them)
          want,      \* the halt the editor wants: "none", "place", "user"
          pushed,    \* that halt is in the commands
          shown,     \* stops shown
          pressed,   \* Ctrl-C pressed, no stop shown since
          bad,       \* a halt for F9 was shown as a stop
          runs,      \* runs the user started (F5)
          commands,  \* the queue to the engine: <<"run", v>>, <<"halt">>
          events,    \* the queue to the editor: <<"stop", kind>>, kind "halt" or "self"
          running, runver   \* the engine: the target runs, with breakpoints runver
vars == <<phase, ver, snap, want, pushed, shown, pressed, bad, runs, commands, events, running, runver>>
eng == <<running, runver>>

Init == /\ phase = "stopped" /\ ver = 0 /\ snap = 0 /\ want = "none" /\ pushed = FALSE /\ shown = 0
        /\ pressed = FALSE /\ bad = FALSE /\ runs = 0 /\ commands = <<>> /\ events = <<>>
        /\ running = FALSE /\ runver = 0

\* the editor
Start == /\ phase = "stopped" /\ runs < MaxRuns /\ runs' = runs + 1
         /\ phase' = "asking" /\ snap' = ver
         /\ UNCHANGED <<ver, want, pushed, shown, pressed, bad, commands, events, eng>>
\* the last place answered: the run goes; wanted meanwhile, F9's asks again with the breakpoints now, Ctrl-C's
\* stops there, the program not run (it stands still while the places are asked)
Send == /\ phase = "asking"
        /\ IF want = "none" \/ Variant = "early"
           THEN commands' = Append(commands, <<"run", snap>>) /\ phase' = "out" /\ UNCHANGED <<snap, want, shown, pressed>>
           ELSE IF want = "place" THEN snap' = ver /\ want' = "none" /\ UNCHANGED <<phase, commands, shown, pressed>>
           ELSE phase' = "stopped" /\ want' = "none" /\ shown' = shown + 1 /\ pressed' = FALSE /\ UNCHANGED <<snap, commands>>
        /\ UNCHANGED <<ver, pushed, bad, runs, events, eng>>
Wish(w) == /\ want' = (IF want = "user" THEN "user" ELSE w)
           /\ IF (phase = "out" \/ Variant = "early") /\ (~pushed \/ Variant = "twice") /\ Len(commands) < 4
              THEN commands' = Append(commands, <<"halt">>) /\ pushed' = TRUE
              ELSE UNCHANGED <<commands, pushed>>
F9 == /\ ver < MaxVer /\ ver' = ver + 1
      /\ IF phase # "stopped" /\ Variant # "nohalt" THEN Wish("place")
         ELSE UNCHANGED <<want, pushed, commands>>
      /\ UNCHANGED <<phase, snap, shown, pressed, bad, runs, events, eng>>
CtrlC == /\ phase # "stopped" /\ pressed' = TRUE /\ Wish("user")
         /\ UNCHANGED <<phase, ver, snap, shown, bad, runs, events, eng>>
Take == /\ events # <<>> /\ events' = Tail(events) /\ pushed' = FALSE
        /\ IF Head(events)[2] = "halt" /\ (want = "place" \/ (Variant = "redoall" /\ want = "user"))
           THEN /\ phase' = "asking" /\ snap' = ver /\ want' = "none"   \* runs on, the stop not shown
                /\ UNCHANGED <<shown, pressed, bad>>
           ELSE /\ phase' = "stopped" /\ want' = "none" /\ shown' = shown + 1 /\ pressed' = FALSE
                /\ bad' = (bad \/ (Head(events)[2] = "halt" /\ ~pressed))
                /\ UNCHANGED snap
        /\ UNCHANGED <<ver, runs, commands, eng>>

\* the engine (session.c): stopped it starts a run and drops a halt; running a halt stops it
Command == /\ commands # <<>> /\ commands' = Tail(commands)
           /\ LET c == Head(commands) IN
              IF c[1] = "run" /\ ~running THEN running' = TRUE /\ runver' = c[2] /\ UNCHANGED events
              ELSE IF c[1] = "halt" /\ running THEN running' = FALSE /\ events' = Append(events, <<"stop", "halt">>) /\ UNCHANGED runver
              ELSE UNCHANGED <<events, eng>>
           /\ UNCHANGED <<phase, ver, snap, want, pushed, shown, pressed, bad, runs>>
\* the program stops by itself (a breakpoint, a step's end, its exit), or never: no fairness
Self == /\ running /\ running' = FALSE /\ events' = Append(events, <<"stop", "self">>)
        /\ UNCHANGED <<phase, ver, snap, want, pushed, shown, pressed, bad, runs, commands, runver>>

Next == Start \/ Send \/ F9 \/ CtrlC \/ Take \/ Command \/ Self
Spec == Init /\ [][Next]_vars /\ WF_vars(Send) /\ WF_vars(Take) /\ WF_vars(Command)

Fresh == running /\ runver < ver => want # "none"
Quiet == ~bad
Bounded == Len(commands) <= 3
Resolved == (want # "none") ~> (want = "none")
Answered == pressed ~> ~pressed
=============================================================================
