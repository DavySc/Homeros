#!/usr/bin/env bash
# The reviewer's seven planted errors in the models' check (run from the repo's
# root, tlc on PATH).  Expected with check.sh as of 2ab39e28: the first three
# exit 0 (not caught), the last four exit 1.
P="python3 $(dirname "$0")/plant.py"
$P p1-invariant-dropped Save_ok.cfg "INVARIANTS Whole NoLoss" "INVARIANTS Whole" -- Save_ok.cfg
$P p1b-properties-dropped Save_ok.cfg "PROPERTIES GoneWritten Ends
" "" -- Save_ok.cfg
# "stop" no longer ends a run at an error, but sends a batch twice: it still
# fails Safe, now for Once and not for Complete
$P p2-other-reason SqlSess.tla '(error /\ Variant = "stop")' '(error /\ Variant = "stopx")' SqlSess.tla 'IF Variant = "resend" /\ srv' 'IF Variant \in {"resend", "stop"} /\ srv' -- SqlSess_stop.cfg SqlSess_ok.cfg SqlSess_resend.cfg
$P p4-variant-gone SaveAll.tla 'Variant = "clean"' 'Variant = "cleanx"' -- SaveAll_clean.cfg
$P p5-more-states Quit_ok.cfg "Edits = 5" "Edits = 6" -- Quit_ok.cfg
$P p6-no-count Quit_ok.cfg "expect: pass 102" "expect: pass" -- Quit_ok.cfg
$P p7-parse-error Quit.tla "Kept == jrn = mod" "Kept == jrn = mod \\ {}x" -- Quit_ok.cfg Quit_journals.cfg
