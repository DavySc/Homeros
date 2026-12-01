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
(*             soon as nothing does (Ctrl-C is Vim's again).               *)
(*                                                                         *)
(* Mechanism (Variant = "ok"): each command the editor sends carries the   *)
(* count of commands sent; the editor believes something runs while that  *)
(* count is above the highest the bridge said it finished.  The bridge's   *)
(* loop alone changes its state: a Run shuts the last program down (its    *)
(* thread can no longer report), input fed to a running program raises the *)
(* number that program's end reports, and an unfinished expression is      *)
(* reported at once.                                                       *)
(* Broken variants, each must fail TLC:                                    *)
(*  "nonum"  the editor believes nothing runs at any idle report: the     *)
(*           report of the interaction before a Run arrives after it       *)
(*  "own"    a program's end reports its own command, not the input it was *)
(*           fed, so the editor waits for an answer that never comes      *)
(***************************************************************************)
EXTENDS Naturals, Sequences

CONSTANTS N, Variant      \* N: commands the user sends at most

VARIABLES sent, done, flag, toB, toE, th, ack, fin
vars == <<sent, done, flag, toB, toE, th, ack, fin>>

Init == sent = 0 /\ done = 0 /\ flag = FALSE /\ toB = <<>> /\ toE = <<>>
        /\ th = 0 /\ ack = 0 /\ fin = FALSE

Busy == IF Variant = "nonum" THEN flag ELSE sent > done   \* "nonum": a flag set by a send, cleared by any report

\* the user: F5, Enter (whole expressions or not), Ctrl-C while busy
Send(k) == sent < N /\ sent' = sent + 1 /\ flag' = TRUE /\ toB' = Append(toB, <<k, sent + 1>>)
           /\ UNCHANGED <<done, toE, th, ack, fin>>
User == Send("run") \/ Send("eval") \/ Send("part")
        \/ (Busy /\ Len(toB) < N /\ toB' = Append(toB, <<"break", 0>>) /\ UNCHANGED <<sent, done, flag, toE, th, ack, fin>>)

\* the editor reads an idle report
Hear == toE /= <<>>
        /\ done' = (IF Head(toE) > done THEN Head(toE) ELSE done)
        /\ flag' = FALSE
        /\ toE' = Tail(toE) /\ UNCHANGED <<sent, toB, th, ack, fin>>

Idle(n) == toE' = Append(toE, n)

\* the bridge's loop: one command
Feed(n) == ack' = (IF Variant = "own" THEN ack ELSE n) /\ UNCHANGED <<th, toE>>   \* input to the program
Cmd == toB /= <<>> /\ toB' = Tail(toB) /\ fin' = (IF Head(toB)[1] = "run" THEN FALSE ELSE fin)
       /\ UNCHANGED <<sent, done, flag>>
       /\ LET k == Head(toB)[1]
              n == Head(toB)[2] IN
          \/ k = "run" /\ th' = n /\ ack' = n /\ UNCHANGED toE
          \/ k = "eval" /\ th = 0 /\ th' = n /\ ack' = n /\ UNCHANGED toE
          \/ k = "part" /\ th = 0 /\ Idle(n) /\ ack' = n /\ UNCHANGED th
          \/ k \in {"eval", "part"} /\ th /= 0 /\ Feed(n)
          \/ k = "break" /\ UNCHANGED <<th, ack, toE>>   \* the program may end (Finish)

\* the program's thread ends (its own end, an error, a break) and waits for the loop
Finish == th /= 0 /\ ~fin /\ fin' = TRUE /\ UNCHANGED <<sent, done, flag, toB, toE, th, ack>>
\* the loop hears it: the prompt, then the report
Done == fin /\ fin' = FALSE /\ th' = 0 /\ Idle(ack) /\ UNCHANGED <<sent, done, flag, toB, ack>>

Next == User \/ Hear \/ Cmd \/ Finish \/ Done
Spec == Init /\ [][Next]_vars /\ WF_vars(Hear) /\ WF_vars(Cmd) /\ WF_vars(Finish) /\ WF_vars(Done)

Breakable == th /= 0 => Busy
Settles == <>[](th = 0 /\ toB = <<>>) => <>[](~Busy)
=============================================================================
