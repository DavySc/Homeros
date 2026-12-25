------------------------------ MODULE Journal ------------------------------
(***************************************************************************)
(* The crash journal (src/file/journal.c, core.c's undo_seen): unsaved     *)
(* text survives a killed editor and a power loss.  A version number      *)
(* stands for a text; one buffer, one file.                                *)
(* Properties, stated before the mechanism:                                *)
(*  Kill   after the editor is killed, recovery gives a text no older     *)
(*         than the last one whose record was written; after a failed      *)
(*         sync, until the next base is whole, no older than the synced one*)
(*  Power  after a power loss, no older than the last one synced           *)
(*  Warned after every change that did not reach the journal, the user is  *)
(*         told, each time (Davy, 2026-12-23: editing goes on with E297,   *)
(*         and a crash then loses what was typed since)                    *)
(*  SyncTold after a failed sync the user is told too, though every change  *)
(*         is in the journal: a power loss may take more than a second     *)
(* Any write may fail (a full disk), also after the truncation before it. *)
(* Variants:                                                               *)
(*  "append" (passes) a new base goes after what is there, and counts once *)
(*          whole; a failed write is cut off again; after a failed sync    *)
(*          the next change cuts back to the last good one, new base there *)
(*          (until then no sync is tried again: Linux may call the second  *)
(*          one good though the pages are lost)                            *)
(*  "code"  a new base truncates the journal, then writes into it (what    *)
(*          journal.c does until "append" is built)                        *)
(*  "nocut"  as "append", but a base is written even when that cut failed: *)
(*          it lands behind the torn piece, where replay never comes       *)
(*  "deaf"   as "append", but a failed fdatasync counts as done            *)
(*          (journal_sync does until then)                                 *)
(*  "quietsync" as "append", but a failed fdatasync is not told            *)
(*  "behind" as "append", but after a failed fdatasync the new base goes  *)
(*          after the lost pages, where a power loss makes it unreadable   *)
(*  "once"   as "append", but E297 comes only the first time              *)
(*  "swap"  (passes, KillStrict too) a new base goes to a second file, is  *)
(*          synced, then renamed: a sync in the key's way                  *)
(***************************************************************************)
EXTENDS Naturals
CONSTANTS Max, Variant
VARIABLES text, file, mem, dsk, based, pc, written, synced, out, torn, told, bad, safe, cut
vars == <<text, file, mem, dsk, based, pc, written, synced, out, torn, told, bad, safe, cut>>
\* bad: an fdatasync failed, so what came after the last good one may never
\* reach the disk; safe: what the journal held at that good one; cut: the
\* journal was cut back to it and the new base is not whole yet
\* told: the version E297 was last said for; 0 = never
\* torn: a piece of a failed write is still at the journal's end
\* mem, dsk: the version the journal gives back as the kernel and as the
\* disk holds it; 0 = nothing to recover, so the file is what is left.
Hi(a, b) == IF a > b THEN a ELSE b

Init == /\ text = 1 /\ file = 1 /\ mem = 0 /\ dsk = 0 /\ based = FALSE
        /\ pc = "idle" /\ written = 1 /\ synced = 1 /\ out = "none" /\ torn = FALSE
        /\ told = 0 /\ bad = FALSE /\ safe = 0 /\ cut = FALSE

Say(v) == told' = IF Variant = "once" /\ told # 0 THEN told ELSE v

\* A change: first a new base of the text as it stands, if there is none, then
\* the change's record.  The text changes also when either fails.
Edit == /\ pc = "idle" /\ text < Max /\ pc' = IF based THEN "record" ELSE "base"
        /\ UNCHANGED <<text, file, mem, dsk, based, written, synced, out, torn, told, bad, safe, cut>>
Lost == pc' = "idle" /\ text' = text + 1 /\ Say(text + 1)   \* E297
Record == /\ pc = "record"
          /\ \/ /\ pc' = "idle" /\ text' = text + 1 /\ written' = text + 1
                /\ mem' = (IF torn THEN mem ELSE text + 1) /\ UNCHANGED <<based, torn, told>>
             \/ Lost /\ based' = FALSE /\ torn' \in BOOLEAN /\ UNCHANGED <<mem, written>>
          /\ UNCHANGED <<file, dsk, synced, out, bad, safe, cut>>
Trunc == /\ pc = "base" /\ Variant # "swap"
         /\ \/ /\ pc' = "fill" /\ torn' = FALSE
               /\ mem' = IF Variant = "code" THEN 0
                         ELSE IF bad /\ Variant # "behind" THEN safe ELSE mem
               /\ bad' = (bad /\ Variant = "behind") /\ cut' = (cut \/ bad' # bad)
               /\ UNCHANGED <<text, told, safe>>
            \/ /\ UNCHANGED <<mem, torn, bad, safe, cut>>   \* the cut fails
               /\ IF Variant = "nocut" THEN pc' = "fill" /\ UNCHANGED <<text, told>> ELSE Lost
         /\ UNCHANGED <<file, dsk, based, written, synced, out>>
Fill == /\ pc = "fill"
        /\ \/ /\ pc' = "record" /\ mem' = IF torn THEN mem ELSE text
              /\ based' = TRUE /\ written' = text /\ cut' = FALSE /\ UNCHANGED <<text, torn, told>>
           \/ Lost /\ torn' \in BOOLEAN /\ UNCHANGED <<mem, based, written, cut>>
        /\ UNCHANGED <<file, dsk, synced, out, bad, safe>>
Swap == /\ pc = "base" /\ Variant = "swap"
        /\ \/ /\ pc' = "record" /\ mem' = text /\ dsk' = text /\ based' = TRUE
              /\ written' = text /\ synced' = text /\ torn' = FALSE
              /\ bad' = FALSE /\ safe' = text /\ UNCHANGED <<text, told, cut>>
           \/ Lost /\ UNCHANGED <<mem, dsk, based, written, synced, torn, bad, safe, cut>>
        /\ UNCHANGED <<file, out>>
\* the kernel writes back when it likes; journal_sync waits for it
Flush == ~bad /\ dsk' = mem /\ UNCHANGED <<text, file, mem, based, pc, written, synced, out, torn, told, bad, safe, cut>>
Sync == /\ pc = "idle"
        /\ \/ /\ dsk' = (IF bad THEN dsk ELSE mem) /\ synced' = IF cut THEN synced ELSE written
              /\ (bad => Variant = "behind" /\ based)   \* else the next change makes the base first
              /\ safe' = mem /\ UNCHANGED <<told, based, bad>>
           \/ /\ UNCHANGED dsk                                    \* fdatasync fails
              /\ bad' = TRUE
              /\ IF Variant = "deaf" THEN synced' = written /\ UNCHANGED <<told, based, safe>>
                 ELSE UNCHANGED <<synced, safe>> /\ based' = FALSE
                      /\ told' = IF Variant = "quietsync" THEN told ELSE text   \* E297
        /\ UNCHANGED <<text, file, mem, pc, written, out, torn, cut>>
\* :w (durable, Save2.tla), then the journal is emptied
Save == /\ pc = "idle" /\ file' = text /\ mem' = 0 /\ based' = FALSE
        /\ written' = text /\ synced' = text /\ torn' = FALSE /\ UNCHANGED <<text, dsk, pc, out, told>>
        /\ bad' = FALSE /\ safe' = 0 /\ cut' = FALSE
Die == /\ out = "none" /\ \E o \in {"kill", "power"} : out' = o
       /\ UNCHANGED <<text, file, mem, dsk, based, pc, written, synced, torn, told, bad, safe, cut>>
Next == out = "none" /\ (Edit \/ Record \/ Trunc \/ Fill \/ Swap \/ Flush \/ Sync \/ Save \/ Die)
Spec == Init /\ [][Next]_vars

\* after a failed sync, until the new base is whole, only what was synced
Kill  == out = "kill"  => Hi(file, mem) >= IF cut THEN synced ELSE written
KillStrict == out = "kill" => Hi(file, mem) >= written   \* holds for "swap" only
Warned == pc = "idle" /\ written # text => told = text
SyncTold == pc = "idle" /\ bad => told = text
Power == out = "power" => Hi(file, dsk) >= synced
=============================================================================
