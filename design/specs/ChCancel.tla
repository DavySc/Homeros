------------------------------ MODULE ChCancel ------------------------------
(***************************************************************************)
(* Package 22: cancelling a ClickHouse statement (src/sql/ch.c).  A        *)
(* statement is a request on one connection; a cancel is KILL QUERY on     *)
(* another, so the server may read it before it has listed the statement,  *)
(* and answers then that it found nothing.  Each statement may run for     *)
(* ever.                                                                   *)
(*                                                                         *)
(* Properties, stated before the mechanism:                               *)
(*  Stops   a cancelled statement ends;                                    *)
(*  Own     a statement nobody cancelled is not killed.                    *)
(*                                                                         *)
(* Mechanism (Variant = "ok", stop() and ch_io()): the KILL names the      *)
(* statement's own id; one that found nothing is sent again until it finds *)
(* it or the statement's answer ends, which closes its connection (a KILL  *)
(* on its way still reaches the server).  sql.c waits 100 ms before each:  *)
(* Again has fairness, no time.                                            *)
(* Broken variants, must fail TLC:                                         *)
(*  "once"     a KILL that found nothing is not sent again;                *)
(*  "session"  the KILL names the session, so a late one stops the next    *)
(*             statement                                                   *)
(***************************************************************************)
EXTENDS Naturals

CONSTANTS S, Variant   \* statements

VARIABLES cur, cst, cancelled,   \* the client: its statement, "ready" "busy" "cancel", those it cancelled
          req, ans,              \* the statement on its way to the server, its end on its way back (0 none)
          run, killed,           \* the server: the statement it has listed, those it killed
          kills, nack            \* KILLs on their way (by the statement they were sent for), "found nothing" on its way
vars == <<cur, cst, cancelled, req, ans, run, killed, kills, nack>>

Init == cur = 0 /\ cst = "ready" /\ cancelled = {} /\ req = 0 /\ ans = 0 /\ run = 0
        /\ killed = {} /\ kills = {} /\ nack = FALSE

Send == cst = "ready" /\ cur < S /\ cur' = cur + 1 /\ cst' = "busy" /\ req' = cur + 1
        /\ UNCHANGED <<cancelled, ans, run, killed, kills, nack>>
Cancel == cst = "busy" /\ cst' = "cancel" /\ cancelled' = cancelled \cup {cur} /\ kills' = kills \cup {cur}
          /\ UNCHANGED <<cur, req, ans, run, killed, nack>>
Again == nack /\ nack' = FALSE /\ kills' = (IF Variant = "once" THEN kills ELSE kills \cup {cur})
         /\ UNCHANGED <<cur, cst, cancelled, req, ans, run, killed>>
Ended == ans # 0 /\ ans' = 0 /\ cst' = "ready" /\ nack' = FALSE
         /\ UNCHANGED <<cur, cancelled, req, run, killed, kills>>

List == req # 0 /\ run' = req /\ req' = 0
        /\ UNCHANGED <<cur, cst, cancelled, ans, killed, kills, nack>>
Finish == run # 0 /\ run \notin killed /\ ans' = run /\ run' = 0
          /\ UNCHANGED <<cur, cst, cancelled, req, killed, kills, nack>>
Stop == run # 0 /\ run \in killed /\ ans' = run /\ run' = 0
        /\ UNCHANGED <<cur, cst, cancelled, req, killed, kills, nack>>
Kill(k) == k \in kills /\ kills' = kills \ {k}
           /\ (IF run # 0 /\ (run = k \/ Variant = "session")
              THEN killed' = killed \cup {run} /\ UNCHANGED nack
              ELSE killed' = killed /\ nack' = (nack \/ (cst = "cancel" /\ k = cur)))
           /\ UNCHANGED <<cur, cst, cancelled, req, ans, run>>

Next == Send \/ Cancel \/ Again \/ Ended \/ List \/ Finish \/ Stop \/ \E k \in 1..S : Kill(k)
\* Finish and Cancel have no fairness: a statement may run for ever, and nobody need cancel it
Spec == Init /\ [][Next]_vars /\ WF_vars(Again) /\ WF_vars(Ended) /\ WF_vars(List) /\ WF_vars(Stop)
        /\ \A k \in 1..S : WF_vars(Kill(k))

Own == killed \subseteq cancelled
Stops == [](cst = "cancel" => <>(cst = "ready"))
=============================================================================
