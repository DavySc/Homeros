---- MODULE SqlExplore ----
\* The object explorer's reads (src/sql/sql.c, xask, xpump, xread, xdrop):
\* nodes on one server share the explorer's connection to it, which reads
\* one node's children at a time; a key (l, Enter, R) asks for a node's
\* children and returns at once; R reads a node again, also while it is
\* being read; the server may die at any step, logging in or reading.
\* The properties come first:
\*   Fresh   a node shown read holds the answer to its last ask, never an
\*           answer asked for before an R
\*   Ends    a node asked for ends read or failed, a dead server too
\*   Keys    a key never waits on the server: it is done before the next
\*           server step
\* Variant "ok" is sql.c.  "stale" takes an answer for a node asked again
\* since (xread without its st check); "hang" leaves a dead server's nodes
\* asked (xdrop without its loop); "wait" makes a key wait for the answer
\* (a read in the key, as SSMS's tree does on a slow server).
EXTENDS Naturals
CONSTANTS Nodes, Keys, Variant

VARIABLES st,      \* each node: "none", "asked", "reading", "read", "failed"
          gen,     \* each node's asks so far (an R is a new one)
          shown,   \* each node's answer shown: the ask it answers
          conn,    \* "closed", "auth" (logging in), "idle", "busy"
          sent,    \* the node being read (0 none) and its ask
          sentgen,
          keys,    \* keys so far (bounds the model)
          kwait    \* a key not yet done
vars == <<st, gen, shown, conn, sent, sentgen, keys, kwait>>

Init == st = [n \in Nodes |-> "none"] /\ gen = [n \in Nodes |-> 0] /\ shown = [n \in Nodes |-> 0]
        /\ conn = "closed" /\ sent = 0 /\ sentgen = 0 /\ keys = 0 /\ kwait = FALSE

\* xask: asked; dial when there is no connection, else pump
Ask(n) == /\ gen' = [gen EXCEPT ![n] = @ + 1]
          /\ IF conn = "closed" THEN conn' = "auth" /\ st' = [st EXCEPT ![n] = "asked"] /\ UNCHANGED <<sent, sentgen>>
             ELSE IF conn = "idle"
                  THEN conn' = "busy" /\ st' = [st EXCEPT ![n] = "reading"] /\ sent' = n /\ sentgen' = gen[n] + 1
                  ELSE conn' = conn /\ st' = [st EXCEPT ![n] = "asked"] /\ UNCHANGED <<sent, sentgen>>

\* a key: l or Enter on a node not read or failed, R on any node; with
\* "wait" it is done only when its answer is in (Answer, Die)
Key == /\ keys < Keys /\ ~kwait /\ keys' = keys + 1
       /\ \E n \in Nodes : Ask(n)
       /\ kwait' = (Variant = "wait")
       /\ UNCHANGED shown

\* the login ends: the first node asked is read
Auth == /\ conn = "auth"
        /\ IF \E n \in Nodes : st[n] = "asked"
           THEN LET n == CHOOSE m \in Nodes : st[m] = "asked" IN
                conn' = "busy" /\ st' = [st EXCEPT ![n] = "reading"] /\ sent' = n /\ sentgen' = gen[n]
           ELSE conn' = "idle" /\ UNCHANGED <<st, sent, sentgen>>
        /\ UNCHANGED <<gen, shown, keys, kwait>>

\* xread then xpump: the answer kept only for a node still reading
\* (an R since made it asked again); then the next node asked is read
Answer == /\ conn = "busy"
          /\ LET take == st[sent] = "reading" \/ (Variant = "stale" /\ st[sent] = "asked")
                 s1 == IF take THEN [st EXCEPT ![sent] = "read"] ELSE st
             IN /\ shown' = IF take THEN [shown EXCEPT ![sent] = sentgen] ELSE shown
                /\ IF \E n \in Nodes : s1[n] = "asked"
                   THEN LET n == CHOOSE m \in Nodes : s1[m] = "asked" IN
                        conn' = "busy" /\ st' = [s1 EXCEPT ![n] = "reading"] /\ sent' = n /\ sentgen' = gen[n]
                   ELSE conn' = "idle" /\ st' = s1 /\ sent' = 0 /\ sentgen' = 0
          /\ kwait' = FALSE
          /\ UNCHANGED <<gen, keys>>

\* xdrop: the server gone, its nodes asked or reading failed
Die == /\ conn # "closed"
       /\ conn' = "closed" /\ sent' = 0 /\ sentgen' = 0
       /\ st' = [n \in Nodes |-> IF st[n] \in {"asked", "reading"} /\ Variant # "hang" THEN "failed" ELSE st[n]]
       /\ kwait' = FALSE
       /\ UNCHANGED <<gen, shown, keys>>

Next == Key \/ Auth \/ Answer \/ Die
Spec == Init /\ [][Next]_vars /\ WF_vars(Auth) /\ WF_vars(Answer)

Fresh == \A n \in Nodes : st[n] = "read" => shown[n] = gen[n]
NoWait == ~kwait
Ends == \A n \in Nodes : st[n] \in {"asked", "reading"} ~> st[n] \in {"read", "failed"}
====
