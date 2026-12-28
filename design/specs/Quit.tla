---- MODULE Quit ----
\* Unsaved text when Homeros is told to quit (:q, :q!, the last window
\* closed) with several files open, one window left.
\* Properties, stated before the mechanism:
\*   Dropped  unsaved text goes only by a command given while its file is
\*            the current one, so the user sees what goes (Davy, 2026-12-23:
\*            :q! drops only this file)
\*   Kept     a file with unsaved text has its journal; the journal goes
\*            only with the text or at a save
\*   Told     Homeros is gone only when no unsaved text was left but the
\*            current file's, dropped by !
\*   Leaves   :q! given again and again ends in quitting
\* Mechanism, Neovim's check_changed_any() (run once each on 0.12.7, three
\* files): :q! drops the current file's changes; if another file has unsaved
\* text, E162 names it, it becomes the current one and the editor stays; else
\* it quits.  :q refuses (E37, E162) and drops nothing.
\* Variants that must fail: "all" quits at once, every file's text and
\* journal gone (quit_check() before PR 346); "stay" names the file but does
\* not go to it, so the next :q! has nothing to drop; "journals" drops one
\* file's text and every journal.
\* Residual: a window closed by the compositor, and a lost display, are not
\* here; the second must leave every journal.
EXTENDS Naturals, FiniteSets
CONSTANTS Files, Edits, Variant
VARIABLES cur, mod, jrn, gone, edits, bad
vars == <<cur, mod, jrn, gone, edits, bad>>

Init == cur \in Files /\ mod = {} /\ jrn = {} /\ gone = FALSE /\ edits = 0 /\ bad = FALSE

Edit == ~gone /\ edits < Edits /\ edits' = edits + 1 /\ mod' = mod \cup {cur} /\ jrn' = jrn \cup {cur} /\ UNCHANGED <<cur, gone, bad>>
Go(f) == ~gone /\ f # cur /\ edits < Edits /\ edits' = edits + 1 /\ cur' = f /\ UNCHANGED <<mod, jrn, gone, bad>>
Save == ~gone /\ cur \in mod /\ mod' = mod \ {cur} /\ jrn' = jrn \ {cur} /\ UNCHANGED <<cur, gone, edits, bad>>
Quit == ~gone /\ mod = {} /\ gone' = TRUE /\ UNCHANGED <<cur, mod, jrn, edits, bad>>   \* :q, else refused
Force == /\ ~gone /\ UNCHANGED edits
         /\ IF Variant = "all"
            THEN gone' = TRUE /\ mod' = {} /\ jrn' = {} /\ bad' = (bad \/ mod \ {cur} # {}) /\ UNCHANGED cur
            ELSE LET left == mod \ {cur} IN
                 /\ mod' = left /\ jrn' = (IF Variant = "journals" THEN {} ELSE jrn \ {cur}) /\ UNCHANGED bad
                 /\ IF left = {} THEN gone' = TRUE /\ UNCHANGED cur
                    ELSE gone' = FALSE /\ (IF Variant = "stay" THEN UNCHANGED cur ELSE cur' \in left)

Next == Edit \/ Save \/ Quit \/ Force \/ \E f \in Files : Go(f)
Spec == Init /\ [][Next]_vars /\ WF_vars(Force)

Dropped == ~bad
Kept == jrn = mod
Told == gone => mod = {}
Leaves == <>gone
====
