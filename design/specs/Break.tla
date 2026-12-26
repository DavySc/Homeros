-------------------------------- MODULE Break -------------------------------
(***************************************************************************)
(* Ctrl-C during an endless command (Neovim stops `:while 1 | endwhile`,   *)
(* Helix ignores Ctrl-C during a 100-million-repeat macro: REVIEW1 #6).    *)
(* The user types keys at any rate into the terminal's buffer; the editor  *)
(* holds keys it has read in a queue of Q until a command takes them.      *)
(*                                                                         *)
(* Property, stated before the mechanism:                                 *)
(*  Stops  once Ctrl-C is typed, the running command ends, however many    *)
(*         keys were typed before it;                                      *)
(*  Prompt the command never does more than Gap steps without looking for  *)
(*         input, so the stop comes while the user still waits for it;     *)
(*  Kept   what the command did before the stop stays, and one u takes all *)
(*         of it back (Neovim 0.12, run once each: @a that calls itself    *)
(*         and 1000000iabc, stopped with Ctrl-C, then u).                  *)
(*                                                                         *)
(* Which commands must look: every loop whose length the user's count, a  *)
(* macro or the size of the text sets.  Three places cover them:           *)
(*  1. taking a key that was not typed: @a, 5@a, a macro that calls        *)
(*     itself, ., and a counted i a A I o O R, which replay their keys     *)
(*  2. each line a pattern is tried on: / ? n N * #, :s and what else      *)
(*     searches (regex.c does this today, and is the only one that does)   *)
(*  3. each round of a loop inside one command over a count or over lines: *)
(*     a counted p or P, J, gq, =, > <, g~ gu gU, and what joins them      *)
(* A step is one such key, line or round, so making all rounds' text       *)
(* first and looking after is one endless step.  A new long command is     *)
(* checked against this list: it goes through 1 or 2, or looks itself.     *)
(*                                                                         *)
(* Mechanism (Variant = "ok"): the command calls loop_breakcheck, which    *)
(* runs the input's read function (Neovim's line_breakcheck); that         *)
(* function reads even when its queue is full, and a Ctrl-C sets loop_int  *)
(* and drops the keys typed before it (Vim's flush_buffers).               *)
(* Between commands the read function leaves input in the terminal while *)
(* its queue is full, so nothing is lost (PR 7's review: reading past a    *)
(* full queue there lost 26 KB of a 40 KB paste); that is why Read below   *)
(* runs only while the command does.                                       *)
(* Broken variants, each must fail TLC:                                    *)
(*  "nocheck"  input is read only between commands (Helix)                 *)
(*  "full"     the read function stops reading while its queue is full,    *)
(*             so a Ctrl-C behind Q keys stays unread                      *)
(*  "unlisted" the read is there, but the command does not wait for its    *)
(*             turn to look: a loop missing from the list above            *)
(*  "rollback" the stop throws away what was done                          *)
(*  "pieces"   each step is an undo step of its own, so one u takes back   *)
(*             only the last                                               *)
(***************************************************************************)
EXTENDS Naturals, Sequences

CONSTANTS Q, Typed, Gap, Variant

\* since: steps done since the command last looked; done: steps in the text
\* (counted to Most, the command itself is endless); undo: what u goes back to
VARIABLES tty, q, typed, pressed, int, running, since, done, undo, ended
vars == <<tty, q, typed, pressed, int, running, since, done, undo, ended>>
work == <<done, undo, ended>>
Most == Gap + 2

Init == tty = <<>> /\ q = <<>> /\ typed = 0 /\ pressed = FALSE /\ int = FALSE /\ running = TRUE
        /\ since = 0 /\ done = 0 /\ undo = 0 /\ ended = 0

\* The user: up to Typed keys, any of them may be the one Ctrl-C.
Type == typed < Typed /\ typed' = typed + 1
        /\ \E k \in {"k", "C"} : /\ k = "C" => ~pressed
                                 /\ tty' = Append(tty, k)
                                 /\ pressed' = (pressed \/ k = "C")
        /\ UNCHANGED <<q, int, running, since, work>>

\* One key, line or round of the command's work.
Step == /\ running /\ ~int
        /\ since < Gap \/ Variant \in {"nocheck", "unlisted"}
        /\ since' = IF since <= Gap THEN since + 1 ELSE since
        /\ done' = IF done < Most THEN done + 1 ELSE done
        /\ undo' = IF Variant = "pieces" THEN done ELSE undo
        /\ UNCHANGED <<tty, q, typed, pressed, int, running, ended>>

\* loop_breakcheck inside the command runs the read function, if there is input.
Read == /\ running /\ Variant /= "nocheck" /\ since' = 0
        /\ IF tty = <<>> \/ (Variant = "full" /\ Len(q) = Q) THEN since > 0 /\ UNCHANGED <<tty, q, int>>
           ELSE /\ tty' = Tail(tty)
                /\ IF Head(tty) = "C" THEN int' = TRUE /\ q' = <<>>
                   ELSE int' = int /\ q' = IF Len(q) < Q THEN Append(q, Head(tty)) ELSE q
        /\ UNCHANGED <<typed, pressed, running, work>>

\* The endless command ends only when it sees loop_int.
Stop == /\ running /\ int /\ running' = FALSE /\ ended' = done
        /\ done' = IF Variant = "rollback" THEN 0 ELSE done
        /\ UNCHANGED <<tty, q, typed, pressed, int, since, undo>>

Next == Type \/ Step \/ Read \/ Stop
Spec == Init /\ [][Next]_vars /\ WF_vars(Step) /\ WF_vars(Read) /\ WF_vars(Stop)

Stops  == pressed ~> ~running
Prompt == since <= Gap
Kept   == ~running => done = ended /\ undo = 0
=============================================================================
