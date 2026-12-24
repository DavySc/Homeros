------------------------------ MODULE UndoKeep ------------------------------
(***************************************************************************)
(* Undo across restarts (FEATURES.md F1.6): :w writes the file, then its   *)
(* undo tree to the undo file, stamped with the hash of the text it leads  *)
(* to (Neovim's u_write_undo(), src/undo undo_write).  A start reads the   *)
(* file, takes the tree only when the stamp is the file's, and then puts a *)
(* crash's text from the journal on top as one change (DESIGN.md           *)
(* "Sessions").  Other programs write the file too, and a crash or a power *)
(* loss comes between any two steps.                                       *)
(* A text is a number; a tree is the sequence of texts u walks back        *)
(* through, the last being the text it leads to.                           *)
(* Properties, stated before the mechanism:                                *)
(*  Right     after a start the tree ends in the text on the screen: u     *)
(*            and Ctrl-R apply their edits to the text they were made on   *)
(*  Disk      after a recovery one u gives the text of the file            *)
(*  Mine      the recovered text is what was typed last, never the file's  *)
(*  Honest    text that is not the file's is marked unsaved                *)
(*  Deep      after a clean :w and restart, with nobody else writing, u    *)
(*            goes back as far as before                                   *)
(* Broken variants, each must fail:                                        *)
(*  "nostamp"  the tree is taken without looking at the stamp (Right)      *)
(*  "treefirst" the undo file is written before the file, and the stamp is *)
(*             its name's, not the text's (Right)                          *)
(*  "ontree"   the recovered text is shown without a change of its own     *)
(*             (Right)                                                     *)
(*  "onbase"   the tree is read against the journal's base, and the file   *)
(*             has changed since (Disk)                                    *)
(*  "asread"   the recovered text counts as read from the file (Honest)    *)
(*  "newer"    a journal is dropped when the file has changed since (Mine) *)
(*  "today"    no tree is read, main fb8bb699 (Deep)                       *)
(***************************************************************************)
EXTENDS Naturals, Sequences
CONSTANTS MaxText, MaxOut, MaxCrash, Variant
VARIABLES pc, file, fdisk, und, udisk, jrn, base, tree, saved, next, nout, ncrash, ghost, fresh
vars == <<pc, file, fdisk, und, udisk, jrn, base, tree, saved, next, nout, ncrash, ghost, fresh>>
\* file, fdisk: the file's text in the kernel and on the disk (:w syncs it);
\* und, udisk: the undo file, [stamp, tree], <<>> as tree for none;
\* jrn: the journal's text, 0 for none, on the base text base;
\* tree: the editor's; Text its last; saved: the text it takes the file for;
\* ghost: what the user typed last and did not save, 0 for none;
\* fresh: the tree before a clean quit after a :w, <<>> once anybody wrote
NoUndo == [stamp |-> 0, tree |-> <<>>]
Text == tree[Len(tree)]
Init == /\ pc = "off" /\ file = 1 /\ fdisk = 1 /\ und = NoUndo /\ udisk = NoUndo
        /\ jrn = 0 /\ base = 0 /\ tree = <<1>> /\ saved = 1 /\ next = 2 /\ nout = 0 /\ ncrash = 0
        /\ ghost = 0 /\ fresh = <<>>

Lost == Variant = "newer" /\ file # base
Start == /\ pc = "off" /\ pc' = "run"
         /\ LET against == IF Variant = "onbase" /\ jrn # 0 THEN base ELSE file
                ok == und.tree # <<>> /\ Variant # "today" /\ (und.stamp = against \/ Variant \in {"nostamp", "treefirst"})
                t == IF ok THEN und.tree ELSE <<against>>
            IN tree' = IF jrn = 0 \/ jrn = file \/ Lost THEN t
                       ELSE IF Variant = "ontree" THEN t ELSE Append(t, jrn)
         /\ saved' = IF Variant = "asread" /\ jrn # 0 THEN jrn ELSE file
         /\ jrn' = IF jrn = file \/ Lost THEN 0 ELSE jrn
         /\ UNCHANGED <<file, fdisk, und, udisk, base, next, nout, ncrash, ghost, fresh>>
\* a change; undoing one gives a text there already, and the journal has it too
Type == /\ pc = "run" /\ next <= MaxText /\ next' = next + 1
        /\ tree' = Append(tree, next) /\ jrn' = next /\ ghost' = next
        /\ base' = IF jrn = 0 THEN Text ELSE base
        /\ UNCHANGED <<pc, file, fdisk, und, udisk, saved, nout, ncrash, fresh>>
Undo == /\ pc = "run" /\ Len(tree) > 1
        /\ tree' = SubSeq(tree, 1, Len(tree) - 1)
        /\ LET t == tree[Len(tree) - 1] IN jrn' = t /\ ghost' = IF t = saved THEN 0 ELSE t
        /\ base' = IF jrn = 0 THEN Text ELSE base
        /\ UNCHANGED <<pc, file, fdisk, und, udisk, saved, next, nout, ncrash, fresh>>
Tree == [stamp |-> Text, tree |-> tree]
\* :w, refused when somebody else wrote the file (Save.tla); then the undo file
W1 == /\ pc = "run" /\ Text # saved /\ file = saved
      /\ pc' = "undo"
      /\ IF Variant = "treefirst"
           THEN und' = Tree /\ UNCHANGED <<file, fdisk, saved, jrn, ghost>>
           ELSE file' = Text /\ fdisk' = Text /\ saved' = Text /\ jrn' = 0 /\ ghost' = 0 /\ UNCHANGED und
      /\ UNCHANGED <<udisk, base, tree, next, nout, ncrash, fresh>>
W2 == /\ pc = "undo" /\ pc' = "run"
      /\ IF Variant = "treefirst"
           THEN file' = Text /\ fdisk' = Text /\ saved' = Text /\ jrn' = 0 /\ ghost' = 0 /\ UNCHANGED und
           ELSE und' = Tree /\ UNCHANGED <<file, fdisk, saved, jrn, ghost>>
      /\ UNCHANGED <<udisk, base, tree, next, nout, ncrash, fresh>>
Quit == /\ pc = "run" /\ Text = saved /\ pc' = "off" /\ jrn' = 0
        /\ fresh' = IF und.stamp = Text /\ und.tree = tree /\ file = Text THEN tree ELSE <<>>
        /\ UNCHANGED <<file, fdisk, und, udisk, base, tree, saved, next, nout, ncrash, ghost>>
Other == /\ nout < MaxOut /\ nout' = nout + 1 /\ next <= MaxText /\ next' = next + 1
         /\ file' = next /\ fdisk' = next /\ fresh' = <<>>
         /\ UNCHANGED <<pc, und, udisk, jrn, base, tree, saved, ncrash, ghost>>
Crash == /\ pc # "off" /\ ncrash < MaxCrash /\ ncrash' = ncrash + 1 /\ pc' = "off" /\ fresh' = <<>>
         /\ UNCHANGED <<file, fdisk, und, udisk, jrn, base, tree, saved, next, nout, ghost>>
\* the undo file is not synced: a power loss may leave the one before
Flush == udisk' = und /\ udisk # und /\ UNCHANGED <<pc, file, fdisk, und, jrn, base, tree, saved, next, nout, ncrash, ghost, fresh>>
Power == /\ pc # "off" /\ ncrash < MaxCrash /\ ncrash' = ncrash + 1 /\ pc' = "off" /\ fresh' = <<>>
         /\ file' = fdisk /\ und' = udisk
         /\ UNCHANGED <<fdisk, udisk, jrn, base, tree, saved, next, nout, ghost>>
Next == Start \/ Type \/ Undo \/ W1 \/ W2 \/ Quit \/ Other \/ Crash \/ Flush \/ Power
Spec == Init /\ [][Next]_vars

\* the text on the screen just after a start, from the disk alone
Shown == IF jrn # 0 THEN jrn ELSE file
Right == [][Start => tree'[Len(tree')] = Shown]_vars
Disk  == [][Start /\ jrn' # 0 => Len(tree') > 1 /\ tree'[Len(tree') - 1] = file]_vars
Mine  == [][Start /\ ghost # 0 => tree'[Len(tree')] = ghost]_vars
Honest == [][Start /\ Shown # file => saved' # Shown]_vars
Deep  == [][Start /\ fresh # <<>> => tree' = fresh]_vars
=============================================================================
