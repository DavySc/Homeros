---- MODULE SqlCat ----
\* A connection's catalog in the editor (src/sql/sql.c, sql_catalog): a
\* session on the connection logs in (F5) and out (:Disconnect, :Connect);
\* the catalog's own connection logs in, may run a batch of its own first
\* (TDS's), then answers the catalog's query; any of its steps may fail;
\* R in the object explorer asks for the rows again at any time.
\* The properties come first (the review of PR 168):
\*   Rows    the rows kept are the query's answer, never the login's batch
\*   Retry   a session's login after a failed read starts a new read
\*   Ends    a read that started ends (read or failed)
\*   Pick    the picker opens again with a server's databases (PR 179)
\*           only after a :Connect on that server alone, only once, and
\*           not after a key reached sql_key since, nor while the
\*           terminal is open (it takes the keys first)
\*   Shown   a read the pick waits for that ends read, with no key since
\*           and the terminal shut, opens it
\*   Fresh   once a run that made, altered or dropped something is over, and
\*           its transaction too, names offered are ones read after it
\*           (Davy, 2026-12-23: completion refreshes by itself; also after R
\*           in the object explorer, which is Drop here)
\*   Again   that read does start: it is not left waiting
\*   Kept    the names read last are offered until newer ones are in: only a
\*           :Connect takes them away, not a read that failed (the review of
\*           PR 325)
\* A run's change counts from its end (RunEnd), when the read is asked again,
\* also when one is under way, which may have looked before the change (one
\* still logging in has not, and is kept).  In
\* an open transaction the change is not visible yet to the catalog's own
\* connection (Postgres), or its locks would hold the read (SQL Server), so
\* the read waits for the end of the run that ends the transaction.
\* Variant "ok" is sql.c.  "loginbatch" sends the query only when the login
\* goes straight to idle and takes the next idle for the rows (PR 168
\* before 5c54708e); "noretry" reads at the first login only (PR 168 at
\* f88dda11, finding C); "keykeeps" does not clear the pick on a key,
\* "underterm" opens it under the terminal (PR 179's review, finding 4).
\* "never" does not read again by itself (sql.c before); "skipreading"
\* does not while a read is under way; "atstart" reads at F5, before the change is
\* made; "intxn" reads at the end of the run that changed, transaction or
\* not, and not at the COMMIT's, which itself changes nothing; "dropfirst"
\* drops the names when it asks for them again (sql.c before PR 325), "faildrops"
\* when a read fails (PR 325 before its review).
\* Other programs' changes are not seen before R or the next read.
\* Residual: keys the terminal took and that it gave back before the read
\* ended are not seen (the terminal is shut by then).
EXTENDS Naturals
CONSTANTS Logins, Drops, Picks, Alters, Variant

VARIABLES sess,   \* the session: "out", "in"
          st,     \* the catalog: "none", "login", "reading", "read", "failed"
          conn,   \* its connection: "closed", "auth", "own" (the login's own batch), "busy" (the query)
          rows,   \* what the rows are: "none", "answer", "other"
          logins, \* session logins so far (bounds the model)
          drops,  \* Rs so far
          bad,    \* "" or the property a step broke
          pick,   \* pickfor: "none", "wait" (a server alone picked), "open" (the picker opened again)
          keyed,  \* a key reached sql_key since the pick
          term,   \* the terminal is open
          picks,  \* :Connects on the server alone so far
          ver,    \* the database's names, as others see them: a version
          seen,   \* the version the last query found
          run,    \* a run that changes names: "no", "going", "done" (on the server; its end not seen)
          txn,    \* the session's transaction: "none", "open", "changed" (names changed in it)
          due,    \* the names have changed since the read, as far as the editor knows
          alters  \* such runs so far
vars == <<sess, st, conn, rows, logins, drops, bad, pick, keyed, term, picks, ver, seen, run, txn, due, alters>>
nv == <<ver, seen, run, txn, due, alters>>
pv == <<pick, keyed, term, picks>>

Init == sess = "out" /\ st = "none" /\ conn = "closed" /\ rows = "none" /\ logins = 0 /\ drops = 0 /\ bad = ""
        /\ pick = "none" /\ keyed = FALSE /\ term = FALSE /\ picks = 0
        /\ ver = 0 /\ seen = 0 /\ run = "no" /\ txn = "none" /\ due = FALSE /\ alters = 0

Read == st' = "login" /\ conn' = "auth" /\ rows' = (IF Variant = "dropfirst" THEN "none" ELSE rows)   \* catread: dial

\* the session logs in (wake): catread unless read or reading
Login == sess = "out" /\ logins < Logins /\ sess' = "in" /\ logins' = logins + 1
         /\ (IF st = "none" \/ (st = "failed" /\ Variant # "noretry") THEN Read ELSE UNCHANGED <<st, conn, rows>>)
         /\ bad' = (IF st = "failed" /\ st' # "login" THEN "Retry" ELSE bad)
         /\ UNCHANGED <<drops, pv, nv>>

\* the server rolls an open transaction back; a run cut off still ends (RunEnd)
Logout == sess = "in" /\ sess' = "out" /\ txn' = "none" /\ run' = (IF run = "going" THEN "done" ELSE run)
          /\ UNCHANGED <<st, conn, rows, logins, drops, bad, pv, ver, seen, due, alters>>

\* reread: a read still logging in finds the change, one further is begun again
Reread == IF st = "login" THEN UNCHANGED <<st, conn, rows, bad>>
          ELSE /\ (IF sess = "in" \/ st = "reading" THEN Read
                   ELSE st' = "none" /\ conn' = "closed" /\ rows' = (IF Variant = "dropfirst" THEN "none" ELSE rows))
               /\ UNCHANGED bad
\* R in the object explorer
Drop == drops < Drops /\ drops' = drops + 1 /\ Reread /\ UNCHANGED <<sess, logins, pv, nv>>

\* F5 on a run that changes names, perhaps after a BEGIN; F5 on a COMMIT or ROLLBACK
F5 == /\ sess = "in" /\ run = "no" /\ alters < Alters /\ alters' = alters + 1 /\ run' = "going"
      /\ txn' \in {txn, IF txn = "none" THEN "open" ELSE txn}
      /\ (IF Variant = "atstart" THEN Reread ELSE UNCHANGED <<st, conn, rows, bad>>)
      /\ UNCHANGED <<sess, logins, drops, pv, ver, seen, due>>
Alter == /\ run = "going" /\ sess = "in" /\ run' = "done" /\ due' = TRUE
         /\ (IF txn = "none" THEN ver' = ver + 1 /\ UNCHANGED txn ELSE txn' = "changed" /\ UNCHANGED ver)
         /\ UNCHANGED <<sess, st, conn, rows, logins, drops, bad, pv, seen, alters>>
EndTxn == /\ run = "no" /\ sess = "in" /\ txn # "none" /\ txn' = "none" /\ run' = "done"
          /\ ver' \in {ver, IF txn = "changed" THEN ver + 1 ELSE ver}
          /\ UNCHANGED <<sess, st, conn, rows, logins, drops, bad, pv, seen, due, alters>>
\* end(): the run is over, or its connection went
RunEnd == /\ run = "done" /\ run' = "no"
          /\ LET read == /\ due /\ (txn = "none" \/ Variant = "intxn")
                         /\ Variant \notin {"never", "atstart"} /\ (Variant = "skipreading" => conn = "closed")
             IN /\ (IF read THEN Reread ELSE UNCHANGED <<st, conn, rows, bad>>)
                /\ due' = (due /\ txn # "none" /\ Variant # "intxn")
          /\ UNCHANGED <<sess, logins, drops, pv, ver, seen, txn, alters>>

\* uncat at a read's end: a waiting pick is spent; it opens the picker if
\* the read ended read, the terminal is shut (and no key cleared it)
Ended(read) == IF pick = "wait"
               THEN /\ pick' = (IF read /\ (~term \/ Variant = "underterm") THEN "open" ELSE "none")
                    /\ bad' = (IF pick' = "open" /\ (keyed \/ term) THEN "Pick"
                              ELSE IF pick' # "open" /\ read /\ ~keyed /\ ~term THEN "Shown" ELSE bad)
               ELSE UNCHANGED <<pick, bad>>

\* catwake on the connection going idle from state from; the query may look
\* at the names as soon as it is sent
Idle(from) == IF st = "login" /\ (Variant # "loginbatch" \/ from = "auth")
              THEN st' = "reading" /\ conn' = "busy" /\ rows' = rows /\ seen' = ver /\ UNCHANGED <<pick, bad>>   \* the query sent
              ELSE st' = "read" /\ conn' = "closed" /\ rows' = (IF from = "busy" THEN "answer" ELSE "other") /\ Ended(TRUE) /\ UNCHANGED seen

Auth == conn = "auth" /\ ((conn' = "own" /\ UNCHANGED <<st, rows, pick, bad, seen>>) \/ Idle("auth")) /\ UNCHANGED <<sess, logins, drops, keyed, term, picks, ver, run, txn, due, alters>>
Own == conn = "own" /\ Idle("own") /\ UNCHANGED <<sess, logins, drops, keyed, term, picks, ver, run, txn, due, alters>>
Answer == conn = "busy" /\ Idle("busy") /\ UNCHANGED <<sess, logins, drops, keyed, term, picks, ver, run, txn, due, alters>>
Fail == conn # "closed" /\ st' = "failed" /\ conn' = "closed" /\ rows' = (IF Variant = "faildrops" THEN "none" ELSE rows) /\ Ended(FALSE) /\ UNCHANGED <<sess, logins, drops, keyed, term, picks, nv>>

\* :Connect on the server alone (sql_connect): its catalog read again
\* (uncat, then catread), the pick waiting; a pick before closes the read
OnServer == picks < Picks /\ picks' = picks + 1 /\ st' = "login" /\ conn' = "auth" /\ rows' = "none" /\ pick' = "wait" /\ keyed' = FALSE
        /\ UNCHANGED <<sess, logins, drops, bad, term, nv>>
\* a key while the terminal is shut reaches sql_key, which clears the pick
Key == ~term /\ keyed' = TRUE /\ pick' = (IF pick = "wait" /\ Variant # "keykeeps" THEN "none" ELSE pick)
       /\ UNCHANGED <<sess, st, conn, rows, logins, drops, bad, term, picks, nv>>
\* Ctrl+. (tools_key): the terminal opens or shuts; its keys never reach sql_key
Term == term' = ~term /\ UNCHANGED <<sess, st, conn, rows, logins, drops, bad, pick, keyed, picks, nv>>

Next == F5 \/ Alter \/ EndTxn \/ RunEnd \/ Login \/ Logout \/ Drop \/ Auth \/ Own \/ Answer \/ Fail \/ OnServer \/ Key \/ Term
Spec == Init /\ [][Next]_vars /\ WF_vars(Auth) /\ WF_vars(Own) /\ WF_vars(Answer)
        /\ WF_vars(Alter) /\ WF_vars(RunEnd)

Rows   == (st = "read" => rows = "answer") /\ rows # "other"
Retry  == bad # "Retry"
Pick   == bad # "Pick"
Safe   == bad = "" /\ Rows   \* all of them, and Shown
Kept   == [][rows # "none" /\ rows' = "none" => picks' > picks]_vars
Fresh  == (st = "read" /\ run = "no" /\ txn = "none") => seen = ver
Ends == conn # "closed" ~> conn = "closed"
Again == run # "no" ~> run = "no"
====
