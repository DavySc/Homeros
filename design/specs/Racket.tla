-------------------------------- MODULE Racket -------------------------------
(***************************************************************************)
(* Racket's Run and interactions (src/racket/): the editor sends Run, Enter *)
(* (eval) and Ctrl-C (break) to one racket process, the bridge, over a    *)
(* pipe; the bridge runs each program, or each interaction, in a thread of *)
(* its own and tells the editor over another pipe when it is idle.  Ctrl-C *)
(* is the editor's break only while it believes something runs, else it   *)
(* stays Vim's.  Enter while a program runs is that program's input; an   *)
(* unfinished expression waits for the next Enter.                         *)
(*                                                                         *)
(* Properties, stated before the mechanism:                                *)
(*  Breakable  while a program or an interaction runs, the editor believes *)
(*             so (a Ctrl-C then reaches it);                              *)
(*  Settles    once the user stops, the editor believes nothing runs as    *)
(*             soon as nothing does (Ctrl-C is Vim's again);               *)
(*  Clean      the interactions a Run cleared never show what the program *)
(*             before it printed (PR 199's third review, T1).              *)
(*                                                                         *)
(* Mechanism (Variant = "ok"): each command the editor sends carries the   *)
(* count of commands sent; the editor believes something runs while that  *)
(* count is above the highest the bridge said it finished.  The bridge's   *)
(* loop alone changes its state: a Run shuts the last program down (its    *)
(* thread can no longer report), input fed to a running program raises the *)
(* number that program's end reports, and an unfinished expression is      *)
(* reported at once.  After shutting a program down a Run reports itself  *)
(* ("r" n); the editor drops output from its own Run until it hears that.  *)
(* Broken variants, each must fail TLC:                                    *)
(*  "nonum"  the editor believes nothing runs at any idle report: the     *)
(*           report of the interaction before a Run arrives after it       *)
(*  "own"    a program's end reports its own command, not the input it was *)
(*           fed, so the editor waits for an answer that never comes      *)
(*  "noskip" the editor shows all output after its Run: what the last     *)
(*           program printed before its shutdown is still in the pipe     *)
(***************************************************************************)
EXTENDS Naturals, Sequences

CONSTANTS N, Variant      \* N: commands the user sends at most

VARIABLES sent, done, flag, toB, toE, th, ack, fin,
          prog,      \* the bridge: the Run whose program may print (its custodian lives)
          run, skip, \* the editor: its last Run, and the Run whose report it awaits (0 none)
          old        \* the editor showed a program's output after a later Run cleared it
vars == <<sent, done, flag, toB, toE, th, ack, fin, prog, run, skip, old>>
ed == <<run, skip, old>>

Init == sent = 0 /\ done = 0 /\ flag = FALSE /\ toB = <<>> /\ toE = <<>>
        /\ th = 0 /\ ack = 0 /\ fin = FALSE /\ prog = 0 /\ run = 0 /\ skip = 0 /\ old = FALSE

Busy == IF Variant = "nonum" THEN flag ELSE sent > done   \* "nonum": a flag set by a send, cleared by any report

\* the user: F5, Enter (whole expressions or not), Ctrl-C while busy
Send(k) == sent < N /\ sent' = sent + 1 /\ flag' = TRUE /\ toB' = Append(toB, <<k, sent + 1>>)
           /\ UNCHANGED <<done, toE, th, ack, fin, prog, old>>
           /\ IF k = "run" THEN run' = sent + 1 /\ skip' = (IF Variant = "noskip" THEN 0 ELSE sent + 1)
              ELSE UNCHANGED <<run, skip>>
User == Send("run") \/ Send("eval") \/ Send("part")
        \/ (Busy /\ Len(toB) < N /\ toB' = Append(toB, <<"break", 0>>) /\ UNCHANGED <<sent, done, flag, toE, th, ack, fin, prog, run, skip, old>>)

\* the editor reads a report: idle ("i"), a Run's start ("r") or output ("o")
Hear == toE /= <<>> /\ toE' = Tail(toE) /\ UNCHANGED <<sent, toB, th, ack, fin, prog, run>>
        /\ LET k == Head(toE)[1]
               n == Head(toE)[2] IN
           \/ k = "i" /\ done' = (IF n > done THEN n ELSE done) /\ flag' = FALSE /\ UNCHANGED <<skip, old>>
           \/ k = "r" /\ skip' = (IF n = skip THEN 0 ELSE skip) /\ UNCHANGED <<done, flag, old>>
           \/ k = "o" /\ old' = (old \/ (skip = 0 /\ n < run)) /\ UNCHANGED <<done, flag, skip>>

Idle(n) == toE' = Append(toE, <<"i", n>>)

\* the bridge's loop: one command
Feed(n) == ack' = (IF Variant = "own" THEN ack ELSE n) /\ UNCHANGED <<th, toE>>   \* input to the program
Cmd == toB /= <<>> /\ toB' = Tail(toB) /\ fin' = (IF Head(toB)[1] = "run" THEN FALSE ELSE fin)
       /\ UNCHANGED <<sent, done, flag>> /\ UNCHANGED ed
       /\ LET k == Head(toB)[1]
              n == Head(toB)[2] IN
          \/ k = "run" /\ th' = n /\ ack' = n /\ prog' = n /\ toE' = Append(toE, <<"r", n>>)   \* after custodian-shutdown-all
          \/ k = "eval" /\ th = 0 /\ th' = n /\ ack' = n /\ UNCHANGED <<toE, prog>>
          \/ k = "part" /\ th = 0 /\ Idle(n) /\ ack' = n /\ UNCHANGED <<th, prog>>
          \/ k \in {"eval", "part"} /\ th /= 0 /\ Feed(n) /\ UNCHANGED prog
          \/ k = "break" /\ UNCHANGED <<th, ack, toE, prog>>   \* the program may end (Finish)

\* the running program prints (bounded, so the model is finite)
Print == th /= 0 /\ ~fin /\ Len(toE) < 2 /\ toE' = Append(toE, <<"o", prog>>)
         /\ UNCHANGED <<sent, done, flag, toB, th, ack, fin, prog>> /\ UNCHANGED ed
\* the program's thread ends (its own end, an error, a break) and waits for the loop
Finish == th /= 0 /\ ~fin /\ fin' = TRUE /\ UNCHANGED <<sent, done, flag, toB, toE, th, ack, prog>> /\ UNCHANGED ed
\* the loop hears it: the prompt, then the report
Done == fin /\ fin' = FALSE /\ th' = 0 /\ Idle(ack) /\ UNCHANGED <<sent, done, flag, toB, ack, prog>> /\ UNCHANGED ed

Next == User \/ Hear \/ Cmd \/ Print \/ Finish \/ Done
Spec == Init /\ [][Next]_vars /\ WF_vars(Hear) /\ WF_vars(Cmd) /\ WF_vars(Finish) /\ WF_vars(Done)

Breakable == th /= 0 => Busy
Settles == <>[](th = 0 /\ toB = <<>>) => <>[](~Busy)
Clean == ~old
=============================================================================
