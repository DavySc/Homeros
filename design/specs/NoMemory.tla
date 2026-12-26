------------------------------ MODULE NoMemory ------------------------------
(***************************************************************************)
(* Memory runs out while the text is changed: core.c's edit(), and undo   *)
(* and redo (undo.c's undoredo()).  A change is one or more edits, each   *)
(* replacing at most one character here; every allocation may fail, at    *)
(* most Fails times.  What cannot fail: taking bytes out of the text      *)
(* (text_delete() only frees).  Putting bytes in can (text_insert()), and *)
(* leaves the text unchanged when it does.  One thread and no kill inside *)
(* a command (Journal.tla has those), so a command is one step here, with *)
(* every place it can stop as an outcome.  Branches are UndoTree.tla's:   *)
(* an edit after an undo drops what could be redone.                       *)
(*                                                                         *)
(* Properties, stated before the mechanism:                               *)
(*  Kept     an edit that fails leaves the text as it was                 *)
(*  Tracked  the text is the one the undo history says it is, so a later  *)
(*           u or C-r never applies an edit to another text               *)
(*  Heard    who follows the text (the journal, the language server) has  *)
(*           the same text after every command, failed or not: what a     *)
(*           crash brings back is what was on screen                      *)
(*  Told     a command that failed says so                                 *)
(*  Finish   an undo that stopped halfway is only finished, never built   *)
(*           on: outside such a stop the text is a whole change's text     *)
(*                                                                         *)
(* Mechanism (Variant = "ok"): an edit puts the new bytes in, records the *)
(* undo step, and takes the old bytes out last, so giving up only takes   *)
(* bytes out and cannot fail; the followers, told before the edit (they   *)
(* need the old text), are told when it did not happen.  An undo that     *)
(* stops halfway keeps where it stopped; the next u, C-r or edit finishes *)
(* it first, and an edit is refused while it cannot.                      *)
(* Broken variants, each must fail TLC:                                    *)
(*  "outfirst"  the old bytes go first and are put back when the new ones *)
(*              do not fit, which can fail too (today's edit(); Kept)      *)
(*  "deaf"      the followers never hear that an edit failed (today;      *)
(*              Heard)                                                     *)
(*  "asdone"    an undo that stopped counts as done (today's undo_undo(); *)
(*              Tracked)                                                   *)
(*  "asundone"  an undo that stopped counts as not begun (today's         *)
(*              undo_redo(); Tracked)                                      *)
(*  "buildon"   an edit is recorded on a half undone text (Tracked)       *)
(***************************************************************************)
EXTENDS Naturals, Sequences

CONSTANTS MaxEdits, MaxLen, Fails, Variant

VARIABLES text, heard, groups, at, open, half, fails, made, failed, msg, kept, snap
vars == <<text, heard, groups, at, open, half, fails, made, failed, msg, kept, snap>>

\* e: at pos (0 is the start) the characters del become ins
Min(a, b) == IF a < b THEN a ELSE b
Sub(s, pos, n, ins) == SubSeq(s, 1, Min(pos, Len(s))) \o ins
                       \o (IF pos + n >= Len(s) THEN <<>> ELSE SubSeq(s, pos + n + 1, Len(s)))
Do(s, e) == Sub(s, e.pos, Len(e.del), e.ins)
Back(e) == [pos |-> e.pos, del |-> e.ins, ins |-> e.del]
Reverse(g) == [i \in 1..Len(g) |-> Back(g[Len(g) + 1 - i])]
\* s after the edits k + 1 to j of es
RECURSIVE Go(_, _, _, _)
Go(s, es, k, j) == IF j = k THEN s ELSE Do(Go(s, es, k, j - 1), es[j])

None == [k |-> 0, es |-> <<>>, to |-> 0]   \* no undo stopped halfway

Init == /\ text = <<1, 2>> /\ heard = text /\ snap = <<text>>
        /\ groups = <<>> /\ at = 0 /\ open = FALSE /\ half = None
        /\ fails = 0 /\ made = 0 /\ failed = FALSE /\ msg = FALSE /\ kept = TRUE

\* the edits a key can make here: new characters get new numbers
Edits == {[pos |-> p, del |-> IF n = 0 \/ p = Len(text) THEN <<>> ELSE <<text[p + 1]>>, ins |-> i] :
            p \in 0..Len(text), n \in {0, 1}, i \in {<<>>, <<made + 3>>}}
Real(e) == (e.del # <<>> \/ e.ins # <<>>) /\ Len(Do(text, e)) <= MaxLen

Made(e) ==   \* recorded: in the open change, or a new one
  LET old == SubSeq(groups, 1, at)
      join == open /\ at = Len(groups) /\ at > 0
  IN /\ text' = Do(text, e) /\ heard' = Do(heard, e)
     /\ groups' = IF join THEN [old EXCEPT ![at] = Append(@, e)] ELSE Append(old, <<e>>)
     /\ at' = IF join THEN at ELSE at + 1
     /\ snap' = IF join THEN [SubSeq(snap, 1, at + 1) EXCEPT ![at + 1] = Do(text, e)]
                ELSE Append(SubSeq(snap, 1, at + 1), Do(text, e))
     /\ open' = TRUE /\ failed' = FALSE /\ msg' = FALSE
     /\ UNCHANGED <<half, fails, kept>>

\* t: the text it leaves behind; n: how many allocations failed
Gave(e, t, n) ==
  /\ fails + n <= Fails /\ fails' = fails + n
  /\ text' = t /\ kept' = (kept /\ t = text)
  /\ heard' = IF Variant = "deaf" THEN Do(heard, e) ELSE t
  /\ failed' = TRUE /\ msg' = TRUE
  /\ UNCHANGED <<groups, at, open, half, snap>>

Edit == \E e \in Edits :
  /\ made < MaxEdits /\ made' = made + 1
  /\ Real(e)
  /\ half = None \/ Variant = "buildon"
  /\ \/ Made(e)
     \/ Gave(e, text, 1)      \* the new bytes, or the undo record, did not fit
     \/ /\ Variant = "outfirst" /\ e.del # <<>>   \* nor did the old ones
        /\ Gave(e, Do(text, [e EXCEPT !.ins = <<>>]), 2)

\* es, from its edit k + 1 on, to where the history is at change `to`:
\* the whole of it, or stopped before edit j + 1 whose bytes did not fit
Walk(es, k, to) ==
  \/ /\ text' = Go(text, es, k, Len(es)) /\ heard' = Go(heard, es, k, Len(es))
     /\ at' = to /\ half' = None /\ failed' = FALSE /\ msg' = FALSE
     /\ UNCHANGED fails
  \/ \E j \in k..Len(es) - 1 :
     /\ es[j + 1].ins # <<>> /\ fails < Fails /\ fails' = fails + 1
     /\ text' = Go(text, es, k, j) /\ heard' = Go(heard, es, k, j)
     /\ failed' = TRUE /\ msg' = TRUE
     /\ CASE Variant = "asdone" -> at' = to /\ half' = None
          [] Variant = "asundone" -> at' = at /\ half' = None
          [] OTHER -> at' = at /\ half' = IF j = 0 THEN None ELSE [k |-> j, es |-> es, to |-> to]

Rest == open' = FALSE /\ UNCHANGED <<groups, made, kept, snap>>
Undo   == half = None /\ at > 0 /\ Walk(Reverse(groups[at]), 0, at - 1) /\ Rest
Redo   == half = None /\ at < Len(groups) /\ Walk(groups[at + 1], 0, at + 1) /\ Rest
\* the next command after a stop, whichever it is, first does this
Resume == half # None /\ Walk(half.es, half.k, half.to) /\ Rest

Next == Edit \/ Undo \/ Redo \/ Resume
Spec == Init /\ [][Next]_vars /\ WF_vars(Resume)

Kept    == kept
Tracked == text = Go(snap[at + 1], half.es, 0, half.k)
Heard   == heard = text
Told    == failed => msg
Finish  == half = None => text = snap[at + 1]
Ends    == half # None ~> half = None
=============================================================================
