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
(*  Answered  every request is answered (applied or refused), so nothing   *)
(*            waits forever.                                               *)
(*                                                                         *)
(* Mechanism (Variant = "ok", src/lsp/lsp.c): the client keeps the version *)
(* at which it asked (the rename, the code actions, executeCommand); an    *)
(* answer's edits, and an applyEdit's that name no version, are applied    *)
(* only when the text is still at that version, else refused with          *)
(* Neovim's "Buffer ... newer than edits." (vim.lsp.util's rule for a      *)
(* versioned edit, here also for an unversioned one to the file asked    *)
(* about).  A versioned edit's own version is the base the server states.  *)
(* Each file is checked on its own (a refused one does not stop the        *)
(* others', as apply_workspace_edit()), so the model follows one file.     *)
(* Broken variants, each must fail TLC:                                    *)
(*  "noguard"   apply whatever comes (PR 205 as first submitted)           *)
(*  "neovim"    refuse only an edit that names an older version (Neovim    *)
(*              0.12's apply_text_document_edit): an unversioned one still *)
(*              lands on changed text                                      *)
(***************************************************************************)
EXTENDS Naturals

CONSTANTS N, M, Variant

\* ver: the client's text version; typed: edits made so far.
\* req: requests in flight, each [base |-> version asked at, cmd |-> is it
\*      executeCommand (whose edits come as applyEdit)].
\* out: edits on their way back, [base |-> the version they were computed
\*      for, named |-> whether they state it (documentChanges' version),
\*      asked |-> the version the client kept when asking].
VARIABLES ver, typed, asks, req, out, applied, stale
vars == <<ver, typed, asks, req, out, applied, stale>>

Init == ver = 0 /\ typed = 0 /\ asks = 0 /\ req = {} /\ out = {} /\ applied = 0 /\ stale = FALSE

Type == typed < N /\ ver' = ver + 1 /\ typed' = typed + 1
        /\ UNCHANGED <<asks, req, out, applied, stale>>

Ask(cmd) == asks < M /\ req = {} /\ asks' = asks + 1 /\ req' = {[base |-> ver, cmd |-> cmd]}
            /\ UNCHANGED <<ver, typed, out, applied, stale>>

\* The server answers a request from the version it was sent at (didChange
\* came first); a command's applyEdit may come from any later version the
\* server has seen by then.  It may or may not name the version.
Serve == \E r \in req, named \in BOOLEAN, b \in 0..ver :
           /\ b >= r.base /\ (r.cmd \/ b = r.base)
           /\ req' = req \ {r}
           /\ out' = out \cup {[base |-> b, named |-> named, asked |-> r.base]}
           /\ UNCHANGED <<ver, typed, asks, applied, stale>>

Accept(e) ==
  CASE Variant = "noguard" -> TRUE
    [] Variant = "neovim"  -> ~(e.named /\ ver > e.base)
    [] OTHER               -> (IF e.named THEN e.base ELSE e.asked) = ver

Arrive == \E e \in out :
            /\ out' = out \ {e}
            /\ IF Accept(e)
                 THEN applied' = applied + 1 /\ stale' = (stale \/ e.base # ver)
                      /\ ver' = ver + 1
                 ELSE UNCHANGED <<applied, stale, ver>>
            /\ UNCHANGED <<typed, asks, req>>

Next == Type \/ Ask(TRUE) \/ Ask(FALSE) \/ Serve \/ Arrive
Spec == Init /\ [][Next]_vars /\ WF_vars(Serve) /\ WF_vars(Arrive)

NoStale == ~stale
Answered == [](req # {} \/ out # {} => <>(req = {} /\ out = {}))
=============================================================================
