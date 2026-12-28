---- MODULE DebugLine ----
\* Where a breakpoint is while its file is edited (Davy, 2026-12-23: "as in
\* Visual Studio", it stays on its statement when lines above it change).
\* A line is modelled as the statement on it; the program is the text as it
\* was built.
\* Properties, stated before the mechanism:
\*   Follows  a breakpoint is shown on the statement it was set on, while that
\*            is in the text
\*   Kept     a statement it was set on that is still in the text shows it,
\*            also when an undo takes its line out and puts it back
\*   Right    one the program can stop at stops at that statement, never at
\*            another one that has its line number in one of the two texts
\*   Armed    one set before the program started, or while the text is the
\*            one built, can be stopped at
\* Mechanism.  The line shown moves with the marks (core.c, adjust();
\* Neovim's mark_adjust()); one whose line is deleted goes to the line in its
\* place, as an undo that replaces lines (of a join) is a deletion too.  The
\* line the program knows is taken at each start and does not move: every run
\* asks by it.  One set while the text is not the one built has none before
\* the next start, and must be shown so.  Two that a deletion brings on one
\* line stay two until the next start, as they are two places in the program.
\* Variants that must fail: "fixed", the line number stays (debug.c before PR 310);
\* "askagain" asks by the line now at every run; "blind" takes the line of a
\* new one in a text that is not the one built; "drops" lets one go with its
\* line; "merges" makes two on one line one at once, and it may be the one
\* whose statement is there that goes.
\* Residual: undoing a deletion does not bring its breakpoint back to its
\* line; the line shown at a stop is the built text's number, off when the
\* file was edited since; that the text at the start is the one built is
\* assumed, not checked.
EXTENDS Naturals, Sequences
CONSTANTS Lines, Edits, Variant   \* lines at first; edits at most

VARIABLES text, prog,   \* the statements by line; the program's, <<>> none runs
          bps,          \* {[line, on, code]}: on, the statement it was set on; code, the one it stops at (0 none)
          set, old,     \* the statements with a breakpoint; those of them that must be stopped at
          edits
vars == <<text, prog, bps, set, old, edits>>

Init == text = [i \in 1..Lines |-> i] /\ prog = <<>> /\ bps = {} /\ set = {} /\ old = {} /\ edits = 0

In(s) == \E i \in 1..Len(text) : text[i] = s
Ask(l) == IF l <= Len(prog) THEN prog[l] ELSE 0   \* the engine's answer for a line number

Toggle(l) == /\ l \in 1..Len(text)
             /\ (IF \E b \in bps : b.line = l THEN bps' = {b \in bps : b.line # l} /\ set' = set \ {text[l]} /\ old' = old \ {text[l]}
                 ELSE bps' = bps \cup {[line |-> l, on |-> text[l], code |-> IF prog = <<>> \/ (text # prog /\ Variant # "blind") THEN 0 ELSE Ask(l)]}
                      /\ set' = set \cup {text[l]} /\ old' = (IF text = prog THEN old \cup {text[l]} ELSE old))
             /\ UNCHANGED <<text, prog, edits>>
\* a new line at l, the ones from there on one further
Insert(l) == /\ edits < Edits /\ edits' = edits + 1 /\ l \in 1..Len(text) + 1
             /\ text' = SubSeq(text, 1, l - 1) \o <<Lines + edits + 1>> \o SubSeq(text, l, Len(text))
             /\ bps' = (IF Variant = "fixed" THEN bps ELSE {[b EXCEPT !.line = IF @ >= l THEN @ + 1 ELSE @] : b \in bps})
             /\ UNCHANGED <<prog, set, old>>
Delete(l) == /\ edits < Edits /\ edits' = edits + 1 /\ l \in 1..Len(text) /\ Len(text) > 1
             /\ text' = SubSeq(text, 1, l - 1) \o SubSeq(text, l + 1, Len(text))
             /\ LET n == Len(text) - 1
                    m == {[b EXCEPT !.line = IF @ > l \/ @ > n THEN @ - 1 ELSE @] : b \in {c \in bps : c.line # l \/ Variant # "drops"}}
                    gone == {b \in m : b.on = text[l]} IN
                bps' = (CASE Variant = "fixed" -> bps
                          [] Variant = "merges" -> {b \in m : b \in gone \/ \A g \in gone : g.line # b.line}
                          [] OTHER -> m)
             /\ set' = set \ {text[l]} /\ old' = old \ {text[l]} /\ UNCHANGED prog
\* an undo that puts the same line in the place of l
Replace(l) == /\ edits < Edits /\ edits' = edits + 1 /\ l \in 1..Len(text)
              /\ bps' = (IF Variant = "drops" THEN {b \in bps : b.line # l} ELSE bps)
              /\ UNCHANGED <<text, prog, set, old>>
\* built and started: each is the shown line's now, two on one line are one; ended
Start == /\ prog = <<>> /\ prog' = text /\ bps' = {[line |-> b.line, on |-> text[b.line], code |-> text[b.line]] : b \in {c \in bps : c.line <= Len(text)}}
         /\ set' = {b.on : b \in bps'} /\ old' = set' /\ UNCHANGED <<text, edits>>
End == prog # <<>> /\ prog' = <<>> /\ bps' = {[b EXCEPT !.code = 0] : b \in bps} /\ old' = {} /\ UNCHANGED <<text, set, edits>>
\* F5 or a step at a stop
Run == /\ prog # <<>> /\ bps' = (IF Variant = "askagain" THEN {[b EXCEPT !.code = Ask(b.line)] : b \in bps} ELSE bps)
       /\ UNCHANGED <<text, prog, set, old, edits>>

Next == Start \/ End \/ Run \/ \E l \in 1..Lines + Edits + 1 : Toggle(l) \/ Insert(l) \/ Delete(l) \/ Replace(l)
Spec == Init /\ [][Next]_vars

Follows == \A b \in bps : In(b.on) => b.line <= Len(text) /\ text[b.line] = b.on
Kept == \A s \in set : In(s) => \E b \in bps : b.line <= Len(text) /\ text[b.line] = s
Right == \A b \in bps : b.code # 0 => b.code = b.on
Armed == prog # <<>> => \A s \in old : \E b \in bps : b.on = s /\ b.code = s
====
