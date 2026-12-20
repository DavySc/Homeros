---- MODULE SqlExplore ----
\* The object explorer's reads (src/sql/sql.c, xask, xpump, xread, xdrop,
\* xrefresh, xstop): nodes on one server share the explorer's connection
\* to it, which reads one node's children at a time; a key (l, Enter, R)
\* asks for a node's children and returns at once; R reads a node again,
\* also while it is being read; Ctrl-C ends every read under way; the
\* server may die at any step, logging in or reading, or never answer.
\* The properties come first:
\*   Fresh   a node shown read holds the answer to its last ask, never an
\*           answer asked for before an R
\*   Ends    on a server that answers, a node asked for ends read or
\*           failed, a dead server too
\*   Stops   Ctrl-C leaves no node asked or being read (a server that
\*           never answers: the person's way out)
\* Keys never wait on the server: a key changes state and is done, as
\* each action below is one step (sql.c's keys only send).
\* Variant "ok" is sql.c.  "stale" keeps the connection on an R of the
\* node it is reading (xrefresh without its xclose), so the old answer
\* comes and is taken; "hang" leaves a dead server's nodes asked (xdrop
\* without its loop); "nocancel" closes the connection on Ctrl-C but
\* leaves its nodes as they were.
EXTENDS Naturals
CONSTANTS Nodes, Keys, Variant

VARIABLES st,      \* each node: "none", "asked", "reading", "read", "failed"
          gen,     \* each node's asks so far (an R is a new one)
          shown,   \* each node's answer shown: the ask it answers
          conn,    \* "closed", "auth" (logging in), "idle", "busy"
          sent,    \* the node being read (0 none) and its ask
          sentgen,
          keys,    \* keys so far (bounds the model)
          mute     \* the server never answers (it takes the connection)
vars == <<st, gen, shown, conn, sent, sentgen, keys, mute>>

Init == st = [n \in Nodes |-> "none"] /\ gen = [n \in Nodes |-> 0] /\ shown = [n \in Nodes |-> 0]
        /\ conn = "closed" /\ sent = 0 /\ sentgen = 0 /\ keys = 0 /\ mute \in BOOLEAN

\* the first node asked read on an idle connection, else the connection idle
Pump(s) == IF \E n \in Nodes : s[n] = "asked"
           THEN LET n == CHOOSE m \in Nodes : s[m] = "asked" IN
                conn' = "busy" /\ st' = [s EXCEPT ![n] = "reading"] /\ sent' = n /\ sentgen' = gen'[n]
           ELSE conn' = "idle" /\ st' = s /\ sent' = 0 /\ sentgen' = 0

\* a key: l or Enter on a node not read or failed, R on any node (xask:
\* dial when there is no connection, else pump).  R on a node while the
\* connection logs in or reads that node: the connection closed and
\* dialled again, what it was to read asked again (xrefresh)
Key == /\ keys < Keys /\ keys' = keys + 1
       /\ \E n \in Nodes :
          /\ gen' = [gen EXCEPT ![n] = @ + 1]
          /\ LET redial == Variant # "stale" /\ (conn = "auth" \/ (conn = "busy" /\ sent = n))
                 s1 == [m \in Nodes |-> IF m = n \/ (redial /\ st[m] = "reading") THEN "asked" ELSE st[m]]
             IN IF conn = "closed" \/ redial THEN conn' = "auth" /\ st' = s1 /\ sent' = 0 /\ sentgen' = 0
                ELSE IF conn = "idle" THEN Pump(s1)
                ELSE conn' = conn /\ st' = s1 /\ UNCHANGED <<sent, sentgen>>
       /\ UNCHANGED <<shown, mute>>

\* the login ends: the first node asked is read
Auth == /\ conn = "auth" /\ ~mute
        /\ UNCHANGED <<gen, shown, keys, mute>>
        /\ Pump(st)

\* xread then xpump: the answer is the node's; then the next node asked is read
Answer == /\ conn = "busy" /\ ~mute
          /\ UNCHANGED <<gen, keys, mute>>
          /\ shown' = [shown EXCEPT ![sent] = sentgen]
          /\ Pump([st EXCEPT ![sent] = "read"])

\* xdrop: the server gone (or Ctrl-C, xstop), its nodes asked or reading failed
Drop(keep) == /\ conn # "closed"
              /\ conn' = "closed" /\ sent' = 0 /\ sentgen' = 0
              /\ st' = [n \in Nodes |-> IF st[n] \in {"asked", "reading"} /\ ~keep THEN "failed" ELSE st[n]]
              /\ UNCHANGED <<gen, shown, keys, mute>>
Die == Drop(Variant = "hang")
Cancel == conn \in {"auth", "busy"} /\ Drop(Variant = "nocancel")

Next == Key \/ Auth \/ Answer \/ Die \/ Cancel
Spec == Init /\ [][Next]_vars /\ WF_vars(Auth) /\ WF_vars(Answer)

Fresh == \A n \in Nodes : st[n] = "read" => shown[n] = gen[n]
Ends == \A n \in Nodes : (~mute /\ st[n] \in {"asked", "reading"}) ~> st[n] \in {"read", "failed"}
Stops == [][Cancel => \A n \in Nodes : st'[n] \notin {"asked", "reading"}]_vars
====
