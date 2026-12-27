------------------------------- MODULE LuaAsk -------------------------------
(***************************************************************************)
(* A LuaLS needs the folders only an nvim can name (src/lsp/lsp.c,         *)
(* ask_nvim() and on_dirs()).  N servers start, end and start again at any *)
(* time (a restart, another project's file), one nvim answers for all.     *)
(* "closing" is a server whose last file closed before it was told.        *)
(*                                                                         *)
(* Properties, stated before the mechanism:                                *)
(*  Known   while a server is told (initialize), the answer is there: it   *)
(*          may ask for its settings again at any time.                    *)
(*  Quiet   a closing or dead server is not told.                          *)
(*  Told    a server that keeps running is told in the end.                *)
(*                                                                         *)
(* Mechanism (Variant = "wait"): initialize waits for nvim's end; a server *)
(* starting while an nvim runs waits for that one, a later one is told at  *)
(* once from the answer kept.                                              *)
(* Broken variants, must fail TLC:                                         *)
(*  "limit"  the first design: the answer is waited for up to a limit,     *)
(*           then initialize goes without it (seen with a cold disk)       *)
(*  "all"    nvim's end tells closing servers too                          *)
(*  "first"  nvim's end tells only one of the servers waiting              *)
(*  "again"  each start asks again and drops the answer it has             *)
(***************************************************************************)
EXTENDS Naturals

CONSTANTS N, Starts, Variant

VARIABLES sv, asking, have, left, bad
vars == <<sv, asking, have, left, bad>>
Srv == 1..N

Init == sv = [s \in Srv |-> "none"] /\ asking = FALSE /\ have = FALSE /\ left = Starts /\ bad = FALSE

\* start(): asks unless an nvim runs or has answered
Start(s) == /\ sv[s] = "none" /\ left > 0
            /\ left' = left - 1
            /\ have' = (have /\ Variant /= "again")
            /\ sv' = [sv EXCEPT ![s] = IF have' THEN "told" ELSE "waits"]
            /\ asking' = ~have'
            /\ UNCHANGED bad

Woken == IF Variant = "first" THEN {s \in Srv : sv[s] = "waits" /\ \A t \in 1..(s - 1) : sv[t] /= "waits"}
         ELSE {s \in Srv : sv[s] = "waits" \/ (Variant = "all" /\ sv[s] = "closing")}

\* on_dirs() at nvim's end
Answer == /\ asking
          /\ asking' = FALSE /\ have' = TRUE
          /\ bad' = (bad \/ \E s \in Woken : sv[s] = "closing")
          /\ sv' = [s \in Srv |-> IF s \in Woken /\ sv[s] = "waits" THEN "told" ELSE sv[s]]
          /\ UNCHANGED left

Limit(s) == Variant = "limit" /\ sv[s] = "waits" /\ sv' = [sv EXCEPT ![s] = "told"]
            /\ UNCHANGED <<asking, have, left, bad>>

Close(s) == sv[s] \in {"waits", "told"} /\ sv' = [sv EXCEPT ![s] = "closing"] /\ UNCHANGED <<asking, have, left, bad>>
Exit(s)  == sv[s] /= "none" /\ sv' = [sv EXCEPT ![s] = "none"] /\ UNCHANGED <<asking, have, left, bad>>

Next == Answer \/ \E s \in Srv : Start(s) \/ Limit(s) \/ Close(s) \/ Exit(s)
Spec == Init /\ [][Next]_vars /\ WF_vars(Answer)

Known == \A s \in Srv : sv[s] = "told" => have
Quiet == ~bad
Told == \A s \in Srv : sv[s] = "waits" ~> sv[s] /= "waits"
=============================================================================
