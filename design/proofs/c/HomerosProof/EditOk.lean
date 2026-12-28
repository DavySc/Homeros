import HomerosProof.Edit

/-! # `replay`: one edit record does what the format says -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv}

/-! ## The text, assumed: src/text/text.c is a later stage's -/

/-- What `replay` needs of the text.  `Is m x t`: the `Text` at `x` holds `t`;
`foot m x`: the blocks it is made of. -/
structure TextLib (xi : ExternalCalls) (ge : genv) where
  Is : mem → block → List UInt8 → Prop
  foot : mem → block → block → Prop
  short : ∀ {m x t}, Is m x t → t.length < 2 ^ 64
  keep : ∀ {m m' x t}, Is m x t → Mem.unchanged_on (fun b _ => foot m x b) m m' → Is m' x t ∧ ∀ b, foot m' x b ↔ foot m x b
  len : ∀ x t, Calls xi ge jr.id.text_len [tptr tText] tulong
    { pre := fun args m => args = [.Vptr x (ofs 0)] ∧ Is m x t
      post := fun _ m tr v m' => tr = E0 ∧ m' = m ∧ v = .Vlong (lr t.length) }
  delete : ∀ x t (p n : Nat), Calls xi ge jr.id.text_delete [tptr tText, tulong, tulong] tint
    { pre := fun args m => args = [.Vptr x (ofs 0), .Vlong (lr p), .Vlong (lr n)] ∧ Is m x t ∧ p ≤ t.length ∧ n ≤ t.length - p
      post := fun _ m tr v m' => tr = E0 ∧ Mem.unchanged_on (fun b _ => ¬ foot m x b) m m' ∧
        (∀ b, foot m' x b → foot m x b ∨ ¬ Mem.valid_block m b) ∧
        (v = .Vint (ir 0) ∧ Is m' x (t.take p ++ t.drop (p + n)) ∨ v = .Vint (ir (-1)) ∧ Is m' x t) }
  insert : ∀ x t (p : Nat) ib io s, Calls xi ge jr.id.text_insert [tptr tText, tulong, tptr tschar, tulong] tint
    { pre := fun args m => args = [.Vptr x (ofs 0), .Vlong (lr p), .Vptr ib (ofs io), .Vlong (lr s.length)] ∧ Is m x t ∧ p ≤ t.length ∧
        Held m ib io s ∧ ¬ foot m x ib ∧ io + s.length < 2 ^ 64
      post := fun _ m tr v m' => tr = E0 ∧ Mem.unchanged_on (fun b _ => ¬ foot m x b) m m' ∧
        (∀ b, foot m' x b → foot m x b ∨ ¬ Mem.valid_block m b) ∧
        (v = .Vint (ir 0) ∧ Is m' x (t.take p ++ s ++ t.drop p) ∨ v = .Vint (ir (-1)) ∧ Is m' x t) }

/-! ## The format of one edit -/

/-- Four bytes, or eight, of `s` from `a`. -/
abbrev at4 (s : List UInt8) (a : Nat) : Nat := num ((s.drop a).take 4)
abbrev at8 (s : List UInt8) (a : Nat) : Nat := num ((s.drop a).take 8)

abbrev ePos (s : List UInt8) := at8 s 0
abbrev eDel (s : List UInt8) := at8 s 8
abbrev eLen (s : List UInt8) := at8 s 16
abbrev eSt (s : List UInt8) := at4 s 24
abbrev eIns (s : List UInt8) := (s.drop 28).take (eLen s)

/-- The sum over a record's bytes. -/
def sum0 (s : List UInt8) : BitVec 32 := Hash.hash 2166136261#32 s

/-- `s` starts with an edit that is whole and applies to `t`. -/
structure Edit (s t : List UInt8) : Prop where
  whole : 28 + eLen s + 4 ≤ s.length
  sum : BitVec.ofNat 32 (at4 s (28 + eLen s)) = sum0 (s.take (28 + eLen s))
  pos : ePos s ≤ t.length
  del : eDel s ≤ t.length - ePos s

def splice (t : List UInt8) (pos ndel : Nat) (ins : List UInt8) : List UInt8 := t.take pos ++ ins ++ t.drop (pos + ndel)

/-! ## Pointer arithmetic -/

theorem ptr_sub (a k : Nat) (h : k ≤ a) : Ptrofs.sub (ofs a) (ofs k) = ofs (a - k) := by
  apply bvp_inj.1
  rw [bvp_sub, bvp_repr, bvp_repr, bvp_repr, intOfZ_zOfInt, intOfZ_zOfInt, intOfZ_zOfInt, BitVec.sub_eq_add_neg,
    ← BitVec.ofInt_neg, ← BitVec.ofInt_add]; congr 1; omega

theorem ptr_diff {m : mem} (b : block) (x y : Nat) (h : y ≤ x) :
    sem_binary_operation ge.genv_cenv .Osub (.Vptr b (ofs x)) (tptr tschar) (.Vptr b (ofs y)) (tptr tschar) m = some (.Vlong (lr (x - y : Nat))) := by
  have e1 : ∀ w : ptrofs, Ptrofs.divs w (Ptrofs.repr (zOfInt 1)) = w := fun w => by
    have hq : ∀ z : Z, ZArith.BinInt.Z.quot z (zOfInt 1) = z := fun z => by
      apply intOfZ_injective
      simp only [ZArith.BinInt.Z.quot, intOfZ_zOfInt]; exact Int.tdiv_one _
    apply bvp_inj.1
    show toBV (WordCore.repr _ (ZArith.BinInt.Z.quot (WordCore.signed w) (zOfInt 1))) = _
    rw [hq, toBV_repr, intOfZ_signed (by decide)]; exact BitVec.ofInt_toInt
  show (if _ then _ else none) = _
  rw [ite_eq_left (decide_eq_true (rfl : b = b))]
  show some (Vptrofs (Ptrofs.divs (Ptrofs.sub (ofs x) (ofs y)) (Ptrofs.repr (zOfInt 1)))) = _
  rw [e1, ptr_sub _ _ h]
  show some (Common.Values.val.Vlong (Ptrofs.to_int64 _)) = _
  congr 2
  apply bv64_inj.1
  rw [show ∀ w, Ptrofs.to_int64 w = Int64.repr (Ptrofs.unsigned w) from fun _ => rfl, bv64_repr, bv64_repr, intOfZ_Ptrofs_unsigned,
    bvp_repr, intOfZ_zOfInt]
  exact ofInt_toNat _

theorem ptr_minus4 {m : mem} (b : block) (x : Nat) (h : 4 ≤ x) :
    sem_binary_operation ge.genv_cenv .Osub (.Vptr b (ofs x)) (tptr tschar) (.Vint (ir 4)) tint m = some (.Vptr b (ofs (x - 4))) := by
  rw [show sem_binary_operation ge.genv_cenv .Osub (.Vptr b (ofs x)) (tptr tschar) (.Vint (ir 4)) tint m =
    some (.Vptr b (Ptrofs.sub (ofs x) (ofs 4))) from rfl, ptr_sub _ _ h]

/-! ## `if (a || b) return` -/

theorem wp_thenRet {f : function} {Q : Post} {e : env} {le : temp_env} {m : mem} {t : Nat} {r : expr} {p : Bool}
    (hg : PTree.get (idOf t) le = some (Val.of_bool p)) (h1 : p = true → Wp xi ge f (skip1 (.Sreturn (some r))) Q e le m)
    (h2 : p = false → Q.normal E0 e le m) : Wp xi ge f (thenRet t r) Q e le m := by
  refine wp_if (v := Val.of_bool p) (b := p) (eval_tmp hg) (by simp [typeof]) ?_
  cases p with
  | true => exact h1 rfl
  | false => exact wp_skip (h2 rfl)

/-- `t = a || b`, `b` only looked at when `a` is false. -/
theorem wp_orS {f : function} {Q : Post} {e : env} {le : temp_env} {m : mem} {t : Nat} {a b : expr} {p q : Bool}
    (ha : Exec.evalExpr ge e le m a = some (Val.of_bool p)) (hta : typeof a = tint) (htb : typeof b = tint)
    (hb : p = false → Exec.evalExpr ge e le m b = some (Val.of_bool q))
    (h : Q.normal E0 e (PTree.set (idOf t) (Val.of_bool (p || q)) le) m) : Wp xi ge f (orS t a b) Q e le m := by
  refine wp_if (v := Val.of_bool p) (b := p) ha (by rw [hta]; simp) ?_
  cases p with
  | true => exact wp_set (v := .Vint (ir 1)) (by simp only [Exec.evalExpr]) h
  | false =>
    apply wp_seq; apply wp_skip
    exact wp_set (v := Val.of_bool q) (eval_cast (hb rfl) (by rw [htb]; cases q <;> rfl)) h

/-! ## Where everything is -/

structure Blk where
  (r e st s j t x u : block)
  (to uo : Nat)

/-- `replay`'s own variables. -/
def Blk.ours (B : Blk) (b : block) : Prop := b = B.r ∨ b = B.e ∨ b = B.st ∨ b = B.s

structure Apart (B : Blk) : Prop where
  er : B.e ≠ B.r
  tr : B.st ≠ B.r
  sr : B.s ≠ B.r
  te : B.st ≠ B.e
  se : B.s ≠ B.e
  st : B.s ≠ B.st
  j : ¬ B.ours B.j
  t : ¬ B.ours B.t
  u : ¬ B.ours B.u
  ju : B.j ≠ B.u
  tu : B.t ≠ B.u
  ualign : B.uo % 4 = 0
  ufit : B.uo + 4 < 2 ^ 64
  tfit : B.to + 8 < 2 ^ 64

variable (T : TextLib xi ge)

/-- Between two records: the bytes `s` are still to be read, and the text is `t`. -/
structure Here (B : Blk) (m : mem) (so : Nat) (s t : List UInt8) : Prop where
  rd : Rd m B.r 0 B.j so s true
  re : Room m B.e 0 24
  rst : Room m B.st 0 4
  rs : Room m B.s 0 4
  ru : Room m B.u B.uo 4
  tp : Mem.load Mptr m B.t (zOfInt B.to) = some (.Vptr B.x (ofs 0))
  text : T.Is m B.x t
  clear : ∀ b, B.ours b ∨ b = B.j ∨ b = B.t ∨ b = B.u → ¬ T.foot m B.x b

/-- What one round may change. -/
structure Moved (B : Blk) (m m' : mem) : Prop where
  rest : Mem.unchanged_on (fun b i => Mem.valid_block m b ∧ ¬ B.ours b ∧ ¬ T.foot m B.x b ∧ ¬ Span B.u B.uo 4 b i) m m'
  perm : ∀ b i k p, Mem.valid_block m b → ¬ T.foot m B.x b → Mem.perm m b i k p → Mem.perm m' b i k p
  grown : ∀ b, T.foot m' B.x b → T.foot m B.x b ∨ ¬ Mem.valid_block m b

/-- The parameters keep their values. -/
def Params (le le' : temp_env) : Prop :=
  ∀ i ∈ [jr.id.b, jr.id.file, TP, jr.id.state, jr.id.id, jr.id.end], PTree.get i le' = PTree.get i le

theorem Params.set {le le' : temp_env} (h : Params le le') {i : ident} (v : val)
    (hi : ∀ j ∈ [jr.id.b, jr.id.file, TP, jr.id.state, jr.id.id, jr.id.end], j ≠ i) : Params le (PTree.set i v le') :=
  fun j hj => by rw [temps_gso _ _ (hi j hj)]; exact h j hj

/-! ## Reading the head -/

section
variable {f : function} {Q : Post} {e : env} {le : temp_env} {m : mem} {B : Blk} {so : Nat} {s : List UInt8}

theorem eval_ok {k : Bool} {s : List UInt8} {so : Nat} (hl : Layout ge) (hv : Locals e B.r B.e B.st B.s) (hr : Rd m B.r 0 B.j so s k) :
    Exec.evalExpr ge e le m (.Eunop .Onotbool kX tint) = some (Val.of_bool (!k)) := by
  have := rval (le := le) (m := m) (t := tint) (isRd_var hv.r) hl.ok rfl (by omega)
  rw [show (0 + 16 : Nat) = 0 + 16 from rfl, hr.ok] at this
  exact eval_un this (by cases k <;> rfl)

theorem eval_n {k : Bool} {s : List UInt8} {so : Nat} (hl : Layout ge) (hv : Locals e B.r B.e B.st B.s) (hr : Rd m B.r 0 B.j so s k) :
    Exec.evalExpr ge e le m nX = some (.Vlong (lr s.length)) := by
  rw [rval (le := le) (m := m) (t := tulong) (isRd_var hv.r) hl.n rfl (by omega)]; exact hr.n

theorem eval_p {k : Bool} {s : List UInt8} {so : Nat} (hl : Layout ge) (hv : Locals e B.r B.e B.st B.s) (hr : Rd m B.r 0 B.j so s k) :
    Exec.evalExpr ge e le m pX = some (.Vptr B.j (ofs so)) := by
  rw [rval (le := le) (m := m) (t := tptr tschar) (isRd_var hv.r) hl.p rfl (by omega)]; exact hr.p

abbrev Ours (B : Blk) : block → Z → Prop := fun b _ => B.ours b

/-- `take(&r, e, 24); take(&r, &st, 4);` -/
theorem wp_head {rest : statement} (ht : takeFn xi ge) (hv : Locals e B.r B.e B.st B.s) (ha : Apart B)
    (hr : Rd m B.r 0 B.j so s true) (re : Room m B.e 0 24) (rst : Room m B.st 0 4)
    (hq : ∀ m', Only (Ours B) m m' →
      (28 ≤ s.length → Rd m' B.r 0 B.j (so + 28) (s.drop 28) true ∧ Held m' B.e 0 (s.take 24) ∧ Held m' B.st 0 ((s.drop 24).take 4)) →
      (s.length < 28 → ∃ so' s', Rd m' B.r 0 B.j so' s' false) → Wp xi ge f rest Q e le m') :
    Wp xi ge f (.Ssequence take3 (.Ssequence takeSt rest)) Q e le m := by
  have hje : B.e ≠ B.j := fun h => ha.j (.inr (.inl h.symm))
  have hjt : B.st ≠ B.j := fun h => ha.j (.inr (.inr (.inl h.symm)))
  apply wp_seq
  refine wp_takeS (ob := B.e) (n := 24) ht hv hr (eval_arr hv.arr) rfl (vn := .Vlong (lr 24)) (by simp only [Exec.evalExpr]; rfl) rfl re
    ha.er hje (by omega) fun m1 hO1 hR1 => ?_
  have hW1 : Only (Ours B) m m1 := hO1.mono fun b i h => h.elim (fun h => .inl h.1) fun h => .inr (.inl h.1)
  apply wp_seq
  by_cases h24 : 24 ≤ s.length
  · simp only [after, h24, decide_true, Bool.and_true, ite_true] at hR1
    refine wp_takeS (ob := B.st) (n := 4) ht hv hR1.1 (eval_addr hv.st) rfl (vn := .Vint (ir 4)) (by simp only [Exec.evalExpr]) rfl (rst.keep hO1)
      ha.tr hjt (by omega) fun m2 hO2 hR2 => ?_
    refine hq m2 (hW1.trans (hO2.mono fun b i h => h.elim (fun h => .inl h.1) fun h => .inr (.inr (.inl h.1)))) (fun h28 => ?_) (fun h28 => ?_)
    · simp only [after, List.length_drop, show 4 ≤ s.length - 24 by omega, decide_true, Bool.and_true, ite_true, List.drop_drop] at hR2
      refine ⟨hR2.1, hR1.2.only hO2 fun i _ h => ?_, hR2.2⟩
      rcases h with h | h
      · exact ha.er h.1
      · exact ha.te h.1.symm
    · simp only [after, List.length_drop, show ¬ 4 ≤ s.length - 24 by omega, decide_false, Bool.and_false, Bool.false_eq_true, ite_false] at hR2
      exact ⟨_, _, hR2⟩
  · simp only [after, h24, decide_false, Bool.and_false, Bool.false_eq_true, ite_false] at hR1
    refine wp_takeS (ob := B.st) (n := 4) ht hv hR1 (eval_addr hv.st) rfl (vn := .Vint (ir 4)) (by simp only [Exec.evalExpr]) rfl (rst.keep hO1)
      ha.tr hjt (by omega) fun m2 hO2 hR2 => ?_
    refine hq m2 (hW1.trans (hO2.mono fun b i h => h.elim (fun h => .inl h.1) fun h => .inr (.inr (.inl h.1)))) (fun h28 => by omega) (fun h28 => ?_)
    simp only [after, Bool.false_and, Bool.false_eq_true, ite_false] at hR2
    exact ⟨_, _, hR2⟩
end

end Homeros.Reader
