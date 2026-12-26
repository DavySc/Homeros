------------------------------ MODULE SaveText ------------------------------
(***************************************************************************)
(* What :w puts in the file.  Save.tla says whether the file is whole and *)
(* whose version it replaces; this says which text it holds, what the     *)
(* buffer holds after, and what the user is told, when the formatter or   *)
(* the write fails.  A text is a number: typing makes a new odd one, and  *)
(* the formatter turns odd t into t + 1 (even: already laid out).         *)
(*                                                                         *)
(* Properties, stated before the mechanism:                               *)
(*  Content   after a :w that says it wrote, the file holds the buffer's  *)
(*            text: the formatter's result if it ran, else what was typed  *)
(*  Saves     a formatter that fails (missing, too slow, a syntax error,  *)
(*            no memory) never keeps the text from being saved             *)
(*  ToldFmt   and the user can still read that it failed once :w is done  *)
(*  OldKept   a :w whose write fails leaves the file as it was, the text  *)
(*            in the buffer, marked unsaved, in the journal, and says so   *)
(*  Honest    a buffer marked saved holds the file's text                  *)
(*  Undone    one u after a :w gives back what was typed, marked unsaved  *)
(*                                                                         *)
(* Mechanism (Variant = "ok"): :w runs the formatter over the text and    *)
(* applies its result as one change with its own undo step; a failure is  *)
(* kept for the last message; then the text is written, and only a write  *)
(* that succeeded marks the buffer saved and empties the journal.  No key *)
(* is handled in between, so a :w is one command.                          *)
(* Broken variants, each must fail TLC:                                    *)
(*  "after"  the text is written first, then formatted (Content)          *)
(*  "stop"   a failed formatter ends the :w (Saves)                       *)
(*  "quiet"  "written" replaces the formatter's message (ToldFmt; today's *)
(*           core_msg(), which keeps one line)                             *)
(*  "early"  the buffer is marked saved and the journal emptied before    *)
(*           the write is known to have worked (OldKept)                   *)
(*  "joined" the formatter's change joins the last typed one (Undone)     *)
(***************************************************************************)
EXTENDS Naturals, Sequences

CONSTANTS MaxText, Variant

VARIABLES pc, text, file, saved, journal, undo, fmt, wrote, msg, was
vars == <<pc, text, file, saved, journal, undo, fmt, wrote, msg, was>>
\* undo: the texts u goes back to, last one first; saved: the buffer is
\* marked saved; journal: it holds the unsaved text; was: at the start of
\* the last :w, the text and the file

Even(t) == t % 2 = 0
Fmt(t) == IF Even(t) THEN t ELSE t + 1

Init == /\ pc = "idle" /\ text = 0 /\ file = 0 /\ saved = TRUE /\ journal = FALSE
        /\ undo = <<>> /\ fmt = "none" /\ wrote = "none" /\ msg = {}
        /\ was = [text |-> 0, file |-> 0]

Type == /\ pc = "idle" /\ text < MaxText
        /\ \E t \in {x \in text + 1 .. MaxText : ~Even(x)} :
             /\ \A x \in text + 1 .. t - 1 : Even(x)   \* the next odd one
             /\ text' = t
        /\ undo' = <<text>> \o undo /\ saved' = FALSE /\ journal' = TRUE
        /\ wrote' = "none" /\ msg' = {} /\ fmt' = "none" /\ UNCHANGED <<pc, file, was>>

Undo == /\ pc = "idle" /\ undo # <<>>
        /\ text' = Head(undo) /\ undo' = Tail(undo)
        /\ saved' = (Head(undo) = file)
        /\ journal' = TRUE /\ wrote' = "none" /\ msg' = {} /\ fmt' = "none"
        /\ UNCHANGED <<pc, file, was>>

Start == /\ pc = "idle" /\ was' = [text |-> text, file |-> file]
         /\ pc' = IF Variant = "after" THEN "write" ELSE "format"
         /\ fmt' = "none" /\ wrote' = "none" /\ msg' = {}
         /\ UNCHANGED <<text, file, saved, journal, undo>>

Format == /\ pc = "format"
          /\ \/ /\ fmt' = "ok" /\ text' = Fmt(text)
                /\ undo' = IF Even(text) \/ Variant = "joined" THEN undo ELSE <<text>> \o undo
                /\ saved' = (saved /\ Even(text)) /\ journal' = (journal \/ ~Even(text))
                /\ UNCHANGED msg
             \/ /\ fmt' = "failed" /\ msg' = msg \cup {"formatter failed"}
                /\ UNCHANGED <<text, undo, saved, journal>>
          /\ pc' = IF Variant = "after" \/ (Variant = "stop" /\ fmt' = "failed") THEN "idle" ELSE "write"
          /\ UNCHANGED <<file, wrote, was>>

Say(m) == msg' = IF Variant = "quiet" THEN {m} ELSE msg \cup {m}
Write == /\ pc = "write"
         /\ \/ /\ file' = text /\ wrote' = "ok" /\ Say("written")
               /\ saved' = TRUE /\ journal' = FALSE
            \/ /\ wrote' = "error" /\ Say("can't write")
               /\ IF Variant = "early" THEN saved' = TRUE /\ journal' = FALSE
                                       ELSE UNCHANGED <<saved, journal>>
               /\ UNCHANGED file
         /\ pc' = IF Variant = "after" THEN "format" ELSE "idle"
         /\ UNCHANGED <<text, undo, fmt, was>>

Next == Type \/ Undo \/ Start \/ Format \/ Write
Spec == Init /\ [][Next]_vars /\ WF_vars(Format) /\ WF_vars(Write)

Done == pc = "idle" /\ fmt # "none"   \* right after a :w
Content == Done /\ wrote = "ok" => /\ file = text
                                   /\ text = IF fmt = "ok" THEN Fmt(was.text) ELSE was.text
Saves   == Done => wrote # "none"
ToldFmt == Done /\ fmt = "failed" => "formatter failed" \in msg
OldKept == Done /\ wrote = "error" =>
             /\ file = was.file /\ text \in {was.text, Fmt(was.text)} /\ "can't write" \in msg
             /\ (text # file => ~saved /\ journal)
Honest  == pc = "idle" /\ saved => text = file
Undone  == Done /\ fmt = "ok" /\ text # was.text => undo # <<>> /\ Head(undo) = was.text
Ends    == pc # "idle" ~> pc = "idle"
=============================================================================
