---- MODULE SqlCat ----
\* A connection's catalog in the editor (src/sql/sql.c, sql_catalog): a
\* session on the connection logs in (F5) and out (:Disconnect, :Connect);
\* the catalog's own connection logs in, may run a batch of its own first
\* (TDS's), then answers the catalog's query; any of its steps may fail;
\* a run of ours that changed names (CREATE and the like) reads them again
\* at its end, on the session's connection (reread).
\* The properties come first (the review of PR 168):
\*   Rows    the rows kept are the query's answer, never the login's batch,
\*           and once settled as read, of a query sent after our last run
\*           that changed names ended
\*   Kept    rows once kept go only at a :Connect: not while they are read
\*           again, nor when that fails (the review of PR 325)
\*   Retry   a session's login after a failed read starts a new read
\*   Ends    a read that started ends (read or failed)
\*   Pick    the picker opens again with a server's databases (PR 179)
\*           only after a :Connect on that server alone, only once, and
\*           not after a key reached sql_key since, nor while the
\*           terminal is open (it takes the keys first)
\*   Shown   a read the pick waits for that ends read, with no key since
\*           and the terminal shut, opens it
\* Variant "ok" is sql.c.  "loginbatch" sends the query only when the login
\* goes straight to idle and takes the next idle for the rows (PR 168
\* before 5c54708e); "noretry" reads at the first login only (PR 168 at
\* f88dda11, finding C); "keykeeps" does not clear the pick on a key,
\* "underterm" opens it under the terminal (PR 179's review, finding 4);
\* "skipreading" leaves a query that is out alone when a run changes names,
\* "dropfirst" drops the rows as the reread begins (fn NULL before PR 325),
\* "faildrops" when a read fails (PR 325 before its review).
\* Residual: keys the terminal took and that it gave back before the read
\* ended are not seen (the terminal is shut by then).
EXTENDS Naturals
CONSTANTS Logins, Changes, Picks, Variant

VARIABLES sess,   \* the session: "out", "in"
          st,     \* the catalog: "none", "login", "reading", "read", "failed"
          conn,   \* its connection: "closed", "auth", "own" (the login's own batch), "busy" (the query)
          rows,   \* what the rows are: "none", "answer", "other", "old" (a query's that was out as names changed)
          old,    \* names changed since the query was sent
          logins, \* session logins so far (bounds the model)
          changes, \* runs of ours that changed names so far
          bad,    \* "" or the property a step broke
          pick,   \* pickfor: "none", "wait" (a server alone picked), "open" (the picker opened again)
          keyed,  \* a key reached sql_key since the pick
          term,   \* the terminal is open
          picks   \* :Connects on the server alone so far
vars == <<sess, st, conn, rows, old, logins, changes, bad, pick, keyed, term, picks>>
pv == <<pick, keyed, term, picks>>

Init == sess = "out" /\ st = "none" /\ conn = "closed" /\ rows = "none" /\ old = FALSE /\ logins = 0 /\ changes = 0 /\ bad = ""
        /\ pick = "none" /\ keyed = FALSE /\ term = FALSE /\ picks = 0

Read == st' = "login" /\ conn' = "auth" /\ UNCHANGED old   \* catread: dial

\* the session logs in (wake): catread unless read or reading
Login == sess = "out" /\ logins < Logins /\ sess' = "in" /\ logins' = logins + 1
         /\ (IF st = "none" \/ (st = "failed" /\ Variant # "noretry") THEN Read ELSE UNCHANGED <<st, conn, old>>) /\ UNCHANGED rows
         /\ bad' = (IF st = "failed" /\ st' # "login" THEN "Retry" ELSE bad)
         /\ UNCHANGED <<changes, pv>>

Logout == sess = "in" /\ sess' = "out" /\ UNCHANGED <<st, conn, rows, old, logins, changes, bad, pv>>

\* a run that changed names ends (reread): a read still logging in will see
\* them; else uncat, then read now if the session is in or a read was out
Change == changes < Changes /\ changes' = changes + 1
          /\ (IF st = "none" \/ st = "login" \/ (st = "reading" /\ Variant = "skipreading")
              THEN old' = TRUE /\ UNCHANGED <<st, conn, rows>>
              ELSE /\ (IF st = "reading" \/ sess = "in" THEN Read ELSE st' = "none" /\ conn' = "closed" /\ UNCHANGED old)
                   /\ rows' = (IF Variant = "dropfirst" THEN "none" ELSE rows))
          /\ UNCHANGED <<sess, logins, bad, pv>>

\* uncat at a read's end: a waiting pick is spent; it opens the picker if
\* the read ended read, the terminal is shut (and no key cleared it)
Ended(read) == IF pick = "wait"
               THEN /\ pick' = (IF read /\ (~term \/ Variant = "underterm") THEN "open" ELSE "none")
                    /\ bad' = (IF pick' = "open" /\ (keyed \/ term) THEN "Pick"
                              ELSE IF pick' # "open" /\ read /\ ~keyed /\ ~term THEN "Shown" ELSE bad)
               ELSE UNCHANGED <<pick, bad>>

\* catwake on the connection going idle from state from
Idle(from) == IF st = "login" /\ (Variant # "loginbatch" \/ from = "auth")
              THEN st' = "reading" /\ conn' = "busy" /\ old' = FALSE /\ rows' = rows /\ UNCHANGED <<pick, bad>>   \* the query sent
              ELSE st' = "read" /\ conn' = "closed" /\ rows' = (IF from # "busy" THEN "other" ELSE IF old THEN "old" ELSE "answer")
                   /\ UNCHANGED old /\ Ended(TRUE)

Auth == conn = "auth" /\ ((conn' = "own" /\ UNCHANGED <<st, rows, old, pick, bad>>) \/ Idle("auth")) /\ UNCHANGED <<sess, logins, changes, keyed, term, picks>>
Own == conn = "own" /\ Idle("own") /\ UNCHANGED <<sess, logins, changes, keyed, term, picks>>
Answer == conn = "busy" /\ Idle("busy") /\ UNCHANGED <<sess, logins, changes, keyed, term, picks>>
Fail == conn # "closed" /\ st' = "failed" /\ conn' = "closed" /\ rows' = (IF Variant = "faildrops" THEN "none" ELSE rows) /\ Ended(FALSE) /\ UNCHANGED <<sess, old, logins, changes, keyed, term, picks>>

\* :Connect on the server alone (sql_connect): its catalog read again
\* (uncat, then catread), the pick waiting; a pick before closes the read
Pick == picks < Picks /\ picks' = picks + 1 /\ Read /\ rows' = "none" /\ pick' = "wait" /\ keyed' = FALSE
        /\ UNCHANGED <<sess, logins, changes, bad, term>>
\* a key while the terminal is shut reaches sql_key, which clears the pick
Key == ~term /\ keyed' = TRUE /\ pick' = (IF pick = "wait" /\ Variant # "keykeeps" THEN "none" ELSE pick)
       /\ UNCHANGED <<sess, st, conn, rows, old, logins, changes, bad, term, picks>>
\* Ctrl+. (tools_key): the terminal opens or shuts; its keys never reach sql_key
Term == term' = ~term /\ UNCHANGED <<sess, st, conn, rows, old, logins, changes, bad, pick, keyed, picks>>

Next == Login \/ Logout \/ Change \/ Auth \/ Own \/ Answer \/ Fail \/ Pick \/ Key \/ Term
Spec == Init /\ [][Next]_vars /\ WF_vars(Auth) /\ WF_vars(Own) /\ WF_vars(Answer)

Safe == bad = "" /\ (st = "read" => rows = "answer")
Kept == [][rows # "none" /\ rows' = "none" => picks' > picks]_vars
Ends == conn # "closed" ~> conn = "closed"
====
