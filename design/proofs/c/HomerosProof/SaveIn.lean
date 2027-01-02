import HomerosProof.Begin

/-! # `save_in_place` of src/file/file.c, whole: each of its runs is a run of the model -/

namespace Homeros.Reader.Sv

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {Q : Post} {e : env} {le : temp_env} {m m' m₀ m₁ : mem}

theorem opt_gss (k : ident) (v : val) (l : temp_env) : PTree.get k (set_opttemp (some k) v l) = some v := temps_gss _ _ _

abbrev pathE : expr := tmp 147 (tptr tschar)
abbrev openI : statement := .Ssequence (skip1 (.Scall (some (idOf 215)) (.Evar (idOf 104) (vfun [tptr tschar, tint] tint)) [pathE, .Ebinop .Oor (ci 2 tint) (ci 524288 tint) tint])) (.Sset (idOf 136) (tmp 215 tint))
abbrev badI : statement := skip1 (.Sifthenelse (.Ebinop .Olt (tmp 136 tint) (ci 0 tint) tint) (retI 3) .Sskip)
abbrev lookI : statement := .Ssequence (statS 216) (.Sifthenelse (tmp 216 tint) (.Sgoto (idOf 158)) .Sskip)
abbrev diffI : statement := .Ssequence (diffS (tmp 132 (tptr tFid)) (fidE 152) 218 217) (.Sifthenelse (tmp 217 tint) shut1 .Sskip)
abbrev makeI : statement := .Ssequence (skip1 (.Scall (some (idOf 219)) (.Evar (idOf 79) (tfun [tptr tschar, tptr tschar, tulong] tint)) [pathE, bakE, .Esizeof (.Tarray tschar (zOfInt 4096) at0) tulong])) (.Sset (idOf 95) (tmp 219 tint))
abbrev backedI : statement := skip1 (.Sset (idOf 154) (.Ebinop .Oge (tmp 95 tint) (ci 0 tint) tint))
abbrev bareI : statement := .Ssequence (skip1 (.Sifthenelse (.Eunop .Onotbool (tmp 154 tint) tint) (skip1 (.Sset (idOf 220) (notC 148))) (.Sset (idOf 220) (ci 0 tint)))) (.Sifthenelse (tmp 220 tint) (.Sgoto (idOf 158)) .Sskip)
abbrev restI : statement := .Ssequence backS (.Ssequence chainF undoS)

kernel_rfl inplace_body : fl.body.save_in_place = .Ssequence openI (.Ssequence badI (.Ssequence lookI (.Ssequence (identS (fidE 152)) (.Ssequence diffI (.Ssequence makeI (.Ssequence backedI (.Ssequence bareI restI)))))))

theorem inplace_label (k : cont) : find_label (idOf 158) fl.fn.save_in_place.fn_body k = some (errJ, .Kseq (retI 3) k) := by rw [fl.fn.save_in_place.fn_body_eq, inplace_body]; rfl

section
variable {O : Fs xi ge} {T : FText xi ge} {a : Arg} {V : ident → block} {fd i : Nat} (C : Cx O T a e m₀ m₁ V fd)
include C

theorem At.wr (h : At O a m₀ m₁ V fd i le m) {x n} (hx : x ∈ vars) (w : Wrote (V x.1) 0 n m m') : At O a m₀ m₁ V fd i le m' := by
  have hf : O.open_ m' = O.open_ m := O.keep' w fun _ q => (C.F.var hx).1 q.1.symm
  exact ⟨h.I.wr C.F w (.inl ⟨x, hx, rfl⟩) (C.F.var hx).1 (C.F.var hx).2, h.tmp, by rw [hf]; exact h.fd_, h.seen.keep w fun _ _ q => C.F.lcl.old C.vid hx q.1.symm⟩

/-- From the copy's making on: the identity is acceptable. -/
theorem wp_make (N : Fns O T) (h : At O a m₀ m₁ V fd i le m) {y : Fid} (hb : IdAt m (V (idOf 152)) (some y)) (hy : FidOk y) (h0 : O.open_ m fd = some (i, 0)) :
    Wp xi ge fl.fn.save_in_place (.Ssequence makeI (.Ssequence backedI (.Ssequence bareI restI))) { normal := fun _ _ _ _ => False, ret := Res O a m₀ (.held i y) } e le m := by
  have h142 : ((idOf 152, tFid) : ident × type) ∈ vars := by decide
  have hpv : Mem.valid_block m₀ a.pb := C.P.path.1.valid (by simp)
  have hstr : Str m a.pb a.path := h.I.str C.F C.P.path hpv fun i q => by
    rcases q with (q | q) | q | q
    · exact C.P.ps.1 q
    · exact C.P.ps.2.1 q
    · exact C.P.ps.2.2.1 q.1
    · exact C.P.ps.2.2.2 q.1
  apply wp_seq; apply wp_seq
  refine wp_calls (C.A.backup a.pb (V (idOf 151)) a.path) (C.no (by decide)) (argsC (eval_tmp (h.tmp (idOf 147, .Vptr a.pb (ofs 0)) (by simp [base]))) rfl (argsC (eval_array (C.F.lcl.get _ vb)) rfl
      (args1 (v := .Vlong (lr (4096 : Nat))) (by simp only [Exec.evalExpr]; rfl) rfl)))
    ⟨rfl, hstr, h.I.room C.F vb rfl, C.F.lcl.old hpv vb, (C.F.var vb).1, (C.F.var vb).2⟩ ?_
  rintro t v m1 ⟨s, hv⟩
  have hbk : IdAt m1 (V (idOf 152)) (some y) := hb.keep s.only fun _ _ q => by
    rcases q with (q | q) | q
    · exact (C.F.var h142).1 q
    · exact (C.F.var h142).2 q
    · exact absurd (C.F.lcl.inj _ h142 _ vb q.1) (by decide)
  refine wp_set (v := v) (eval_tmp (temps_gss _ _ _)) ?_
  apply wp_seq; apply wp_seq; apply wp_skip
  rcases hv with ⟨rfl, ⟨b, a1⟩, o1⟩ | ⟨fb, j, b, rfl, n, a1, hbp, hs⟩
  · have h1 := ((((h.sy' C s ⟨_, vb, rfl⟩ fun g _ => by rw [o1]).set (idOf 219) (.Vint (ir (-1))) (by simp [base]; decide)).set (idOf 95) (.Vint (ir (-1))) (by simp [base]; decide)).set (idOf 154) (Val.of_bool false) (by simp [base]; decide))
    refine wp_set (v := Val.of_bool false) (eval_bin (eval_tmp (temps_gss _ _ _)) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) (ge0 (z := -1) (by decide) (by decide))) ?_
    apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_if (b := true) (eval_not (b := false) (temps_gss _ _ _)) (Exec.bool_of_bool _ _ _) ?_
    apply wp_seq; apply wp_skip
    refine wp_set (eval_notC (h1.tmp (idOf 148, Val.of_bool a.force) (by simp [base]))) ?_
    have h2 := h1.set (idOf 220) (Val.of_bool (!a.force)) (by simp [base]; decide)
    refine wp_if (eval_tmp (temps_gss _ _ _)) (Exec.bool_of_bool _ _ _) ?_
    cases hf : a.force with
    | false =>
      rw [hf] at h2
      exact wp_after (wp_err C inplace_label h2) fun t' v m' r => r.at t (by flat) (by rw [a1]; exact .one .nomake)
    | true =>
      rw [hf] at h2
      apply wp_skip
      apply wp_seq; apply wp_seq; apply wp_skip
      have g144 : PTree.get (idOf 154) (PTree.set (idOf 220) (Val.of_bool (!true)) (PTree.set (idOf 154) (Val.of_bool false) (PTree.set (idOf 95) (.Vint (ir (-1))) (PTree.set (idOf 219) (.Vint (ir (-1))) le)))) = some (Val.of_bool false) :=
        (temps_gso _ _ (by decide)).trans (temps_gss _ _ _)
      refine wp_if (b := false) (eval_tmp g144) (Exec.bool_of_bool _ _ _) (wp_skip ?_)
      refine wp_after (wp_fill C (k := none) (y := y) N ⟨h2, ⟨g144, by rintro _ ⟨⟩, hbk, hy⟩, fun _ => ⟨-1, by decide, by decide, ((temps_gso _ _ (by decide)).trans (temps_gso _ _ (by decide))).trans (temps_gss _ _ _)⟩⟩ (by rw [o1]; exact h0))
        fun t' v m' r => r.at t (by flat) (by rw [a1]; exact .one (.bare hf))
  · have hne : fb ≠ fd := fun q => by have := n.free; rw [q, h0] at this; cases this
    have hb0 : O.open_ m₀ fb = none := by
      cases q : O.open_ m₀ fb with
      | none => rfl
      | some x => exact absurd ((h.I.fds fb (by rw [q]; simp)).symm.trans n.free) (by rw [q]; simp)
    have h1 := ((((h.sy' C s ⟨_, vb, rfl⟩ fun g hg => n.rest g (by rintro rfl; exact hg.elim (fun q => q hb0) hne)).set (idOf 219) (.Vint (ir fb)) (by simp [base]; decide)).set (idOf 95) (.Vint (ir fb)) (by simp [base]; decide)).set (idOf 154) (Val.of_bool true) (by simp [base]; decide))
    refine wp_set (v := Val.of_bool true) (eval_bin (eval_tmp (temps_gss _ _ _)) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) ((ge0 (z := fb) (by omega) (by have := n.lt; omega)).trans (by rw [decide_eq_true (by omega)]))) ?_
    apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_if (b := false) (eval_not (b := true) (temps_gss _ _ _)) (Exec.bool_of_bool _ _ _) ?_
    refine wp_set (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) ?_
    have h2 := h1.set (idOf 220) (.Vint (ir 0)) (by simp [base]; decide)
    refine wp_if (b := false) (eval_tmp (temps_gss _ _ _)) rfl (wp_skip ?_)
    refine wp_after (wp_back C (k := ⟨b, j, true⟩) (y := y) (fb := fb) N ⟨⟨h2, ⟨(temps_gso _ _ (by decide)).trans (temps_gss _ _ _), fun c hc => by cases hc; exact hs, hbk, hy⟩, by rintro ⟨⟩⟩,
      ((temps_gso _ _ (by decide)).trans (temps_gso _ _ (by decide))).trans (temps_gss _ _ _), ⟨0, n.is_⟩, (n.rest fd hne.symm).trans h0⟩ n.is_ hne hb0) fun t' v m' r => r.at t (by flat) (by rw [a1]; exact .one (.make hbp))
end

/-- Each run is a run of the model, and the answer says where it ended. -/
theorem inplace_ok (O : Fs xi ge) (T : FText xi ge) (A : Ask O) (L : SLayout ge) (N : Fns O T) (a : Arg) : Satisfies xi ge (.Internal fl.fn.save_in_place) (placeSpec O T a) := by
  let le0 := PTree.set (idOf 150) (.Vlong (lr a.ksz)) (PTree.set (idOf 149) (.Vptr a.kb (ofs 0)) (PTree.set (idOf 148) (Val.of_bool a.force) (PTree.set (idOf 132) (.Vptr a.ib (ofs 0)) (PTree.set (idOf 94) (Val.of_bool a.dos)
    (PTree.set (idOf 85) (.Vlong (lr a.n)) (PTree.set (idOf 92) (.Vptr a.xb (ofs 0)) (PTree.set (idOf 147) (.Vptr a.pb (ofs 0)) (create_undef_temps fl.fn.save_in_place.fn_temps))))))))
  have hnd : (vars.map Prod.fst).Nodup := by decide
  refine satisfies_internal (Entry := fun _ m₀ e le m => Entered ge m₀ vars empty_env e m ∧ le = le0) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    obtain ⟨e, m1, ha, h⟩ := enter ge vars m empty_env hnd
    exact ⟨e, le0, m1, ⟨norepet_of_nodup hnd, norepet_of_nodup (by decide), fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, ha, rfl⟩, h, rfl⟩
  rintro args m₀ ⟨rfl, P⟩
  rw [triple_iff_wp]
  rintro e le m₁ ⟨hE, rfl⟩
  obtain ⟨V, L0⟩ := lcl hE hnd
  have F : Fr O vars e m₀ m₁ V (a.W O) := ⟨L0, P.sig, P.err, P.ne, fun _ _ h => .inl h⟩
  have I0 : In O vars m₀ m₁ V (a.W O) m₁ := In.first F P.er
  have hpv : Mem.valid_block m₀ a.pb := P.path.1.valid (by simp)
  have S0 : IdAt m₁ a.ib a.seen := P.seen.keep L0.ent.only fun _ _ h => h
  have B0 : Tmp le0 (base a 0).dropLast := fun x hx => by
    simp only [base, List.dropLast, List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl | rfl | rfl | rfl | rfl | rfl | rfl <;> simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
  have hstr : Str m₁ a.pb a.path := ⟨P.path.1.only L0.ent.only fun _ _ h => h, P.path.2⟩
  rw [fl.fn.save_in_place.fn_body_eq, inplace_body]
  apply wp_seq; apply wp_seq
  refine wp_callsV (A.open_ a.pb a.path 524290 (.inr rfl)) (L0.none _ (by decide)) (argsC (eval_tmp (B0 (idOf 147, .Vptr a.pb (ofs 0)) (by simp [base]))) rfl (args1 (v := .Vint (ir 524290)) (by simp only [Exec.evalExpr]; rfl) rfl)) ⟨rfl, hstr⟩ ?_
  rintro t1 v m ⟨s, hv⟩
  have S1 : IdAt m a.ib a.seen := S0.keep s.only fun _ _ q => q.elim P.is_.1 P.is_.2
  have vid : Mem.valid_block m₀ a.ib := valid_room P.rid (by omega)
  refine wp_set (v := v) (eval_tmp (opt_gss _ _ _)) ?_
  apply wp_seq; apply wp_seq; apply wp_skip
  rcases hv with ⟨rfl, a1, o1⟩ | ⟨fd, i, rfl, n, a1⟩
  · refine wp_if (b := true) (eval_bin (eval_tmp (temps_gss _ _ _)) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) (ltz (z := -1) (by decide) (by decide))) (Exec.bool_of_bool _ _ _) ?_
    refine wp_retI rfl ?_
    obtain ⟨m3, f, r⟩ := fin0 F (p := .stop .err) (v := .Vint (ir 3)) (I0.sy F s fun g _ => by rw [o1]) fun m' k _ => .inr ⟨k _ _ S1 vid, .inr ⟨rfl, .inl rfl⟩⟩
    exact ⟨m3, f, r.at t1 (by flat) (by rw [a1]; exact .one .noopen)⟩
  refine wp_if (b := false) (eval_bin (eval_tmp (temps_gss _ _ _)) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) ((ltz (z := fd) (by omega) (by have := n.lt; omega)).trans (by rw [decide_eq_false (by omega)]))) (Exec.bool_of_bool _ _ _) (wp_skip ?_)
  have hfr : O.open_ m₀ fd = none := by
    cases q : O.open_ m₀ fd with
    | none => rfl
    | some x => exact absurd ((I0.fds fd (by rw [q]; simp)).symm.trans n.free) (by rw [q]; simp)
  have C : Cx O T a e m₀ m₁ V fd := ⟨F, P, A, L, hfr⟩
  have hst : ((idOf 131, tSt) : ident × type) ∈ vars := by decide
  have h142 : ((idOf 152, tFid) : ident × type) ∈ vars := by decide
  have h : At O a m₀ m₁ V fd i (PTree.set (idOf 136) (.Vint (ir fd)) (PTree.set (idOf 215) (.Vint (ir fd)) le0)) m :=
    ⟨I0.sy F s fun g hg => n.rest g (by rintro rfl; exact hg hfr), fun x hx => by
      simp only [base, List.mem_cons, List.not_mem_nil, or_false] at hx
      rcases hx with rfl | rfl | rfl | rfl | rfl | rfl | rfl | rfl | rfl <;> simp (config := {decide := true}) only [le0, temps_gso, temps_gss], ⟨0, n.is_⟩, S1⟩
  have P1 : Path a.Go .start (O.acts t1) (.opened i) := by rw [a1]; exact .one .openf
  -- its identity
  apply wp_seq; apply wp_seq
  refine wp_calls (A.fstat fd i 0 (V (idOf 131))) (C.no (by decide)) (argsC (eval_tmp (h.tmp (idOf 136, .Vint (ir fd)) (by simp [base]))) rfl (args1 (eval_addr' (C.F.lcl.get _ hst)) rfl))
    ⟨rfl, n.is_, h.I.room C.F hst (congrArg intOfZ C.L.stsize), (C.F.var hst).1, (C.F.var hst).2⟩ ?_
  rintro t2 v m2 ⟨s2, o2, hv2⟩
  have h2 := (h.sy' C s2 ⟨_, hst, rfl⟩ fun g _ => by rw [o2]).set (idOf 216) v (by simp [base]; decide)
  rcases hv2 with ⟨rfl, a2⟩ | ⟨y, rfl, a2, hS⟩
  · refine wp_if (v := .Vint (ir (-1))) (b := true) (eval_tmp (opt_gss _ _ _)) rfl ?_
    exact wp_after (wp_err C inplace_label h2) fun t' v m' r => r.at (t1 ++ t2) (by flat) (P1.and (by rw [a2]; exact .one .nostat))
  refine wp_if (v := .Vint (ir 0)) (b := false) (eval_tmp (opt_gss _ _ _)) rfl (wp_skip ?_)
  apply wp_seq
  refine wp_calls (N.ident (V (idOf 131)) (V (idOf 152)) y) (C.no (by decide)) (argsC (eval_addr' (C.F.lcl.get _ hst)) rfl (args1 (eval_addr' (C.F.lcl.get _ h142)) rfl))
    ⟨rfl, hS, h2.I.room C.F h142 (congrArg intOfZ C.L.fsize), fun q => absurd (C.F.lcl.inj _ hst _ h142 q) (by decide)⟩ ?_
  rintro t3 v m3 ⟨rfl, w3, hI⟩
  have h3 := h2.wr C h142 w3
  have o3 : O.open_ m3 fd = some (i, 0) := by rw [O.keep' w3 fun _ q => (C.F.var h142).1 q.1.symm, o2]; exact n.is_
  apply wp_seq; apply wp_seq
  refine wp_diff C h3 (eval_tmp (h3.tmp (idOf 132, .Vptr a.ib (ofs 0)) (by simp [base]))) (eval_addr' (C.F.lcl.get _ h142)) rfl rfl h3.seen hI P.ok (fun z q => id_lit q ▸ hS.ok) fun v => ?_
  have h4 : At O a m₀ m₁ V fd i (PTree.set (idOf 217) (Val.of_bool (!a.force && !decide (a.seen = some y))) (if a.force then PTree.set (idOf 216) (.Vint (ir 0)) (PTree.set (idOf 136) (.Vint (ir fd)) (PTree.set (idOf 215) (.Vint (ir fd)) le0)) else
      PTree.set (idOf 218) v (PTree.set (idOf 216) (.Vint (ir 0)) (PTree.set (idOf 136) (.Vint (ir fd)) (PTree.set (idOf 215) (.Vint (ir fd)) le0))))) m3 := by
    cases a.force
    · exact (h3.set _ _ (by simp [base]; decide)).set _ _ (by simp [base]; decide)
    · exact h3.set _ _ (by simp [base]; decide)
  refine wp_if (eval_tmp (temps_gss _ _ _)) (Exec.bool_of_bool _ _ _) ?_
  by_cases hF : Disk.Fine a.seen (a.force = true) (some y)
  · have hb : (!a.force && !decide (a.seen = some y)) = false := by
      rcases hF with q | q | q
      · cases q
      · rw [q]; rfl
      · rw [decide_eq_true q.symm]; simp
    rw [hb] at h4 ⊢
    exact wp_skip (wp_after (wp_make C N h4 hI hS.ok o3) fun t' v m' r => r.at (t1 ++ t2) (by flat) (P1.and (by rw [a2]; exact .one (.held hF))))
  · have hb : (!a.force && !decide (a.seen = some y)) = true := by
      have q1 : a.force = false := by cases q : a.force with
        | false => rfl
        | true => exact absurd (.inr (.inl q)) hF
      rw [q1, decide_eq_false fun q => hF (.inr (.inr q.symm))]; rfl
    rw [hb] at h4 ⊢
    exact wp_after (wp_shut1 C h4) fun t' v m' r => r.at (t1 ++ t2) (by flat) (P1.and (by rw [a2]; exact .one (.other hF)))

#print axioms inplace_ok

end Homeros.Reader.Sv
