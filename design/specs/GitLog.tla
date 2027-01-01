------------------------------- MODULE GitLog -------------------------------
(***************************************************************************)
(* The status buffer's log and tag, read again only when something in .git *)
(* moved that is not the index or an object (git.c, Repo.refs): after s    *)
(* and u the screen waits for status and the diffs alone.  Property:       *)
(*  Truthful   once activity stops, the log shown is the repository's      *)
(*  Agree      no screen shows a HEAD from status that its log lacks, even  *)
(*             where .git's changes send no event (Deaf: a network folder)  *)
(* Mechanism ("ok"): each watch event taken marks the buffer dirty, and    *)
(* one that is not the index's sets refs; a refresh reads status first,    *)
(* then clears refs and starts git log, if refs was set or status says     *)
(* another HEAD than when the log was last read (Repo.said).               *)
(* Broken variants, each must fail:                                        *)
(*  "late"   refs is cleared when the log has been read, not before: a     *)
(*           commit during the read is forgotten                           *)
(*  "first"  a batch of events is looked at only up to the first that      *)
(*           counts, as win.c's git_batch did: the index's hides the ref's *)
(*  "watch"  the events alone decide: status saw a commit whose event is   *)
(*           not taken yet, and its HEAD stands beside the old log         *)
(* Where nothing or only a part is watched (Repo.blind) the log is read    *)
(* every time, as before.                                                  *)
(***************************************************************************)
EXTENDS Naturals
CONSTANTS MaxOps, Variant, Deaf
VARIABLES head, log, pend,      \* the refs' version: the repository's, the one shown, the one git log read
          hd,                   \* the version that last moved HEAD; a tag moves head alone, and status does not say it
          st, said,             \* the one status read, and the one it had read at the last git log
          qi, qr,               \* events not yet taken: the index's, another's
          refs, dirty, busy, ops
vars == <<head, log, pend, hd, st, said, qi, qr, refs, dirty, busy, ops>>

Init == head = 0 /\ log = 0 /\ pend = 0 /\ hd = 0 /\ st = 0 /\ said = 0 /\ qi = FALSE /\ qr = FALSE /\ refs = FALSE /\ dirty = FALSE /\ busy = "no" /\ ops = 0

Index == ops < MaxOps /\ ops' = ops + 1 /\ qi' = TRUE /\ UNCHANGED <<head, log, pend, hd, st, said, qr, refs, dirty, busy>>
Ref == ops < MaxOps /\ ops' = ops + 1 /\ qr' = ~Deaf /\ head' = head + 1 /\ hd' \in {hd, head + 1} /\ UNCHANGED <<log, pend, st, said, qi, refs, dirty, busy>>

Taken == refs \/ (qr /\ (Variant = "first" => ~qi))
Drain == (qi \/ qr) /\ refs' = Taken /\ dirty' = TRUE /\ qi' = FALSE /\ qr' = FALSE /\ UNCHANGED <<head, log, pend, hd, st, said, busy, ops>>
Start == busy = "no" /\ dirty /\ busy' = "status" /\ dirty' = FALSE /\ refs' = Taken /\ qi' = FALSE /\ qr' = FALSE
         /\ UNCHANGED <<head, log, pend, hd, st, said, ops>>
StatusReads == busy = "status" /\ busy' = "said" /\ st' = hd /\ UNCHANGED <<head, log, pend, hd, said, qi, qr, refs, dirty, ops>>
Again == refs \/ (st # said /\ Variant # "watch")
StatusDone == /\ busy = "said" /\ busy' = (IF Again THEN "log" ELSE "no") /\ said' = (IF Again THEN st ELSE said)
              /\ refs' = (Variant = "late" /\ refs) /\ UNCHANGED <<head, log, pend, hd, st, qi, qr, dirty, ops>>
LogReads == busy = "log" /\ busy' = "read" /\ pend' = head /\ UNCHANGED <<head, log, hd, st, said, qi, qr, refs, dirty, ops>>
LogDone == busy = "read" /\ busy' = "no" /\ log' = pend /\ refs' = (refs /\ Variant # "late")
           /\ UNCHANGED <<head, pend, hd, st, said, qi, qr, dirty, ops>>

Next == Index \/ Ref \/ Drain \/ Start \/ StatusReads \/ StatusDone \/ LogReads \/ LogDone
Spec == Init /\ [][Next]_vars /\ WF_vars(Drain) /\ WF_vars(Start) /\ WF_vars(StatusReads) /\ WF_vars(StatusDone) /\ WF_vars(LogReads) /\ WF_vars(LogDone)

Truthful == <>[](log = head)
Agree == busy = "no" => log >= st
=============================================================================
