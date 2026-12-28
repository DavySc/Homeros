------------------------------- MODULE GitLog -------------------------------
(***************************************************************************)
(* The status buffer's log and tag, read again only when something in .git *)
(* moved that is not the index or an object (git.c, Repo.refs): after s    *)
(* and u the screen waits for status and the diffs alone.  Property:       *)
(*  Truthful   once activity stops, the log shown is the repository's      *)
(* Mechanism ("ok"): each watch event taken marks the buffer dirty, and    *)
(* one that is not the index's sets refs; a refresh reads status first,    *)
(* then clears refs and starts git log, if refs was set.                   *)
(* Broken variants, each must fail:                                        *)
(*  "late"   refs is cleared when the log has been read, not before: a     *)
(*           commit during the read is forgotten                           *)
(*  "first"  a batch of events is looked at only up to the first that      *)
(*           counts, as win.c's git_batch did: the index's hides the ref's *)
(* Where nothing or only a part is watched (Repo.blind) the log is read    *)
(* every time, as before.                                                  *)
(***************************************************************************)
EXTENDS Naturals
CONSTANTS MaxOps, Variant
VARIABLES head, log, pend,      \* the refs' version: the repository's, the one shown, the one git log read
          qi, qr,               \* events not yet taken: the index's, another's
          refs, dirty, busy, ops
vars == <<head, log, pend, qi, qr, refs, dirty, busy, ops>>

Init == head = 0 /\ log = 0 /\ pend = 0 /\ qi = FALSE /\ qr = FALSE /\ refs = FALSE /\ dirty = FALSE /\ busy = "no" /\ ops = 0

Index == ops < MaxOps /\ ops' = ops + 1 /\ qi' = TRUE /\ UNCHANGED <<head, log, pend, qr, refs, dirty, busy>>
Ref == ops < MaxOps /\ ops' = ops + 1 /\ qr' = TRUE /\ head' = head + 1 /\ UNCHANGED <<log, pend, qi, refs, dirty, busy>>

Taken == refs \/ (qr /\ (Variant = "first" => ~qi))
Drain == (qi \/ qr) /\ refs' = Taken /\ dirty' = TRUE /\ qi' = FALSE /\ qr' = FALSE /\ UNCHANGED <<head, log, pend, busy, ops>>
Start == busy = "no" /\ dirty /\ busy' = "status" /\ dirty' = FALSE /\ refs' = Taken /\ qi' = FALSE /\ qr' = FALSE
         /\ UNCHANGED <<head, log, pend, ops>>
StatusDone == /\ busy = "status" /\ busy' = (IF refs THEN "log" ELSE "no")
              /\ refs' = (Variant = "late" /\ refs) /\ UNCHANGED <<head, log, pend, qi, qr, dirty, ops>>
LogReads == busy = "log" /\ busy' = "read" /\ pend' = head /\ UNCHANGED <<head, log, qi, qr, refs, dirty, ops>>
LogDone == busy = "read" /\ busy' = "no" /\ log' = pend /\ refs' = (refs /\ Variant # "late")
           /\ UNCHANGED <<head, pend, qi, qr, dirty, ops>>

Next == Index \/ Ref \/ Drain \/ Start \/ StatusDone \/ LogReads \/ LogDone
Spec == Init /\ [][Next]_vars /\ WF_vars(Drain) /\ WF_vars(Start) /\ WF_vars(StatusDone) /\ WF_vars(LogReads) /\ WF_vars(LogDone)

Truthful == <>[](log = head)
=============================================================================
