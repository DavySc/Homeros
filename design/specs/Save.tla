-------------------------------- MODULE Save --------------------------------
(***************************************************************************)
(* Saving a buffer while other programs (git checkout, a formatter, a     *)
(* second editor) may write or delete the same file, and the power may go. *)
(* Where a rename would break the file, SaveInPlace.tla applies.           *)
(*                                                                         *)
(* Properties, stated before the mechanism:                               *)
(*  Whole        after a crash the name holds one complete version;       *)
(*  NoLoss       a version another program wrote is never gone without    *)
(*               :w!, or the user being told where it is kept;            *)
(*  GoneWritten  a file another program deleted is written again by a      *)
(*               plain save, without asking (Davy, 2026-12-23, for a       *)
(*               buffer with unsaved edits; Neovim's :w does the same);     *)
(*  Stays        what the user was told is saved is still there after the   *)
(*               power goes;                                               *)
(*  Ends         a save that has begun ends.                               *)
(*                                                                         *)
(* Mechanism (Variant = "ok"): compare the file's identity (inode, size,  *)
(* mtime_ns; here a version) with the one seen at load or last save; if    *)
(* different, refuse.  Write a temp file, fsync, swap it with the file     *)
(* (RENAME_EXCHANGE); if what comes out is not what the check saw, keep it *)
(* and say where.  If there was no file, rename only onto a free name      *)
(* (RENAME_NOREPLACE).  Then fsync the directory, so that the name holds   *)
(* the new version on disk too; if that fails, say so (E667, which Neovim  *)
(* has for the file only) and count the buffer as not saved.  Undo is not  *)
(* modelled: the C lets no text of the buffer count as saved then, so one  *)
(* undone is not taken for the file's (test_file_core.c).                  *)
(* Broken variants, each must fail TLC:                                    *)
(*  "nocheck"   write without comparing                                    *)
(*  "nofsync"   swap before the temp's data is durable                     *)
(*  "askgone"   a deleted file counts as changed (E13, main fb8bb699)      *)
(*  "clobber"   after a delete, rename over whatever is there              *)
(*  "quietdir"  a failed fsync of the directory goes unsaid (main 57e97bf6) *)
(*  "plain"     rename over the file: what the C falls back to on a file    *)
(*              system without the swap (NFS), where no check can close the *)
(*              gap between it and the rename                              *)
(***************************************************************************)
EXTENDS Naturals

CONSTANTS MaxExt, Variant

\* Versions are 1, 2, ...; 0 is no file.  name: what the file's name holds;
\* seen: what the editor loaded or wrote; found: what the check saw; cached:
\* versions not on disk yet; disk: what the name on disk holds, name being what programs see; force: this save is :w!; told: how the last one ended.
VARIABLES name, disk, seen, found, next, cached, pc, ext, force, told, lost, torn
vars == <<name, disk, seen, found, next, cached, pc, ext, force, told, lost, torn>>

Init == /\ name = 1 /\ disk = 1 /\ seen = 1 /\ found = 1 /\ next = 2 /\ cached = {} /\ pc = "idle"
        /\ ext = 0 /\ force = FALSE /\ told = "ok" /\ lost = FALSE /\ torn = FALSE

\* Another program writes the file (or creates it), or deletes it, durably.
ExtWrite == /\ ext < MaxExt /\ ext' = ext + 1 /\ name' = next /\ disk' = next /\ next' = next + 1
            /\ UNCHANGED <<seen, found, cached, pc, force, told, lost, torn>>
ExtDelete == /\ ext < MaxExt /\ ext' = ext + 1 /\ name /= 0 /\ name' = 0 /\ disk' = 0
             /\ UNCHANGED <<seen, found, next, cached, pc, force, told, lost, torn>>

Start == /\ pc = "idle" /\ pc' = "check" /\ force' \in BOOLEAN
         /\ UNCHANGED <<name, disk, seen, found, next, cached, ext, told, lost, torn>>

Check == /\ pc = "check" /\ found' = name
         /\ IF ~force /\ name /= seen /\ (name /= 0 \/ Variant = "askgone") /\ Variant /= "nocheck"
              THEN pc' = "idle" /\ told' = "changed"
              ELSE pc' = "tmp" /\ UNCHANGED told
         /\ UNCHANGED <<name, disk, seen, next, cached, ext, force, lost, torn>>

\* The temp is written, and durable from here on.
WriteTmp == /\ pc = "tmp" /\ pc' = "swap"
            /\ cached' = IF Variant = "nofsync" THEN cached \cup {next} ELSE cached
            /\ UNCHANGED <<name, disk, seen, found, next, ext, force, told, lost, torn>>

Swap ==
  /\ pc = "swap"
  /\ IF found = 0 /\ name /= 0 /\ ~force /\ Variant /= "clobber"   \* the name is taken by now
       THEN pc' = "idle" /\ told' = "changed" /\ UNCHANGED <<name, seen, next, lost>>
     ELSE IF found /= 0 /\ name = 0 /\ Variant /= "plain"          \* nothing to swap with
       THEN pc' = "idle" /\ told' = "err" /\ UNCHANGED <<name, seen, next, lost>>
     ELSE LET kept == found /= 0 /\ name /= found /\ Variant /= "plain" IN
          /\ pc' = "dir" /\ name' = next /\ seen' = next /\ next' = next + 1
          /\ told' = IF kept THEN "kept" ELSE "ok"
          /\ lost' = (lost \/ (name \notin {0, seen} /\ ~force /\ ~kept))
  /\ UNCHANGED <<disk, found, cached, ext, force, torn>>

\* The directory is synced, or that fails: the disk may keep the name's old version.
SyncDir == /\ pc = "dir" /\ pc' = "idle" /\ disk' = name
           /\ UNCHANGED <<name, seen, found, next, cached, ext, force, told, lost, torn>>
SyncFail == /\ pc = "dir" /\ pc' = "idle" /\ told' = (IF Variant = "quietdir" THEN told ELSE "unsynced")
            /\ UNCHANGED <<name, disk, seen, found, next, cached, ext, force, lost, torn>>

\* The temp cannot be written, or the swap fails (a full disk, no permission).
Fail == /\ pc \in {"tmp", "swap"} /\ pc' = "idle" /\ told' = "err"
        /\ UNCHANGED <<name, disk, seen, found, next, cached, ext, force, lost, torn>>

\* The kernel writes cached data, and names, back at some point.
Flush == /\ cached /= {} /\ cached' = {}
         /\ UNCHANGED <<name, disk, seen, found, next, pc, ext, force, told, lost, torn>>

Commit == /\ disk /= name /\ disk' = name
          /\ UNCHANGED <<name, seen, found, next, cached, pc, ext, force, told, lost, torn>>

\* Power loss: the disk's name is left, cached data is gone.  The file is opened again.
Crash == /\ torn' = (torn \/ disk \in cached)
         /\ pc' = "idle" /\ cached' = {} /\ name' = disk /\ seen' = disk
         /\ (pc /= "idle" \/ cached /= {} \/ disk /= name)
         /\ UNCHANGED <<disk, found, next, ext, force, told, lost>>

\* The user reads the file again after being told it changed.
Reload == /\ pc = "idle" /\ seen /= name /\ seen' = name
          /\ UNCHANGED <<name, disk, found, next, cached, pc, ext, force, told, lost, torn>>

Next == ExtWrite \/ ExtDelete \/ Start \/ Check \/ WriteTmp \/ Swap \/ SyncDir \/ SyncFail \/ Fail \/ Flush \/ Commit \/ Crash \/ Reload
Spec == Init /\ [][Next]_vars /\ WF_vars(Check) /\ WF_vars(WriteTmp) /\ WF_vars(Swap) /\ WF_vars(SyncDir)

Bound == next <= 2 * MaxExt + 3

Whole       == ~torn
NoLoss      == ~lost
GoneWritten == [][Check /\ name = 0 => pc' = "tmp"]_vars
Stays       == [][Crash /\ pc = "idle" /\ told \in {"ok", "kept"} => name' = name]_vars
Ends        == pc = "check" ~> pc = "idle"
=============================================================================
