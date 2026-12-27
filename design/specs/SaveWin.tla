------------------------------ MODULE SaveWin ------------------------------
(***************************************************************************)
(* The short gap in a save on Windows (src/file/win.c).  Linux swaps the  *)
(* two files and looks at what came out (Save.tla "ok"); Windows          *)
(* has no such call, and ReplaceFileW is not used (DESIGN.md: it can fail *)
(* with the original gone).  So a program that writes the file between    *)
(* our look at it and our rename is overwritten.  This says how small     *)
(* that gap is and what would make it smaller.  Outside programs write in *)
(* two ways: over the same file, or by renaming a new one over it.        *)
(*                                                                         *)
(* Properties, stated before the mechanism:                               *)
(*  OnlyGap    an outside version is lost only if it was written between  *)
(*             the save's last look at the file and its rename, with no   *)
(*             other step of the save in between; never one written while  *)
(*             the new text goes to the temporary file                     *)
(*  WholeName  the name always holds a whole file, also after a crash      *)
(*  NoneInPlace, NoLossAtAll  (stronger, both expected to FAIL for "ok")  *)
(*             none written over the same file is lost; none at all is     *)
(*                                                                         *)
(* Mechanism (Variant = "ok"): write and flush the temporary file, look   *)
(* at the file, rename at once; if it changed since it was read, refuse.  *)
(* Others:                                                                  *)
(*  "early"  look first, then write the temporary file (fails OnlyGap)    *)
(*  "link"   give the file a second name before the look, compare again   *)
(*           after the rename and keep that name if it changed: passes    *)
(*           NoneInPlace, still fails NoLossAtAll.  Three more system     *)
(*           calls a save, and none of it works on FAT; not taken.         *)
(***************************************************************************)
EXTENDS Naturals

CONSTANTS MaxExt, Variant

\* a file object: its version, and by whom; `old`: what the second name holds
VARIABLES obj, ver, extv, seen, old, pc, ext, gap, lost, told
vars == <<obj, ver, extv, seen, old, pc, ext, gap, lost, told>>
\* obj: which file the name points at; ver: file -> version; extv: versions
\* outside programs wrote; gap: those written with only the rename to go

Files == 0 .. 2 * MaxExt + 3
New == CHOOSE f \in Files : ver[f] = 0 /\ \A g \in Files : ver[g] = 0 => f <= g
Top == CHOOSE v \in {ver[f] : f \in Files} : \A f \in Files : ver[f] <= v
None == [f |-> 0, v |-> 0]

Init == /\ obj = 0 /\ ver = [f \in Files |-> IF f = 0 THEN 1 ELSE 0] /\ extv = {}
        /\ seen = [f |-> 0, v |-> 1] /\ old = None /\ pc = "idle" /\ ext = 0
        /\ gap = {} /\ lost = {} /\ told = {}

Now == [f |-> obj, v |-> ver[obj]]
Outside(next, v) == /\ ext < MaxExt /\ ext' = ext + 1 /\ next
                    /\ extv' = extv \cup {v} /\ gap' = IF pc = "rename" THEN gap \cup {v} ELSE gap
                    /\ UNCHANGED <<seen, old, pc, told>>
\* an outside program loses only its own or an earlier outside version: not ours
Over   == Outside(ver' = [ver EXCEPT ![obj] = Top + 1] /\ UNCHANGED <<obj, lost>>, Top + 1)
Rename == Outside(ver' = [ver EXCEPT ![New] = Top + 1] /\ obj' = New /\ UNCHANGED lost, Top + 1)

Look(next) == /\ IF Now = seen THEN pc' = next /\ UNCHANGED told
                 ELSE pc' = "idle" /\ told' = told \cup {ver[obj]}   \* refused, and said
              /\ UNCHANGED <<obj, ver, extv, seen, ext, gap, lost>>

Start == /\ pc = "idle" /\ Top < 2 * MaxExt + 2
         /\ pc' = IF Variant = "early" THEN "look" ELSE "temp"
         /\ UNCHANGED <<obj, ver, extv, seen, old, ext, gap, lost, told>>
Temp  == /\ pc = "temp" /\ pc' = IF Variant = "early" THEN "rename" ELSE "look"
         /\ UNCHANGED <<obj, ver, extv, seen, old, ext, gap, lost, told>>
Check == /\ pc = "look" /\ Look(IF Variant = "early" THEN "temp" ELSE "rename")
         /\ old' = IF Variant = "link" THEN Now ELSE None
Swap  == /\ pc = "rename" /\ pc' = "idle"
         /\ ver' = [ver EXCEPT ![New] = Top + 1] /\ obj' = New
         /\ seen' = [f |-> New, v |-> Top + 1]
         /\ LET kept == Variant = "link" /\ old.f = obj     \* the second name still has it
                gone == Now # seen /\ ver[obj] \in extv
            IN /\ lost' = IF gone /\ ~kept THEN lost \cup {[v |-> ver[obj], gap |-> ver[obj] \in gap, same |-> obj = seen.f]} ELSE lost
               /\ told' = IF gone /\ kept THEN told \cup {ver[obj]} ELSE told
         /\ old' = None /\ UNCHANGED <<extv, ext, gap>>
\* :e, after the refusal
Reload == /\ pc = "idle" /\ seen # Now /\ seen' = Now
          /\ UNCHANGED <<obj, ver, extv, old, pc, ext, gap, lost, told>>
Crash == /\ pc # "idle" /\ pc' = "idle" /\ old' = None
         /\ UNCHANGED <<obj, ver, extv, seen, ext, gap, lost, told>>

Next == Over \/ Rename \/ Start \/ Temp \/ Check \/ Swap \/ Reload \/ Crash
Spec == Init /\ [][Next]_vars

OnlyGap == \A l \in lost : l.gap
WholeName == ver[obj] > 0
NoneInPlace == \A l \in lost : ~l.same
NoLossAtAll == lost = {}
=============================================================================
