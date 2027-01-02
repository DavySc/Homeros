import HomerosProof.Final
import HomerosProof.Same
import HomerosProof.LMain
import HomerosProof.QMain
import HomerosProof.PMain

/-! What the proofs rest on, and that they speak of something. -/

/- All that is in HomerosProof/ comes down to Lean's own three axioms: no `sorry`, no compiled check. -/
open Lean in
run_cmd do
  let env ← getEnv
  let mut todo := #[]
  for m in env.header.moduleNames, d in env.header.moduleData do
    if m.getRoot == `HomerosProof then todo := todo ++ d.constNames.map fun c => (c, m)
  let mut seen : Std.HashSet Name := {}
  while h : todo.size > 0 do
    let (c, user) := todo[todo.size - 1]
    todo := todo.pop
    if seen.contains c then continue
    seen := seen.insert c
    let some i := env.find? c | continue
    if i matches .axiomInfo _ && !#[``propext, ``Classical.choice, ``Quot.sound].contains c then throwError "{user} uses {c}"
    todo := todo ++ i.getUsedConstantsAsSet.toArray.map fun d => (d, c)

/- The compiler takes each program: the theorems about machine code say "if it does". -/
open CompCert4Lean NautyVerified NautyVerified.Source Homeros in
#guard [(prog.fresh, prog.program), (jr.fresh, jr.program), (fl.fresh, fl.program), (rl.fresh, rl.program), (sq.fresh, sq.program), (sp.fresh, sp.program)].all fun (n, p) => (Build.compile n p) matches .ok _
