------------------------------- MODULE Render -------------------------------
(***************************************************************************)
(* The main loop (src/main.c): input arrives, commands edit the buffer,   *)
(* frames are drawn, then what the windows show is parsed.                 *)
(* Single-threaded, as in Neovim, Helix and Emacs.                         *)
(*                                                                         *)
(* Properties, stated before the mechanism:                               *)
(*  NoTornFrame  no frame shows a command half-applied (a macro, `.`, or a *)
(*               multi-cursor edit is one step on screen);                 *)
(*  Responsive   whatever the input rate, every change reaches the screen *)
(*               (key repeat or a paste storm cannot freeze the display);  *)
(*  Coloured     once the keys stop, every buffer a window shows is parsed *)
(*               (one in a window beside the current one too);             *)
(*  NoSpin       the loop goes round without waiting only when there is    *)
(*               something it can do.                                      *)
(*  Taken        input is taken: a full queue does not stay full.          *)
(*                                                                         *)
(* Mechanism (Variant = "ok"): draw only between commands and after the   *)
(* last frame's callback; run at most Batch commands between frames while  *)
(* input is pending; parse the current buffer, then the others shown, each *)
(* after the frame that is due and with no key waiting.                    *)
(* Broken variants, each must fail TLC:                                    *)
(*  "drain"    process all pending input before drawing (fails Responsive) *)
(*  "midcmd"   allow a draw between the steps of a compound command        *)
(*             (fails NoTornFrame)                                         *)
(*  "current"  parse only the current buffer (fails Coloured)              *)
(*  "spin"     do not wait while a parse is due, also when a frame that    *)
(*             waits for its callback goes first (fails NoSpin)            *)
(* What a parse stopped by a key has done is kept (syntax.h); here it has  *)
(* then not run yet.                                                       *)
(***************************************************************************)
EXTENDS Naturals

CONSTANTS Cap, Batch, Variant

VARIABLES inq, steps, dirty, since, torn,
  ready,    \* the last frame's callback has come
  due       \* the shown buffers whose parse is due
vars == <<inq, steps, dirty, since, torn, ready, due>>

Shown == {"current", "beside"}
Known == IF Variant = "current" THEN due \cap {"current"} ELSE due

Init == inq = 0 /\ steps = 0 /\ dirty = FALSE /\ since = 0 /\ torn = FALSE /\ ready = TRUE /\ due = Shown

\* The environment: input may arrive at any time, as fast as it likes.
Arrive == inq < Cap /\ inq' = inq + 1 /\ UNCHANGED <<steps, dirty, since, torn, ready, due>>

Callback == ~ready /\ ready' = TRUE /\ UNCHANGED <<inq, steps, dirty, since, torn, due>>

\* Take one input event: a simple edit (1 step) or a compound one (2 steps).
\* With no frame possible yet the next batch follows at once.
Take ==
  /\ inq > 0 /\ steps = 0
  /\ Variant = "drain" \/ since < Batch \/ ~ready
  /\ inq' = inq - 1
  /\ \E n \in {1, 2} : steps' = n
  /\ UNCHANGED <<dirty, since, torn, ready, due>>

\* It may change any buffer shown, or show another.
Step ==
  /\ steps > 0
  /\ steps' = steps - 1 /\ dirty' = TRUE
  /\ since' = IF steps = 1 /\ since < Batch THEN since + 1 ELSE since
  /\ \E b \in SUBSET Shown : due' = due \cup b
  /\ UNCHANGED <<inq, torn, ready>>

Draw ==
  /\ dirty /\ ready
  /\ Variant = "midcmd" \/ steps = 0
  /\ Variant /= "drain" \/ inq = 0
  /\ torn' = (torn \/ steps > 0)
  /\ dirty' = FALSE /\ since' = 0 /\ ready' = FALSE
  /\ UNCHANGED <<inq, steps, due>>

\* New colours are drawn, so the next parse comes after that frame.
Parse ==
  /\ steps = 0 /\ inq = 0 /\ ~dirty
  /\ \E b \in Known :
       /\ b = "current" \/ "current" \notin due
       /\ due' = due \ {b}
  /\ dirty' \in BOOLEAN
  /\ UNCHANGED <<inq, steps, since, torn, ready>>

Next == Arrive \/ Callback \/ Take \/ Step \/ Draw \/ Parse
Spec == Init /\ [][Next]_vars /\ WF_vars(Callback) /\ WF_vars(Take) /\ WF_vars(Step) /\ WF_vars(Draw) /\ WF_vars(Parse)

\* loop_once's 0 between commands: a key, a parse, a frame
Hurries ==
  \/ inq > 0
  \/ Known /= {} /\ (Variant = "spin" \/ ~(dirty /\ ~ready))
  \/ dirty /\ ready

NoTornFrame == ~torn
NoSpin == steps = 0 /\ Hurries => ENABLED (Take \/ Draw \/ Parse)
Responsive == dirty ~> ~dirty
Coloured == <>[](inq = 0) => <>[](due = {})
Taken == inq = Cap ~> inq < Cap
=============================================================================
