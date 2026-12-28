-------------------------------- MODULE Git --------------------------------
(***************************************************************************)
(* Integrated magit: the status buffer and git commands on one event loop. *)
(* Properties, stated before the mechanism:                                *)
(*  NoLock     two git commands that write the index never run at once    *)
(*             (git fails one with "index.lock exists")                    *)
(*  ActsOnSeen a stage/unstage/discard is applied only to the repository   *)
(*             as it is shown, and never once an outside change the editor *)
(*             can tell from its own came after what the user saw          *)
(*  Kept       a key is dropped only for an outside change, never for the  *)
(*             editor's own command (Davy, 2026-12-23: quick keys wait     *)
(*             for the last one)                                           *)
(*  Lands      it acts on the line the keys before it moved to             *)
(*  Heard      a key pressed is acted on, or dropped with a message        *)
(*  Truthful   once activity stops, the buffer shows the repository as it  *)
(*             is, including changes made outside the editor               *)
(* Mechanism ("ok"): a key that acts sends a write with the version shown; *)
(* if the version moved on, it is dropped there with a message, and so is *)
(* every key after it until the buffer is read again; else it runs.  From *)
(* then until its result is shown (own) every key, movements too, waits in *)
(* the main loop's queue and then acts on the buffer as read again.  Keys  *)
(* that do not wait act before the loop turns.                             *)
(* Any finished write and any watch event on .git/index, HEAD, refs or    *)
(* the work tree marks the buffer dirty, and a dirty buffer is read again  *)
(* when nothing runs.                                                      *)
(* Broken variants, each must fail:                                        *)
(*  "parallel"  a write starts while another runs                          *)
(*  "blind"     a write is applied without checking its version            *)
(*  "nowatch"   only the editor's own writes trigger a refresh             *)
(*  "nohold"    no key waits (before 2026-12-23)                           *)
(*  "moveslive" only writes wait; a movement acts at once                  *)
(*  "third"     the version is looked at only when the write starts        *)
(*              (write.c, 9cd367b9): one chosen while the buffer is being  *)
(*              read again sets own first, so the key after it waits, and  *)
(*              acts on a list the user never saw                          *)
(*  "late"      the system tells of the editor's own write only after the  *)
(*              buffer is being read again: it counts as an outside change *)
(*              (not our code but the system's order: Linux's inotify has  *)
(*              it queued before git ends; under Wine 50 bursts of s j s   *)
(*              staged both, measured, one run; real Windows: a hypothesis)*)
(* Residual: a watch event does not say who wrote, so an outside change    *)
(* while the editor's own write runs counts as its own, and a waiting key  *)
(* acts on the list as read again, which is true but was not seen.  A      *)
(* commit, fetch, pull or push holds only the keys that start another      *)
(* command; keys behind such a key wait too, so Lands holds there as well. *)
(***************************************************************************)
EXTENDS Naturals, Sequences
CONSTANTS MaxOps, Variant
VARIABLES repo, ver,            \* the repository; the version as the editor counts it
          shown, shownVer,      \* both, as the buffer shows them
          pendRepo, pendVer,    \* both, as the refresh under way began
          busy,                 \* "no", "write", "refresh"
          dirty, own, ops,
          keys,                 \* waiting: [k |-> "move" or "write", out |-> outs seen at the press, row |-> where it must act]
          wq,                   \* a write chosen, not started: <<>> or its key with v, the version it carries
          outs, shownOuts, pendOuts,   \* outside changes the editor can tell from its own
          moved, row,
          echo,                 \* "late": the own write's watch event is still to come
          lockClash, staleApply, wrongDrop, missed
vars == <<repo, ver, shown, shownVer, pendRepo, pendVer, busy, dirty, own, ops, keys, wq, outs, shownOuts, pendOuts, moved, row, echo, lockClash, staleApply, wrongDrop, missed>>
flags == <<lockClash, staleApply, wrongDrop, missed>>
view == <<shown, shownVer, shownOuts>>
pend == <<pendRepo, pendVer, pendOuts>>

Init == /\ repo = 0 /\ ver = 0 /\ shown = 0 /\ shownVer = 0 /\ pendRepo = 0 /\ pendVer = 0 /\ busy = "no" /\ dirty = FALSE
        /\ own = FALSE /\ ops = 0 /\ keys = <<>> /\ wq = <<>> /\ outs = 0 /\ shownOuts = 0 /\ pendOuts = 0
        /\ moved = 0 /\ row = 0 /\ echo = FALSE
        /\ lockClash = FALSE /\ staleApply = FALSE /\ wrongDrop = FALSE /\ missed = FALSE

Press(k) == /\ ops < MaxOps /\ ops' = ops + 1
            /\ IF k = "move" /\ Variant = "moveslive" THEN row' = row + 1 /\ UNCHANGED keys
               ELSE keys' = Append(keys, [k |-> k, out |-> shownOuts, row |-> moved]) /\ UNCHANGED row
            /\ moved' = moved + (IF k = "move" THEN 1 ELSE 0)
            /\ UNCHANGED <<repo, ver, view, pend, busy, dirty, own, wq, outs, echo, flags>>

Held == own /\ (busy # "no" \/ dirty \/ wq # <<>>) /\ Variant \notin {"nohold", "parallel"}
Drained == keys = <<>> \/ Held   \* the loop turns only then
\* the oldest key acts, unless it waits (git_hold)
Act == /\ keys # <<>> /\ ~Held /\ wq = <<>> /\ keys' = Tail(keys)
       /\ LET h == Head(keys) IN
          IF h.k = "move" THEN row' = row + 1 /\ UNCHANGED <<own, wq, flags>>
          ELSE IF shownVer # ver /\ Variant \notin {"third", "blind", "parallel"}
          THEN wrongDrop' = (wrongDrop \/ h.out = outs) /\ UNCHANGED <<row, own, wq, lockClash, staleApply, missed>>
          ELSE /\ wq' = <<[out |-> h.out, v |-> shownVer]>> /\ own' = TRUE
               /\ missed' = (missed \/ row # h.row) /\ UNCHANGED <<row, lockClash, staleApply, wrongDrop>>
       /\ UNCHANGED <<repo, ver, view, pend, busy, dirty, ops, outs, moved, echo>>

\* git_start_write
Start == /\ wq # <<>> /\ (busy = "no" \/ (Variant = "parallel" /\ busy = "write")) /\ wq' = <<>>
         /\ LET w == Head(wq) IN
            IF w.v # ver /\ Variant \notin {"blind", "parallel"}
            THEN /\ own' = FALSE /\ wrongDrop' = (wrongDrop \/ w.out = outs) /\ UNCHANGED <<busy, lockClash, staleApply>>
            ELSE /\ busy' = "write" /\ lockClash' = (lockClash \/ busy = "write")
                 /\ staleApply' = (staleApply \/ shown # repo \/ w.out # outs) /\ UNCHANGED <<own, wrongDrop>>
         /\ UNCHANGED <<repo, ver, view, pend, dirty, ops, keys, outs, moved, row, echo, missed>>

\* finish, and the refresh it starts at once
Finish == /\ busy = "write" /\ Drained /\ repo' = repo + 1 /\ ver' = ver + 1 /\ echo' = (Variant = "late")
          /\ (IF wq = <<>> THEN busy' = "refresh" /\ dirty' = FALSE /\ pendRepo' = repo + 1 /\ pendVer' = ver + 1 /\ pendOuts' = outs
              ELSE busy' = "no" /\ dirty' = TRUE /\ UNCHANGED pend)
          /\ UNCHANGED <<view, own, ops, keys, wq, outs, moved, row, flags>>
Echo == echo /\ Drained /\ echo' = FALSE /\ ver' = ver + 1 /\ dirty' = TRUE
        /\ UNCHANGED <<repo, view, pend, busy, own, ops, keys, wq, outs, moved, row, flags>>

\* A terminal, another program or a formatter changes the repository.
Outside == /\ ops < MaxOps /\ ops' = ops + 1 /\ repo' = repo + 1
           /\ outs' = (IF busy = "write" THEN outs ELSE outs + 1)
           /\ (IF Variant = "nowatch" THEN UNCHANGED <<ver, dirty>> ELSE ver' = ver + 1 /\ dirty' = TRUE)
           /\ UNCHANGED <<view, pend, busy, own, keys, wq, moved, row, echo, flags>>

\* git status --porcelain=v2 -z --branch, diff, diff --cached; log, describe or the merge log if they moved (GitLog.tla); redraw.
Refresh == /\ dirty /\ Drained /\ busy = "no" /\ wq = <<>> /\ busy' = "refresh" /\ dirty' = FALSE
           /\ pendRepo' = repo /\ pendVer' = ver /\ pendOuts' = outs
           /\ UNCHANGED <<repo, ver, view, own, ops, keys, wq, outs, moved, row, echo, flags>>
Shown == /\ busy = "refresh" /\ Drained /\ busy' = "no" /\ shown' = pendRepo /\ shownVer' = pendVer /\ shownOuts' = pendOuts
         /\ own' = (wq # <<>>)
         /\ UNCHANGED <<repo, ver, pend, dirty, ops, keys, wq, outs, moved, row, echo, flags>>

Next == Press("move") \/ Press("write") \/ Act \/ Start \/ Finish \/ Echo \/ Outside \/ Refresh \/ Shown
Spec == Init /\ [][Next]_vars /\ WF_vars(Act) /\ WF_vars(Start) /\ WF_vars(Finish) /\ WF_vars(Echo) /\ WF_vars(Refresh) /\ WF_vars(Shown)

NoLock == ~lockClash
ActsOnSeen == ~staleApply
Kept == ~wrongDrop
Lands == ~missed
Heard == keys # <<>> ~> keys = <<>>
Truthful == <>[](shown = repo)
=============================================================================
