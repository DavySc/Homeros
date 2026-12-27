------------------------------ MODULE Review ------------------------------
(* Sending a pull request review from Homeros: N draft comments kept in a
   file in .git, sent one request at a time, then the vote (Azure DevOps), or
   all of them and the vote in one request (GitHub: VoteBy "commit"), of
   which any part can fail.
   A reply can be lost after the server took the request (a timeout, the
   network gone, the editor killed), the author can push at any time, and
   the person can press "send" again at any time nothing is running.  Heads
   only grow: a push that puts back the very commit you read is that commit.

   Retry: what a send after an unknown outcome does.
     "look"   reads the pull request's comments first and drops the drafts
              that are there.  A draft is known there by your name, its
              words and its place, on a comment newer than every one read
              before the send (pr.c's Pr.known): the same words said there
              before are not it.  Left: the same words sent there from a
              browser between that reading and this send
     "blind"  sends the draft again
     "forget" drops a draft when it is sent, not when the reply came
   VoteBy: what ties the vote to the commit the person read.
     "commit"  the request names that commit (GitHub's commit_id)
     "check"   the request cannot (Azure DevOps): the head is read again after
               it, and a vote that may stand on a head never shown is withdrawn
     "plain"   nothing
   With "commit" the vote stands on the commit it names whether or not the site
   takes a review of one that is not the newest.
   No action changes the drafts while a request is on its way: the answer
   takes away what was in the file when it was sent, so the screen refuses c,
   x, R and a comment's end until then.
   Note: the commit a vote is for is in the file before the vote is sent, so
   that an editor started again still checks it. *)
EXTENDS Naturals, FiniteSets
CONSTANTS N, Retry, VoteBy, Note, MaxPush, MaxLost
D == 1..N
VARIABLES draft,    \* drafts in the file
          server,   \* comment -> how many copies the server holds
          doubt,    \* the last request's outcome is unknown
          flight,   \* what the request on its way has: comments, and N+1 for the vote
          head, seen,           \* the server's head, the one shown
          voted,    \* the head the vote stands on and the one shown then
          checked,  \* the vote is final for us
          push, lost
vars == <<draft, server, doubt, flight, head, seen, voted, checked, push, lost>>
None == [head |-> 0, seen |-> 0]
Init == /\ draft = D /\ server = [d \in D |-> 0] /\ doubt = FALSE /\ flight = {}
        /\ head = 1 /\ seen = 1 /\ voted = None /\ checked = FALSE /\ push = 0 /\ lost = 0

(* the pull request is read again, and shown: what is there leaves the drafts *)
Look == /\ flight = {} /\ doubt /\ Retry = "look"
        /\ draft' = {d \in draft : server[d] = 0} /\ doubt' = FALSE
        /\ seen' = head /\ UNCHANGED <<server, flight, head, voted, checked, push, lost>>
Send(d) == /\ flight = {} /\ VoteBy # "commit" /\ d \in draft /\ (Retry = "look" => ~doubt)
           /\ flight' = {d} /\ draft' = IF Retry = "forget" THEN draft \ {d} ELSE draft
           /\ UNCHANGED <<server, doubt, head, seen, voted, checked, push, lost>>
SendAll == /\ flight = {} /\ VoteBy = "commit" /\ ~doubt /\ (draft # {} \/ voted = None)
           /\ flight' = draft \cup {N + 1}
           /\ UNCHANGED <<draft, server, doubt, head, seen, voted, checked, push, lost>>
(* What the server has after a request of which it did the part got; the
   vote stands on the commit it names, or else on the newest one. *)
Arrive(got) ==
  /\ server' = [d \in D |-> server[d] + IF d \in got THEN 1 ELSE 0]
  /\ voted' = IF N + 1 \notin got THEN voted
              ELSE [head |-> IF VoteBy = "commit" THEN seen ELSE head, seen |-> seen]
(* the server took it and the reply came *)
Taken == /\ flight # {} /\ Arrive(flight) /\ draft' = draft \ flight /\ flight' = {}
         /\ checked' = (checked \/ (voted' # None /\ VoteBy # "check"))
         /\ UNCHANGED <<doubt, head, seen, push, lost>>
(* no reply, no editor to get it, or a reply that says a part failed: the
   server may have any part of it *)
Lost == /\ flight # {} /\ lost < MaxLost /\ lost' = lost + 1 /\ flight' = {} /\ doubt' = TRUE
        /\ \E got \in SUBSET flight : Arrive(got)
        /\ checked' = (checked \/ (voted' # None /\ (VoteBy # "check" \/ ~Note)))
        /\ UNCHANGED <<draft, head, seen, push>>
Push == /\ push < MaxPush /\ push' = push + 1 /\ head' = head + 1
        /\ UNCHANGED <<draft, server, doubt, flight, seen, voted, checked, lost>>
(* the person refreshes and reads the new commits *)
Refresh == /\ flight = {} /\ seen # head /\ seen' = head
           /\ UNCHANGED <<draft, server, doubt, flight, head, voted, checked, push, lost>>
Vote == /\ VoteBy # "commit" /\ flight = {} /\ draft = {} /\ ~doubt /\ voted = None
        /\ flight' = {N + 1} /\ UNCHANGED <<draft, server, doubt, head, seen, voted, checked, push, lost>>
(* it is read again after the vote: your vote stays when the head is the one
   you read, else it is taken back.  Taking it back can get lost too: then
   this happens again. *)
Check == /\ flight = {} /\ voted # None /\ ~checked
         /\ IF head = voted.seen THEN checked' = TRUE /\ voted' = voted
                                  ELSE checked' = FALSE /\ voted' = None
         /\ seen' = head /\ UNCHANGED <<draft, server, doubt, flight, head, push, lost>>
Next == Look \/ (\E d \in D : Send(d)) \/ SendAll \/ Taken \/ Lost \/ Push \/ Refresh \/ Vote \/ Check
Spec == Init /\ [][Next]_vars /\ WF_vars(Look) /\ WF_vars(Taken) /\ WF_vars(Check) /\ WF_vars(Vote)
             /\ WF_vars(Refresh) /\ WF_vars(SendAll) /\ \A d \in D : WF_vars(Send(d))

Once == \A d \in D : server[d] <= 1
Kept == \A d \in D : d \in draft \/ server[d] >= 1 \/ d \in flight
VoteSeen == checked => voted.head = voted.seen
Done == <>(checked /\ \A d \in D : server[d] = 1)
=============================================================================
