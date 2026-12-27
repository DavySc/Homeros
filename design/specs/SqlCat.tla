---- MODULE SqlCat ----
\* A connection's catalog in the editor (src/sql/sql.c, sql_catalog): a
\* session on the connection logs in (F5) and out (:Disconnect, :Connect);
\* the catalog's own connection logs in, may run a batch of its own first
\* (TDS's), then answers the catalog's query; any of its steps may fail;
\* a run of ours that changed names (CREATE and the like) reads them again
\* at its end, on the session's connection (reread).
\* A .sql buffer shown on the connection starts the read too, with no key
\* asking for a login (Davy, 2026-12-25: "Yes it may"): first a child
\* process looks up the server (its name, a named instance's port), since
\* that waits in place; its end starts the login.
\* The properties come first (the review of PR 168):
\*   Asked   a login the user did not ask for is never tried again after a
\*           failure (a wrong password would lock the account), until a
\*           session's login or a :Connect
\*   Quick   a server not known to answer is looked up in place only when
\*           the user asked for the login
\*   Shows   a buffer shown on a connection never read ends with it read
\*           or failed
\*   Rows    the rows kept are the query's answer, never the login's batch,
\*           and once settled as read, of a query sent after our last run
\*           that changed names ended, each once (the review of PR 337)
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
\* "faildrops" when a read fails (PR 325 before its review); "eager" reads
\* a failed one again when a buffer is shown, "inplace" looks the server up
\* itself, "oldlook" takes a lookup's end for the one begun after it,
\* "halfkept" adds to the names a read that was cut off had so far,
\* "forgets" has a run that changed names make a failed read one never
\* begun, which the next drawing begins (the review of PR 336).
\* Residual: keys the terminal took and that it gave back before the read
\* ended are not seen (the terminal is shut by then).  Quick takes an answer
\* once had for quick from then on; for a named instance dial asks the server's
\* Browser again, in place, for up to BROWSE_MS if that answer is lost.
EXTENDS Naturals
CONSTANTS Logins, Changes, Picks, Variant

VARIABLES sess,   \* the session: "out", "in"
          st,     \* the catalog: "none", "look" (its server looked up), "login", "reading", "read", "failed"
          conn,   \* its connection: "closed", "look" (the child), "auth", "own" (the login's own batch), "busy" (the first query), "more" (those after it)
          rows,   \* what the rows are: "none", "answer", "other", "old" (a query's that was out as names changed), "twice"
          old,    \* names changed since the query was sent
          logins, \* session logins so far (bounds the model)
          changes, \* runs of ours that changed names so far
          bad,    \* "" or the property a step broke
          pick,   \* pickfor: "none", "wait" (a server alone picked), "open" (the picker opened again)
          keyed,  \* a key reached sql_key since the pick
          term,   \* the terminal is open
          picks,  \* :Connects on the server alone so far
          known,  \* the server answered the lookup of the spec as it is now
          olds,   \* lookups still out whose connection was replaced
          refused, \* a read failed, and since then no login passed, no session logged in and no :Connect came
          half    \* reads whose first query's names wait for the rest
vars == <<sess, st, conn, rows, old, logins, changes, bad, pick, keyed, term, picks, known, olds, refused, half>>
pv == <<pick, keyed, term, picks>>
lv == <<known, olds, refused>>

Init == sess = "out" /\ st = "none" /\ conn = "closed" /\ rows = "none" /\ old = FALSE /\ logins = 0 /\ changes = 0 /\ bad = ""
        /\ pick = "none" /\ keyed = FALSE /\ term = FALSE /\ picks = 0
        /\ known = FALSE /\ olds = 0 /\ refused = FALSE /\ half = 0

Read == st' = "login" /\ conn' = "auth" /\ UNCHANGED old   \* catread: dial

\* uncat at a read's end: a waiting pick is spent; it opens the picker if
\* the read ended read, the terminal is shut (and no key cleared it)
Ended(read) == IF pick = "wait"
               THEN /\ pick' = (IF read /\ (~term \/ Variant = "underterm") THEN "open" ELSE "none")
                    /\ bad' = (IF pick' = "open" /\ (keyed \/ term) THEN "Pick"
                              ELSE IF pick' # "open" /\ read /\ ~keyed /\ ~term THEN "Shown" ELSE bad)
               ELSE UNCHANGED <<pick, bad>>

\* uncat, with or without a new read after it
Cut == half' = (IF Variant = "halfkept" THEN half ELSE 0)

\* uncat while a lookup is out: its child runs on
Leave == olds' = olds + (IF conn = "look" THEN 1 ELSE 0)

\* a buffer on the connection is drawn (conn): nothing read, failed or begun
Show == (st = "none" \/ (st = "failed" /\ Variant = "eager"))
        /\ (IF Variant = "inplace" THEN Read ELSE st' = "look" /\ conn' = "look" /\ UNCHANGED old)
        /\ bad' = (IF refused THEN "Asked" ELSE IF conn' = "auth" /\ ~known THEN "Quick" ELSE bad)
        /\ UNCHANGED <<sess, rows, logins, changes, pv, lv, half>>
\* the child ends (looked): the server answered or not
Looked == conn = "look" /\ (\/ known' = TRUE /\ Read /\ UNCHANGED <<rows, pick, bad, refused>>
                            \/ st' = "failed" /\ conn' = "closed" /\ Ended(FALSE) /\ refused' = TRUE /\ UNCHANGED <<rows, old, known>>)
          /\ UNCHANGED <<sess, logins, changes, keyed, term, picks, olds, half>>
\* one whose connection was replaced ends: its answer is about the old one
OldLooked == olds > 0 /\ olds' = olds - 1
             /\ (IF Variant = "oldlook" /\ conn = "look" THEN Read /\ bad' = "Quick" ELSE UNCHANGED <<st, conn, old, bad>>)
             /\ UNCHANGED <<sess, rows, logins, changes, pv, known, refused, half>>

\* the session logs in (wake): catread unless read or reading
Login == sess = "out" /\ logins < Logins /\ sess' = "in" /\ logins' = logins + 1
         /\ (IF st = "none" \/ (st = "failed" /\ Variant # "noretry") THEN Read ELSE UNCHANGED <<st, conn, old>>) /\ UNCHANGED rows
         /\ bad' = (IF st = "failed" /\ st' # "login" THEN "Retry" ELSE bad)
         /\ refused' = FALSE /\ UNCHANGED <<changes, pv, known, olds, half>>

Logout == sess = "in" /\ sess' = "out" /\ UNCHANGED <<st, conn, rows, old, logins, changes, bad, pv, lv, half>>

\* a run that changed names ends, or R in the explorer (reread): a read still
\* logging in will see them; else read now if the session is in or a read was
\* out, and one that ended read is begun by the next drawing
Change == changes < Changes /\ changes' = changes + 1
          /\ (IF st = "login" \/ (st = "reading" /\ Variant = "skipreading")
              THEN old' = TRUE /\ UNCHANGED <<st, conn, rows, olds, half>>
              ELSE /\ (IF st = "reading" \/ sess = "in" THEN Read /\ Leave
                      ELSE IF st = "read" \/ (st = "failed" /\ Variant = "forgets") THEN st' = "none" /\ conn' = "closed" /\ UNCHANGED <<old, olds>>
                      ELSE UNCHANGED <<st, conn, old, olds>>)
                   /\ rows' = (IF Variant = "dropfirst" THEN "none" ELSE rows) /\ Cut)
          /\ UNCHANGED <<sess, logins, bad, pv, known, refused>>

\* catwake on the connection going idle from state from
Idle(from) == IF st = "login" /\ (Variant # "loginbatch" \/ from = "auth")
              THEN st' = "reading" /\ conn' = "busy" /\ old' = FALSE /\ rows' = rows /\ UNCHANGED <<pick, bad>>   \* the query sent
              ELSE st' = "read" /\ conn' = "closed" /\ rows' = (IF from # "more" THEN "other" ELSE IF old THEN "old" ELSE IF half > 1 THEN "twice" ELSE "answer")
                   /\ UNCHANGED old /\ Ended(TRUE)

Auth == conn = "auth" /\ ((conn' = "own" /\ UNCHANGED <<st, rows, old, pick, bad>>) \/ Idle("auth")) /\ refused' = FALSE /\ UNCHANGED <<sess, logins, changes, keyed, term, picks, known, olds, half>>
Own == conn = "own" /\ Idle("own") /\ UNCHANGED <<sess, logins, changes, keyed, term, picks, lv, half>>
First == conn = "busy" /\ conn' = "more" /\ half' = half + 1 /\ UNCHANGED <<sess, st, rows, old, logins, changes, bad, pv, lv>>
Answer == conn = "more" /\ Idle("more") /\ half' = 0 /\ UNCHANGED <<sess, logins, changes, keyed, term, picks, lv>>
Fail == conn \notin {"closed", "look"} /\ st' = "failed" /\ conn' = "closed" /\ rows' = (IF Variant = "faildrops" THEN "none" ELSE rows) /\ Ended(FALSE) /\ refused' = TRUE /\ Cut /\ UNCHANGED <<sess, old, logins, changes, keyed, term, picks, known, olds>>

\* :Connect on the server alone (sql_connect): its catalog read again
\* (uncat, then catread), the pick waiting; a pick before closes the read
Pick == picks < Picks /\ picks' = picks + 1 /\ Read /\ rows' = "none" /\ pick' = "wait" /\ keyed' = FALSE
        /\ known' = FALSE /\ refused' = FALSE /\ Leave /\ Cut /\ UNCHANGED <<sess, logins, changes, bad, term>>
\* a key while the terminal is shut reaches sql_key, which clears the pick
Key == ~term /\ keyed' = TRUE /\ pick' = (IF pick = "wait" /\ Variant # "keykeeps" THEN "none" ELSE pick)
       /\ UNCHANGED <<sess, st, conn, rows, old, logins, changes, bad, term, picks, lv, half>>
\* :Connect to this connection again (sql_connect): the file may name
\* another server now; the next drawing reads it
Reconnect == picks < Picks /\ picks' = picks + 1 /\ st' = "none" /\ conn' = "closed" /\ rows' = "none" /\ known' = FALSE /\ refused' = FALSE /\ Leave /\ Cut
             /\ pick' = "none" /\ keyed' = TRUE /\ UNCHANGED <<sess, old, logins, changes, bad, term>>
\* Ctrl+. (tools_key): the terminal opens or shuts; its keys never reach sql_key
Term == term' = ~term /\ UNCHANGED <<sess, st, conn, rows, old, logins, changes, bad, pick, keyed, picks, lv, half>>

Next == Login \/ Logout \/ Change \/ Auth \/ Own \/ First \/ Answer \/ Fail \/ Pick \/ Key \/ Term \/ Show \/ Looked \/ OldLooked \/ Reconnect
Spec == Init /\ [][Next]_vars /\ WF_vars(Auth) /\ WF_vars(Own) /\ WF_vars(First) /\ WF_vars(Answer) /\ WF_vars(Show) /\ WF_vars(Looked)

Safe == bad = "" /\ (st = "read" => rows = "answer")
Kept == [][rows # "none" /\ rows' = "none" => picks' > picks]_vars
Ends == conn # "closed" ~> conn = "closed"
Shows == st = "none" ~> st \in {"read", "failed"}
====
