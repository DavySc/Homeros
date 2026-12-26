-------------------------------- MODULE Edit --------------------------------
(***************************************************************************)
(* Texts of issues on GitHub, edited and sent (src/git/story.c, page.c):   *)
(* two pages (two repositories) with two texts each (title, description),  *)
(* one text written at a time, one send under way per page.  GitHub takes  *)
(* a change whatever the text is by then, so a send reads the text again   *)
(* and changes it only if it is still the one that was edited.  Forge.tla  *)
(* has the login and answers that get lost.                                *)
(* Properties, stated before the mechanism:                                *)
(*  NoLost   no text is replaced that was, at the reading just before,     *)
(*           another than the one that was edited                           *)
(*  Kept     a draft goes away only once the site has its text             *)
(*  Once     the site gets a text at most once                             *)
(* Mechanism ("ok"): a send has its own copy of what was edited, how it    *)
(* stood and its draft; no text is opened on a page that is sending.       *)
(* Broken variants, each must fail:                                        *)
(*  "shared"  the send looks at the text written last                      *)
(*  "open"    a text can be opened while its page is sending               *)
(* Not covered, as GitHub offers nothing for it: a change by somebody      *)
(* between that reading and ours.                                          *)
(***************************************************************************)
EXTENDS Naturals
CONSTANTS MaxOther, MaxBegin, Variant
Page == 1..2
Text == Page \X {"title", "body"}
VARIABLES site,   \* each text's version at the site
          other,  \* how often somebody else changed one
          begun,  \* how often a text was opened here
          open,   \* a text is being written
          W,      \* the text written last: which, and its version when it was opened
          draft,  \* its file is in .git
          took,   \* how often the site got what the last file of a text holds
          send,   \* per page: "no", "read", "change", "back"
          held,   \* per page: the send's own copy
          saw,    \* per page: the version the reading just before found
          lost    \* another version was replaced
vars == <<site, other, begun, open, W, draft, took, send, held, saw, lost>>

None == [t |-> <<1, "title">>, was |-> 0]
Init == /\ site = [t \in Text |-> 0] /\ other = 0 /\ begun = 0 /\ open = FALSE /\ W = None
        /\ draft = [t \in Text |-> FALSE] /\ took = [t \in Text |-> 1]
        /\ send = [p \in Page |-> "no"] /\ held = [p \in Page |-> None] /\ saw = [p \in Page |-> 0] /\ lost = FALSE

\* what page p's send goes by
Mine(p) == IF Variant = "shared" THEN W ELSE held[p]

Other(t) == /\ other < MaxOther /\ other' = other + 1 /\ site' = [site EXCEPT ![t] = @ + 1]
            /\ UNCHANGED <<begun, open, W, draft, took, send, held, saw, lost>>
\* i: a draft that is there is opened again, else a new one is made
Begin(t) == /\ begun < MaxBegin /\ ~open /\ (send[t[1]] = "no" \/ Variant = "open")
            /\ begun' = begun + 1 /\ open' = TRUE /\ W' = [t |-> t, was |-> site[t]]
            /\ draft' = [draft EXCEPT ![t] = TRUE]
            /\ took' = IF draft[t] THEN took ELSE [took EXCEPT ![t] = 0]
            /\ UNCHANGED <<site, other, send, held, saw, lost>>
\* Z Z: a page that is sending does not take it, and the draft stays
Send == /\ open /\ open' = FALSE
        /\ LET p == W.t[1] IN
           IF send[p] = "no" THEN send' = [send EXCEPT ![p] = "read"] /\ held' = [held EXCEPT ![p] = W]
           ELSE UNCHANGED <<send, held>>
        /\ UNCHANGED <<site, other, begun, W, draft, took, saw, lost>>
ReadBack(p) == /\ send[p] = "read"
               /\ LET m == Mine(p) IN send' = [send EXCEPT ![p] = IF site[m.t] = m.was THEN "change" ELSE "no"]
               /\ saw' = [saw EXCEPT ![p] = site[held[p].t]]
               /\ UNCHANGED <<site, other, begun, open, W, draft, took, held, lost>>
Change(p) == /\ send[p] = "change" /\ send' = [send EXCEPT ![p] = "back"]
             /\ LET t == held[p].t IN
                /\ site' = [site EXCEPT ![t] = @ + 1]
                /\ took' = [took EXCEPT ![t] = @ + 1]
             /\ lost' = (lost \/ saw[p] /= held[p].was)
             /\ UNCHANGED <<other, begun, open, W, draft, held, saw>>
Back(p) == /\ send[p] = "back" /\ send' = [send EXCEPT ![p] = "no"]
           /\ draft' = [draft EXCEPT ![Mine(p).t] = FALSE]
           /\ UNCHANGED <<site, other, begun, open, W, took, held, saw, lost>>

Next == \/ Send \/ \E t \in Text : Other(t) \/ Begin(t)
        \/ \E p \in Page : ReadBack(p) \/ Change(p) \/ Back(p)
Spec == Init /\ [][Next]_vars

NoLost == ~lost
Kept == \A t \in Text : ~draft[t] => took[t] > 0
Once == \A t \in Text : took[t] <= 1
=============================================================================
