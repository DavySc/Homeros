------------------------------- MODULE OrgRun -------------------------------
(***************************************************************************)
(* F5 in an Org note (src/sql/sql.c, block and written): the SQL of the    *)
(* source block at the cursor runs on a server, and its answer goes under  *)
(* it when it comes.  Until then the note is Davy's to edit: blocks typed  *)
(* in, copied, changed and deleted.  SqlSess.tla has the session itself.   *)
(* Properties, stated before the mechanism:                                *)
(*  Own    an answer is written only under the SQL that gave it            *)
(*  Same   unless a block with that SQL was added meanwhile, only under    *)
(*         the block that ran, never under a copy of it                    *)
(*  Kept   while the blocks with that SQL are the ones there were at F5,   *)
(*         it is written in the note (else it is in the results split)     *)
(* Mechanism ("ok"): F5 keeps the block's text, how many blocks before it  *)
(* have the same and how many there are in all; the answer goes to the     *)
(* block found so when there are as many as there were.                    *)
(* Broken variants, each must fail:                                        *)
(*  "place"   the block where the one that ran was                         *)
(*  "first"   the first with its text                                      *)
(*  "uncounted"  the one after as many copies, however many there are now  *)
(* Not covered: a header argument inherited from a headline or the file    *)
(* and changed meanwhile (the answer's message names its connection).      *)
(***************************************************************************)
EXTENDS Integers, Sequences, FiniteSets
CONSTANTS MaxOps, Variant
Sql == {"a", "b"}
VARIABLES note,   \* the blocks in order: each its number, for the properties only, and its text
          ops,    \* edits so far
          run,    \* the run: its block, and what F5 kept
          put     \* where the answer went: 0 nowhere yet, -1 the split, else a block's place in note
vars == <<note, ops, run, put>>

None == [on |-> FALSE]
Copies(n, t) == {i \in 1..Len(n) : n[i].sql = t}
Ids(n, t) == {n[i].id : i \in Copies(n, t)}
Before(n, i) == Cardinality({j \in Copies(n, n[i].sql) : j < i})

Init == /\ note \in {<<[id |-> 1, sql |-> s], [id |-> 2, sql |-> t], [id |-> 3, sql |-> u]>> : s, t, u \in Sql}
        /\ ops = 0 /\ run = None /\ put = 0

F5(i) == /\ ~run.on /\ put = 0
         /\ run' = [on |-> TRUE, id |-> note[i].id, sql |-> note[i].sql, at |-> i, nth |-> Before(note, i),
                    of |-> Cardinality(Copies(note, note[i].sql)), ids |-> Ids(note, note[i].sql)]
         /\ UNCHANGED <<note, ops, put>>

Edit == /\ ops < MaxOps /\ run.on /\ ops' = ops + 1 /\ UNCHANGED <<run, put>>
        /\ \/ \E i \in 1..Len(note), s \in Sql : note' = [note EXCEPT ![i].sql = s]
           \/ \E i \in 1..Len(note) : note' = SubSeq(note, 1, i - 1) \o SubSeq(note, i + 1, Len(note))
           \/ \E i \in 0..Len(note), s \in Sql :
                note' = SubSeq(note, 1, i) \o <<[id |-> 4 + ops, sql |-> s]>> \o SubSeq(note, i + 1, Len(note))

Found == LET c == Copies(note, run.sql) IN
         CASE Variant = "place" -> {run.at} \cap (1..Len(note))
           [] Variant = "first" -> {i \in c : Before(note, i) = 0}
           [] Variant = "uncounted" -> {i \in c : Before(note, i) = run.nth}
           [] OTHER -> IF Cardinality(c) = run.of THEN {i \in c : Before(note, i) = run.nth} ELSE {}
Answer == /\ run.on /\ run' = [run EXCEPT !.on = FALSE]
          /\ put' = IF Found = {} THEN -1 ELSE CHOOSE i \in Found : TRUE
          /\ UNCHANGED <<note, ops>>

Next == Edit \/ Answer \/ \E i \in 1..Len(note) : F5(i)
Spec == Init /\ [][Next]_vars

Own == put > 0 => note[put].sql = run.sql
Same == put > 0 /\ Ids(note, run.sql) \subseteq run.ids => note[put].id = run.id
Kept == put = -1 => Ids(note, run.sql) /= run.ids
=============================================================================
