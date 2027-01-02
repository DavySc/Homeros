import HomerosProof.QCp

/-! # `tds_utf16`: a text in UTF-16 -/

namespace Homeros.Reader.Sq

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open Homeros.Tds (low point units widen)
open Homeros.Reader.Sv (retI wp_retI)

variable {xi : ExternalCalls} {ge : genv} {A : Out xi} {tb : block} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' m'' : mem}

/-! ## What one round of the loop adds -/

theorem widen_at {z : List UInt8} {i : Nat} (h : i < z.length) : widen (z.drop i) = (units (pointAt z i)).flatMap (low 2) ++ widen (z.drop (i + Homeros.lenAt z i)) := by
  have h1 := (lenAt_le z i h).1
  have hd : ∀ k, z.drop (i + k) = (z.drop i).drop k := fun k => by rw [List.drop_drop]
  rw [hd]
  simp only [pointAt, Homeros.lenAt] at h1 ⊢
  have hne : z.drop i ≠ [] := by simp; omega
  generalize z.drop i = y at *
  match y with
  | [] => exact absurd rfl hne
  | a :: r =>
    rw [widen]
    have h1 : 1 ≤ Homeros.U16.len a r := h1
    obtain ⟨k, hk⟩ : ∃ k, Homeros.U16.len a r = k + 1 := ⟨Homeros.U16.len a r - 1, by omega⟩
    show _ = _ ++ widen ((a :: r).drop (Homeros.U16.len a r))
    rw [hk]; rfl

private theorem p2 {a b : Nat} (h1 : a < 256) (h2 : b < 256) : (a - 0xC0) * 64 + (b - 0x80) < 2 ^ 23 := by omega
private theorem p3 {a b c : Nat} (h1 : a < 256) (h2 : b < 256) (h3 : c < 256) : ((a - 0xE0) * 64 + (b - 0x80)) * 64 + (c - 0x80) < 2 ^ 23 := by omega
private theorem p4 {a b c d : Nat} (h1 : a < 256) (h2 : b < 256) (h3 : c < 256) (h4 : d < 256) : (((a - 0xF0) * 64 + (b - 0x80)) * 64 + (c - 0x80)) * 64 + (d - 0x80) < 2 ^ 23 := by omega
private theorem p1 {a : Nat} (h : a < 256) : (if a < 0x80 then a else 0xFFFD) < 65536 := by split <;> omega

theorem pointAt_lt {z : List UInt8} {i : Nat} (h : i < z.length) : pointAt z i < 2 ^ 23 ∧ (Homeros.lenAt z i = 1 → pointAt z i < 65536) := by
  have h1 := byte_lt z i; have h2 := byte_lt z (i + 1); have h3 := byte_lt z (i + 2); have h4 := byte_lt z (i + 3)
  rw [pointAt_eq z i h]
  split
  · exact ⟨p2 h1 h2, fun q => by omega⟩
  · exact ⟨p3 h1 h2 h3, fun q => by omega⟩
  · exact ⟨p4 h1 h2 h3 h4, fun q => by omega⟩
  · exact ⟨Nat.lt_trans (p1 h1) (by omega), fun _ => p1 h1⟩

theorem units_len (c : Nat) : (units c).length ≤ 2 ∧ (c < 65536 → (units c).length = 1) ∧ ∀ u ∈ units c, c < 2 ^ 23 → u < 65536 := by
  by_cases h : c < 65536
  · rw [units_lo h]; exact ⟨by simp, fun _ => rfl, fun u hu _ => by simp at hu; omega⟩
  · rw [units_hi h]; exact ⟨by simp, fun q => absurd q h, fun u hu _ => by simp at hu; omega⟩

theorem flat_len : ∀ l : List Nat, (l.flatMap (low 2)).length = 2 * l.length
  | [] => rfl
  | a :: l => by rw [List.flatMap_cons, List.length_append, flat_len l, low_len, List.length_cons]; omega

/-! ## A string that grows call by call -/

/-- Since `m₁` nothing was asked of the connection, and `u` came behind `s` in the string at `b`. -/
def Grown (A : Out xi) (tb b : block) (d : Dat) (W : block → Z → Prop) (m₁ : mem) (s : List UInt8) (t : trace) (m : mem) : Prop :=
  A.acts t = [] ∧ ∃ d', Moved m₁ d d' ∧ Step A tb d.gone W m₁ m ∧ StrAt A tb m b d' s

theorem Grown.more {b : block} {d : Dat} {W : block → Z → Prop} {m₁ : mem} {s' : List UInt8} {t t' : trace} (hW : ∀ b' i, Span b 0 24 b' i → W b' i) (h : A.acts t = []) {d' d'' : Dat} (mv : Moved m₁ d d') (st : Step A tb d.gone W m₁ m)
    (h' : A.acts t' = []) (mv' : Moved m d' d'') (st' : Step A tb d'.gone (Span b 0 24) m m') (hs : StrAt A tb m' b d'' s') : Grown A tb b d W m₁ s' (t ++ t') m' :=
  ⟨by rw [A.app, h, h']; rfl, d'', mv.trans mv' fun _ => st.valid, st.trans st' (fun _ hv g => mv.gone hv g) fun _ _ _ => hW _ _, hs⟩

/-! ## The function -/

/-- `tds_utf16(b, z)`: the text comes behind what is there, in UTF-16; or -1, and who knows how much of it. -/
def u16Spec (A : Out xi) (tb b : block) (d : Dat) (s : List UInt8) (zb : block) (z : List UInt8) : FunSpec where
  pre args m := args = [.Vptr b (ofs 0), .Vptr zb (ofs 0)] ∧ StrAt A tb m b d s ∧ A.conn m tb ∧ s.length + 2 * z.length + 3 ≤ 2 ^ 63 ∧ Held m zb 0 (z ++ [0]) ∧ 0 ∉ z ∧ Mine A tb m zb ∧ zb ≠ b ∧ ¬ d.gone zb
  post _ m t r m' := (r = .Vint (ir 0) ∧ Grown A tb b d (Span b 0 24) m (s ++ widen z) t m') ∨ (r = .Vint (ir (-1)) ∧ ∃ s', Grown A tb b d (Span b 0 24) m s' t m')

abbrev wA : expr := .Evar (idOf 114) (tarray tushort 2)
abbrev xT : expr := tmp 116 tint
abbrev inS : statement := .Sloop (.Ssequence (skip1 (.Sifthenelse (.Ebinop .Olt xT (tmp 141 tint) tint) .Sskip .Sbreak))
  (.Ssequence (skip1 (.Scall (some (idOf 170)) (.Evar (idOf 139) (tfun [tptr tStr, tulong, tulong] tint)) [tmp 105 (tptr tStr), .Ederef (.Ebinop .Oadd wA xT (tptr tushort)) tushort, ci 2 tint])) (.Sifthenelse (tmp 170 tint) retN .Sskip)))
  (skip1 (.Sset (idOf 116) (.Ebinop .Oadd xT (ci 1 tint) tint)))
abbrev charS : statement := .Ssequence (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 168)) (.Evar (idOf 124) (tfun [up, tulong, tulong] tuint)) [tmp 2 up, tmp 3 tulong, iT]))
  (.Scall (some (idOf 169)) (.Evar (idOf 135) (tfun [tptr tushort, tuint] tint)) [wA, tmp 168 tuint])) (.Sset (idOf 141) (tmp 169 tint))) (.Ssequence (skip1 (.Sset (idOf 116) (ci 0 tint))) inS)
abbrev nextS : statement := .Ssequence (skip1 (.Scall (some (idOf 167)) (.Evar (idOf 121) (tfun [up, tulong, tulong] tulong)) [tmp 2 up, tmp 3 tulong, iT])) (.Sset (idOf 91) (.Ebinop .Oadd iT (tmp 167 tulong) tulong))
kernel_rfl u16_body : sq.body.tds_utf16 = .Ssequence (skip1 (.Sset (idOf 2) (.Ecast (tmp 140 cp) up)))
  (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 166)) (.Evar (idOf 81) (tfun [cp] tulong)) [tmp 140 cp])) (.Sset (idOf 3) (tmp 166 tulong)))
  (.Ssequence (.Ssequence (skip1 (.Sset (idOf 91) (.Ecast (ci 0 tint) tulong))) (.Sloop (.Ssequence (skip1 (.Sifthenelse (.Ebinop .Olt iT (tmp 3 tulong) tint) .Sskip .Sbreak)) charS) nextS)) (retI 0)))

theorem addw {b : block} {x : Nat} (h : x < 2) : sem_binary_operation ge.genv_cenv .Oadd (.Vptr b (ofs 0)) (tarray tushort 2) (.Vint (ir x)) tint m = some (.Vptr b (ofs (2 * x))) := by
  match x, h with
  | 0, _ => rfl
  | 1, _ => rfl

theorem addi1 {x : Nat} : sem_binary_operation ge.genv_cenv .Oadd (.Vint (ir x)) tint (.Vint (ir 1)) tint m = some (.Vint (ir (x + 1 : Nat))) :=
  (rfl : _ = some (Common.Values.val.Vint (Lib.Integers.Int.add (ir x) (ir 1)))).trans (by rw [ir_add]; rfl)

def Lows (A : Out xi) (ge : genv) : Prop := ∀ tb b d s v n, Calls xi ge (idOf 139) [tptr tStr, tulong, tulong] tint (leSpec A tb b d s v n)
def Cps (xi : ExternalCalls) (ge : genv) : Prop := ∀ b s i, Calls xi ge (idOf 124) [up, tulong, tulong] tuint (cpSpec b s i)
def Puts (xi : ExternalCalls) (ge : genv) : Prop := ∀ b c, Calls xi ge (idOf 135) [tptr tushort, tuint] tint (putSpec b c)

/-- The loop over a character's units. -/
theorem wp_in {b w : block} {d : Dat} {W : block → Z → Prop} {m₁ : mem} {s : List UInt8} {t₀ : trace} {us : List Nat} {l : List (ident × val)} (D : Lows A ge) (hW : ∀ b' i, Span b 0 24 b' i → W b' i)
    (hf : PTree.get (idOf 114) e = some (w, tarray tushort 2)) (hn : PTree.get (idOf 139) e = none)
    (hw : Mine A tb m₁ w) (hwb : w ≠ b) (hwd : ¬ d.gone w) (hu : us.length ≤ 2) (hu' : ∀ u ∈ us, u < 65536) (hs : s.length + 2 * us.length + 1 ≤ 2 ^ 63)
    (h : Grown A tb b d W m₁ s t₀ m) (hl : ∀ x < us.length, Mem.load .Mint16unsigned m w (zOfInt (2 * x : Nat)) = some (.Vint (ir (us.getD x 0))))
    (g : Tmp le ((idOf 116, .Vint (ir (0 : Nat))) :: (idOf 141, .Vint (ir us.length)) :: (idOf 105, .Vptr b (ofs 0)) :: l)) (hl' : (l.map Prod.fst).contains (idOf 116) = false ∧ (l.map Prod.fst).contains (idOf 170) = false)
    (hq : ∀ t le' m', Grown A tb b d W m₁ (s ++ us.flatMap (low 2)) (t₀ ++ t) m' → Tmp le' l → Q.normal t e le' m')
    (hr : f.fn_return = tint) (hb : ∀ t m' s', Grown A tb b d W m₁ s' (t₀ ++ t) m' → ∃ m'', Mem.free_list m' (blocks_of_env ge e) = some m'' ∧ Q.ret t (.Vint (ir (-1))) m'') : Wp xi ge f inS Q e le m := by
  obtain ⟨hl1, hl2⟩ := hl'
  let L' : List (ident × val) := (idOf 141, .Vint (ir us.length)) :: (idOf 105, .Vptr b (ofs 0)) :: l
  have n1 : (L'.map Prod.fst).contains (idOf 116) = false := by
    show (idOf 141 :: idOf 105 :: l.map Prod.fst).contains (idOf 116) = false
    simp only [List.contains_cons, hl1]; rfl
  have n3 : (L'.map Prod.fst).contains (idOf 170) = false := by
    show (idOf 141 :: idOf 105 :: l.map Prod.fst).contains (idOf 170) = false
    simp only [List.contains_cons, hl2]; rfl
  let R : Nat → trace → temp_env → mem → Prop := fun x t le' m' => Tmp le' L' ∧ Grown A tb b d W m₁ (s ++ (us.take x).flatMap (low 2)) (t₀ ++ t) m' ∧
    ∀ x < us.length, Mem.load .Mint16unsigned m' w (zOfInt (2 * x : Nat)) = some (.Vint (ir (us.getD x 0)))
  let I : Nat → trace → Assn := fun k t e' le' m' => e' = e ∧ ∃ x, k = us.length - x ∧ x ≤ us.length ∧ PTree.get (idOf 116) le' = some (.Vint (ir x)) ∧ R x t le' m'
  refine wp_loop (I := I) (J := fun k t e' le' m' => e' = e ∧ ∃ x, k = us.length - x ∧ x < us.length ∧ PTree.get (idOf 116) le' = some (.Vint (ir x)) ∧ R (x + 1) t le' m') ?_ ?_
    (n := us.length) ⟨rfl, 0, rfl, Nat.zero_le _, g.head, g.tail, by rw [append_E0]; simpa using h, hl⟩
  case refine_2 =>
    rintro k t e' le' m' ⟨rfl, x, rfl, hx, gx, gl, r⟩
    apply wp_seq; apply wp_skip
    exact wp_set (eval_bin (eval_tmp gx) ev_ci addi1) ⟨us.length - (x + 1), by omega, rfl, x + 1, rfl, by omega, temps_gss _ _ _, gl.set _ _ n1, by simpa [R] using r⟩
  rintro k t e' le1 m1 ⟨rfl, x, rfl, hx, gx, gl, ⟨a1, d', mv, st, sa⟩, r⟩
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (decide (x < us.length))) (b := decide (x < us.length)) (eval_bin (eval_tmp gx) (eval_tmp gl.head) (Homeros.Reader.lt_ir (by omega) (by omega))) (by simp [typeof]) ?_
  by_cases hlt : x < us.length
  case neg =>
    rw [decide_eq_false hlt]
    obtain rfl : x = us.length := by omega
    apply wp_break
    refine hq _ _ _ ?_ gl.tail.tail
    rw [append_E0, append_E0]; rw [List.take_length] at sa; exact ⟨a1, d', mv, st, sa⟩
  rw [decide_eq_true hlt]
  apply wp_skip
  have hux : us.getD x 0 < 65536 := hu' _ (by simp [List.getD_eq_getElem?_getD, hlt])
  have ew : Exec.evalExpr ge e' le1 m1 (.Ederef (.Ebinop .Oadd wA xT (tptr tushort)) tushort) = some (.Vint (ir (us.getD x 0))) := by
    have h1 : Exec.evalExpr ge e' le1 m1 (.Ebinop .Oadd wA xT (tptr tushort)) = some (.Vptr w (ofs (2 * x))) := eval_bin (Homeros.Reader.eval_array hf) (eval_tmp gx) (addw (by omega))
    simp only [Exec.evalExpr] at h1 ⊢
    simp only [h1]
    show Mem.load .Mint16unsigned m1 w (Ptrofs.unsigned (ofs (2 * x))) = _
    rw [unsigned_ofs (by omega)]; exact r x hlt
  have hlen : (s ++ (us.take x).flatMap (low 2)).length + 2 + 1 ≤ 2 ^ 63 := by rw [List.length_append, flat_len, List.length_take]; omega
  apply wp_seq
  have eb : Exec.evalExpr ge e' le1 m1 (tmp 105 (tptr tStr)) = some (.Vptr b (ofs 0)) := eval_tmp gl.tail.head
  have e2 : Exec.evalExpr ge e' le1 m1 (ci 2 tint) = some (.Vint (ir 2)) := ev_ci
  refine wp_calls (D tb b d' _ (us.getD x 0) 2) hn (argsC eb rfl (argsC ew (w := .Vlong (lr (us.getD x 0))) ?_ (args1 (w := .Vlong (lr (2 : Nat))) e2 rfl))) ⟨rfl, sa, st.conn, hlen, by omega, by omega⟩ ?_
  · refine (rfl : _ = some (Common.Values.val.Vlong (Lib.Integers.Int64.repr (Lib.Integers.Int.unsigned (ir (us.getD x 0)))))).trans ?_
    rw [show Lib.Integers.Int.unsigned (ir (us.getD x 0)) = zOfInt (us.getD x 0 : Nat) from intOfZ_injective (by rw [usg (by omega), intOfZ_zOfInt])]
  rintro t1 v m2 ⟨a2, d'', mv', st', hv⟩
  have asc : (t₀ ++ t) ++ t1 = t₀ ++ (t ++ t1) := List.append_assoc _ _ _
  have hw' : ¬ d'.gone w := fun g => hwd (mv.gone hw.valid g)
  rcases hv with ⟨rfl, sa'⟩ | ⟨rfl, sa'⟩
  · refine wp_if (v := .Vint (ir 0)) (b := false) (eval_tmp (temps_gss _ _ _)) rfl (wp_skip ?_)
    refine ⟨rfl, x, rfl, hlt, (temps_gso _ _ (by decide)).trans gx, gl.set _ _ n3, ?_, fun y hy => ?_⟩
    · have := Grown.more hW a1 mv st a2 mv' st' sa'
      rw [List.append_assoc, asc] at this
      have e1 : us.take (x + 1) = us.take x ++ [us.getD x 0] := by rw [List.take_add_one]; simp [List.getD_eq_getElem?_getD, hlt]
      rw [e1, List.flatMap_append]
      simpa [Grown] using this
    · exact (hw.step st).load st' (r y hy) (n := 2) rfl hw' fun i _ h => hwb h.1
  · refine wp_if (v := .Vint (ir (-1))) (b := true) (eval_tmp (temps_gss _ _ _)) rfl ?_
    obtain ⟨m3, h1, h2⟩ := hb (t ++ t1) m2 _ (by have := Grown.more hW a1 mv st a2 mv' st' sa'; rw [asc] at this; exact this)
    exact Homeros.Reader.wp_ret hr ev_neg rfl ⟨m3, h1, by simpa [Post.after] using h2⟩

theorem u16_ok (K : Asks A ge) (D : Lows A ge) (C : Cps xi ge) (P : Puts xi ge) (N : Lens xi ge) (hsz : sizeof ge.genv_cenv (tarray tushort 2) = zOfInt 4) (tb b : block) (d : Dat) (s : List UInt8) (zb : block) (z : List UInt8) :
    Satisfies xi ge (.Internal sq.fn.tds_utf16) (u16Spec A tb b d s zb z) := by
  refine framed (by decide) (by decide) (by decide) ?_
  rintro args m ⟨rfl, h, hc, hn, hz0, hz, mzb, hzb, hzd⟩
  refine ⟨_, rfl, fun e m1 V E => ?_⟩
  have iz : (idOf 114, tarray tushort 2) ∈ sq.fn.tds_utf16.fn_vars := by decide
  have hz4 : intOfZ (sizeof ge.genv_cenv (tarray tushort 2)) = 4 := by rw [hsz, intOfZ_zOfInt]
  have only : ∀ {P : ident → Prop}, P (idOf 114) → ∀ x ∈ sq.fn.tds_utf16.fn_vars, P x.1 := fun h x hx => by cases List.mem_singleton.1 hx; exact h
  obtain ⟨s1, hm⟩ := E.enter hc (by intro x hx; cases List.mem_singleton.1 hx; show 0 < intOfZ (sizeof ge.genv_cenv (tarray tushort 2)); omega)
  have g : Tmp (PTree.set (idOf 140) (.Vptr zb (ofs 0)) (PTree.set (idOf 105) (.Vptr b (ofs 0)) (create_undef_temps sq.fn.tds_utf16.fn_temps))) [(idOf 105, .Vptr b (ofs 0)), (idOf 140, .Vptr zb (ofs 0))] := by
    intro x hx; simp only [List.mem_cons, List.not_mem_nil, or_false] at hx
    rcases hx with rfl | rfl <;> simp (config := {decide := true}) only [temps_gso, temps_gss]
  change Wp xi ge _ _ _ e (PTree.set (idOf 140) _ (PTree.set (idOf 105) _ _)) _
  revert g; generalize PTree.set (idOf 140) _ (PTree.set (idOf 105) _ _) = le1; intro g
  have mw := hm _ iz
  have wb : V (idOf 114) ≠ b := E.old h.mine.valid iz
  have wd : ¬ d.gone (V (idOf 114)) := fun ⟨c, e⟩ => E.new _ iz (h.some _ c e).1.mine.valid
  have wz : V (idOf 114) ≠ zb := E.old mzb.valid iz
  generalize hw : V (idOf 114) = w at *
  let W : block → Z → Prop := fun b' i => Span b 0 24 b' i ∨ b' = w
  have hW : ∀ b' i, Span b 0 24 b' i → W b' i := fun _ _ => .inl
  have h1 : StrAt A tb m1 b d s := h.step s1 id (fun _ _ => id) (fun _ _ => id) fun _ _ _ => id
  have mz1 := mzb.step s1
  have hz1 : Held m1 zb 0 (z ++ [0]) := mzb.held s1 hz0 id fun _ _ => id
  -- leaving with what the string then holds
  have leave : ∀ {s' t m'}, Grown A tb b d W m1 s' t m' → ∃ m'', Mem.free_list m' (blocks_of_env ge e) = some m'' ∧ Grown A tb b d (Span b 0 24) m s' t m'' := by
    rintro s' t m' ⟨a, d', mv, st, sa⟩
    obtain ⟨m'', hf, s4⟩ := E.exit hm st (only (P := fun i => ¬ d.gone (V i)) (by rw [hw]; exact wd))
    refine ⟨m'', hf, a, d', mv.back fun _ => s1.valid, ?_, sa.exit s4 (only (P := fun i => V i ≠ b) (by rw [hw]; exact wb)) (only (P := fun i => ¬ d'.gone (V i)) (by rw [hw]; exact fun g => wd (mv.gone mw.valid g)))⟩
    refine ((s1.mono (F' := d.gone) (W' := Span b 0 24) (fun _ _ => False.elim) fun _ _ _ => False.elim).trans st (fun _ _ => id) fun b' i hv h => h.elim id fun e => ?_).trans s4
      (fun b' hv ⟨x, hx, e⟩ => (only (P := fun i => V i ≠ b') (E.old hv iz) x hx e).elim) fun _ _ _ => False.elim
    exact (E.old hv iz (hw.trans e.symm)).elim
  rw [sq.fn.tds_utf16.fn_body_eq, u16_body]
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (eval_cast (eval_tmp g.tail.head) rfl) ?_
  have g1 := g.put (idOf 2) (.Vptr zb (ofs 0)) rfl
  apply wp_seq; apply wp_seq
  refine wp_calls (K.strlen zb z) (E.none _ (by decide)) (args1 (eval_tmp g1.tail.tail.head) rfl) ⟨rfl, hz1, hz⟩ ?_
  rintro t v m2 ⟨rfl, rfl, rfl⟩
  refine wp_set (eval_tmp (temps_gss _ _ _)) ?_
  have g2 := (g1.set (idOf 166) (.Vlong (lr z.length)) rfl).put (idOf 3) (.Vlong (lr z.length)) rfl
  change Wp xi ge _ _ _ _ (PTree.set (idOf 3) _ (PTree.set (idOf 166) _ _)) _
  revert g2; generalize PTree.set (idOf 3) _ (PTree.set (idOf 166) _ _) = le2; intro g2
  let L' : List (ident × val) := [(idOf 3, .Vlong (lr z.length)), (idOf 2, .Vptr zb (ofs 0)), (idOf 105, .Vptr b (ofs 0))]
  have g2 : Tmp le2 L' := fun x hx => g2 x (by simp only [L', List.mem_cons, List.not_mem_nil, or_false] at hx ⊢; rcases hx with rfl | rfl | rfl <;> simp)
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (eval_cast (v := .Vint (ir 0)) ev_ci rfl) ?_
  let R : Nat → trace → Assn := fun i t e' le' m' => e' = e ∧ i ≤ z.length ∧ Tmp le' L' ∧ ∃ u, widen z = u ++ widen (z.drop i) ∧ u.length ≤ 2 * i ∧ Grown A tb b d W m2 (s ++ u) t m'
  let I : Nat → trace → Assn := fun k t e' le' m' => ∃ i, k = z.length - i ∧ PTree.get (idOf 91) le' = some (.Vlong (lr i)) ∧ R i t e' le' m'
  refine wp_loop (I := I) (J := fun k t e' le' m' => ∃ i, k = z.length - i ∧ i < z.length ∧ PTree.get (idOf 91) le' = some (.Vlong (lr i)) ∧ R (i + Homeros.lenAt z i) t e' le' m') ?_ ?_
    (n := z.length) ⟨0, rfl, temps_gss _ _ _, rfl, Nat.zero_le _, g2.set _ _ rfl, [], by simp, by simp, by simpa [Grown] using (⟨A.nil, d, .refl d, .refl s1.conn, h1⟩ : Grown A tb b d W m2 s E0 m2)⟩
  case refine_2 =>
    rintro k t e' le' m' ⟨i, rfl, hi, gi, rfl, hle, gl, u, hu, hul, a, d', mv, st, sa⟩
    have h1 := lenAt_le z i hi
    have mz' := mz1.step st
    have hz' : Held m' zb 0 z := (mz1.held st hz1 hzd fun i _ h => h.elim (fun h => hzb h.1) fun h => wz h.symm).split.1
    apply wp_seq
    refine wp_calls (N zb z i) (E.none _ (by decide)) (argsC (eval_tmp gl.tail.head) rfl (argsC (eval_tmp gl.head) rfl (args1 (eval_tmp gi) rfl))) ⟨rfl, hz', hi, by omega⟩ ?_
    rintro t' v m3 ⟨rfl, rfl, rfl⟩
    refine wp_set (eval_bin (eval_tmp ((temps_gso _ _ (by decide)).trans gi)) (eval_tmp (temps_gss _ _ _)) add2) ?_
    exact ⟨z.length - (i + Homeros.lenAt z i), by omega, _, rfl, temps_gss _ _ _, rfl, hle, (gl.set _ _ rfl).set _ _ rfl, u, hu, hul, by simpa [Grown] using (⟨a, d', mv, st, sa⟩ : Grown A tb b d W m2 (s ++ u) t m3)⟩
  rintro k t e' le3 m' ⟨i, rfl, gi, rfl, hle, gl, u, hu, hul, a, d', mv, st, sa⟩
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (decide (i < z.length))) (b := decide (i < z.length)) (eval_bin (eval_tmp gi) (eval_tmp gl.head) ((Exec.lt_ll ..).trans (by rw [lr_ltu (by omega) (by omega)]))) (by simp [typeof]) ?_
  by_cases hlt : i < z.length
  case neg =>
    rw [decide_eq_false hlt]
    obtain rfl : i = z.length := by omega
    apply wp_break
    have hu : widen z = u := by rw [hu, List.drop_length]; simp [widen]
    obtain ⟨m'', hf, hg⟩ := leave ⟨a, d', mv, st, sa⟩
    exact wp_retI rfl ⟨m'', hf, .inl ⟨rfl, by simpa [Grown, hu] using hg⟩⟩
  rw [decide_eq_true hlt]
  apply wp_skip
  have l1 := lenAt_le z i hlt
  obtain ⟨p1, p2⟩ := pointAt_lt hlt
  obtain ⟨n1, n2, n3⟩ := units_len (pointAt z i)
  have n4 : (units (pointAt z i)).length ≤ Homeros.lenAt z i := by
    by_cases q : Homeros.lenAt z i = 1
    · have := n2 (p2 q); omega
    · omega
  have mz' := mz1.step st
  have hz' : Held m' zb 0 z := (mz1.held st hz1 hzd fun i _ h => h.elim (fun h => hzb h.1) fun h => wz h.symm).split.1
  apply wp_seq; apply wp_seq; apply wp_seq
  refine wp_calls (C zb z i) (E.none _ (by decide)) (argsC (eval_tmp gl.tail.head) rfl (argsC (eval_tmp gl.head) rfl (args1 (eval_tmp gi) rfl))) ⟨rfl, hz', hlt, by omega⟩ ?_
  rintro t' v m3 ⟨rfl, rfl, rfl⟩
  have rw4 : Room m3 w 0 4 := mw.room st (hw ▸ (E.own _ iz).room (n := 4) hz4) wd
  refine wp_calls' (P w (pointAt z i)) (E.none _ (by decide)) (argsC (Homeros.Reader.eval_array (hw ▸ E.get _ iz)) rfl (args1 (eval_tmp (temps_gss _ _ _)) rfl)) ⟨rfl, rw4, p1⟩ ?_
  rintro t' v m4 ⟨rfl, w4, rfl, hl⟩
  refine wp_set (eval_tmp (temps_gss _ _ _)) ?_
  have mw3 := mw.step st
  have s4 := Step.wrote st.conn w4 mw3.ne mw3.own
  have wd' : ¬ d'.gone w := fun g => wd (mv.gone mw.valid g)
  have hg : Grown A tb b d W m2 (s ++ u) t m4 := ⟨a, d', mv, st.trans s4 (fun _ _ => False.elim) fun _ _ _ h => .inr h.1, sa.step s4 id (fun _ _ => id) (fun _ _ h => wb h.1.symm) fun q _ g h => wd' (h.1 ▸ g)⟩
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set ev_ci ?_
  have gA : Tmp le3 ((idOf 105, .Vptr b (ofs 0)) :: (idOf 91, .Vlong (lr i)) :: L') := by
    intro x hx
    rcases List.mem_cons.1 hx with rfl | hx
    · exact gl.tail.tail.head
    rcases List.mem_cons.1 hx with rfl | hx
    · exact gi
    · exact gl x hx
  have n5 : (s ++ u).length + 2 * (units (pointAt z i)).length + 1 ≤ 2 ^ 63 := by rw [List.length_append]; omega
  refine wp_in (l := (idOf 91, .Vlong (lr i)) :: L') D hW (hw ▸ E.get _ iz) (E.none _ (by decide)) mw wb wd n1 (fun u hu => n3 u hu p1) n5 (by simpa [Grown] using hg) hl
    ((((gA.set _ _ rfl).set _ _ rfl).put _ _ rfl).put _ _ rfl) ⟨rfl, rfl⟩ (fun t' le' m5 hg' gl' => ?_) rfl fun t' m5 s' hg' => ?_
  · exact ⟨i, rfl, hlt, gl'.head, rfl, by omega, gl'.tail, _, by rw [hu, widen_at hlt, List.append_assoc], by rw [List.length_append, flat_len]; omega, by simpa [Grown, List.append_assoc] using hg'⟩
  · obtain ⟨m6, hf, hg⟩ := leave hg'
    exact ⟨m6, hf, .inr ⟨rfl, s', by simpa [Grown] using hg⟩⟩

#print axioms u16_ok
end Homeros.Reader.Sq
