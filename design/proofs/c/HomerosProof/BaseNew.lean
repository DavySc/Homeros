import HomerosProof.BaseText

/-! # `replay_base`: its last lines -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

abbrev NULL : val := .Vlong (lr 0)

/-- The pointer `p` is `NULL`, or a text made of the blocks `F`. -/
def Was {xi ge} (T : TextLib xi ge) (m : mem) (p : val) (F : block → Prop) : Prop :=
  p = NULL ∧ (∀ b, ¬ F b) ∨ ∃ x t, p = .Vptr x (ofs 0) ∧ T.Is m x t ∧ F = T.foot m x

/-- `text_free` and `text_new`: what `replay_base` needs of them, beside `TextLib`. -/
structure TextMake {xi ge} (T : TextLib xi ge) : Prop where
  old : ∀ {m x t b}, T.Is m x t → T.foot m x b → Mem.valid_block m b
  ptr : ∀ {m x t}, T.Is m x t → Mem.weak_valid_pointer m x (Ptrofs.unsigned (ofs 0)) = true
  free : ∀ p F, Calls xi ge jr.id.text_free [tptr tT] .Tvoid
    { pre := fun args m => args = [p] ∧ Was T m p F
      post := fun _ m tr _ m' => tr = E0 ∧ Mem.unchanged_on (fun b _ => ¬ F b) m m' }
  new : ∀ b o s, Calls xi ge jr.id.text_new [tptr tschar, tulong] (tptr tT)
    { pre := fun args m => args = [.Vptr b (ofs o), .Vlong (lr s.length)] ∧ Held m b o s ∧ o + s.length < 2 ^ 64
      post := fun _ m tr v m' => tr = E0 ∧ Mem.unchanged_on (fun b _ => Mem.valid_block m b) m m' ∧
        (v = NULL ∨ ∃ x, v = .Vptr x (ofs 0) ∧ T.Is m' x s ∧ ∀ b, T.foot m' x b → ¬ Mem.valid_block m b) }

/-- Where `*t`, `*id` and `*state` are. -/
structure Dst where
  (t i u : block) (to io uo : Nat)

abbrev Dst.At (D : Dst) (b : block) (i : Z) : Prop := Span D.t D.to 8 b i ∨ Span D.i D.io 40 b i ∨ Span D.u D.uo 4 b i

structure DstOk (D : Dst) (V : Vr → block) (O : Out) : Prop where
  ti : D.t ≠ D.i
  tu : D.t ≠ D.u
  iu : D.i ≠ D.u
  v : ∀ w, V w ≠ D.t ∧ V w ≠ D.i ∧ V w ≠ D.u
  j : O.j ≠ D.t ∧ O.j ≠ D.i ∧ O.j ≠ D.u
  r : O.r ≠ D.t ∧ O.r ≠ D.i ∧ O.r ≠ D.u
  ta : D.to % 8 = 0
  ia : D.io % 8 = 0
  ua : D.uo % 4 = 0
  tf : D.to + 8 < 2 ^ 64
  jf : D.io + 40 < 2 ^ 64
  uf : D.uo + 4 < 2 ^ 64

/-- `FileId`'s fields. -/
structure IdLayout (ge : genv) : Prop where
  f0 : ∀ b o, Exec.lvalOfField ge tId (idOf 9) (.Vptr b o) = some (b, Ptrofs.add o (ofs 0), .Full)
  f1 : ∀ b o, Exec.lvalOfField ge tId (idOf 10) (.Vptr b o) = some (b, Ptrofs.add o (ofs 8), .Full)
  f2 : ∀ b o, Exec.lvalOfField ge tId (idOf 11) (.Vptr b o) = some (b, Ptrofs.add o (ofs 16), .Full)
  f3 : ∀ b o, Exec.lvalOfField ge tId (idOf 12) (.Vptr b o) = some (b, Ptrofs.add o (ofs 24), .Full)
  f4 : ∀ b o, Exec.lvalOfField ge tId (idOf 13) (.Vptr b o) = some (b, Ptrofs.add o (ofs 32), .Full)
  size : sizeof ge.genv_cenv tId = zOfInt 40
  align : alignof_blockcopy ge.genv_cenv tId = zOfInt 8

/-- The identity a base gives: `f` its four numbers, `mt` the time. -/
abbrev idFlds (f mt : List UInt8) : List (memory_chunk × Nat × val) :=
  [(.Mint64, 32, .Vlong (lr (num mt))), (.Mint64, 24, .Vlong (lr (num ((f.drop 24).take 8)))), (.Mint64, 16, .Vlong (lr (num ((f.drop 16).take 8)))),
    (.Mint64, 8, .Vlong (lr (num ((f.drop 8).take 8)))), (.Mint32, 0, .Vint (ir (num (f.take 8))))]

theorem low32 {n : Nat} (h : n < 2 ^ 64) : Lib.Integers.Int.repr (Lib.Integers.Int64.unsigned (lr n)) = ir n := by
  apply bv32_inj.1
  rw [bv32_repr, bv32_repr, intOfZ_Int64_unsigned, bv64_repr, intOfZ_zOfInt, BitVec.toNat_ofInt]
  congr 1; omega

section
variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m₁ : mem} {V : Vr → block} {O : Out}

/-- One field of the compound literal. -/
theorem wp_idf {a : expr} {i : ident} {t : type} {c : memory_chunk} {d n : Nat} {v w : val} {L : List (memory_chunk × Nat × val)} (hV : InEnv e V)
    (hi : ∀ b o, Exec.lvalOfField ge tId i (.Vptr b o) = some (b, Ptrofs.add o (ofs d), .Full)) (hc : access_mode t = .By_value c)
    (hn : intOfZ (size_chunk c) = n) (hal : d % (intOfZ (align_chunk c)).toNat = 0) (hd : d + n ≤ 40) (hr : Room m (V .c) 0 40)
    (ha : Exec.evalExpr ge e le m a = some w) (hw : sem_cast w (typeof a) t m = some v)
    (hL : Flds m (V .c) 0 L) (hb : ∀ x ∈ L, x.2.1 + 8 ≤ d ∧ intOfZ (size_chunk x.1) ≤ 8 ∧ 0 ≤ intOfZ (size_chunk x.1))
    (hq : ∀ m', Wrote (V .c) 0 40 m m' → Flds m' (V .c) 0 ((c, d, Val.load_result c v) :: L) → Q.normal E0 e le m') :
    Wp xi ge f (.Sassign (.Efield cE i t) a) Q e le m := by
  obtain ⟨m', hs, hW, h1, -⟩ := store_ok (m := m) (b := V .c) (o := 0 + d) c v hn (fun i hi => hr i ⟨by have := hi.1; omega, by have := hi.2; omega⟩) (by rw [Nat.zero_add]; exact hal)
  have hcE : Exec.evalExpr ge e le m cE = some (.Vptr (V .c) (ofs 0)) := by
    simp only [Exec.evalExpr, lval_var (show PTree.get VID e = some (V .c, tId) from hV.get .c)]; rfl
  refine wp_assign (loc := V .c) (ofs := ofs (0 + d)) (bf := .Full) (v := v) (m' := m') ?_ ha hw ?_ (hq m' (hW.mono fun _ _ h => ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩) ?_)
  · simp only [Exec.evalLvalue, hcE, typeof, hi, ofs_add]
  · simp only [typeof, Exec.assignLoc, hc]
    show Mem.store _ _ _ (Ptrofs.unsigned _) _ = _
    rw [unsigned_ofs (by omega)]; exact hs
  · intro x hx
    cases hx with
    | head => exact h1
    | tail _ hx =>
      obtain ⟨h8, h9, h0⟩ := hb x hx
      exact hW.load (hL x hx) (n := (intOfZ (size_chunk x.1)).toNat) (by omega) fun i hi hs => by have := hi.2; have := hs.2.1; omega

theorem assign_copy (hI : IdLayout ge) {m m' : mem} {b b' : block} {o : Nat} {bs : List memval} (hb : b' ≠ b) (ho : o % 8 = 0) (hf : o < 2 ^ 64)
    (hl : Mem.loadbytes m b' (zOfInt (0 : Nat)) (zOfInt (40 : Nat)) = some bs) (hs : Mem.storebytes m b (zOfInt o) bs = some m') :
    Exec.assignLoc ge.genv_cenv tId m b (ofs o) (.Vptr b' (ofs 0)) .Full = some m' := by
  have h0 : Ptrofs.unsigned (ofs 0) = zOfInt (0 : Nat) := unsigned_ofs (by omega)
  have hok : Exec.copyOk ge.genv_cenv tId b (ofs o) b' (ofs 0) := by
    refine ⟨by rw [hI.align, h0]; decide, ?_, .inl hb⟩
    rw [hI.align, unsigned_ofs hf]
    have hq : zOfInt o = ZArith.BinInt.Z.mul (zOfInt 8) (zOfInt (o / 8 : Nat)) := intOfZ_injective (by rw [intOfZ_mul, intOfZ_zOfInt, intOfZ_zOfInt, intOfZ_zOfInt]; omega)
    have hd := ZArith.Zdiv.Zdiv_unique_full (zOfInt o) (zOfInt 8) (zOfInt (o / 8 : Nat)) (zOfInt 0) (.inl ⟨by show (0 : Int) ≤ 0; omega, by show (0 : Int) < 8; omega⟩)
      (intOfZ_injective (by rw [intOfZ_add, intOfZ_mul, intOfZ_zOfInt, intOfZ_zOfInt, intOfZ_zOfInt, intOfZ_zOfInt]; omega))
    show zOfInt o = ZArith.BinInt.Z.mul _ _
    rw [← hd]; exact hq
  show (if _ then (match Mem.loadbytes _ _ _ _ with | some bytes => _ | none => none) else none) = _
  rw [ite_eq_left hok, h0, unsigned_ofs hf, hI.size, show zOfInt 40 = zOfInt (40 : Nat) from rfl, hl]
  exact hs

/-- `*id = (FileId){ (int)f[0], f[1], f[2], f[3], mt };` -/
theorem wp_idS {rest : statement} {D : Dst} {fb mtb : List UInt8} (hV : InEnv e V) (hI : IdLayout ge) (hv : ∀ w, V w ≠ D.i) (hvi : ∀ v w, V v = V w → v = w)
    (hia : D.io % 8 = 0) (hif : D.io + 40 < 2 ^ 64) (gI : PTree.get TID le = some (.Vptr D.i (ofs D.io)))
    (hc : Room m (V .c) 0 40) (hi : Room m D.i D.io 40) (hf : Held m (V .f) 0 fb) (hfl : fb.length = 32) (hm : Held m (V .mt) 0 mtb) (hml : mtb.length = 8)
    (hq : ∀ m', Only (fun b i => b = V .c ∨ Span D.i D.io 40 b i) m m' → Flds m' D.i D.io (idFlds fb mtb) → Wp xi ge f rest Q e le m') :
    Wp xi ge f (.Ssequence idS rest) Q e le m := by
  have hfv : ∀ (k : Nat) (m' : mem), k < 4 → Wrote (V .c) 0 40 m m' → Exec.evalExpr ge e le m' (at_ fA (ci k tint)) = some (.Vlong (lr (num ((fb.drop (8 * k)).take 8)))) := fun k m' hk hW => by
    have h1 : Held m' (V .f) 0 fb := hf.only hW fun _ _ h => by have := hvi _ _ h.1; cases this
    refine (eval_at (o := 0 + 8 * k) (eval_ix (eval_array (hV.get .f)) (.inr rfl) (by simp only [Exec.evalExpr]) rfl (by omega)) (by omega)).trans ?_
    have h2 : Held m' (V .f) (0 + 8 * k) ((fb.drop (8 * k)).take 8) := by
      have h3 := h1
      rw [← List.take_append_drop (8 * k) fb, ← List.take_append_drop 8 (fb.drop (8 * k))] at h3
      have := h3.split.2.split.1
      rwa [List.length_take, Nat.min_eq_left (by omega)] at this
    exact h2.load64 (by simp; omega) (by omega)
  have hn : ∀ k : Nat, num ((fb.drop (8 * k)).take 8) < 2 ^ 64 := fun k => Nat.lt_of_lt_of_le (num_lt _) (Nat.pow_le_pow_right (n := 256) (j := 8) (by omega) (by rw [List.length_take]; omega))
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  have r0 := Only.refl (Span (V .c) 0 40) m
  refine wp_idf (L := []) (n := 4) hV hI.f0 rfl rfl rfl (by omega) hc (eval_cast (hfv 0 m (by omega) r0) (w := .Vint (ir (num (fb.take 8)))) ?_) rfl (fun _ h => by cases h) (fun _ h => by cases h) fun m1 w1 l1 => ?_
  · have := hn 0
    rw [Nat.mul_zero, List.drop_zero] at this ⊢
    exact congrArg (fun x => some (Common.Values.val.Vint x)) (low32 this)
  refine wp_idf (n := 8) hV hI.f1 rfl rfl rfl (by omega) (hc.keep w1) (hfv 1 m1 (by omega) w1) rfl l1 (by simp [size_chunk]) fun m2 w2 l2 => ?_
  have w2 := w1.trans w2
  refine wp_idf (n := 8) hV hI.f2 rfl rfl rfl (by omega) (hc.keep w2) (hfv 2 m2 (by omega) w2) rfl l2 (by simp [size_chunk]) fun m3 w3 l3 => ?_
  have w3 := w2.trans w3
  refine wp_idf (n := 8) hV hI.f3 rfl rfl rfl (by omega) (hc.keep w3) (hfv 3 m3 (by omega) w3) rfl l3 (by simp [size_chunk]) fun m4 w4 l4 => ?_
  have w4 := w3.trans w4
  have hm4 : Held m4 (V .mt) 0 mtb := hm.only w4 fun _ _ h => by have := hvi _ _ h.1; cases this
  refine wp_idf (n := 8) hV hI.f4 rfl rfl rfl (by omega) (hc.keep w4) (w := .Vlong (lr (num mtb))) ?_ rfl l4 (by simp [size_chunk]) fun m5 w5 l5 => ?_
  · rw [show Exec.evalExpr ge e le m4 (.Evar VMT tlong) = Mem.load .Mint64 m4 (V .mt) (zOfInt (0 : Nat)) by simp only [Exec.evalExpr, lval_var (show PTree.get VMT e = some (V .mt, tlong) from hV.get .mt)]; rfl]
    exact hm4.load64 hml rfl
  have w5 := w4.trans w5
  obtain ⟨bs, m6, hb, hs, hb', w6⟩ := copy_ok (hc.keep w5) (hi.keep w5)
  refine wp_assign (loc := D.i) (ofs := ofs D.io) (bf := .Full) (v2 := .Vptr (V .c) (ofs 0)) (v := .Vptr (V .c) (ofs 0)) (m' := m6) ?_ ?_ rfl ?_ ?_
  · simp only [Exec.evalLvalue, eval_tmp gI]
  · simp only [Exec.evalExpr, lval_var (show PTree.get VID e = some (V .c, tId) from hV.get .c)]; rfl
  · exact assign_copy hI (hv .c) hia (by omega) hb hs
  · refine hq m6 ((w5.mono fun _ _ h => .inl h.1).trans (w6.mono fun _ _ h => .inr h)) (copied l5 hb hb' ?_ hia)
    simp [size_chunk, align_chunk]; decide
/-- What `replay_base` has written by its end. -/
abbrev Dst.W (D : Dst) (V : Vr → block) (b : block) (i : Z) : Prop := D.At b i ∨ b = V .c

/-- `text_free(*t); if (!(*t = text_new(base, len))) return -1; *id = ...; *state = st; return 1;` -/
theorem wp_lastB {T : TextLib xi ge} (K : TextMake T) {D : Dst} (hD : DstOk D V O) (hV : InEnv e V) (hI : IdLayout ge) (hr : f.fn_return = tint) {F : block → Prop} {p : val}
    {bo : Nat} {fb mtb stb lb base : List UInt8} (hp : Mem.load Mptr m D.t (zOfInt D.to) = some p) (hw : Was T m p F) (hFv : ∀ v, ¬ F (V v))
    (hFt : ¬ F D.t) (hFi : ¬ F D.i) (hFu : ¬ F D.u) (hFj : ¬ F O.j) (rt : Room m D.t D.to 8) (ri : Room m D.i D.io 40) (ru : Room m D.u D.uo 4) (rc : Room m (V .c) 0 40)
    (hf : Held m (V .f) 0 fb) (hfl : fb.length = 32) (hm : Held m (V .mt) 0 mtb) (hml : mtb.length = 8) (hs : Held m (V .st) 0 stb) (hsl : stb.length = 4)
    (hl : Held m (V .len) 0 lb) (hll : lb.length = 8) (hln : num lb = base.length) (hb : Held m O.j bo base) (hbf : bo + base.length < 2 ^ 64)
    (gT : PTree.get TP le = some (.Vptr D.t (ofs D.to))) (gB : PTree.get TBASE le = some (.Vptr O.j (ofs bo))) (gI : PTree.get TID le = some (.Vptr D.i (ofs D.io)))
    (gS : PTree.get TSTATE le = some (.Vptr D.u (ofs D.uo)))
    (hfail : ∀ m', Thru F (D.W V) m m' → Mem.load Mptr m' D.t (zOfInt D.to) = some NULL → Rets ge e Q (-1) m')
    (hdone : ∀ m' x, Thru F (D.W V) m m' → Mem.load Mptr m' D.t (zOfInt D.to) = some (.Vptr x (ofs 0)) → T.Is m' x base → (∀ b, T.foot m' x b → ¬ Mem.valid_block m b) →
      Flds m' D.i D.io (idFlds fb mtb) → Mem.load .Mint32 m' D.u (zOfInt D.uo) = some (.Vint (ir (num stb))) → Rets ge e Q 1 m') :
    Wp xi ge f lastB Q e le m := by
  have hV0 : ∀ {v : Vr} {l : List UInt8}, Held m (V v) 0 l → 0 < l.length → Mem.valid_block m (V v) := fun h hl => h.valid hl
  have hW0 : ∀ v : Vr, v ≠ .c → ∀ i, ¬ D.W V (V v) i := fun v hv i h => by
    obtain ⟨h1, h2, h3⟩ := hD.v v
    rcases h with (h | h | h) | h
    · exact h1 h.1
    · exact h2 h.1
    · exact h3 h.1
    · exact hv (hV.inj _ _ h)
  have vt : Mem.valid_block m D.t := valid_room rt (by omega)
  have vi : Mem.valid_block m D.i := valid_room ri (by omega)
  have vu : Mem.valid_block m D.u := valid_room ru (by omega)
  have vc : Mem.valid_block m (V .c) := valid_room rc (by omega)
  -- text_free(*t)
  apply wp_seq
  refine wp_calls (K.free p F) (hV.none _ (by decide)) (args1 (v := p) (w := p) ?_ ?_) ⟨rfl, hw⟩ ?_
  · simp only [Exec.evalExpr, gT]
    show Mem.load _ _ _ (Ptrofs.unsigned _) = _
    rw [unsigned_ofs (by have := hD.tf; omega)]; exact hp
  · rcases hw with ⟨h, -⟩ | ⟨x, t, h, -⟩ <;> rw [h] <;> rfl
  rintro tr v m1 ⟨rfl, hu⟩
  have t1 : Thru F (D.W V) m m1 := .of hu
  have hb1 : Held m1 O.j bo base := hb.keep hu fun i _ => hFj
  -- *t = text_new(base, len)
  show Wp xi ge f _ _ e le m1
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_seq
  have hl1 : Held m1 (V .len) 0 lb := hl.keep hu fun i _ => hFv _
  refine wp_calls (K.new O.j bo base) (hV.none _ (by decide)) (argsC (eval_tmp gB) rfl (args1 (eval_cast (eval_v64 (hV.get .len) hl1 hll) rfl) (by rw [hln]; rfl))) ⟨rfl, hb1, hbf⟩ ?_
  rintro tr q m2 ⟨rfl, hn, hq⟩
  have t2 := t1.new hn
  have hcast : sem_cast q (tptr tT) (tptr tT) m2 = some q := by rcases hq with h | ⟨x, h, -⟩ <;> rw [h] <;> rfl
  have g231 : PTree.get (idOf 241) (set_opttemp (some (idOf 241)) q le) = some q := temps_gss _ _ _
  refine wp_set (eval_cast (eval_tmp g231) hcast) ?_
  have gg : ∀ {i : ident} {w : val}, PTree.get i le = some w → i ≠ idOf 241 → i ≠ idOf 242 → PTree.get i (PTree.set (idOf 242) q (set_opttemp (some (idOf 241)) q le)) = some w :=
    fun h h1 h2 => by rw [temps_gso _ _ h2]; exact (temps_gso _ _ h1).trans h
  have gT := gg gT (by decide) (by decide)
  have gI := gg gI (by decide) (by decide)
  have gS := gg gS (by decide) (by decide)
  have g232 : PTree.get (idOf 242) (PTree.set (idOf 242) q (set_opttemp (some (idOf 241)) q le)) = some q := temps_gss _ _ _
  revert gT gI gS g232
  generalize PTree.set (idOf 242) q (set_opttemp (some (idOf 241)) q le) = le2
  intro gT gI gS g232
  obtain ⟨m3, hs3, w3, l3, -⟩ := store_ok (m := m2) (b := D.t) (o := D.to) Mptr q (n := 8) rfl (t2.room rt vt hFt) hD.ta
  have hres : Val.load_result Mptr q = q := by rcases hq with h | ⟨x, h, -⟩ <;> rw [h] <;> rfl
  rw [hres] at l3
  have t3 := t2.only w3 fun _ _ h => .inl (.inl h)
  refine wp_assign (loc := D.t) (ofs := ofs D.to) (bf := .Full) (v2 := q) (v := q) (m' := m3) (by simp only [Exec.evalLvalue, eval_tmp gT]) (eval_tmp g232) hcast ?_ ?_
  · show Mem.store _ _ _ (Ptrofs.unsigned _) _ = _
    rw [unsigned_ofs (by have := hD.tf; omega)]; exact hs3
  rcases hq with rfl | ⟨x, rfl, hIs, hnew⟩
  · refine wp_if (v := Val.of_bool true) (b := true) (eval_un (eval_tmp g232) rfl) (by simp [typeof]) ?_
    exact wp_neg1 hr (hfail m3 t3 l3)
  have new : ∀ b, T.foot m2 x b → ¬ Mem.valid_block m b := fun b h hv => hnew b h (t1.valid hv)
  obtain ⟨hIs3, hf3⟩ := T.keep hIs (Mem.unchanged_on_implies _ _ _ _ w3.rest fun b i h _ hs => new b h (hs.1 ▸ vt))
  refine wp_if (v := Val.of_bool false) (b := false) (eval_un (eval_tmp g232) ?_) (by simp [typeof]) ?_
  · show (Option.map _ (if Mem.weak_valid_pointer m3 x (Ptrofs.unsigned (ofs 0)) = true then _ else _)) = _
    rw [ite_eq_left (K.ptr hIs3)]; rfl
  apply wp_skip
  -- *id = ...
  refine wp_idS hV hI (fun w => (hD.v w).2.1) hV.inj hD.ia hD.jf gI (t3.room rc vc (hFv _)) (t3.room ri vi hFi) (t3.held hf (hV0 hf (by omega)) (hFv _) (hW0 _ (by decide))) hfl
    (t3.held hm (hV0 hm (by omega)) (hFv _) (hW0 _ (by decide))) hml fun m4 w4 l4 => ?_
  have t4 := t3.only w4 fun _ _ h => h.elim .inr fun h => .inl (.inr (.inl h))
  obtain ⟨hIs4, hf4⟩ := T.keep hIs3 (Mem.unchanged_on_implies _ _ _ _ w4.rest fun b i h _ hs => new b ((hf3 b).1 h) (hs.elim (fun h => h ▸ vc) fun h => h.1 ▸ vi))
  -- *state = st
  obtain ⟨m5, hs5, w5, l5, -⟩ := store_ok (m := m4) (b := D.u) (o := D.uo) .Mint32 (.Vint (ir (num stb))) (n := 4) rfl (t4.room ru vu hFu) hD.ua
  have t5 := t4.only w5 fun _ _ h => .inl (.inr (.inr h))
  obtain ⟨hIs5, hf5⟩ := T.keep hIs4 (Mem.unchanged_on_implies _ _ _ _ w5.rest fun b i h _ hs => new b ((hf3 b).1 ((hf4 b).1 h)) (hs.1 ▸ vu))
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_assign (loc := D.u) (ofs := ofs D.uo) (bf := .Full) (v2 := .Vint (ir (num stb))) (v := .Vint (ir (num stb))) (m' := m5) (by simp only [Exec.evalLvalue, eval_tmp gS])
    (eval_v32 (hV.get .st) (t4.held hs (hV0 hs (by omega)) (hFv _) (hW0 _ (by decide))) hsl) rfl ?_ ?_
  · show Mem.store _ _ _ (Ptrofs.unsigned _) _ = _
    rw [unsigned_ofs (by have := hD.uf; omega)]; exact hs5
  refine wp_ret (i := ir 1) hr (by simp only [Exec.evalExpr]) rfl (hdone m5 x t5 ?_ hIs5 (fun b h => new b ((hf3 b).1 ((hf4 b).1 ((hf5 b).1 h)))) ?_ l5)
  · refine w5.load (n := 8) (w4.load l3 (n := 8) rfl fun i _ h => ?_) rfl fun i _ h => hD.tu h.1
    exact h.elim (fun h => (hD.v .c).1 h.symm) fun h => hD.ti h.1
  · intro y hy
    refine w5.load (l4 y hy) (n := (intOfZ (size_chunk y.1)).toNat) ?_ fun i _ h => hD.iu h.1
    revert y; simp [size_chunk]; decide
end

end Homeros.Reader
