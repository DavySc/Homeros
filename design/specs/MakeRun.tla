------------------------------- MODULE MakeRun -------------------------------
(***************************************************************************)
(* SPC m r (src/tools/cmake.c): build a project with :make's runner, and  *)
(* when that build ends with 0, start the project's program.  While it    *)
(* builds the user may look up another project (any :CMake or SPC m key   *)
(* moves cmake.c's current project), start another command (it replaces  *)
(* the build), or write a file while :make's window is shown (the last    *)
(* command runs again).                                                    *)
(*                                                                         *)
(* Properties, stated before the mechanism:                               *)
(*  RightProgram  a program started is the one of the project whose build *)
(*                just ended with 0.                                       *)
(*  Once          one SPC m r starts at most one program.                  *)
(*  Runs          a build of SPC m r that ends with 0 starts its program.  *)
(*                                                                         *)
(* Mechanism (Variant = "ok"): SPC m r keeps its project (runp) and gives  *)
(* make_run a callback; the build's end calls it only with 0, and the     *)
(* callback takes runp, not the current project.  A new command replaces  *)
(* the callback with its own (none); a rerun (a write, SPC c C) has none. *)
(* Broken variants, each must fail TLC:                                    *)
(*  "current"  the callback reads the current project (PR 215 as first    *)
(*             reviewed): fails RightProgram                               *)
(*  "keep"     a rerun keeps the callback: fails Once                      *)
(***************************************************************************)
EXTENDS Naturals

CONSTANTS Projects, Variant

\* started: the program the last build's end started (None: none);
\* req: programs started since the last SPC m r
VARIABLES cur, runp, job, building, cb, started, req, ended
vars == <<cur, runp, job, building, cb, started, req, ended>>

None == "none"

Init == /\ cur \in Projects /\ runp = None /\ job = None /\ building = FALSE
        /\ cb = FALSE /\ started = None /\ req = 0 /\ ended = None

\* SPC m r in project p: a build of p with the callback; a request counted
RunKey(p) == /\ cur' = p /\ runp' = p /\ job' = p /\ building' = TRUE /\ cb' = TRUE
             /\ req' = 0 /\ started' = None /\ ended' = None

\* any other look-up of a project
Look(p) == /\ cur' = p /\ UNCHANGED <<runp, job, building, cb, started, req, ended>>

\* another command (SPC m m, :make ...) in project p replaces the build
Other(p) == /\ cur' = p /\ job' = p /\ building' = TRUE /\ cb' = FALSE
            /\ UNCHANGED <<runp, started, req, ended>>

\* a write while :make's window is shown: the last command runs again
Rerun == /\ job /= None /\ building' = TRUE
         /\ cb' = (Variant = "keep" /\ cb)
         /\ UNCHANGED <<cur, runp, job, started, req, ended>>

\* the build ends with 0: the callback starts a program
Ok == /\ building /\ building' = FALSE /\ ended' = job
      /\ IF cb THEN /\ started' = IF Variant = "current" THEN cur ELSE runp
                    /\ req' = req + 1
               ELSE started' = None /\ UNCHANGED req
      /\ UNCHANGED <<cur, runp, job, cb>>

\* the build fails: nothing starts
Fail == /\ building /\ building' = FALSE /\ ended' = None /\ started' = None
        /\ UNCHANGED <<cur, runp, job, cb, req>>

Next == \/ \E p \in Projects : RunKey(p) \/ Look(p) \/ Other(p)
        \/ Rerun \/ Ok \/ Fail

Spec == Init /\ [][Next]_vars

RightProgram == started /= None => started = ended
Once         == req <= 1
\* a step that ends SPC m r's own build with 0 starts its program
Runs         == [][building /\ cb /\ job = runp /\ ~building' /\ ended' /= None => started' = runp]_vars
\* bound for TLC: one request's count cannot grow without new requests
Bound        == req <= 3
=============================================================================
