------------------------------ MODULE LspEdits ------------------------------
(***************************************************************************)
(* Edits a language server sends: a rename's or a code action's answer,    *)
(* and workspace/applyEdit, which a server sends while it runs a code      *)
(* action's command.  Each names places in the text as it was at some     *)
(* version (its base); the user may type between the request and the      *)
(* edits' arrival, up to N edits in all.  The server sees the client's     *)
(* versions in order (didChange before any later request on one pipe).    *)
(* At most M requests are asked, to keep the model finite.               *)
(*                                                                         *)
(* Property, stated before the mechanism:                                  *)
(*  NoStale   edits are applied only to the text at their base version:    *)
(*            a place is never taken in a text it was not computed for     *)
(*            (PR 205's review: "// ncommonst line").                      *)
(*  Whole     an answer's edits are made in all its files or in none      *)
(*            (Davy, 2026-12-23: a rename is cancelled as a whole when one *)
(*            of its files changed meanwhile; code actions and applyEdit   *)
(*            share the code, so the same here, not asked).                *)
(*  Answered  every request is answered (applied or refused), so nothing   *)
(*            waits forever.                                               *)
(*                                                                         *)
(* Mechanism (Variant = "ok", src/lsp/lsp.c): the client keeps the version *)
(* of every open file at which it asked (the rename, the code actions,     *)
(* executeCommand); an answer's edits, and an applyEdit's that name no     *)
(* version, are applied only when each text is still at that version and   *)
(* each file could be opened, both looked at before the first edit is      *)
(* made; else all are refused with                                         *)
(* Neovim's "Buffer ... newer than edits." (vim.lsp.util's rule for a      *)
(* versioned edit, here also for an unversioned one).  A versioned edit's  *)
(* own version is the base the server states.                              *)
(* Broken variants, each must fail TLC:                                    *)
(*  "noguard"   apply whatever comes (PR 205 as first submitted)           *)
(*  "neovim"    refuse only an edit that names an older version (Neovim    *)
(*              0.12's apply_text_document_edit): an unversioned one still *)
(*              lands on changed text                                      *)
(*  "each"      each file is checked on its own, a refused one does not    *)
(*              stop the others' (lsp.c today, as apply_workspace_edit())  *)
(*  "openlate"  the versions are looked at first, but a file is opened     *)
(*              when its turn comes                                        *)
(*  "askedonly" keeps only the version of the file asked about: another's  *)
(*              unversioned edits are not checked (edits_of() today)       *)
(* Residual: a file that is not open has no version; a change to it on     *)
(* disk between the server's answer and the edits is not seen.             *)
(***************************************************************************)
EXTENDS Naturals

CONSTANTS N, M, Variant

Files == 1..2   \* 1 is the file asked about

\* ver: the client's text versions; typed: edits made so far.
\* req: requests in flight, each [base |-> versions asked at, cmd |-> is it
\*      executeCommand (whose edits come as applyEdit)].
\* out: edits on their way back, [base |-> the versions they were computed
\*      for, named |-> whether they state it (documentChanges' version),
\*      asked |-> the versions the client kept when asking].
VARIABLES ver, typed, asks, req, out, stale, part
vars == <<ver, typed, asks, req, out, stale, part>>

Init == ver = [f \in Files |-> 0] /\ typed = 0 /\ asks = 0 /\ req = {} /\ out = {} /\ stale = FALSE /\ part = FALSE

Type(f) == typed < N /\ ver' = [ver EXCEPT ![f] = @ + 1] /\ typed' = typed + 1
           /\ UNCHANGED <<asks, req, out, stale, part>>

Ask(cmd) == asks < M /\ req = {} /\ asks' = asks + 1 /\ req' = {[base |-> ver, cmd |-> cmd]}
            /\ UNCHANGED <<ver, typed, out, stale, part>>

\* The server answers a request from the versions it was sent at (didChange
\* came first); a command's applyEdit may come from any later version the
\* server has seen by then.  It may or may not name the versions.
Serve == \E r \in req, named \in BOOLEAN, b \in [Files -> 0..N + M] :
           /\ \A f \in Files : b[f] >= r.base[f] /\ b[f] <= ver[f] /\ (r.cmd \/ b[f] = r.base[f])
           /\ req' = req \ {r}
           /\ out' = out \cup {[base |-> b, named |-> named, asked |-> r.base]}
           /\ UNCHANGED <<ver, typed, asks, stale, part>>

Accept(e, f) ==
  CASE Variant = "noguard" -> TRUE
    [] Variant = "neovim"  -> ~(e.named /\ ver[f] > e.base[f])
    [] Variant = "askedonly" /\ f # 1 /\ ~e.named -> TRUE
    [] OTHER               -> (IF e.named THEN e.base[f] ELSE e.asked[f]) = ver[f]

\* opens: the files that can be opened (one open already can)
Arrive == \E e \in out, opens \in SUBSET Files :
            LET good == {f \in Files : Accept(e, f)}
                done == CASE Variant = "each" -> good \cap opens
                          [] Variant = "openlate" -> IF good # Files THEN {} ELSE IF 1 \in opens THEN opens ELSE {}
                          [] OTHER -> IF good = Files /\ opens = Files THEN Files ELSE {} IN
            /\ out' = out \ {e}
            /\ stale' = (stale \/ \E f \in done : e.base[f] # ver[f])
            /\ part' = (part \/ done \notin {{}, Files})
            /\ ver' = [f \in Files |-> ver[f] + (IF f \in done THEN 1 ELSE 0)]
            /\ UNCHANGED <<typed, asks, req>>

Next == (\E f \in Files : Type(f)) \/ Ask(TRUE) \/ Ask(FALSE) \/ Serve \/ Arrive
Spec == Init /\ [][Next]_vars /\ WF_vars(Serve) /\ WF_vars(Arrive)

NoStale == ~stale
Whole == ~part
Answered == [](req # {} \/ out # {} => <>(req = {} /\ out = {}))
=============================================================================
