------------------------------ MODULE SqlSess ------------------------------
(***************************************************************************)
(* A SQL buffer's run in the editor (src/sql/sql.c): F5 starts a run of B *)
(* batches on the buffer's connection, perhaps after a :Declare prompt;    *)
(* Alt+Break cancels it; :Connect and :Disconnect replace the connection;  *)
(* the text changes at any time (typing, a reload from disk); the server  *)
(* carries out each batch and answers it; the connection can drop.         *)
(* The properties come first:                                              *)
(*  Snapshot     every batch sent is the text as it was at its run's F5    *)
(*  RightServer  and goes to the connection shown at that F5               *)
(*  ReadySend    a batch is sent only while the server is idle             *)
(*  CancelStops  no batch of a cancelled run is sent after its Break       *)
(*  Once         no batch is sent twice, also after a lost connection      *)
(*  Complete     a run that nobody stopped sent every batch, also after    *)
(*               one that gave an error (Davy, 2026-12-23: each server's   *)
(*               own way; PostgreSQL's text is one batch)                   *)
(*  Told         a run cut off says how far it got: the batches it calls   *)
(*               finished were carried out, and any other that may have    *)
(*               been is called uncertain (Davy, 2026-12-23)               *)
(*  Ends         a run always ends                                         *)
(* Mechanism ("ok"): the run copies its text and connection at F5; the     *)
(* prompt's answer runs only if the text is still the same; the run stays *)
(* busy until the server has answered the cancel; a connection that goes,  *)
(* by itself or by :Connect, ends the run.                                 *)
(* Broken variants, each must fail:                                        *)
(*  "live"      each batch read from the buffer when it is sent            *)
(*  "offsets"   the prompt's answer runs what then stands at the           *)
(*              selection's place (sql.c before PR 308)                    *)
(*  "follow"    a run goes on on the connection :Connect made              *)
(*  "earlyidle" the run ends at Break, before the server's answer          *)
(*  "keep"      goes on with the batches after the cancel is answered      *)
(*  "resend"    connects again and sends the unanswered batch again        *)
(*  "stop"      an error ends the run                                      *)
(*  "success"   a run cut off by :Connect says it succeeded (PR 308)       *)
(*  "deny"      a batch without an answer is said not to have run          *)
(* Not here: the bytes of a batch, and text refused because it cannot be   *)
(* sent exactly (nothing of the run is sent then).                         *)
(***************************************************************************)
EXTENDS Naturals
CONSTANTS B, Edits, Runs, Conns, Variant

VARIABLES ver,    \* the buffer's version (each edit one more)
          cur,    \* the connection the status line shows
          st,     \* the run: "idle", "asking", "running", "cancelling"
          snap,   \* the version at this run's F5
          to,     \* the connection at this run's F5
          sent,   \* its batches sent
          ran,    \* those the server carried out
          ans,    \* those it answered
          srv,    \* the server: "ready", "busy", "ran" (not answered yet), "cancel"
          brk,    \* Break came in this run
          runs,   \* F5s so far (bounds the model)
          bad     \* "" or the property a step broke
vars == <<ver, cur, st, snap, to, sent, ran, ans, srv, brk, runs, bad>>

Init == /\ ver = 0 /\ cur = 1 /\ st = "idle" /\ snap = 0 /\ to = 1 /\ sent = 0 /\ ran = 0
        /\ ans = 0 /\ srv = "ready" /\ brk = FALSE /\ runs = 0 /\ bad = ""

Edit == ver < Edits /\ ver' = ver + 1 /\ UNCHANGED <<cur, st, snap, to, sent, ran, ans, srv, brk, runs, bad>>

F5 == /\ st = "idle" /\ runs < Runs
      /\ st' \in {"asking", "running"} /\ snap' = ver /\ to' = cur
      /\ sent' = 0 /\ ran' = 0 /\ ans' = 0 /\ brk' = FALSE /\ runs' = runs + 1
      /\ UNCHANGED <<ver, cur, srv, bad>>

\* the prompt's Enter, or Esc
Answer == /\ st = "asking"
          /\ \/ st' = "idle" /\ UNCHANGED bad
             \/ /\ ver = snap \/ Variant = "offsets"
                /\ st' = "running" /\ bad' = IF ver # snap THEN "Snapshot" ELSE bad
          /\ UNCHANGED <<ver, cur, snap, to, sent, ran, ans, srv, brk, runs>>

\* next(): the run's next batch, once the previous one is answered
Send == /\ st = "running" /\ sent < B /\ srv \in {"ready", "cancel"}
        /\ bad' = (IF Variant = "live" /\ ver # snap THEN "Snapshot"
                   ELSE IF to # cur THEN "RightServer"
                   ELSE IF srv # "ready" THEN "ReadySend"
                   ELSE IF brk THEN "CancelStops" ELSE bad)
        /\ srv' = "busy" /\ sent' = sent + 1
        /\ UNCHANGED <<ver, cur, st, snap, to, ran, ans, brk, runs>>

\* the server carries the batch out, then its answer arrives
Run == srv = "busy" /\ srv' = "ran" /\ ran' = ran + 1
       /\ UNCHANGED <<ver, cur, st, snap, to, sent, ans, brk, runs, bad>>
Done == /\ srv = "ran" /\ srv' = "ready" /\ ans' = ans + 1
        /\ \E error \in BOOLEAN :
             LET over == sent = B \/ (error /\ Variant = "stop") IN
             /\ st' = (IF st = "running" /\ over THEN "idle" ELSE st)
             /\ bad' = (IF st = "running" /\ over /\ sent < B THEN "Complete" ELSE bad)
        /\ UNCHANGED <<ver, cur, snap, to, sent, ran, brk, runs>>

Break == /\ st = "running" /\ brk' = TRUE
         /\ (IF srv \in {"busy", "ran"}
             THEN srv' = "cancel" /\ st' = (IF Variant = "earlyidle" THEN "idle" ELSE "cancelling")
             ELSE srv' = srv /\ st' = "idle")   \* between batches or logging in: nothing runs on the server
         /\ UNCHANGED <<ver, cur, snap, to, sent, ran, ans, runs, bad>>

\* the server's answer to the cancel (DONE_ATTN; Postgres: ReadyForQuery and the closed cancel connection)
Ack == /\ srv = "cancel" /\ srv' = "ready"
       /\ st' = (IF st = "cancelling" THEN (IF Variant = "keep" /\ sent < B THEN "running" ELSE "idle") ELSE st)
       /\ UNCHANGED <<ver, cur, snap, to, sent, ran, ans, brk, runs, bad>>

\* What a run cut off says: how many batches finished, and whether one more is uncertain.
Say(says, unsure) ==
  IF says <= ran /\ ran <= says + (IF unsure THEN 1 ELSE 0) THEN bad ELSE "Told"
Cut(silent) == Say(IF silent THEN B ELSE ans, sent > ans /\ ~silent /\ Variant # "deny")

Lost == /\ st \in {"running", "cancelling"} /\ srv' = "ready"
        /\ IF Variant = "resend" /\ srv \in {"busy", "ran"}
             THEN bad' = "Once" /\ UNCHANGED st
             ELSE bad' = Cut(FALSE) /\ st' = "idle"
        /\ UNCHANGED <<ver, cur, snap, to, sent, ran, ans, brk, runs>>

\* :Connect, or :Disconnect and the F5 that connects again
Connect == \E c \in Conns \ {cur} :
        /\ cur' = c /\ srv' = "ready"
        /\ IF st \in {"running", "cancelling"} /\ Variant # "follow"
             THEN bad' = Cut(Variant = "success") /\ st' = "idle"
             ELSE UNCHANGED bad /\ st' = IF st = "asking" THEN "idle" ELSE st   \* any key but the answer forgets the F5
        /\ UNCHANGED <<ver, snap, to, sent, ran, ans, brk, runs>>

Next == Edit \/ F5 \/ Answer \/ Send \/ Run \/ Done \/ Break \/ Ack \/ Lost \/ Connect
Spec == Init /\ [][Next]_vars /\ WF_vars(Answer) /\ WF_vars(Send) /\ WF_vars(Run) /\ WF_vars(Done) /\ WF_vars(Ack)

Snapshot    == bad # "Snapshot"
RightServer == bad # "RightServer"
ReadySend   == bad # "ReadySend"
CancelStops == bad # "CancelStops"
Once        == bad # "Once"
Complete    == bad # "Complete"
Told        == bad # "Told"
Safe        == bad = ""   \* all of them
Ends == st # "idle" ~> st = "idle"
=============================================================================
