------------------------------ MODULE PageEnd ------------------------------
(***************************************************************************)
(* Which page an answer reaches (src/git/page.c).  A page of a pull        *)
(* request, story or build can be closed, and another opened in its place, *)
(* while its curl or git still runs; the killed process ends later, and    *)
(* the memory of the closed page is free for the next one.                 *)
(* Properties, stated before the mechanism:                                *)
(*  Own    an answer is only ever written into the page it was asked for   *)
(*  Reads  the page that stays open gets its own answer                    *)
(* Mechanism ("ok"): each page has a number no page had before it; a       *)
(* process keeps the number, and its end goes to the page with it, or to   *)
(* none.                                                                   *)
(* Broken variant, which must fail:                                        *)
(*  "address"  the process keeps the page's address                        *)
(***************************************************************************)
EXTENDS Naturals
CONSTANTS MaxPage, Addr, Variant
VARIABLES page,    \* the open page: its number, its address
          got,     \* the numbers whose answers were written into it
          procs    \* the processes that have not ended, as the page each was started for
vars == <<page, got, procs>>

Init == \E a \in Addr : page = [no |-> 1, at |-> a] /\ got = {} /\ procs = {[no |-> 1, at |-> a]}

\* Enter on another item, or the same again: the open page's memory is free
\* first, and the new one takes any address, that one too
Open == /\ page.no < MaxPage
        /\ \E a \in Addr : page' = [no |-> page.no + 1, at |-> a]
        /\ got' = {} /\ procs' = procs \union {page'}

Takes(p) == IF Variant = "address" THEN p.at = page.at ELSE p.no = page.no
\* a process ends, at any time after its start: killed or answered
End(p) == /\ procs' = procs \ {p}
          /\ got' = IF Takes(p) THEN got \union {p.no} ELSE got
          /\ UNCHANGED page

Next == Open \/ \E p \in procs : End(p)
Spec == Init /\ [][Next]_vars /\ WF_vars(\E p \in procs : End(p))

Own == got \subseteq {page.no}
Reads == <>[](page.no \in got)
=============================================================================
