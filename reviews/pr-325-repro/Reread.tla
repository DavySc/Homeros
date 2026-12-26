---- MODULE Reread ----
\* Review of PR 325: the shape a model of reread() (src/sql/sql.c) could take.
\* The property first:
\*   Fresh  names settled as read are an answer to a query sent after the
\*          last run of ours that changed names ended
\*   Kept   names once read are offered until a read fails
\* Variant "ok" is reread at a54f2edc.  "skipreading" also leaves a read
\* alone whose query is already out; "dropfirst" empties the names when a
\* reread begins (sql_catalog's fn NULL before the PR).
EXTENDS Integers
CONSTANTS G, Variant
VARIABLES sess,  \* a session on the connection: "out", "in"
          st,    \* the catalog: "none", "login", "reading", "read", "failed"
          gen,   \* the server's names, counted
          own,   \* gen at the end of our last run that changed them
          qgen,  \* what the query that is out sees
          rgen   \* the names kept: -1 none
vars == <<sess, st, gen, own, qgen, rgen>>
Init == sess = "out" /\ st = "none" /\ gen = 0 /\ own = 0 /\ qgen = 0 /\ rgen = -1
Login == sess = "out" /\ sess' = "in" /\ st' = (IF st \in {"none", "failed"} THEN "login" ELSE st) /\ UNCHANGED <<gen, own, qgen, rgen>>
Logout == sess = "in" /\ sess' = "out" /\ UNCHANGED <<st, gen, own, qgen, rgen>>
Sent == st = "login" /\ st' = "reading" /\ qgen' = gen /\ UNCHANGED <<sess, gen, own, rgen>>
Answer == st = "reading" /\ st' = "read" /\ rgen' = qgen /\ UNCHANGED <<sess, gen, own, qgen>>
Fail == st \in {"login", "reading"} /\ st' = "failed" /\ rgen' = -1 /\ UNCHANGED <<sess, gen, own, qgen>>
\* a run of ours that changed names ends (its session in, or just dropped): reread
Change == gen < G /\ gen' = gen + 1 /\ own' = gen + 1
          /\ st' = (IF st = "login" \/ (st = "reading" /\ Variant = "skipreading") THEN st
                    ELSE IF st = "reading" \/ sess = "in" THEN "login" ELSE "none")
          /\ rgen' = (IF Variant = "dropfirst" /\ st' # st THEN -1 ELSE rgen)
          /\ UNCHANGED <<sess, qgen>>
Next == Login \/ Logout \/ Sent \/ Answer \/ Fail \/ Change
Spec == Init /\ [][Next]_vars
Fresh == st = "read" => rgen >= own
Kept == [][rgen # -1 /\ rgen' = -1 => st' = "failed"]_vars
====
