import HomerosProof.JEdit

/-! # `journal_base`'s steps: a record's part appended, or all of it taken back -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' : mem}

abbrev LEN := idOf 17
abbrev FAIL := idOf 177
abbrev failJ : statement := skip1 (.Sassign (jf 17 tulong) (tmp 17 tulong))
abbrev failR : statement := .Ssequence (.Ssequence (skip1 (.Scall (some (idOf 234)) (.Evar (idOf 128) (tfun [tint, tlong] tint)) [jf 15 tint, .Ecast (tmp 17 tulong) tlong])) .Sskip) (retS neg1)
abbrev appS (r : Nat) (a : expr) (k : Int) (rest : statement) : statement :=
  .Ssequence (.Ssequence (skip1 (.Scall (some (idOf r)) (.Evar (idOf 157) (tfun [tptr tJ, tptr tV, tint] tint)) [.Etempvar JJ (tptr tJ), a, ci k tint])) (.Sifthenelse (tmp r tint) (.Sgoto FAIL) .Sskip)) rest

/-- `fail:` the room the torn base took is given back, if the system will. -/
theorem wp_fail (O : Sys xi ge) (hj : JLayout ge) {jb : block} {y : Jr} {l : Nat} (hf : f.fn_return = tint) (hl : ∀ k, find_label FAIL f.fn_body k = some (failJ, .Kseq failR k))
    (hn : PTree.get (idOf 128) e = none) (G : Jown O.toOs m jb y) (gJ : PTree.get JJ le = some (.Vptr jb (ofs 0))) (gL : PTree.get LEN le = some (.Vlong (lr l)))
    (hq : ∀ t m', Only (JW O.toOs jb) m m' → Jown O.toOs m' jb { y with len := l } → (O.ops y.fd t = [.cut l] ∨ O.ops y.fd t = []) →
      ∃ m3, Mem.free_list m' (blocks_of_env ge e) = some m3 ∧ Q.ret t (.Vint (ir (-1))) m3) : Wp xi ge f (.Sgoto FAIL) Q e le m := by
  have ej : ∀ {le1 m1}, PTree.get JJ le1 = some (.Vptr jb (ofs 0)) → Exec.evalExpr ge e le1 m1 jE = some (.Vptr jb (ofs 0)) := fun h => by simp only [Exec.evalExpr, h]; rfl
  refine wp_goto hl ?_
  apply wp_seq; apply wp_skip
  refine wp_setJ (n := 8) hj.len G gJ rfl rfl (by decide) (by omega) (eval_tmp gL) rfl rfl (fun _ w l => G.j.putLen w l) fun m1 w1 G1 => ?_
  apply wp_seq; apply wp_seq
  refine wp_calls (O.trunc y.fd l) hn (argsC ((eval_fld hj.fd rfl (ej gJ) rfl (by omega)).trans G1.j.fd) rfl (args1 (v := .Vlong (lr l)) (eval_cast (eval_tmp gL) rfl) rfl)) rfl ?_
  rintro t v m2 ⟨w2, hops⟩
  apply wp_skip
  obtain ⟨m3, h1, h2⟩ := hq t m2 (w1.trans (sysJ w2)) (G1.sys w2) (hops.imp (·.2) (·.2))
  refine wp_ret (i := ir (-1)) hf (by simp only [Exec.evalExpr]; rfl) rfl ⟨m3, h1, ?_⟩
  show Q.ret ((E0 ++ E0) ++ ((t ++ E0) ++ E0)) _ _
  simpa only [append_E0, E0_append] using h2

/-- `if (append(j, a, k)) goto fail;` then `rest`. -/
theorem wp_app (O : Sys xi ge) (hj : JLayout ge) (ha : appendFn O.toOs) {jb vb : block} {y : Jr} {l r : Nat} {k : Int} {ps : List Pc} {a : expr} {rest : statement} (hf : f.fn_return = tint)
    (hl : ∀ k, find_label FAIL f.fn_body k = some (failJ, .Kseq failR k)) (hn : PTree.get (idOf 128) e = none) (hn' : PTree.get (idOf 157) e = none)
    (hr : [JJ, LEN].contains (idOf r) = false) (gJ : PTree.get JJ le = some (.Vptr jb (ofs 0))) (gL : PTree.get LEN le = some (.Vlong (lr l)))
    (hk : k = ps.length) (hva : Exec.evalExpr ge e le m a = some (.Vptr vb (ofs 0))) (hca : sem_cast (.Vptr vb (ofs 0)) (typeof a) (tptr tV) m = some (.Vptr vb (ofs 0)))
    (G : Given O.toOs m jb y vb 0 ps)
    (hq : ∀ t m' ms v, Only (AW O.toOs jb vb 0 ps.length) m m' → Jown O.toOs m' jb { y with len := y.len + (cat ps).length, dirty := true, ms := ms } → Put O.toOs y.fd t (cat ps) →
      Wp xi ge f rest (Q.after t) e (PTree.set (idOf r) v le) m')
    (hF : ∀ t m', Only (AW O.toOs jb vb 0 ps.length) m m' → Jown O.toOs m' jb { y with len := l } → (∃ q, q <+: cat ps ∧ (q = [] ∨ q.length < (cat ps).length) ∧ ∃ ws : List (List UInt8), ws.flatten = q ∧
        (O.ops y.fd t = ws.map .write ++ [.cut l] ∨ O.ops y.fd t = ws.map .write)) →
      ∃ m3, Mem.free_list m' (blocks_of_env ge e) = some m3 ∧ Q.ret t (.Vint (ir (-1))) m3) : Wp xi ge f (appS r a k rest) Q e le m := by
  subst hk
  have ne : ∀ {v x}, x ∈ [JJ, LEN] → PTree.get x (set_opttemp (some (idOf r)) v le) = PTree.get x le := fun {v x} hx => temps_gso _ _ fun h => by
    subst h; rw [List.contains_iff_mem.2 hx] at hr; cases hr
  apply wp_seq; apply wp_seq
  refine wp_calls (ha jb y vb 0 ps) hn' (argsC (eval_tmp gJ) rfl (argsC hva hca (args1 (v := .Vint (ir ps.length)) (by simp only [Exec.evalExpr]) rfl))) ⟨rfl, G⟩ ?_
  rintro t v m1 ⟨w1, h⟩
  have r1 := G.room.keep w1
  have g1 : PTree.get JJ (set_opttemp (some (idOf r)) v le) = some (.Vptr jb (ofs 0)) := (ne (.head _)).trans gJ
  have g2 : PTree.get LEN (set_opttemp (some (idOf r)) v le) = some (.Vlong (lr l)) := (ne (.tail _ (.head _))).trans gL
  rcases h with ⟨rfl, hput, ms, hJ⟩ | ⟨rfl, q, l', ⟨ws, ho, hws⟩, h1, h2, hJ⟩
  · refine wp_if (v := .Vint (ir 0)) (b := false) (eval_tmp (got_call _ _ _)) ((rfl : _ = some (!Lib.Integers.Int.eq (ir 0) Lib.Integers.Int.zero)).trans (by decide +kernel)) ?_
    apply wp_skip
    have := hq t m1 ms (.Vint (ir 0)) w1 ⟨hJ, r1, G.js, G.je⟩ hput
    show Wp xi ge f rest (Q.after (t ++ E0)) e _ m1
    rw [append_E0]; exact this
  · refine wp_if (v := .Vint (ir (-1))) (b := true) (eval_tmp (got_call _ _ _)) ((rfl : _ = some (!Lib.Integers.Int.eq (ir (-1)) Lib.Integers.Int.zero)).trans (by decide +kernel)) ?_
    refine wp_fail O hj hf hl hn (y := { y with len := l' }) ⟨hJ, r1, G.js, G.je⟩ g1 g2 fun t2 m2 w2 G2 ho2 => ?_
    obtain ⟨m3, h3, h4⟩ := hF (t ++ t2) m2 (w1.trans (w2.mono fun _ _ h => h.elim .inl fun h => .inr (h.elim .inl fun h => .inr (.inr h)))) G2 ⟨q, h1, h2, ws, hws, by
      rw [O.app, ho]; exact ho2.imp (fun h => by rw [h]) fun h => by rw [h, List.append_nil]⟩
    exact ⟨m3, h3, h4⟩

end Homeros.Reader
