import HomerosProof.BaseSum

/-! # `replay_base`: whose journal is it? -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

/-- `strlen`, assumed. -/
abbrev lenFn (xi : ExternalCalls) (ge : genv) : Prop := ∀ b o x y, Calls xi ge (idOf 91) [tptr tschar] tulong
  { pre := fun args m => args = [.Vptr b (ofs o)] ∧ Held m b o (x ++ 0 :: y) ∧ 0 ∉ x
    post := fun _ m tr v m' => tr = E0 ∧ m' = m ∧ v = .Vlong (lr x.length) }

/-- The journal names the file `fn`, or `fn` is empty and becomes its name. -/
def Named (fn p : List UInt8) : Prop := p = fn ∨ fn = [] ∧ p.length < 4096 ∧ 0 ∉ p

/-- The string at the file's name. -/
structure File (m : mem) (fb : block) (fo : Nat) (fn : List UInt8) : Prop where
  held : Held m fb fo (fn ++ [0])
  str : 0 ∉ fn
  room : fn = [] → Room m fb fo 4096
  short : fn.length < 4096
  fit : fo + 8192 < 2 ^ 64

/-- From here on the file's name may be written too. -/
abbrev Out.named (O : Out) (fb : block) (fo : Nat) : Out := { O with X := Span fb fo 4096 }

theorem split_zero : ∀ p : List UInt8, 0 ∈ p → ∃ x y, p = x ++ 0 :: y ∧ 0 ∉ x
  | a :: p, h => by
    by_cases ha : a = 0
    · exact ⟨[], p, by rw [ha]; rfl, by simp⟩
    · obtain ⟨x, y, h1, h2⟩ := split_zero p (by simpa [Ne.symm ha] using h)
      exact ⟨a :: x, y, by rw [h1]; rfl, by simp [Ne.symm ha, h2]⟩

theorem sval_zero (a : UInt8) : sval a = 0 ↔ a = 0 := by
  have : ∀ n : Fin 256, ((if n.val < 128 then (n.val : Int) else (n.val : Int) - 256) = 0) ↔ n.val = 0 := by decide +kernel
  exact (this ⟨a.toNat, a.toNat_lt⟩).trans ⟨fun h => UInt8.toNat_inj.1 h, fun h => by rw [h]; rfl⟩

section
variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m₁ : mem} {V : Vr → block} {O : Out} {so : Nat}
  {s : List UInt8} {k : Bool} {vs : List (Vr × List UInt8)} {ts : List (ident × val)} {fb : block} {fo po : Nat} {fn p lb : List UInt8}

theorem St.widen (h : St m₁ V O m so s k vs) (hX : ∀ b i, ¬ O.X b i) : St m₁ V (O.named fb fo) m so s k vs :=
  ⟨h.only.mono fun b i h => h.elim .inl fun h => h.elim (fun h => .inr (.inl h)) fun h => h.elim (fun h => .inr (.inr (.inl h))) fun h => absurd h (hX b i), h.rd, h.vs⟩

theorem notC (i : Int) (hi : InInt i) : sem_unary_operation .Onotbool (.Vint (ir i)) tschar m = some (Val.of_bool (decide (i = 0))) := by
  show some (Val.of_bool (!!Lib.Integers.Int.eq (ir i) (ir 0))) = _
  rw [Bool.not_not, ir_eq hi ⟨by omega, by omega⟩]

/-- `if (!*file && pl < PATH_MAX) memcpy(file, p, pl), file[pl] = 0;` -/
theorem wp_fileS {rest : statement} (C : Ctx xi ge e V O m₁) (hc : Copies xi ge) (h : St m₁ V O m so s k vs) (hX : ∀ b i, ¬ O.X b i)
    (C' : Ctx xi ge e V (O.named fb fo) m₁) (hFl : File m fb fo fn) (hpl : (.pl, lb) ∈ vs) (hll : lb.length = 8) (hln : num lb = p.length)
    (hp : Held m O.j po p) (hpf : po + p.length < 2 ^ 64) (g : Tmp le ts) (hfile : (TFILE, .Vptr fb (ofs fo)) ∈ ts) (hP : (FP, .Vptr O.j (ofs po)) ∈ ts)
    (hr : fb ≠ O.r) (h6 : (ts.map Prod.fst).contains (idOf 236) = false)
    (hq : ∀ le' m', St m₁ V (O.named fb fo) m' so s k vs → (∃ x y, Held m' fb fo (x ++ 0 :: y) ∧ 0 ∉ x ∧ x.length < 2 ^ 64 ∧ (p = x ↔ Named fn p)) → Tmp le' ts → Wp xi ge f rest Q e le' m') :
    Wp xi ge f (.Ssequence fileS rest) Q e le m := by
  have hfit := hFl.fit
  have hshort := hFl.short
  have hln64 := num_lt lb
  rw [hll] at hln64
  have hplv : Held m (V .pl) 0 lb := h.vs (.pl, lb) hpl
  have hnil : ∀ c : List UInt8, c = fn ++ [0] → ∃ a l, c = a :: l ∧ (a = 0 ↔ fn = []) := fun c hc => by
    cases hfn : fn with
    | nil => exact ⟨0, [], by rw [hc, hfn]; rfl, by simp⟩
    | cons a l => exact ⟨a, l ++ [0], by rw [hc, hfn]; rfl, by
        have := hFl.str; rw [hfn] at this; simp at this; simp; exact fun h => this.1 h.symm⟩
  have first : Exec.evalExpr ge e le m (.Eunop .Onotbool (.Ederef fileT tschar) tint) = some (Val.of_bool (decide (fn = []))) := by
    obtain ⟨a, l, hal, haz⟩ := hnil _ rfl
    have hh := hFl.held
    rw [hal] at hh
    have hd : Exec.evalExpr ge e le m (.Ederef fileT tschar) = some (.Vint (ir (sval a))) := by
      simp only [Exec.evalExpr, g _ hfile]
      show Mem.load _ _ _ (Ptrofs.unsigned _) = _
      rw [unsigned_ofs (by omega)]; exact hh.char_at (i := 0) (by simp)
    refine eval_un hd ((notC _ (sval_in _)).trans ?_)
    rw [decide_eq_decide.2 ((sval_zero a).trans haz)]
  apply wp_seq; apply wp_seq
  suffices H : ∀ {Q : Post}, (∀ le', Tmp le' ts → PTree.get (idOf 236) le' = some (Val.of_bool (decide (fn = []) && decide (p.length < 4096))) → Q.normal E0 e le' m) →
      Wp xi ge f (skip1 (.Sifthenelse (.Eunop .Onotbool (.Ederef fileT tschar) tint) (skip1 (.Sset (idOf 236) (.Ecast (.Ebinop .Olt plV (ci 4096 tint) tint) tbool)))
        (.Sset (idOf 236) (ci 0 tint)))) Q e le m by
    refine H fun le1 g1 g6 => ?_
    refine wp_if (v := Val.of_bool (decide (fn = []) && decide (p.length < 4096))) (b := decide (fn = []) && decide (p.length < 4096)) (eval_tmp g6) (by simp [typeof]) ?_
    by_cases hd : fn = [] ∧ p.length < 4096
    case neg =>
      have hd' : (decide (fn = []) && decide (p.length < 4096)) = false := by simpa using hd
      rw [hd']
      refine wp_skip (hq le1 m (h.widen hX) ⟨fn, [], hFl.held, hFl.str, by omega, ?_⟩ g1)
      exact ⟨.inl, fun h => h.elim id fun h => absurd ⟨h.1, h.2.1⟩ hd⟩
    obtain ⟨hfn, hlt⟩ := hd
    rw [decide_eq_true hfn, decide_eq_true hlt]
    have hroom := hFl.room hfn
    apply wp_seq
    obtain ⟨b, fd, hsym, hfun, hty, hS⟩ := hc
    refine wp_calls (S := copySpec fb fo O.j po p) ⟨b, fd, hsym, hfun, hty, hS fb fo O.j po p⟩ (C.inE.none _ (by decide))
      (argsC (eval_tmp (g1 _ hfile)) rfl (argsC (eval_tmp (g1 _ hP)) rfl (args1 (eval_v64 (C.inE.get .pl) hplv hll) (by rw [hln]; rfl))))
      ⟨rfl, hp, fun i hi => hroom i ⟨hi.1, by have := hi.2; omega⟩, (C'.far.x fb (zOfInt fo) ⟨rfl, by rw [Within, intOfZ_zOfInt]; omega⟩).1, by omega, hpf⟩ ?_
    rintro t v m2 ⟨rfl, -, hcp, hW⟩
    have hx := C'.far.x fb (zOfInt fo) ⟨rfl, by rw [Within, intOfZ_zOfInt]; omega⟩
    have wide : ∀ {o n : Nat} {a b : mem}, fo ≤ o → o + n ≤ fo + 4096 → Wrote fb o n a b → St m₁ V (O.named fb fo) a so s k vs → St m₁ V (O.named fb fo) b so s k vs := fun h1 h2 hW h =>
      have hr := hr.symm
      ⟨h.only.trans (hW.mono fun _ _ h => .inr (.inr (.inr ⟨h.1, by have := h.2.1; have := h.2.2; exact ⟨by omega, by omega⟩⟩))),
        ⟨hW.load h.rd.p (n := 8) rfl fun _ _ h => hr h.1, hW.load h.rd.n (n := 8) rfl fun _ _ h => hr h.1, hW.load h.rd.ok (n := 4) rfl fun _ _ h => hr h.1,
          h.rd.room.keep hW, h.rd.src.only hW fun _ _ h => hx.1 h.1.symm, h.rd.apart, h.rd.align, h.rd.fit, h.rd.fits⟩,
        fun x hx' => (h.vs x hx').only hW fun _ _ h => hx.2.2.2 _ h.1⟩
    have h2 := wide (Nat.le_refl _) (by omega) hW (h.widen hX)
    obtain ⟨m3, hs3, hW3, hz⟩ := store_zero (m := m2) (b := fb) (o := fo + p.length) fun i hi => hW.perm _ _ _ _ (hroom i ⟨by have := hi.1; omega, by have := hi.2; omega⟩)
    have h3 := wide (by omega) (by omega) hW3 h2
    have hpl2 : Held m2 (V .pl) 0 lb := h2.vs (.pl, lb) hpl
    have hfin : Held m3 fb fo (p ++ [0]) := (hcp.only hW3 fun i hi hs => by have := hi.2; have := hs.2.1; omega).append hz
    show Wp xi ge f _ _ e le1 m2
    refine wp_assign (loc := fb) (ofs := ofs (fo + p.length)) (bf := .Full) (v := .Vint (ir 0)) (v2 := .Vint (ir 0)) (m' := m3) ?_ (by simp only [Exec.evalExpr]) rfl ?_ ?_
    · have : Exec.evalExpr ge e le1 m2 (.Ebinop .Oadd fileT plV (tptr tschar)) = some (.Vptr fb (ofs (fo + p.length))) :=
        eval_bin (eval_tmp (g1 _ hfile)) (eval_v64 (C.inE.get .pl) hpl2 hll) (by rw [hln]; exact congrArg (fun x => some (Vptr fb x)) (plus_ofs fo p.length))
      simp only [Exec.evalLvalue, this]
    · show Mem.store _ _ _ (Ptrofs.unsigned _) _ = _
      rw [unsigned_ofs (by omega)]; exact hs3
    · refine hq le1 m3 h3 ?_ g1
      by_cases h0 : 0 ∈ p
      · obtain ⟨x, y, hxy, hx0⟩ := split_zero p h0
        refine ⟨x, y ++ [0], by rw [hxy] at hfin; simpa using hfin, hx0, by have := congrArg List.length hxy; simp at this; omega, fun h => absurd (h ▸ h0) hx0, fun h => ?_⟩
        rcases h with h | h
        · rw [h, hfn] at h0; cases h0
        · exact absurd h0 h.2.2
      · exact ⟨p, [], hfin, h0, by omega, fun _ => .inr ⟨hfn, hlt, h0⟩, fun _ => rfl⟩
  intro Q hQ
  apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (decide (fn = []))) (b := decide (fn = [])) first (by simp [typeof]) ?_
  by_cases hfn : fn = []
  · rw [decide_eq_true hfn] at hQ ⊢
    apply wp_seq; apply wp_skip
    refine wp_set (v := Val.of_bool (decide (p.length < 4096))) (eval_cast (eval_bin (eval_v64 (C.inE.get .pl) hplv hll) (w := .Vint (ir 4096)) (by simp only [Exec.evalExpr]) ?_) (of_boolT _))
      (hQ _ (g.set _ _ h6) (temps_gss _ _ _))
    rw [hln]; exact congrArg (fun b => some (Val.of_bool b)) (lr_ltu (a := p.length) (b := 4096) (by omega) (by decide))
  · rw [decide_eq_false hfn] at hQ ⊢
    exact wp_set (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) (hQ _ (g.set _ _ h6) (temps_gss _ _ _))

/-- `if (pl != strlen(file) || memcmp(p, file, pl)) return -1;` -/
theorem wp_nameS {rest : statement} (C : Ctx xi ge e V O m₁) (hlen : lenFn xi ge) (hf : f.fn_return = tint) (h : St m₁ V O m so s k vs)
    (hpl : (.pl, lb) ∈ vs) (hll : lb.length = 8) (hln : num lb = p.length)
    (hp : Held m O.j po p) (g : Tmp le ts) (hfile : (TFILE, .Vptr fb (ofs fo)) ∈ ts) (hP : (FP, .Vptr O.j (ofs po)) ∈ ts)
    {x y : List UInt8} (hx : Held m fb fo (x ++ 0 :: y)) (h0 : 0 ∉ x) (hxl : x.length < 2 ^ 64)
    (h8 : (ts.map Prod.fst).contains (idOf 238) = false) (h9 : (ts.map Prod.fst).contains (idOf 239) = false) (h3 : (ts.map Prod.fst).contains (idOf 240) = false)
    (hret : p ≠ x → Rets ge e Q (-1) m) (hq : ∀ le', p = x → Tmp le' ts → Wp xi ge f rest Q e le' m) :
    Wp xi ge f (.Ssequence nameS rest) Q e le m := by
  have hln64 := num_lt lb
  rw [hll] at hln64
  have hplv : Held m (V .pl) 0 lb := h.vs (.pl, lb) hpl
  apply wp_seq; apply wp_seq; apply wp_seq
  refine wp_calls (hlen fb fo x y) (C.inE.none _ (by decide)) (args1 (eval_tmp (g _ hfile)) rfl) ⟨rfl, hx, h0⟩ ?_
  rintro t v m' ⟨rfl, rfl, rfl⟩
  have g1 := g.set (idOf 238) (.Vlong (lr x.length)) h8
  have e1 : PTree.get (idOf 238) (PTree.set (idOf 238) (.Vlong (lr x.length)) le) = some (.Vlong (lr x.length)) := temps_gss _ _ _
  show Wp xi ge f _ _ e (PTree.set (idOf 238) (.Vlong (lr x.length)) le) m'
  revert g1 e1; generalize PTree.set (idOf 238) (.Vlong (lr x.length)) le = le1; intro g1 e1
  refine wp_if (v := Val.of_bool (!decide (p.length = x.length))) (b := !decide (p.length = x.length)) (eval_bin (eval_v64 (C.inE.get .pl) hplv hll) (eval_tmp e1) ?_) (by simp [typeof]) ?_
  · rw [hln]; exact (rfl : _ = some (Val.of_bool (!Lib.Integers.Int64.eq (lr p.length) (lr x.length)))).trans (by rw [lr_eq (by omega) hxl])
  by_cases hd : p.length = x.length
  case neg =>
    rw [decide_eq_false hd]
    refine wp_set (v := .Vint (ir 1)) (by simp only [Exec.evalExpr]) ?_
    exact wp_thenRet (p := true) (temps_gss _ _ _) (fun _ => wp_neg1 hf (hret fun h => hd (by rw [h]))) fun h => by cases h
  rw [decide_eq_true hd]
  refine wp_cmpS C.cmp (C.inE.none _ (by decide)) (t := 240) (x := p) (y := x) (eval_tmp (g1 _ hP)) rfl (eval_tmp (g1 _ hfile)) rfl (eval_v64 (C.inE.get .pl) hplv hll) (by rw [hln]; rfl) hp hx.split.1 hd fun i hi => ?_
  refine wp_set (v := Val.of_bool (!decide (p = x))) (eval_cast (eval_tmp (temps_gss _ _ _)) (by rw [← hi]; exact castT i)) ?_
  refine wp_thenRet (temps_gss _ _ _) (fun hb => wp_neg1 hf (hret (by simpa using hb))) fun hb => hq _ (by simpa using hb) ((g1.set _ _ h3).set _ _ h9)
end

end Homeros.Reader
