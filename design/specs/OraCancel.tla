----------------------------- MODULE OraCancel -----------------------------
(***************************************************************************)
(* Package 22: an Oracle connection running statements and cancelling     *)
(* them (src/sql/ora.c).  One TCP stream each way, in order.  A run is C   *)
(* calls, each sent once the reply before it has ended.  A cancel is a     *)
(* break marker on the same stream; whether the server is amid a call or   *)
(* has already answered it, it says reset, drops what comes until our      *)
(* reset, and then ends with an error (ORA-01013), which belongs to no     *)
(* call (measured through a proxy on 23.26, both cases).                   *)
(*                                                                         *)
(* Properties, stated before the mechanism:                               *)
(*  OwnEnd    a run that was not cancelled has the replies of all its      *)
(*            calls and no error of a cancel;                              *)
(*  Ends      every run ends.                                              *)
(*                                                                         *)
(* Mechanism (Variant = "ok", ora_cancel, ended and packet): a cancel only *)
(* while busy; until the server's reset has come (broke) an ended reply    *)
(* ends nothing; its reset is answered with ours, once.                    *)
(* Broken variants, must fail TLC:                                         *)
(*  "first"    a cancelled run ends at the first ended reply: the break's  *)
(*             error then ends the next run                                *)
(*  "noreset"  the server's reset is not answered: the run never ends      *)
(***************************************************************************)
EXTENDS Naturals, Sequences

CONSTANTS Q, C, Variant

VARIABLES toS, toC, srv, cst, broke, cur, left, asked, err
vars == <<toS, toC, srv, cst, broke, cur, left, asked, err>>
Runs == 1..Q

Init == toS = <<>> /\ toC = <<>> /\ srv = "idle" /\ cst = "ready" /\ broke = FALSE /\ cur = 0 /\ left = 0
        /\ asked = [q \in Runs |-> FALSE] /\ err = [q \in Runs |-> FALSE]

(* the client: ora_query, ora_cancel, and message() and packet() on what comes *)
CQuery == cst = "ready" /\ cur < Q /\ cur' = cur + 1 /\ cst' = "busy" /\ left' = C - 1 /\ toS' = Append(toS, "call")
          /\ UNCHANGED <<toC, srv, broke, asked, err>>
CCancel == cst = "busy" /\ cst' = "cancel" /\ broke' = TRUE /\ asked' = [asked EXCEPT ![cur] = TRUE] /\ toS' = Append(toS, "break")
           /\ UNCHANGED <<toC, srv, cur, left, err>>
CReset == toC # <<>> /\ Head(toC) = "reset" /\ toC' = Tail(toC) /\ broke' = FALSE
          /\ toS' = (IF Variant = "noreset" THEN toS ELSE Append(toS, "reset")) /\ UNCHANGED <<srv, cst, cur, left, asked, err>>
CEnd == toC # <<>> /\ Head(toC) \in {"end", "err"} /\ toC' = Tail(toC)
        /\ err' = (IF Head(toC) = "err" /\ cur > 0 THEN [err EXCEPT ![cur] = TRUE] ELSE err)
        /\ (IF cst = "busy" /\ Head(toC) = "end" /\ left > 0
            THEN left' = left - 1 /\ toS' = Append(toS, "call") /\ UNCHANGED cst
            ELSE cst' = (IF broke /\ Variant # "first" THEN cst ELSE "ready") /\ UNCHANGED <<left, toS>>)
        /\ UNCHANGED <<srv, broke, cur, asked>>

(* the server: a call, its end; a break in it or after it *)
SRead == toS # <<>> /\ toS' = Tail(toS) /\ UNCHANGED <<cst, broke, cur, left, asked, err>>
         /\ (\/ Head(toS) = "break" /\ srv \in {"idle", "run"} /\ srv' = "wait" /\ toC' = Append(toC, "reset")
             \/ Head(toS) = "reset" /\ srv = "wait" /\ srv' = "idle" /\ toC' = Append(toC, "err")
             \/ Head(toS) = "call" /\ srv = "wait" /\ UNCHANGED <<srv, toC>>
             \/ Head(toS) = "call" /\ srv = "idle" /\ srv' = "run" /\ UNCHANGED toC)
SEnd == srv = "run" /\ srv' = "idle" /\ toC' = Append(toC, "end") /\ UNCHANGED <<toS, cst, broke, cur, left, asked, err>>

Next == CQuery \/ CCancel \/ CReset \/ CEnd \/ SRead \/ SEnd
Spec == Init /\ [][Next]_vars /\ WF_vars(CQuery) /\ WF_vars(CReset) /\ WF_vars(CEnd) /\ WF_vars(SRead) /\ WF_vars(SEnd)

OwnEnd == (\A q \in Runs : err[q] => asked[q]) /\ (cst = "ready" /\ cur > 0 => asked[cur] \/ left = 0)
Ends == [](cst # "ready" => <>(cst = "ready"))
=============================================================================
