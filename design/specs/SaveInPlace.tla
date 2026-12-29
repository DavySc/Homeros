---------------------------- MODULE SaveInPlace ----------------------------
(***************************************************************************)
(* Saving in place, where a rename would break the file: hard links, a     *)
(* folder we may not write in, an owner we cannot give the temp.  Davy,    *)
(* 2026-12-23: keep doing it, with a backup first; a crash halfway can     *)
(* damage the file, but the original is in the backup folder.              *)
(*                                                                         *)
(* Property, stated before the mechanism:                                  *)
(*  Safe     whenever the file is damaged, a whole backup exists of what   *)
(*           it last held, also when it is damaged already and saved again.*)
(*  Refused  an outside write seen before the last check is not            *)
(*           overwritten.  One after it is lost: no lock closes that gap   *)
(*           (Save.tla's NoLossAtAll).                                     *)
(*                                                                         *)
(* Apart    another program may also put a new file at the name while we   *)
(*          save: ours then goes to the old one (the other links have it), *)
(*          the new file stays whole and the next save is refused.          *)
(*                                                                         *)
(* Mechanism (Variant = "ok"): copy the file to a backup under a free      *)
(* name, fsync it, check the file's identity again, write in place, fsync, *)
(* remove that one backup.  A backup left by a crash is never touched.     *)
(* Other variants, each must fail TLC:                                     *)
(*  "reuse"    one backup name per file, truncated by each save            *)
(*             (save_in_place on main fb8bb699)                            *)
(*  "nobackup" write without one (what :w! does when it cannot make one,   *)
(*             as Neovim's E510: Davy accepts that for :w! only)           *)
(*  "early"    remove the backup before the new text is durable            *)
(*  "nofsync"  write before the backup is durable                          *)
(*  "nocheck"  no second look at the identity after the copy               *)
(***************************************************************************)
EXTENDS Naturals

CONSTANTS Max, Variant

Torn == 0      \* what a file holds after a write was cut off; versions are 1, 2, ...

\* file: what it holds; id: its identity, new at each write; seen: the one we
\* loaded.  baks: the durable backups; cached: ours, not durable yet.
\* orig: the last whole version in the file when a save passed its last check;
\* mine: what the running save copied to its backup.
\* apart: the file we opened left the name with this identity (0: it is still there).
VARIABLES file, id, seen, next, baks, cached, orig, mine, pc, late, lost, apart
vars == <<file, id, seen, next, baks, cached, orig, mine, pc, late, lost, apart>>

Init == /\ file = 1 /\ id = 1 /\ seen = 1 /\ next = 2 /\ baks = {} /\ cached = {}
        /\ orig = 1 /\ mine = 1 /\ pc = "idle" /\ late = FALSE /\ lost = FALSE /\ apart = 0

\* Another program writes the file; late: after our last check.  Over our own
\* half it stays, and so does the claim that the text was saved: the same gap.
ExtWrite == /\ next <= Max /\ apart = 0
            /\ file' = next /\ next' = next + 1 /\ id' = id + 1
            /\ late' = (late \/ pc = "write")
            /\ UNCHANGED <<seen, baks, cached, orig, mine, pc, lost, apart>>

\* Another program puts a new file at the name.
ExtMove == /\ next <= Max /\ apart = 0
           /\ file' = next /\ next' = next + 1 /\ id' = id + 1
           /\ apart' = IF pc = "idle" THEN 0 ELSE id
           /\ UNCHANGED <<seen, baks, cached, orig, mine, pc, late, lost>>

Start == /\ pc = "idle" /\ id = seen /\ next <= Max
         /\ pc' = IF Variant = "nobackup" THEN "check" ELSE "copy"
         /\ baks' = IF Variant = "reuse" THEN {} ELSE baks      \* O_TRUNC
         /\ UNCHANGED <<file, id, seen, next, cached, orig, mine, late, lost, apart>>

Copy == /\ pc = "copy" /\ pc' = "check" /\ mine' = file
        /\ IF Variant = "nofsync" THEN cached' = {file} /\ UNCHANGED baks
                                  ELSE baks' = baks \cup {file} /\ UNCHANGED cached
        /\ UNCHANGED <<file, id, seen, next, orig, late, lost, apart>>

Check == /\ pc = "check"
         /\ IF (IF apart = 0 THEN id ELSE apart) = seen \/ Variant = "nocheck" THEN /\ pc' = "write" /\ late' = FALSE
                              /\ orig' = (IF file = Torn THEN orig ELSE file)
                              /\ UNCHANGED <<baks, apart>>
                         ELSE /\ pc' = "idle" /\ baks' = baks \ {mine} /\ apart' = 0
                              /\ UNCHANGED <<orig, late>>
         /\ UNCHANGED <<file, id, seen, next, cached, mine, lost>>

\* The first byte is written: from here to Sync a crash leaves it torn.
Write == /\ pc = "write" /\ pc' = "sync"
         /\ lost' = (lost \/ (id /= seen /\ apart = 0 /\ ~late))
         /\ IF apart = 0 THEN file' = Torn /\ id' = id + 1 ELSE UNCHANGED <<file, id>>
         /\ baks' = IF Variant = "early" THEN {} ELSE baks
         /\ UNCHANGED <<seen, next, cached, orig, mine, late, apart>>

Sync == /\ pc = "sync" /\ pc' = "clean"
        /\ IF apart = 0
             THEN /\ file' = (IF file = Torn THEN next ELSE file)
                  /\ next' = next + 1 /\ id' = id + 1 /\ seen' = id + 1
             ELSE seen' = 0 /\ UNCHANGED <<file, next, id>>
        /\ UNCHANGED <<baks, cached, orig, mine, late, lost, apart>>

\* The backup cannot be made, or its data or its name not made durable (going
\* on without the name is "nofsync"): the file is not touched.
Fail == /\ pc \in {"copy", "check"} /\ pc' = "idle" /\ apart' = 0
        /\ baks' = IF pc = "check" THEN baks \ {mine} ELSE baks
        /\ UNCHANGED <<file, id, seen, next, cached, orig, mine, late, lost>>

\* only the backup this save made: after a crash an older one may hold more
Clean == /\ pc = "clean" /\ pc' = "idle"
         /\ baks' = IF Variant = "reuse" THEN {} ELSE baks \ {mine}
         /\ cached' = {} /\ apart' = 0 /\ UNCHANGED <<file, id, seen, next, orig, mine, late, lost>>

Flush == /\ cached /= {} /\ baks' = baks \cup cached /\ cached' = {}
         /\ UNCHANGED <<file, id, seen, next, orig, mine, pc, late, lost, apart>>

\* Power loss, then the file is opened again as it is.
Crash == /\ pc /= "idle" /\ pc' = "idle" /\ cached' = {} /\ seen' = id /\ apart' = 0
         /\ UNCHANGED <<file, id, next, baks, orig, mine, late, lost>>

\* The user looks at the change and reads the file again.
Reload == /\ pc = "idle" /\ id /= seen /\ seen' = id
          /\ UNCHANGED <<file, id, next, baks, cached, orig, mine, pc, late, lost, apart>>

Next == ExtWrite \/ ExtMove \/ Start \/ Copy \/ Check \/ Write \/ Sync \/ Clean \/ Fail \/ Flush \/ Crash \/ Reload
Spec == Init /\ [][Next]_vars

Bound   == id <= 2 * Max + 2
Safe    == file = Torn => orig \in baks
Refused == ~lost
=============================================================================
