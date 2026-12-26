---- MODULE SaveAll ----
\* :wa saves every file with unsaved text (Davy, 2026-12-23: a rename
\* leaves its files unsaved, :wa saves them all).  How one file is saved is
\* Save.tla's; here a save works or fails (no name, read only, changed on
\* disk by another program, disk full).
\* Properties, stated before the mechanism:
\*   Tried    every file with unsaved text is saved, or its save failed
\*   Honest   a file whose save failed still counts as unsaved and keeps
\*            its journal
\*   Told     the user is told of every file that failed, by name, and of
\*            every one that was saved but replaced another program's
\*            version, kept beside it (SAVE_KEPT: where that is)
\* Mechanism, Neovim's do_wqall() (run once on 0.12.7: a failure in the
\* second and third of four files, the first and fourth saved, both told):
\* the files in turn; a failure is reported and the next file follows.
\* Variants that must fail: "stopfirst" stops at the first failure; "clean"
\* counts a failed one as saved; "last" shows only the last such word, as a
\* message line that each one overwrites does; "first" shows the first
\* failure alone (core_write_all, 23ac3cae).
EXTENDS Naturals, FiniteSets
CONSTANTS Files, Variant   \* 1..Files
VARIABLES mod, jrn, at, failed, kept, told
vars == <<mod, jrn, at, failed, kept, told>>
F == 1..Files
Init == mod \in SUBSET F /\ jrn = mod /\ at = 1 /\ failed = {} /\ kept = {} /\ told = {}
Say(fail) == told' = CASE Variant = "last" -> {at}
                       [] Variant = "first" -> (IF fail /\ told = {} THEN {at} ELSE told)
                       [] OTHER -> told \cup {at}
Next == /\ at <= Files
        /\ IF at \notin mod THEN at' = at + 1 /\ UNCHANGED <<mod, jrn, failed, kept, told>>
           ELSE \/ mod' = mod \ {at} /\ jrn' = jrn \ {at} /\ at' = at + 1 /\ UNCHANGED failed
                   /\ (UNCHANGED <<kept, told>> \/ (kept' = kept \cup {at} /\ Say(FALSE)))
                \/ /\ failed' = failed \cup {at} /\ Say(TRUE) /\ UNCHANGED kept
                   /\ (IF Variant = "clean" THEN mod' = mod \ {at} /\ jrn' = jrn \ {at} ELSE UNCHANGED <<mod, jrn>>)
                   /\ at' = (IF Variant = "stopfirst" THEN Files + 1 ELSE at + 1)
Spec == Init /\ [][Next]_vars /\ WF_vars(Next)
Tried == at > Files => mod \subseteq failed
Honest == failed \subseteq mod /\ jrn = mod
Told == told = failed \cup kept
Ends == <>(at > Files)
====
