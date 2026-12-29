------------------------------ MODULE Session ------------------------------
(***************************************************************************)
(* The session through crashes and restarts (DESIGN.md "Sessions"): what   *)
(* is open, kept beside the texts themselves.  Every unsaved text has a    *)
(* journal (Journal.tla, "append"); a buffer without a name gets one too,  *)
(* under a number.  The layout (frames, splits, files, cursors) is itself  *)
(* a text with a journal, in a slot.  A lock on either goes with its       *)
(* process.  Here a text is a version number (0: nothing unsaved) and a    *)
(* layout is the set of its texts.  Every change is taken to reach the     *)
(* journal; when it cannot, Journal.tla's Warned speaks.                   *)
(* Properties, stated before the mechanism:                                *)
(*  NoLoss    unsaved text goes only by a save or a command that drops it; *)
(*            a power loss may take it back to the last sync, a kill not   *)
(*  NoGhost   text saved or dropped does not come back, unless the power   *)
(*            failed before the disk heard of it                           *)
(*  Found     an editor that has started has opened or named every unsaved *)
(*            text nobody held when it looked, whatever the layout says    *)
(*  Unasked   a start without a file opens a session by itself exactly     *)
(*            when it holds the layout of an editor that died, every such  *)
(*            layout nobody else holds; and each is opened unasked once,   *)
(*            so a text that crashes its reader cannot go on for ever.     *)
(*            After a clean quit, or a second crash, it waits (Davy        *)
(*            2026-12-24)                                                  *)
(*  Back      once restored, every file the claimed layouts of dead        *)
(*            editors had open was opened again, or refused because        *)
(*            another editor holds it                                      *)
(*  Kept      an editor's layout is on disk while it runs, and a dead      *)
(*            one's stays until the editor that restored or offered it     *)
(*            has written its own                                          *)
(*  Guest     an editor started with a file leaves no session at its quit  *)
(*  OneOwner  a text is open in at most one editor, a slot is one editor's *)
(* Mechanism ("ok"): a start without a file goes through the slots, one at *)
(* a time, and claims each layout it can lock.  If one is marked auto (its *)
(* editor never quit), it lets the unmarked ones go, takes the marks off,  *)
(* one at a time, and only then opens the layouts and every journal nobody *)
(* holds.  With none marked, the start screen offers them (key s).  The    *)
(* first change after that writes the new layout, marked, into one claimed *)
(* slot, and only then the others go.  A start with a file (git's editor,  *)
(* a file association) takes an empty slot and names the journals it       *)
(* found.  A clean quit takes the mark off; one started with a file        *)
(* empties its slot, as does a layout with nothing in it.                  *)
(* To look and to lock is one step here.  In the code a look locks only to *)
(* see that nobody holds the journal and reads after it let go, and an open *)
(* waits for such a lock, so no look refuses an editor its text (review of *)
(* PR 352, tests/test_file_journal.c).                                     *)
(* Broken variants, each must fail:                                        *)
(*  "hint"     only what the layout names is opened (Found)                *)
(*  "silent"   a start with a file does not name what it found (Found)     *)
(*  "reuse"    a new buffer takes a number nobody has locked, though a     *)
(*             crash left text there (NoLoss)                              *)
(*  "sweep"    a clean quit removes every journal nobody holds (NoLoss)    *)
(*  "leave"    a dropped buffer's journal stays (NoGhost)                  *)
(*  "first"    a start restores the first layout only (Back)               *)
(*  "all"      the unmarked layouts stay claimed beside a marked one,      *)
(*             never shown, and go with the others (Back; TLC found it in  *)
(*             the first design)                                           *)
(*  "anyslot"  a layout is written into the first unlocked slot (Kept)     *)
(*  "early"    the other slots go before the new layout is written (Kept)  *)
(*  "nolock"   whatever is there is taken as a dead editor's (OneOwner)    *)
(*  "nolockclaim" a start locks its own slot only (Kept)                   *)
(*  "retry"    the marks stay while the texts are opened (Unasked)         *)
(*  "quitmark" a clean quit leaves the mark (Unasked)                      *)
(*  "nevermark" no layout is ever marked (Unasked)                         *)
(*  "filekeeps" an editor started with a file leaves its layout (Guest)    *)
(***************************************************************************)
EXTENDS Naturals, TLC
CONSTANTS Eds, Named, Scratch, Slots, MaxVer, MaxCrash, MaxStart, Variant
Same == Permutations(Eds)   \* the editors are alike
Docs == Named \cup Scratch
None == [auto |-> FALSE, docs |-> {}]   \* an empty slot
Last == CHOOSE k \in Slots : \A j \in Slots : j <= k   \* the slots are 1..Last

VARIABLES pc, plain, at, open, todo, offer, claimed, own, wrote,  \* per editor
          jr, jd, jl,         \* a text's journal: in the kernel, on the disk, its lock (0: none)
          lay, layd, ll,      \* a slot's layout, the same
          want, born, shown, keep, died, saw, ncrash, nstart   \* ghosts and bounds
ed    == <<pc, plain, at, open, todo, offer, claimed, own, wrote>>
rest  == <<ncrash, nstart>>
vars  == <<ed, jr, jd, jl, lay, layd, ll, want, born, shown, keep, died, saw, rest>>
\* want: the unsaved text the user would call theirs; born: the journals
\* nobody held when the editor looked; shown: those it opened or named;
\* keep: per slot, the files of a dead editor's layout nobody has restored;
\* died: the slots of dead editors not opened unasked yet; saw: those
\* nobody held when the editor started

Off == [e \in Eds |-> {}]
Zero == [e \in Eds |-> 0]
Init == /\ pc = [e \in Eds |-> "off"] /\ plain = [e \in Eds |-> TRUE] /\ at = Zero
        /\ open = Off /\ todo = Off /\ offer = Off /\ claimed = Off /\ wrote = Off /\ own = Zero
        /\ jr = [d \in Docs |-> 0] /\ jd = jr /\ jl = jr /\ want = jr
        /\ lay = [k \in Slots |-> None] /\ layd = lay /\ ll = [k \in Slots |-> 0]
        /\ born = Off /\ shown = Off /\ saw = Off /\ died = {} /\ keep = [k \in Slots |-> {}]
        /\ ncrash = 0 /\ nstart = 0

Min(S) == CHOOSE x \in S : \A y \in S : x <= y
Free(k) == ll[k] = 0 \/ Variant = "nolock"
Orphans == {d \in Docs : jr[d] # 0 /\ jl[d] = 0}
Seen == IF Variant = "nolock" THEN {d \in Docs : jr[d] # 0} ELSE Orphans
Real(S) == S \cap (Named \cup {d \in Scratch : jr[d] # 0})   \* a number without text is nothing
In(S) == UNION {lay[k].docs : k \in S}
What(S) == Real(S) \cup IF Variant = "hint" THEN {} ELSE Seen
Marked(e) == {k \in claimed[e] : lay[k].auto}

Start(e) ==   \* without a file
  /\ pc[e] = "off" /\ nstart < MaxStart /\ nstart' = nstart + 1
  /\ pc' = [pc EXCEPT ![e] = "claim"] /\ saw' = [saw EXCEPT ![e] = {k \in died : ll[k] = 0}]
  /\ UNCHANGED <<plain, at, open, todo, offer, claimed, own, wrote, jr, jd, jl, lay, layd, ll, want, born, shown, keep, died, ncrash>>
Claim(e) ==   \* the next slot: locked, then read
  /\ pc[e] = "claim" /\ at[e] < Last /\ at' = [at EXCEPT ![e] = @ + 1]
  /\ LET k == at[e] + 1
         mine == Free(k) /\ lay[k] # None
     IN /\ claimed' = IF mine THEN [claimed EXCEPT ![e] = @ \cup {k}] ELSE claimed
        /\ ll' = IF mine /\ Variant # "nolockclaim" THEN [ll EXCEPT ![k] = e] ELSE ll
  /\ UNCHANGED <<pc, plain, open, todo, offer, own, wrote, jr, jd, jl, lay, layd, want, born, shown, keep, died, saw, rest>>
Choose(e) ==  \* open by itself, or offer
  /\ pc[e] = "claim" /\ at[e] = Last /\ at' = [at EXCEPT ![e] = 0] /\ saw' = [saw EXCEPT ![e] = {}]
  /\ LET auto == Marked(e)
         take == IF auto = {} \/ Variant = "all" THEN claimed[e] ELSE auto
     IN /\ claimed' = [claimed EXCEPT ![e] = take]
        /\ ll' = [k \in Slots |-> IF k \in claimed[e] \ take /\ ll[k] = e THEN 0 ELSE ll[k]]
        /\ IF auto # {}
             THEN /\ pc' = [pc EXCEPT ![e] = "mark"] /\ UNCHANGED <<offer, shown, born>>
                  /\ todo' = [todo EXCEPT ![e] = In(IF Variant = "first" THEN {Min(auto)} ELSE auto)]
             ELSE /\ pc' = [pc EXCEPT ![e] = "run"] /\ offer' = [offer EXCEPT ![e] = What(In(take))]
                  /\ shown' = [shown EXCEPT ![e] = What(In(take))] /\ born' = [born EXCEPT ![e] = Orphans]
                  /\ UNCHANGED todo
  /\ UNCHANGED <<plain, open, own, wrote, jr, jd, jl, lay, layd, want, keep, died, rest>>
Unmark(e) ==  \* one mark at a time, then what to open
  /\ pc[e] = "mark"
  /\ LET left == claimed[e] \cap (died \cup Marked(e)) IN
     IF left # {} /\ ~(Variant = "retry" /\ left \cap died = {})
       THEN /\ died' = died \ {Min(left)}
            /\ lay' = IF Variant = "retry" THEN lay ELSE [lay EXCEPT ![Min(left)].auto = FALSE]
            /\ UNCHANGED <<pc, todo, born>>
       ELSE /\ pc' = [pc EXCEPT ![e] = "load"] /\ born' = [born EXCEPT ![e] = Orphans]
            /\ todo' = [todo EXCEPT ![e] = What(@)]
            /\ UNCHANGED <<died, lay>>
  /\ UNCHANGED <<plain, at, open, offer, claimed, own, wrote, jr, jd, jl, layd, ll, want, shown, keep, saw, rest>>

StartFile(e, f) ==
  /\ pc[e] = "off" /\ nstart < MaxStart /\ nstart' = nstart + 1
  /\ pc' = [pc EXCEPT ![e] = "load"] /\ todo' = [todo EXCEPT ![e] = {f}]
  /\ born' = [born EXCEPT ![e] = Orphans]
  /\ shown' = [shown EXCEPT ![e] = IF Variant = "silent" THEN {} ELSE Seen]
  /\ plain' = [plain EXCEPT ![e] = FALSE]
  /\ UNCHANGED <<at, open, offer, claimed, own, wrote, jr, jd, jl, lay, layd, ll, want, keep, died, saw, ncrash>>

\* s on the start screen
Restore(e) == /\ pc[e] = "run" /\ open[e] = {} /\ offer[e] # {}
              /\ pc' = [pc EXCEPT ![e] = "load"] /\ todo' = [todo EXCEPT ![e] = Real(offer[e])]
              /\ offer' = [offer EXCEPT ![e] = {}]
              /\ shown' = [shown EXCEPT ![e] = @ \ Real(offer[e])]
              /\ UNCHANGED <<plain, at, open, claimed, own, wrote, jr, jd, jl, lay, layd, ll, want, born, keep, died, saw, rest>>

Gone(e) == \* the process ends: its memory and its locks
  /\ pc' = [pc EXCEPT ![e] = "off"] /\ open' = [open EXCEPT ![e] = {}] /\ todo' = [todo EXCEPT ![e] = {}]
  /\ offer' = [offer EXCEPT ![e] = {}] /\ claimed' = [claimed EXCEPT ![e] = {}] /\ wrote' = [wrote EXCEPT ![e] = {}]
  /\ own' = [own EXCEPT ![e] = 0] /\ at' = [at EXCEPT ![e] = 0]
  /\ born' = [born EXCEPT ![e] = {}] /\ shown' = [shown EXCEPT ![e] = {}]
  /\ saw' = [x \in Eds |-> IF x = e THEN {} ELSE saw[x] \ claimed[e]]
  /\ jl' = [d \in Docs |-> IF jl[d] = e THEN 0 ELSE jl[d]]
  /\ ll' = [k \in Slots |-> IF ll[k] = e THEN 0 ELSE ll[k]]
  /\ plain' = [plain EXCEPT ![e] = TRUE]

\* one text opened: its journal's if it has one, else its file's
Load(e, d) ==
  /\ pc[e] = "load" /\ d \in todo[e]
  /\ todo' = [todo EXCEPT ![e] = @ \ {d}] /\ shown' = [shown EXCEPT ![e] = @ \cup {d}]
  /\ IF jl[d] # 0 /\ Variant # "nolock" THEN UNCHANGED <<open, jl>>   \* E303: another editor has it
     ELSE open' = [open EXCEPT ![e] = @ \cup {d}] /\ jl' = [jl EXCEPT ![d] = e]
  /\ UNCHANGED <<pc, plain, at, offer, claimed, own, wrote, jr, jd, lay, layd, ll, want, born, keep, died, saw, rest>>
Loaded(e) == /\ pc[e] = "load" /\ todo[e] = {} /\ pc' = [pc EXCEPT ![e] = "run"]
             /\ UNCHANGED <<plain, at, open, todo, offer, claimed, own, wrote, jr, jd, jl, lay, layd, ll, want, born, shown, keep, died, saw, rest>>

\* :e of a file, or a new buffer under a number nobody has
Open(e, d) == /\ pc[e] = "run" /\ d \notin open[e]
              /\ jl[d] = 0 \/ Variant = "nolock"
              /\ d \in Scratch => (jr[d] = 0 \/ Variant = "reuse")
              /\ open' = [open EXCEPT ![e] = @ \cup {d}] /\ jl' = [jl EXCEPT ![d] = e]
              /\ jr' = IF d \in Scratch THEN [jr EXCEPT ![d] = 0] ELSE jr   \* it starts empty
              /\ UNCHANGED <<pc, plain, at, todo, offer, claimed, own, wrote, jd, lay, layd, ll, want, born, shown, keep, died, saw, rest>>
Edit(e, d) == /\ pc[e] = "run" /\ d \in open[e] /\ jr[d] < MaxVer
              /\ jr' = [jr EXCEPT ![d] = @ + 1] /\ want' = [want EXCEPT ![d] = jr[d] + 1]
              /\ UNCHANGED <<ed, jd, jl, lay, layd, ll, born, shown, keep, died, saw, rest>>
Save(e, d) == /\ pc[e] = "run" /\ d \in open[e] \cap Named /\ jr[d] # 0
              /\ jr' = [jr EXCEPT ![d] = 0] /\ want' = [want EXCEPT ![d] = 0]
              /\ UNCHANGED <<ed, jd, jl, lay, layd, ll, born, shown, keep, died, saw, rest>>
\* closed; with !, what is unsaved goes too
Drop(e, d) == /\ pc[e] = "run" /\ d \in open[e]
              /\ jr' = (IF Variant = "leave" THEN jr ELSE [jr EXCEPT ![d] = 0]) /\ want' = [want EXCEPT ![d] = 0]
              /\ open' = [open EXCEPT ![e] = @ \ {d}] /\ jl' = [jl EXCEPT ![d] = 0]
              /\ UNCHANGED <<pc, plain, at, todo, offer, claimed, own, wrote, jd, lay, layd, ll, born, shown, keep, died, saw, rest>>

\* within a second of a change: the layout, the first time into an empty slot
\* (one with nothing in it gives its slot back), then the claimed slots go
Write(e) == /\ pc[e] = "run" /\ open[e] # wrote[e]
            /\ LET free == {k \in Slots : Free(k) /\ (lay[k] = None \/ Variant = "anyslot")}
                   k == IF own[e] # 0 THEN own[e] ELSE Min(free)
                   gone == open[e] = {}
               IN /\ own[e] # 0 \/ free # {}
                  /\ lay' = [lay EXCEPT ![k] = IF gone THEN None ELSE [auto |-> Variant # "nevermark", docs |-> open[e]]]
                  /\ own' = [own EXCEPT ![e] = IF gone THEN 0 ELSE k]
                  /\ ll' = [ll EXCEPT ![k] = IF gone THEN 0 ELSE e]
            /\ keep' = [k \in Slots |-> IF k \in claimed[e] THEN {} ELSE keep[k]]
            /\ wrote' = [wrote EXCEPT ![e] = open[e]]
            /\ UNCHANGED <<pc, plain, at, open, todo, offer, claimed, jr, jd, jl, layd, want, born, shown, died, saw, rest>>
Remove(e) == /\ pc[e] = "run" /\ claimed[e] # {} /\ (wrote[e] # {} \/ (Variant = "early" /\ open[e] # {}))
             /\ lay' = [k \in Slots |-> IF k \in claimed[e] THEN None ELSE lay[k]]
             /\ ll' = [k \in Slots |-> IF k \in claimed[e] /\ ll[k] = e THEN 0 ELSE ll[k]]
             /\ claimed' = [claimed EXCEPT ![e] = {}] /\ saw' = [x \in Eds |-> saw[x] \ claimed[e]]   \* the next layout there is another's
             /\ UNCHANGED <<pc, plain, at, open, todo, offer, own, wrote, jr, jd, jl, layd, want, born, shown, keep, died, rest>>

\* the last layout is written first; with unsaved text it is E37 or E162
Quit(e) == /\ pc[e] = "run" /\ open[e] = wrote[e] /\ \A d \in open[e] : jr[d] = 0
           /\ Gone(e)
           /\ lay' = IF own[e] = 0 THEN lay
                     ELSE IF ~plain[e] /\ Variant # "filekeeps" THEN [lay EXCEPT ![own[e]] = None]
                     ELSE [lay EXCEPT ![own[e]] = [auto |-> Variant = "quitmark", docs |-> open[e] \cap Named]]
           /\ jr' = IF Variant = "sweep" THEN [d \in Docs |-> IF jl[d] \in {0, e} THEN 0 ELSE jr[d]] ELSE jr
           /\ UNCHANGED <<jd, layd, want, keep, died, rest>>

\* a crash, and every end that is not :q or the window's close button:
\* SIGTERM, a hang-up, a lost display, Windows ending the session
Kill(e) == /\ pc[e] # "off" /\ ncrash < MaxCrash /\ ncrash' = ncrash + 1 /\ Gone(e)
           /\ IF wrote[e] = {} THEN UNCHANGED <<keep, died>>
              ELSE keep' = [keep EXCEPT ![own[e]] = wrote[e] \cap Named] /\ died' = died \cup {own[e]}
           /\ UNCHANGED <<jr, jd, lay, layd, want, nstart>>
\* the journals are synced within a second (JournalSync.tla); the layout is
\* not waited for: the kernel writes it when it likes
Sync == jd' = jr /\ jd # jr /\ UNCHANGED <<ed, jr, jl, lay, layd, ll, want, born, shown, keep, died, saw, rest>>
Flush(k) == /\ layd[k] # lay[k] /\ layd' = [layd EXCEPT ![k] = lay[k]]
            /\ UNCHANGED <<ed, jr, jd, jl, lay, ll, want, born, shown, keep, died, saw, rest>>
Power == /\ ncrash < MaxCrash /\ ncrash' = ncrash + 1 /\ \E e \in Eds : pc[e] # "off"
         /\ pc' = [e \in Eds |-> "off"] /\ plain' = [e \in Eds |-> TRUE] /\ at' = Zero
         /\ open' = Off /\ todo' = Off /\ offer' = Off /\ claimed' = Off /\ wrote' = Off /\ born' = Off /\ shown' = Off /\ saw' = Off
         /\ own' = Zero /\ jl' = [d \in Docs |-> 0] /\ ll' = [k \in Slots |-> 0]
         /\ jr' = jd /\ lay' = layd /\ want' = jd
         \* what the disk says is all that is left to judge by
         /\ died' = {k \in Slots : layd[k].auto}
         /\ keep' = [k \in Slots |-> IF layd[k].auto THEN layd[k].docs \cap Named ELSE IF layd[k] = lay[k] THEN keep[k] ELSE {}]
         /\ UNCHANGED <<jd, layd, nstart>>

Next == \/ Sync \/ Power \/ (\E k \in Slots : Flush(k))
        \/ \E e \in Eds : \/ Start(e) \/ Claim(e) \/ Choose(e) \/ Unmark(e) \/ Restore(e) \/ Loaded(e)
                          \/ Write(e) \/ Remove(e) \/ Quit(e) \/ Kill(e)
                          \/ \E f \in Named : StartFile(e, f)
                          \/ \E d \in Docs : Load(e, d) \/ Open(e, d) \/ Edit(e, d) \/ Save(e, d) \/ Drop(e, d)
Spec == Init /\ [][Next]_vars

NoLoss   == \A d \in Docs : want[d] # 0 => jr[d] = want[d]
NoGhost  == \A d \in Docs : want[d] = 0 => jr[d] = 0
Found    == \A e \in Eds : pc[e] = "run" => born[e] \subseteq shown[e]
Kept     == /\ \A k \in Slots : keep[k] \subseteq lay[k].docs
            /\ \A e \in Eds : wrote[e] # {} => lay[own[e]].docs = wrote[e]
OneOwner == \A a, b \in Eds : a # b => open[a] \cap open[b] = {} /\ (own[a] = own[b] => own[a] = 0)
Unasked  == [][\A e \in Eds : Choose(e) =>
                 /\ pc'[e] = "mark" <=> claimed[e] \cap died # {}
                 /\ \A k \in saw[e] \cap died : k \in claimed'[e] \/ ll'[k] \notin {0, e}]_vars
Back     == [][\A e \in Eds : pc[e] = "load" /\ pc'[e] = "run" /\ plain[e] =>
                 \A k \in claimed[e] : keep[k] \subseteq shown[e]]_vars
Guest    == [][\A e \in Eds : pc[e] = "run" /\ pc'[e] = "off" /\ ncrash' = ncrash /\ ~plain[e] /\ own[e] # 0 =>
                 lay'[own[e]] = None]_vars
=============================================================================
