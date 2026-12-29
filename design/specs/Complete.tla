------------------------------ MODULE Complete ------------------------------
(***************************************************************************)
(* Completion while typing, from a server slower than the keys (package 19 *)
(* src/snip/snip.c lsp_popup, lsp_got; package 13 lsp_complete).  Davy,    *)
(* 2026-12-29: "I think the suggestions are just very slow".               *)
(*                                                                         *)
(* Properties, stated before the mechanism:                                *)
(*  Own      the list shown is of the word being typed, never of one left  *)
(*  Two      at most two questions the editor still wants are out          *)
(*  Settled  with no question out, the list holds what fits the word as it *)
(*           is now: asked about just that, or complete and only filtered  *)
(*  Shown    a word being typed gets a list, though the keys never stop    *)
(*                                                                         *)
(* Mechanism (Variant = "ok"): ask at a new word (the others cancelled)    *)
(* and when Backspace goes before the place last asked about; as the word  *)
(* grows, ask while no list came or the last was incomplete and fewer than *)
(* two are out, else remember that it grew (again) and ask when an answer  *)
(* comes.  An answer is shown unless a later one was; a complete list ends *)
(* the asking.  Once an item is picked nothing out may replace the list.   *)
(*                                                                         *)
(* Broken variants, each must fail TLC:                                    *)
(*  "cancel"   every key cancels the question before (until 2026-12-29)    *)
(*  "keep"     a new word leaves the old word's questions wanted           *)
(*  "all"      no limit on the questions out                               *)
(*  "noagain"  the word that grew while two were out is not asked about    *)
(*  "late"     an answer still out may replace a complete list             *)
(*  "noback"   Backspace only filters                                      *)
(*  "dead"     questions cancelled but unanswered count against the two     *)
(***************************************************************************)
EXTENDS Naturals, Sequences

CONSTANTS Words, Backs, Slow, Variant   \* Slow: the keys come no faster than the server falls Slow behind

VARIABLES word, len, out, list, linc, again, from, backs, picked
vars == <<word, len, out, list, linc, again, from, backs, picked>>

None == [w |-> 0]
\* a question: its word, the length asked at (len) and the shortest since
\* (low), whether the text is still that one (cur), whether it is wanted
Q == [w |-> word, len |-> len, low |-> len, cur |-> TRUE, live |-> TRUE]

Init == /\ word = 0 /\ len = 0 /\ out = <<>> /\ list = None /\ linc = TRUE
        /\ again = FALSE /\ from = 0 /\ backs = 0 /\ picked = FALSE

Live(s) == SelectSeq(s, LAMBDA q : q.live)
\* how many count against the two
Wanted(s) == Len(IF Variant = "dead" THEN s ELSE Live(s))

Dead(s) == [i \in DOMAIN s |-> [s[i] EXCEPT !.live = FALSE]]
Min(a, b) == IF a < b THEN a ELSE b
Moved(q, l) == IF q = None THEN q ELSE [q EXCEPT !.cur = FALSE, !.low = Min(@, l)]
MovedAll(s, l) == [i \in DOMAIN s |-> Moved(s[i], l)]

NewWord ==
  /\ word < Words /\ Len(out) < Slow
  /\ word' = word + 1 /\ len' = 1 /\ from' = 1
  /\ LET q == [w |-> word + 1, len |-> 1, low |-> 1, cur |-> TRUE, live |-> TRUE]
     IN out' = Append(IF Variant = "keep" THEN MovedAll(out, 1) ELSE Dead(out), q)
  /\ list' = None /\ linc' = TRUE /\ again' = FALSE /\ picked' = FALSE
  /\ UNCHANGED backs

\* one more letter; the length stops at 3, the letters do not
Key ==
  /\ word > 0 /\ Len(out) < Slow
  /\ LET l == Min(len + 1, 3)
         o == MovedAll(out, l)
         q == [Q EXCEPT !.len = l, !.low = l]
         ask == linc /\ (Wanted(out) < 2 \/ Variant \in {"cancel", "all"})
     IN /\ len' = l
        /\ out' = IF ask THEN Append(IF Variant = "cancel" THEN Dead(o) ELSE o, q) ELSE o
        /\ from' = IF ask THEN l ELSE from
        /\ again' = (linc /\ ~ask)
        /\ list' = Moved(list, l)
  /\ picked' = FALSE
  /\ UNCHANGED <<word, linc, backs>>

Back ==
  /\ word > 0 /\ len > 1 /\ backs < Backs /\ Len(out) < Slow
  /\ backs' = backs + 1 /\ len' = len - 1 /\ picked' = FALSE
  /\ LET l == len - 1
         o == MovedAll(out, l)
         q == [Q EXCEPT !.len = l, !.low = l]
         new == l < from /\ Variant # "noback"
         ask == new \/ (linc /\ Wanted(out) < 2)
     IN /\ out' = IF ask THEN Append(IF new THEN Dead(o) ELSE o, q) ELSE o
        /\ from' = IF ask THEN l ELSE from
        /\ linc' = (linc \/ new)
        /\ again' = (linc /\ ~ask)
        /\ list' = Moved(list, l)
  /\ UNCHANGED word

Pick == /\ list # None /\ ~picked /\ picked' = TRUE /\ out' = Dead(out)
        /\ UNCHANGED <<word, len, list, linc, again, from, backs>>

Without(s, i) == SubSeq(s, 1, i - 1) \o SubSeq(s, i + 1, Len(s))

\* the server answers question i, inc: with an incomplete list
Answer(i, inc) ==
  /\ i \in DOMAIN out
  /\ LET q == out[i]
         o == Without([j \in DOMAIN out |-> IF j < i THEN [out[j] EXCEPT !.live = FALSE] ELSE out[j]], i)
     IN IF ~q.live THEN out' = Without(out, i) /\ UNCHANGED <<list, linc, again, from>>
        ELSE /\ list' = [w |-> q.w, len |-> q.len, low |-> q.low, cur |-> q.cur, inc |-> inc]
             /\ linc' = inc
             /\ LET ask == inc /\ again /\ Wanted(o) < 2 /\ Variant # "noagain"
                IN /\ out' = IF ask THEN Append(o, Q) ELSE IF inc \/ Variant = "late" THEN o ELSE Dead(o)
                   /\ again' = (again /\ inc /\ ~ask)
                   /\ from' = IF ask THEN len ELSE from
  /\ UNCHANGED <<word, len, backs, picked>>

Next == NewWord \/ Key \/ Back \/ Pick \/ \E i \in 1..Slow, inc \in BOOLEAN : Answer(i, inc)
\* the server answers the oldest question sooner or later; the keys need not stop
Spec == Init /\ [][Next]_vars /\ WF_vars(\E inc \in BOOLEAN : Answer(1, inc))

Fits(l) == l.cur \/ (~l.inc /\ l.low >= l.len)

Own == list # None => list.w = word
Two == Len(Live(out)) <= 2
Settled == (word > 0 /\ Live(out) = <<>> /\ ~picked) => (list # None /\ Fits(list))
Shown == \A w \in 1..Words : (word = w /\ list = None) ~> (word # w \/ list # None)
=============================================================================
