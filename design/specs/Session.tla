------------------------------ MODULE Session ------------------------------
(***************************************************************************)
(* The session through crashes and restarts (DESIGN.md "Sessions"): what   *)
(* is open, kept beside the texts themselves.  Every unsaved text has a    *)
(* journal (Journal.tla, "append"); a buffer without a name gets one too,  *)
(* under a number.  The layout (frames, splits, files, cursors) is itself  *)
(* a text with a journal, in a slot.  A lock on either goes with its       *)
(* process.  Here a text is a version number (0: nothing unsaved) and a    *)
(* layout is the set of its texts.                                         *)
(* Properties, stated before the mechanism:                                *)
(*  NoLoss    unsaved text goes only by a save or a command that drops it; *)
(*            a power loss may take it back to the last sync, a kill not   *)
(*  NoGhost   text saved or dropped does not come back, unless the power   *)
(*            failed before the disk heard of it                           *)
(*  Found     an editor that has started has opened or named every unsaved *)
(*            text nobody held then, whatever the layout says              *)
(*  Back      once restored, every file the crashed layouts had open was   *)
(*            opened again, or refused because another editor holds it     *)
(*  Kept      a crashed session's layout stays on disk until the editor    *)
(*            that restored or offered it has written its own              *)
(*  OneOwner  a text is open in at most one editor, a slot is one editor's *)
(*  NoLoop    a text that crashes whoever opens it never crashes two       *)
(*            starts in a row: the second one waits for the user           *)
(* Mechanism ("ok"): a start without a file claims the unlocked layouts    *)
(* marked auto (their editor never quit), takes the marks off, then opens  *)
(* them and every journal nobody holds; the unmarked ones wait.  With none *)
(* marked it claims them all, and the start screen offers the same (key    *)
(* s).  The first change after that writes the new layout, marked, into    *)
(* one claimed slot, and only then the others go.  A start with a file     *)
(* (git's editor, a file association) takes an empty slot and names the    *)
(* journals it found.  A clean quit takes the mark off; one started with a *)
(* file empties its slot, as does a layout with nothing in it.             *)
(* Broken variants, each must fail:                                        *)
(*  "hint"     only what the layout names is opened (Found)                *)
(*  "silent"   a start with a file does not name what it found (Found)     *)
(*  "reuse"    a new buffer takes a number nobody has locked, though a     *)
(*             crash left text there (NoLoss)                              *)
(*  "sweep"    a clean quit removes every journal nobody holds (NoLoss)    *)
(*  "leave"    a dropped buffer's journal stays (NoGhost)                  *)
(*  "first"    a start restores the first layout only (Back)               *)
(*  "anyslot"  a start with a file takes the first unlocked slot (Kept)    *)
(*  "all"      the unmarked layouts are claimed too, never shown, and go   *)
(*             with the others (Back; TLC found it in the first design)    *)
(*  "early"    the other slots go before the new layout is written (Kept)  *)
(*  "nolock"   whatever is there is taken as crashed (OneOwner)            *)
(*  "retry"    the mark stays while the texts are opened (NoLoop)          *)
(***************************************************************************)
EXTENDS Naturals, TLC
CONSTANTS Eds, Named, Scratch, Slots, MaxVer, MaxCrash, MaxStart, Variant
Same == Permutations(Eds)   \* the editors are alike
Docs == Named \cup Scratch
None == [auto |-> FALSE, docs |-> {}]   \* an empty slot

VARIABLES pc, plain, self, open, todo, offer, claimed, own, wrote,  \* per editor
          jr, jd, jl,         \* a text's journal: in the kernel, on the disk, its lock (0: none)
          lay, layd, ll,      \* a slot's layout, the same
          poison,             \* the text that crashes whoever opens it
          want, born, shown, keep, loops, ncrash, nstart   \* ghosts and bounds
ed    == <<pc, plain, self, open, todo, offer, claimed, own, wrote>>
rest  == <<poison, ncrash, nstart>>
vars  == <<ed, jr, jd, jl, lay, layd, ll, want, born, shown, keep, loops, rest>>
\* want: the unsaved text the user would call theirs; born: the journals
\* nobody held when the editor started; shown: those it opened or named;
\* keep: what crashed layouts named and nobody has restored yet

Off == [e \in Eds |-> {}]
Init == /\ pc = [e \in Eds |-> "off"] /\ plain = [e \in Eds |-> TRUE] /\ self = plain
        /\ open = Off /\ todo = Off /\ offer = Off /\ claimed = Off /\ wrote = Off
        /\ own = [e \in Eds |-> 0]
        /\ jr = [d \in Docs |-> 0] /\ jd = jr /\ jl = jr /\ want = jr
        /\ lay = [k \in Slots |-> None] /\ layd = lay /\ ll = [k \in Slots |-> 0]
        /\ poison = {} /\ born = Off /\ shown = Off /\ keep = {} /\ loops = 0 /\ ncrash = 0 /\ nstart = 0

Min(S) == CHOOSE x \in S : \A y \in S : x <= y
Free == {k \in Slots : ll[k] = 0 \/ Variant = "nolock"}
Full == {k \in Free : lay[k] # None}
Orphans == {d \in Docs : jr[d] # 0 /\ jl[d] = 0}
Seen == IF Variant = "nolock" THEN {d \in Docs : jr[d] # 0} ELSE Orphans
Real(S) == S \cap (Named \cup {d \in Scratch : jr[d] # 0})   \* a number without text is nothing
In(S) == UNION {lay[k].docs : k \in S}

Start(e) ==   \* without a file
  /\ pc[e] = "off" /\ nstart < MaxStart /\ nstart' = nstart + 1
  /\ LET auto == {k \in Full : lay[k].auto}
         from == IF auto = {} THEN Full ELSE IF Variant = "first" THEN {Min(auto)} ELSE auto
         take == IF auto = {} \/ Variant = "all" THEN Full ELSE auto
         what == Real(In(from)) \cup IF Variant = "hint" THEN {} ELSE Seen
     IN /\ Free # {}
        /\ own' = [own EXCEPT ![e] = Min(IF auto # {} THEN auto ELSE IF Full # {} THEN Full ELSE Free)]
        /\ claimed' = [claimed EXCEPT ![e] = take]
        /\ ll' = [k \in Slots |-> IF k = own'[e] \/ k \in take THEN e ELSE ll[k]]
        /\ lay' = IF Variant = "retry" THEN lay
                  ELSE [k \in Slots |-> IF k \in auto THEN [lay[k] EXCEPT !.auto = FALSE] ELSE lay[k]]
        /\ self' = [self EXCEPT ![e] = auto # {}]
        /\ IF auto # {}
             THEN pc' = [pc EXCEPT ![e] = "load"] /\ todo' = [todo EXCEPT ![e] = what] /\ UNCHANGED <<offer, shown, loops>>
             ELSE /\ loops' = 0 /\ pc' = [pc EXCEPT ![e] = "run"] /\ offer' = [offer EXCEPT ![e] = what]
                  /\ shown' = [shown EXCEPT ![e] = what] /\ UNCHANGED todo
  /\ plain' = [plain EXCEPT ![e] = TRUE] /\ born' = [born EXCEPT ![e] = Orphans]
  /\ UNCHANGED <<open, wrote, jr, jd, jl, layd, want, keep, poison, ncrash>>

StartFile(e, f) ==
  /\ pc[e] = "off" /\ nstart < MaxStart /\ nstart' = nstart + 1
  /\ LET spare == IF Variant = "anyslot" THEN Free ELSE {k \in Free : lay[k] = None}
     IN /\ spare # {} /\ own' = [own EXCEPT ![e] = Min(spare)] /\ ll' = [ll EXCEPT ![Min(spare)] = e]
  /\ pc' = [pc EXCEPT ![e] = "load"] /\ todo' = [todo EXCEPT ![e] = {f}]
  /\ born' = [born EXCEPT ![e] = Orphans]
  /\ shown' = [shown EXCEPT ![e] = IF Variant = "silent" THEN {} ELSE Seen]
  /\ plain' = [plain EXCEPT ![e] = FALSE] /\ self' = [self EXCEPT ![e] = FALSE]
  /\ UNCHANGED <<open, offer, claimed, wrote, jr, jd, jl, lay, layd, want, keep, loops, poison, ncrash>>

\* s on the start screen
Restore(e) == /\ pc[e] = "run" /\ open[e] = {} /\ offer[e] # {}
              /\ pc' = [pc EXCEPT ![e] = "load"] /\ todo' = [todo EXCEPT ![e] = Real(offer[e])]
              /\ offer' = [offer EXCEPT ![e] = {}] /\ loops' = 0
              /\ shown' = [shown EXCEPT ![e] = @ \ Real(offer[e])]
              /\ UNCHANGED <<plain, self, open, claimed, own, wrote, jr, jd, jl, lay, layd, ll, want, born, keep, rest>>

Gone(e) == \* the process ends: its memory and its locks
  /\ pc' = [pc EXCEPT ![e] = "off"] /\ open' = [open EXCEPT ![e] = {}] /\ todo' = [todo EXCEPT ![e] = {}]
  /\ offer' = [offer EXCEPT ![e] = {}] /\ claimed' = [claimed EXCEPT ![e] = {}] /\ wrote' = [wrote EXCEPT ![e] = {}]
  /\ own' = [own EXCEPT ![e] = 0] /\ born' = [born EXCEPT ![e] = {}] /\ shown' = [shown EXCEPT ![e] = {}]
  /\ jl' = [d \in Docs |-> IF jl[d] = e THEN 0 ELSE jl[d]]
  /\ ll' = [k \in Slots |-> IF ll[k] = e THEN 0 ELSE ll[k]]
  /\ plain' = [plain EXCEPT ![e] = TRUE] /\ self' = [self EXCEPT ![e] = TRUE]
Crash(e) == Gone(e) /\ keep' = keep \cup (IF lay[own[e]].auto THEN lay[own[e]].docs \cap Named ELSE {})

\* one text opened: its journal's if it has one, else its file's
Load(e, d) ==
  /\ pc[e] = "load" /\ d \in todo[e]
  /\ IF d \in poison
       THEN Crash(e) /\ loops' = loops + (IF self[e] THEN 1 ELSE 0) /\ UNCHANGED <<jr, jd, lay, layd, want>>
       ELSE /\ todo' = [todo EXCEPT ![e] = @ \ {d}] /\ shown' = [shown EXCEPT ![e] = @ \cup {d}]
            /\ IF jl[d] # 0 /\ Variant # "nolock" THEN UNCHANGED <<open, jl>>   \* E303: another editor has it
               ELSE open' = [open EXCEPT ![e] = @ \cup {d}] /\ jl' = [jl EXCEPT ![d] = e]
            /\ UNCHANGED <<pc, plain, self, offer, claimed, own, wrote, jr, jd, lay, layd, ll, want, born, keep, loops>>
  /\ UNCHANGED rest
Loaded(e) == /\ pc[e] = "load" /\ todo[e] = {} /\ pc' = [pc EXCEPT ![e] = "run"] /\ loops' = 0
             /\ UNCHANGED <<plain, self, open, todo, offer, claimed, own, wrote, jr, jd, jl, lay, layd, ll, want, born, shown, keep, rest>>

\* :e of a file, or a new buffer under a number nobody has
Open(e, d) == /\ pc[e] = "run" /\ d \notin open[e] \cup poison
              /\ jl[d] = 0 \/ Variant = "nolock"
              /\ d \in Scratch => (jr[d] = 0 \/ Variant = "reuse")
              /\ open' = [open EXCEPT ![e] = @ \cup {d}] /\ jl' = [jl EXCEPT ![d] = e]
              /\ jr' = IF d \in Scratch THEN [jr EXCEPT ![d] = 0] ELSE jr   \* it starts empty
              /\ UNCHANGED <<pc, plain, self, todo, offer, claimed, own, wrote, jd, lay, layd, ll, want, born, shown, keep, loops, rest>>
Edit(e, d) == /\ pc[e] = "run" /\ d \in open[e] /\ jr[d] < MaxVer
              /\ jr' = [jr EXCEPT ![d] = @ + 1] /\ want' = [want EXCEPT ![d] = jr[d] + 1]
              /\ UNCHANGED <<ed, jd, jl, lay, layd, ll, born, shown, keep, loops, rest>>
Save(e, d) == /\ pc[e] = "run" /\ d \in open[e] \cap Named /\ jr[d] # 0
              /\ jr' = [jr EXCEPT ![d] = 0] /\ want' = [want EXCEPT ![d] = 0]
              /\ UNCHANGED <<ed, jd, jl, lay, layd, ll, born, shown, keep, loops, rest>>
\* closed; with !, what is unsaved goes too
Drop(e, d) == /\ pc[e] = "run" /\ d \in open[e]
              /\ jr' = (IF Variant = "leave" THEN jr ELSE [jr EXCEPT ![d] = 0]) /\ want' = [want EXCEPT ![d] = 0]
              /\ open' = [open EXCEPT ![e] = @ \ {d}] /\ jl' = [jl EXCEPT ![d] = 0]
              /\ UNCHANGED <<pc, plain, self, todo, offer, claimed, own, wrote, jd, lay, layd, ll, born, shown, keep, loops, rest>>

\* within a second of a change: the layout, then the other claimed slots go
Others(e) == claimed[e] \ {own[e]}
Write(e) == /\ pc[e] = "run" /\ open[e] # wrote[e]
            /\ lay' = [lay EXCEPT ![own[e]] = IF open[e] = {} THEN None ELSE [auto |-> TRUE, docs |-> open[e]]]
            /\ keep' = IF plain[e] /\ wrote[e] = {} THEN keep \ In(claimed[e]) ELSE keep
            /\ wrote' = [wrote EXCEPT ![e] = open[e]]
            /\ UNCHANGED <<pc, plain, self, open, todo, offer, claimed, own, jr, jd, jl, layd, ll, want, born, shown, loops, rest>>
Remove(e) == /\ pc[e] = "run" /\ Others(e) # {} /\ (wrote[e] # {} \/ (Variant = "early" /\ open[e] # {}))
             /\ lay' = [k \in Slots |-> IF k \in Others(e) THEN None ELSE lay[k]]
             /\ ll' = [k \in Slots |-> IF k \in Others(e) THEN 0 ELSE ll[k]]
             /\ claimed' = [claimed EXCEPT ![e] = @ \cap {own[e]}]
             /\ UNCHANGED <<pc, plain, self, open, todo, offer, own, wrote, jr, jd, jl, layd, want, born, shown, keep, loops, rest>>

\* the last layout is written first; with unsaved text it is E37 or E162
Quit(e) == /\ pc[e] = "run" /\ open[e] = wrote[e] /\ \A d \in open[e] : jr[d] = 0
           /\ Gone(e)
           /\ lay' = IF ~plain[e] THEN [lay EXCEPT ![own[e]] = None]
                     ELSE IF open[e] = {} THEN lay
                     ELSE [lay EXCEPT ![own[e]] = [auto |-> FALSE, docs |-> open[e] \cap Named]]
           /\ jr' = IF Variant = "sweep" THEN [d \in Docs |-> IF jl[d] \in {0, e} THEN 0 ELSE jr[d]] ELSE jr
           /\ UNCHANGED <<jd, layd, want, keep, loops, rest>>

Kill(e) == /\ pc[e] # "off" /\ ncrash < MaxCrash /\ ncrash' = ncrash + 1 /\ Crash(e)
           /\ UNCHANGED <<jr, jd, lay, layd, want, loops, poison, nstart>>
Turn(d) == poison = {} /\ poison' = {d} /\ UNCHANGED <<ed, jr, jd, jl, lay, layd, ll, want, born, shown, keep, loops, ncrash, nstart>>
\* the journals are synced within a second (JournalSync.tla); the layout is
\* not waited for: the kernel writes it when it likes
Sync == jd' = jr /\ jd # jr /\ UNCHANGED <<ed, jr, jl, lay, layd, ll, want, born, shown, keep, loops, rest>>
Flush(k) == /\ layd[k] # lay[k] /\ layd' = [layd EXCEPT ![k] = lay[k]]
            /\ UNCHANGED <<ed, jr, jd, jl, lay, ll, want, born, shown, keep, loops, rest>>
Power == /\ ncrash < MaxCrash /\ ncrash' = ncrash + 1 /\ \E e \in Eds : pc[e] # "off"
         /\ pc' = [e \in Eds |-> "off"] /\ plain' = [e \in Eds |-> TRUE] /\ self' = plain'
         /\ open' = Off /\ todo' = Off /\ offer' = Off /\ claimed' = Off /\ wrote' = Off /\ born' = Off /\ shown' = Off
         /\ own' = [e \in Eds |-> 0] /\ jl' = [d \in Docs |-> 0] /\ ll' = [k \in Slots |-> 0]
         /\ jr' = jd /\ lay' = layd /\ want' = jd /\ loops' = 0
         /\ keep' = UNION {layd[k].docs \cap Named : k \in {x \in Slots : layd[x].auto}}
         /\ UNCHANGED <<jd, layd, poison, nstart>>

Next == \/ Sync \/ Power \/ (\E k \in Slots : Flush(k)) \/ (\E d \in Named : Turn(d))
        \/ \E e \in Eds : \/ Start(e) \/ Restore(e) \/ Loaded(e) \/ Write(e) \/ Remove(e) \/ Quit(e) \/ Kill(e)
                          \/ \E f \in Named : StartFile(e, f)
                          \/ \E d \in Docs : Load(e, d) \/ Open(e, d) \/ Edit(e, d) \/ Save(e, d) \/ Drop(e, d)
Spec == Init /\ [][Next]_vars

NoLoss   == \A d \in Docs : want[d] # 0 => jr[d] = want[d]
NoGhost  == \A d \in Docs : want[d] = 0 => jr[d] = 0
Found    == \A e \in Eds : pc[e] = "run" => born[e] \subseteq shown[e]
Kept     == keep \subseteq In(Slots)
OneOwner == \A a, b \in Eds : a # b => open[a] \cap open[b] = {} /\ (own[a] = own[b] => own[a] = 0)
NoLoop   == loops <= 1
Back     == [][\A e \in Eds : pc[e] = "load" /\ pc'[e] = "run" /\ plain[e] =>
                 keep \cap In(claimed[e]) \subseteq shown[e]]_vars
=============================================================================
