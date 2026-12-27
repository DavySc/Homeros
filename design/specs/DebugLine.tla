---- MODULE DebugLine ----
\* Where a breakpoint is while its file is edited (Davy, 2026-12-23: "as in
\* Visual Studio", it stays on its statement when lines above it change).
\* A line is modelled as the statement on it; the program is the text as it
\* was built.
\* Properties, stated before the mechanism:
\*   Follows  a breakpoint is shown on the statement it was set on
\*   Right    one the program can stop at stops at that statement, never at
\*            another one that has its line number in one of the two texts
\*   Armed    one set before the program started, or while the text is the
\*            one built, can be stopped at
\* Mechanism.  A breakpoint's line moves with the marks (core.c, adjust();
\* Neovim's mark_adjust()); one whose line is deleted goes.  Its code's
\* address is asked for once, when the program starts or when it is set, and
\* kept for the session: the debug information knows the built text's lines
\* only.  One set while the text is not the one built gets no address before
\* the next start, and must be shown so.
\* Variants that must fail: "fixed", the line number stays (debug.c before PR 310);
\* "askagain" asks for the address by the line now at every run (go() does,
\* which is right only while lines do not move); "blind" asks for a new
\* one's address in a text that is not the one built; "stays" keeps one
\* whose line is deleted, on the next line.  debug.c since PR 310 moves the
\* line, but is still "askagain" and "stays".
\* Residual: undoing a deletion does not bring its breakpoint back; the line
\* shown at a stop is the built text's number, off when the file was edited
\* since; what Visual Studio does in both is not measured here.
EXTENDS Naturals, Sequences
CONSTANTS Lines, Edits, Variant   \* lines at first; edits at most

VARIABLES text, prog,   \* the statements by line; the program's, <<>> none runs
          bps,          \* {[line, on, code]}: on, the statement it was set on; code, the one it stops at (0 none)
          old,          \* the bps there were at the start: their on
          edits
vars == <<text, prog, bps, old, edits>>

Init == text = [i \in 1..Lines |-> i] /\ prog = <<>> /\ bps = {} /\ old = {} /\ edits = 0

Ask(l) == IF l <= Len(prog) THEN prog[l] ELSE 0   \* the engine's answer for a line number

Toggle(l) == /\ l \in 1..Len(text)
             /\ (IF \E b \in bps : b.line = l THEN bps' = {b \in bps : b.line # l} /\ old' = old \ {b.on : b \in {c \in bps : c.line = l}}
                 ELSE bps' = bps \cup {[line |-> l, on |-> text[l], code |-> IF prog = <<>> \/ (text # prog /\ Variant # "blind") THEN 0 ELSE Ask(l)]}
                      /\ old' = (IF text = prog THEN old \cup {text[l]} ELSE old))
             /\ UNCHANGED <<text, prog, edits>>
\* a new line at l, the ones from there on one further
Insert(l) == /\ edits < Edits /\ edits' = edits + 1 /\ l \in 1..Len(text) + 1
             /\ text' = SubSeq(text, 1, l - 1) \o <<Lines + edits + 1>> \o SubSeq(text, l, Len(text))
             /\ bps' = (IF Variant = "fixed" THEN bps ELSE {[b EXCEPT !.line = IF @ >= l THEN @ + 1 ELSE @] : b \in bps})
             /\ UNCHANGED <<prog, old>>
Delete(l) == /\ edits < Edits /\ edits' = edits + 1 /\ l \in 1..Len(text) /\ Len(text) > 1
             /\ text' = SubSeq(text, 1, l - 1) \o SubSeq(text, l + 1, Len(text))
             /\ bps' = (IF Variant = "fixed" THEN bps
                        ELSE {[b EXCEPT !.line = IF @ > l THEN @ - 1 ELSE @] : b \in {c \in bps : c.line # l \/ Variant = "stays"}})
             /\ old' = old \ {text[l]} /\ UNCHANGED prog
\* built and started; ended
Start == /\ prog = <<>> /\ prog' = text /\ bps' = {[b EXCEPT !.code = text[b.line]] : b \in {c \in bps : c.line <= Len(text)}}
         /\ old' = {b.on : b \in bps} /\ UNCHANGED <<text, edits>>
End == prog # <<>> /\ prog' = <<>> /\ bps' = {[b EXCEPT !.code = 0] : b \in bps} /\ old' = {} /\ UNCHANGED <<text, edits>>
\* F5 or a step at a stop
Run == /\ prog # <<>> /\ bps' = (IF Variant = "askagain" THEN {[b EXCEPT !.code = Ask(b.line)] : b \in bps} ELSE bps)
       /\ UNCHANGED <<text, prog, old, edits>>

Next == Start \/ End \/ Run \/ \E l \in 1..Lines + Edits + 1 : Toggle(l) \/ Insert(l) \/ Delete(l)
Spec == Init /\ [][Next]_vars

Follows == \A b \in bps : b.line <= Len(text) /\ text[b.line] = b.on
Right == \A b \in bps : b.code # 0 => b.code = b.on
Armed == prog # <<>> => \A s \in old : \E b \in bps : b.on = s /\ b.code = s
====
