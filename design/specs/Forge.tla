------------------------------- MODULE Forge -------------------------------
(***************************************************************************)
(* A screen of GitHub or Azure DevOps (src/git/page.c): the page on screen *)
(* is read by one curl after another, and a change (a comment, a vote, a   *)
(* state) goes out by one curl of its own, with a login kept in memory     *)
(* that can end at any time.                                               *)
(* Properties, stated before the mechanism:                                *)
(*  Once       the site makes a change at most as often as you asked for it *)
(*  Truthful   after a change is answered, no page read before the site    *)
(*             had it comes on screen                                      *)
(*  Settles    whatever ends or gets lost, reading and sending stop        *)
(* Mechanism ("ok"): no change is sent while the page is read; a reading   *)
(* asked for while a change is out waits for its answer; an answer that    *)
(* the login ended means that nothing was done, so the change goes out     *)
(* once more with a new login, and only once; no answer at all goes to the *)
(* screen, which cannot know whether the site has it.                      *)
(* Broken variants, each must fail:                                        *)
(*  "beside"   a page is read while a change is out                       *)
(*  "again"    a change without an answer is sent again                   *)
(*  "endless"  every answer that the login ended asks for a new one       *)
(***************************************************************************)
EXTENDS Naturals
CONSTANTS MaxAsk, Variant
VARIABLES site,     \* the changes the site has made
          made,     \* how often it made the last one you asked for
          asked,    \* the changes you asked for
          valid,    \* the login in memory is one the site takes
          read,     \* the reading: "no", "login", "out" (questions at the site), "back"
          got,      \* what the page being read saw of the site
          tried,    \* the reading has asked for a new login
          send,     \* the change: "no", "out", "back", "none" (no answer), "ended", "login"
          renewed,  \* the change went out a second time
          again,    \* a reading waits for the change's answer
          answered, \* what the site had when the last answer came
          stale     \* a page from before that came on screen after it
vars == <<site, made, asked, valid, read, got, tried, send, renewed, again, answered, stale>>

Init == /\ site = 0 /\ made = 0 /\ asked = 0 /\ valid = TRUE /\ read = "no" /\ got = 0 /\ tried = FALSE
        /\ send = "no" /\ renewed = FALSE /\ again = FALSE /\ answered = 0 /\ stale = FALSE

\* the login lasts an hour or so, and an administrator can end it at once
Ends == valid /\ valid' = FALSE
        /\ UNCHANGED <<site, made, asked, read, got, tried, send, renewed, again, answered, stale>>

\* g r, or the screen after a change
Read == /\ read = "no"
        /\ IF send = "no" \/ Variant = "beside"
           THEN read' = "out" /\ got' = site /\ tried' = FALSE /\ UNCHANGED again
           ELSE again' = TRUE /\ UNCHANGED <<read, got, tried>>
        /\ UNCHANGED <<site, made, asked, valid, send, renewed, answered, stale>>

\* the site answers the questions with what it has now, or that the login ended
ReadBack == /\ read = "out"
            /\ IF ~valid /\ (~tried \/ Variant = "endless") THEN read' = "login" /\ got' = got
               ELSE read' = "back" /\ got' \in got..site
            /\ UNCHANGED <<site, made, asked, valid, tried, send, renewed, again, answered, stale>>
ReadLogin == /\ read = "login" /\ read' = "out" /\ tried' = TRUE /\ valid' \in BOOLEAN
             /\ UNCHANGED <<site, made, asked, got, send, renewed, again, answered, stale>>
Show == /\ read = "back" /\ read' = "no"
        /\ stale' = (stale \/ got < answered)
        /\ UNCHANGED <<site, made, asked, valid, got, tried, send, renewed, again, answered>>

Change == /\ asked < MaxAsk /\ send = "no" /\ (read = "no" \/ Variant = "beside")
          /\ send' = "out" /\ asked' = asked + 1 /\ made' = 0 /\ renewed' = FALSE
          /\ UNCHANGED <<site, valid, read, got, tried, again, answered, stale>>
\* the change reaches the site or not, and so does the answer to it
Arrives == /\ send = "out"
           /\ IF valid THEN \/ site' = site + 1 /\ made' = made + 1 /\ send' \in {"back", "none"}
                            \/ UNCHANGED <<site, made>> /\ send' = "none"
              ELSE UNCHANGED <<site, made>> /\ send' \in {"ended", "none"}
           /\ UNCHANGED <<asked, valid, read, got, tried, renewed, again, answered, stale>>
Renew == /\ send = "ended" /\ (~renewed \/ Variant = "endless")
         /\ send' = "out" /\ renewed' = TRUE /\ valid' \in BOOLEAN
         /\ UNCHANGED <<site, made, asked, read, got, tried, again, answered, stale>>
Retry == /\ Variant = "again" /\ send = "none" /\ send' = "out"
         /\ UNCHANGED <<site, made, asked, valid, read, got, tried, renewed, again, answered, stale>>
\* the screen has the answer; the reading that waited starts
Answer == /\ send \in {"back", "none", "ended"} /\ (send = "ended" => renewed)
          /\ send' = "no" /\ answered' = site
          /\ IF again /\ read = "no" THEN read' = "out" /\ got' = site /\ tried' = FALSE /\ again' = FALSE
             ELSE UNCHANGED <<read, got, tried, again>>
          /\ UNCHANGED <<site, made, asked, valid, renewed, stale>>

Next == Ends \/ Read \/ ReadBack \/ ReadLogin \/ Show \/ Change \/ Arrives \/ Renew \/ Retry \/ Answer
\* every process ends (curl's own limit is 30 s; Git's is the user's to close)
Spec == Init /\ [][Next]_vars /\ WF_vars(ReadBack) /\ WF_vars(ReadLogin) /\ WF_vars(Show)
        /\ WF_vars(Arrives) /\ WF_vars(Renew) /\ WF_vars(Answer)

Once == made <= 1
Truthful == ~stale
Settles == /\ (read /= "no" ~> read = "no")
           /\ (send /= "no" ~> send = "no")
=============================================================================
