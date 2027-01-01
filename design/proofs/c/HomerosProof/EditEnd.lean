import HomerosProof.EditOk

/-! # `replay`: one edit record, to the end -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv}

theorem _root_.Homeros.Held.sub {m : mem} {b : block} {o : Nat} {s : List UInt8} (h : Held m b o s) (a n : Nat) (hn : a + n ≤ s.length) :
    Held m b (o + a) ((s.drop a).take n) := by
  have h1 : s = s.take a ++ s.drop a := by simp
  rw [h1] at h
  have h2 := h.split.2
  rw [show (s.take a).length = a by simp; omega, ← List.take_append_drop n (s.drop a)] at h2
  exact h2.split.1

theorem at8_lt (s : List UInt8) (a : Nat) : at8 s a < 2 ^ 64 :=
  Nat.lt_of_lt_of_le (num_lt _) (Nat.le_trans (Nat.pow_le_pow_right (by decide) (List.length_take_le 8 _)) (by decide))
theorem at4_lt (s : List UInt8) (a : Nat) : at4 s a < 2 ^ 32 :=
  Nat.lt_of_lt_of_le (num_lt _) (Nat.le_trans (Nat.pow_le_pow_right (by decide) (List.length_take_le 4 _)) (by decide))

theorem head_at {m : mem} {b : block} {s : List UInt8} (h : Held m b 0 (s.take 24)) (hs : 28 ≤ s.length) (k : Nat) (hk : k < 3) :
    Mem.load .Mint64 m b (zOfInt (8 * k : Nat)) = some (.Vlong (lr (at8 s (8 * k)))) := by
  have := h.sub (8 * k) 8 (by simp; omega)
  rw [List.drop_take, List.take_take, Nat.min_eq_left (by omega), Nat.zero_add] at this
  exact this.load64 (by simp; omega) (by omega)

@[simp] theorem ne_uu (ce : composite_env) (m : mem) (x y : Lib.Integers.int) : sem_binary_operation ce .One (.Vint x) tuint
    (.Vint y) tuint m = some (Val.of_bool (!Lib.Integers.Int.eq x y)) := rfl

theorem eval_tX {e : env} {le : temp_env} {m : mem} {tb x : block} {to : Nat} (hg : PTree.get TP le = some (.Vptr tb (ofs to)))
    (hf : to < 2 ^ 64) (h : Mem.load Mptr m tb (zOfInt to) = some (.Vptr x (ofs 0))) :
    Exec.evalExpr ge e le m tX = some (.Vptr x (ofs 0)) := by
  simp only [Exec.evalExpr, hg]
  show Mem.load _ _ _ (Ptrofs.unsigned _) = _
  rw [unsigned_ofs hf]; exact h

theorem e_at {e : env} {le : temp_env} {m : mem} {b : block} {s : List UInt8} (hv : PTree.get VE e = some (b, tarray tulong 3))
    (h : Held m b 0 (s.take 24)) (hs : 28 ≤ s.length) (k : Nat) (hk : k < 3) :
    Exec.evalExpr ge e le m (eX k) = some (.Vlong (lr (at8 s (8 * k)))) := by
  rw [eval_eX hv k hk]; exact head_at h hs k hk

theorem eq_sum (a : Nat) (h : BitVec 32) : Lib.Integers.Int.eq (ir a) (Hash.ofBV h) = decide (BitVec.ofNat 32 a = h) := by
  rw [bv32_eq, bv32_ir, Hash.bv_ofBV, BitVec.ofInt_natCast]

abbrev hashFn (xi : ExternalCalls) (ge : genv) : Prop := ∀ b o s h,
  Calls xi ge jr.id.str_hash [tuint, tptr .Tvoid, tulong] tuint (Hash.hashSpec b o s h)

variable (T : TextLib xi ge)

/-! ## Memory that a call left alone -/

theorem load_keep {P : block → Z → Prop} {m m' : mem} {c : memory_chunk} {b : block} {o : Nat} {v : val}
    (h : Mem.load c m b (zOfInt o) = some v) (hu : Mem.unchanged_on P m m') (hp : ∀ i, P b i) : Mem.load c m' b (zOfInt o) = some v :=
  Mem.load_unchanged_on _ _ _ _ _ _ _ hu (fun i _ => hp i) h

theorem Room.keep' {P : block → Z → Prop} {m m' : mem} {b : block} {o n : Nat} (h : Room m b o n) (hu : Mem.unchanged_on P m m')
    (hp : ∀ i, P b i) : Room m' b o n := fun i hi => Mem.perm_unchanged_on _ _ _ _ _ _ _ hu (hp i) (h i hi)

theorem Rd.keep {P : block → Z → Prop} {m m' : mem} {rb sb : block} {ro so : Nat} {s : List UInt8} {k : Bool} (h : Rd m rb ro sb so s k)
    (hu : Mem.unchanged_on P m m') (hr : ∀ i, P rb i) (hs : ∀ i, P sb i) : Rd m' rb ro sb so s k :=
  ⟨load_keep h.p hu hr, load_keep h.n hu hr, load_keep h.ok hu hr, Room.keep' h.room hu hr, h.src.keep hu fun i _ => hs i, h.apart, h.align,
    h.fit, h.fits⟩

theorem valid_room {m : mem} {b : block} {o n : Nat} (h : Room m b o n) (hn : 0 < n) : Mem.valid_block m b :=
  Mem.perm_valid_block _ _ _ _ _ (h (zOfInt o) ⟨by rw [intOfZ_zOfInt]; omega, by rw [intOfZ_zOfInt]; omega⟩)

theorem valid_load {m : mem} {c : memory_chunk} {b : block} {o : Z} {v : val} (h : Mem.load c m b o = some v) : Mem.valid_block m b :=
  Mem.perm_valid_block _ _ _ _ _ ((Mem.load_valid_access _ _ _ _ _ h).1 o ⟨Int.le_refl _, by
    show intOfZ _ < intOfZ (ZArith.BinInt.Z.add _ _); rw [intOfZ_add]
    have : 0 < intOfZ (size_chunk c) := by cases c <;> decide
    omega⟩)

theorem Moved.ofOurs {B : Blk} {m m' : mem} {x t} (h : Only (Ours B) m m') (ht : T.Is m x t) (hx : x = B.x)
    (hc : ∀ b, B.ours b → ¬ T.foot m B.x b) : Moved T B m m' := by
  subst hx
  refine ⟨Mem.unchanged_on_implies _ _ _ _ h.rest fun b i hb _ => hb.2.1, fun b i k p _ _ => h.perm b i k p, fun b hb => .inl ?_⟩
  exact ((T.keep ht (Mem.unchanged_on_implies _ _ _ _ h.rest fun b _ hf _ ho => hc b ho hf)).2 b).1 hb

theorem wp_ret {f : function} {Q : Post} {e : env} {le : temp_env} {m : mem} {r : expr} {i : Lib.Integers.int} (hf : f.fn_return = tint)
    (hr : Exec.evalExpr ge e le m r = some (.Vint i)) (ht : typeof r = tint)
    (h : ∃ m', Mem.free_list m (blocks_of_env ge e) = some m' ∧ Q.ret E0 (.Vint i) m') : Wp xi ge f (skip1 (.Sreturn (some r))) Q e le m := by
  obtain ⟨m', h1, h2⟩ := h
  apply wp_seq; apply wp_skip; apply wp_return_some_eval
  rw [hr, ht, hf]
  simp only [show sem_cast (.Vint i) tint tint m = some (.Vint i) from rfl, h1]
  exact h2

/-- One round of the loop on an edit: a record that is whole and applies is
applied and passed; at any other the function returns 0; when memory runs out
it returns -1. -/
theorem edit_ok {f : function} {Q : Post} {e : env} {le : temp_env} {m : mem} {B : Blk} {so : Nat} {s t : List UInt8} (hf : f.fn_return = tint)
    (hl : Layout ge) (ht : takeFn xi ge) (hh : hashFn xi ge) (hv : Locals e B.r B.e B.st B.s) (ha : Apart B)
    (H : Here T B m so s t) (gT : PTree.get TP le = some (.Vptr B.t (ofs B.to))) (gU : PTree.get jr.id.state le = some (.Vptr B.u (ofs B.uo)))
    (hstop : ∀ m', ¬ Edit s t → Only (Ours B) m m' → ∃ m'', Mem.free_list m' (blocks_of_env ge e) = some m'' ∧ Q.ret E0 (.Vint (ir 0)) m'')
    (hfail : ∀ m', Edit s t → Moved T B m m' → (∃ t', T.Is m' B.x t') → ∃ m'', Mem.free_list m' (blocks_of_env ge e) = some m'' ∧ Q.ret E0 (.Vint (ir (-1))) m'')
    (hdone : ∀ le' m', Edit s t → Params le le' → Moved T B m m' →
      Here T B m' (so + (28 + eLen s + 4)) (s.drop (28 + eLen s + 4)) (splice t (ePos s) (eDel s) (eIns s)) →
      Mem.load .Mint32 m' B.u (zOfInt B.uo) = some (.Vint (ir (eSt s))) → Q.normal E0 e le' m') :
    Wp xi ge f editS Q e le m := by
  have hn := at8_lt s 16
  have fits := H.rd.fits
  -- at = r.p
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (eval_p hl hv H.rd) ?_
  have hp1 : Params le (PTree.set AT (.Vptr B.j (ofs so)) le) := Params.set (fun _ _ => rfl) _ (by decide)
  have gA : PTree.get AT (PTree.set AT (.Vptr B.j (ofs so)) le) = some (.Vptr B.j (ofs so)) := temps_gss _ _ _
  generalize PTree.set AT (.Vptr B.j (ofs so)) le = le1 at hp1 gA
  refine wp_head ht hv ha H.rd H.re H.rst fun m2 hO2 hlong hshort => ?_
  -- short, or its text is
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  by_cases h28 : 28 ≤ s.length
  case neg =>
    obtain ⟨so', s', hr⟩ := hshort (by omega)
    refine wp_orS (p := true) (q := true) (eval_ok hl hv hr) rfl rfl (fun h => by cases h) ?_
    exact wp_thenRet (p := true) (temps_gss _ _ _) (fun _ => wp_ret hf (by simp only [Exec.evalExpr]) rfl
      (hstop _ (fun h => by have := h.whole; omega) hO2)) (fun h => by cases h)
  obtain ⟨hr2, he2, hst2⟩ := hlong h28
  have e2 := fun le => e_at (ge := ge) (le := le) hv.arr he2 h28
  refine wp_orS (p := false) (q := decide (s.length - 28 < eLen s)) (eval_ok hl hv hr2) rfl rfl (fun _ => ?_) ?_
  · refine eval_bin (e2 _ 2 (by omega)) (eval_n hl hv hr2) ?_
    simp only [typeof, Exec.gt_ll]; rw [List.length_drop, lr_ltu (by omega) hn]
  refine wp_thenRet (p := decide (s.length - 28 < eLen s)) (temps_gss _ _ _) (fun h => wp_ret hf (by simp only [Exec.evalExpr]) rfl
      (hstop _ (fun h' => by have := h'.whole; have := of_decide_eq_true h; omega) hO2)) (fun hle => ?_)
  have hle : eLen s ≤ s.length - 28 := by have := of_decide_eq_false hle; omega
  have hp2 := hp1.set (i := idOf 227) (Val.of_bool (false || decide (s.length - 28 < eLen s))) (by decide)
  rw [← temps_gso (Val.of_bool (false || decide (s.length - 28 < eLen s))) le1 (show AT ≠ idOf 227 by decide)] at gA
  generalize PTree.set (idOf 227) (Val.of_bool (false || decide (s.length - 28 < eLen s))) le1 = le2 at hp2 gA ⊢
  -- ins = r.p
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (eval_p hl hv hr2) ?_
  replace hp2 := hp2.set (i := INS) (.Vptr B.j (ofs (so + 28))) (by decide)
  rw [← temps_gso (.Vptr B.j (ofs (so + 28))) le2 (show AT ≠ INS by decide)] at gA
  have gI : PTree.get INS (PTree.set INS (.Vptr B.j (ofs (so + 28))) le2) = some (.Vptr B.j (ofs (so + 28))) := temps_gss _ _ _
  generalize PTree.set INS (.Vptr B.j (ofs (so + 28))) le2 = le3 at hp2 gA gI ⊢
  -- r.p += e[2]
  have nr : ∀ {c l a k : Nat}, (a + k ≤ c ∨ c + l ≤ a) → ∀ i, Within a k i → ¬ Span B.r c l B.r i := fun h i hi hs => by
    have := hi.1; have := hi.2; have := hs.2.1; have := hs.2.2; omega
  apply wp_seq
  refine wp_fld (isRd_var hv.r) hl.p rfl (n := 8) rfl (by omega) rfl hr2.room hr2.fit
    (w := .Vptr B.j (ofs (so + 28 + eLen s))) (v := .Vptr B.j (ofs (so + 28 + eLen s)))
    (eval_bin (eval_p hl hv hr2) (e2 _ 2 (by omega)) (by
      simp only [typeof, Exec.add_pul]; exact congrArg (fun x => some (Vptr B.j x)) (plus_ofs (so + 28) (eLen s)))) rfl rfl fun m3 hW3 hp3 => ?_
  have hn3 := hW3.load hr2.n (n := 8) rfl (nr (by omega))
  have hk3 := hW3.load hr2.ok (n := 4) rfl (nr (by omega))
  have he3 : Held m3 B.e 0 (s.take 24) := he2.only hW3 fun i _ h => ha.er h.1
  -- r.n -= e[2]
  apply wp_seq
  refine wp_fld (isRd_var hv.r) hl.n rfl (n := 8) rfl (by omega) rfl (hr2.room.keep hW3) hr2.fit
    (w := .Vlong (lr ((s.drop 28).drop (eLen s)).length)) (v := .Vlong (lr ((s.drop 28).drop (eLen s)).length))
    (eval_bin (by rw [rval (le := le3) (m := m3) (t := tulong) (isRd_var hv.r) hl.n rfl (by omega)]; exact hn3)
      (eval_cast (e_at hv.arr he3 h28 2 (by omega)) rfl) (by
        simp only [typeof, sub_ll, lr_sub]; rw [List.length_drop (i := eLen s), Int.ofNat_sub (by simpa using hle)])) rfl rfl fun m4 hW4 hn4 => ?_
  have hO4 : Only (Ours B) m2 m4 := (hW3.mono fun b i h => .inl h.1).trans (hW4.mono fun b i h => .inl h.1)
  have hr4 : Rd m4 B.r 0 B.j (so + 28 + eLen s) ((s.drop 28).drop (eLen s)) true := by
    refine ⟨hW4.load hp3 (n := 8) rfl (nr (by omega)), hn4, hW4.load hk3 (n := 4) rfl (nr (by omega)), (hr2.room.keep hW3).keep hW4, ?_,
      hr2.apart, hr2.align, hr2.fit, ?_⟩
    · have := hr2.src.sub (eLen s) ((s.drop 28).length - eLen s) (by simp; omega)
      rw [List.take_of_length_le (Nat.le_of_eq List.length_drop)] at this
      exact this.only hO4 fun i _ h => ha.j h
    · simp; omega
  have he4 : Held m4 B.e 0 (s.take 24) := he3.only hW4 fun i _ h => ha.er h.1
  have hst4 : Held m4 B.st 0 ((s.drop 24).take 4) := (hst2.only hW3 fun i _ h => ha.tr h.1).only hW4 fun i _ h => ha.tr h.1
  have hrs4 : Room m4 B.s 0 4 := (H.rs.keep hO2).keep hO4
  rw [List.drop_drop] at hr4
  -- take(&r, &s, 4)
  apply wp_seq
  refine wp_takeS (ob := B.s) (n := 4) ht hv hr4 (eval_addr hv.s) rfl (vn := .Vint (ir 4)) (by simp only [Exec.evalExpr]) rfl hrs4
    ha.sr (fun h => ha.j (.inr (.inr (.inr h.symm)))) (by omega) fun m5 hO5 hR5 => ?_
  have hO45 : Only (Ours B) m4 m5 := hO5.mono fun b i h => h.elim (fun h => .inl h.1) fun h => .inr (.inr (.inr h.1))
  have hO : Only (Ours B) m m5 := (hO2.trans hO4).trans hO45
  have ns : ∀ {b : block}, b ≠ B.r → b ≠ B.s → ∀ i, Within 0 24 i → ¬ (Span B.r 0 24 b i ∨ Span B.s 0 4 b i) := fun h1 h2 i _ h =>
    h.elim (fun h => h1 h.1) fun h => h2 h.1
  have he5 : Held m5 B.e 0 (s.take 24) := he4.only hO5 fun i _ h => h.elim (fun h => ha.er h.1) fun h => ha.se h.1.symm
  have hst5 : Held m5 B.st 0 ((s.drop 24).take 4) := hst4.only hO5 fun i _ h => h.elim (fun h => ha.tr h.1) fun h => ha.st h.1.symm
  have e5 := fun le => e_at (ge := ge) (le := le) hv.arr he5 h28
  -- the sum
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  by_cases h4 : 28 + eLen s + 4 ≤ s.length
  case neg =>
    simp only [after, List.length_drop, show ¬ 4 ≤ s.length - (28 + eLen s) by omega, decide_false, Bool.and_false, Bool.false_eq_true, ite_false] at hR5
    refine wp_if (v := Val.of_bool true) (b := true) (eval_ok hl hv hR5) (by simp [typeof]) ?_
    refine wp_set (v := .Vint (ir 1)) (by simp only [Exec.evalExpr]) ?_
    exact wp_thenRet (p := true) (temps_gss _ _ _) (fun _ => wp_ret hf (by simp only [Exec.evalExpr]) rfl
      (hstop _ (fun h => h4 h.whole) hO)) (fun h => by cases h)
  simp only [after, List.length_drop, show 4 ≤ s.length - (28 + eLen s) by omega, decide_true, Bool.and_true, ite_true, List.drop_drop] at hR5
  obtain ⟨hr5, hs5⟩ := hR5
  have hsrc : Held m5 B.j so (s.take (28 + eLen s)) := by
    have := H.rd.src.sub 0 (28 + eLen s) (by omega)
    exact this.only hO fun i _ h => ha.j h
  refine wp_if (v := Val.of_bool false) (b := false) (eval_ok hl hv hr5) (by simp [typeof]) ?_
  have hlen : (s.take (28 + eLen s)).length = 28 + eLen s := by simp; omega
  apply wp_seq
  refine wp_calls (hh B.j (ofs so) (s.take (28 + eLen s)) 2166136261#32) (hv.none _ (by decide))
    (vargs := [.Vint (Hash.ofBV 2166136261#32), .Vptr B.j (ofs so), .Vlong (lr (s.take (28 + eLen s)).length)])
    (argsC (v := .Vint (ir 2166136261)) (by simp only [Exec.evalExpr]) rfl (argsC (eval_tmp gA) rfl (args1 (eval_cast (eval_bin
      (eval_bin (eval_p hl hv hr5) (w := .Vint (ir 4)) (by simp only [Exec.evalExpr]) (ptr_minus4 _ _ (by omega))) (eval_tmp gA)
      (ptr_diff _ _ _ (by omega))) rfl) (by
        rw [hlen]; show some (Common.Values.val.Vlong _) = _; congr 3; omega))))
    ⟨rfl, hsrc.bytes (by omega), by omega⟩ ?_
  rintro tr v m' ⟨rfl, rfl, rfl⟩
  have hsum : Exec.evalExpr ge e (set_opttemp (some (idOf 229)) (.Vint (Hash.ofBV (sum0 (s.take (28 + eLen s))))) le3) m'
      (.Ebinop .One (.Evar VS tuint) (tmp 229 tuint) tint) = some (Val.of_bool (!decide (BitVec.ofNat 32 (at4 s (28 + eLen s)) = sum0 (s.take (28 + eLen s))))) := by
    refine eval_bin (v := .Vint (ir (at4 s (28 + eLen s)))) ?_ (eval_tmp (temps_gss _ _ _)) (by simp only [typeof, ne_uu, eq_sum])
    rw [eval_var hv.s]; exact hs5.load32 (by simp; omega) rfl
  refine wp_set (v := Val.of_bool (!decide (BitVec.ofNat 32 (at4 s (28 + eLen s)) = sum0 (s.take (28 + eLen s)))))
    (eval_cast hsum (by cases decide (BitVec.ofNat 32 (at4 s (28 + eLen s)) = sum0 (s.take (28 + eLen s))) <;> rfl)) ?_
  refine wp_thenRet (temps_gss _ _ _) (fun h => wp_ret hf (by simp only [Exec.evalExpr]) rfl
      (hstop _ (fun h' => by rw [decide_eq_true h'.sum] at h; cases h) hO)) (fun h => ?_)
  have hsumok : BitVec.ofNat 32 (at4 s (28 + eLen s)) = sum0 (s.take (28 + eLen s)) := by simpa using h
  clear h hsum
  generalize Val.of_bool (!decide (BitVec.ofNat 32 (at4 s (28 + eLen s)) = sum0 (s.take (28 + eLen s)))) = w1
  generalize Common.Values.val.Vint (Hash.ofBV (Hash.hash 2166136261#32 (s.take (28 + eLen s)))) = w2
  have hp5 : Params le (PTree.set (idOf 228) w1 (set_opttemp (some (idOf 229)) w2 le3)) := (hp2.set _ (by decide)).set _ (by decide)
  have gI5 : PTree.get INS (PTree.set (idOf 228) w1 (set_opttemp (some (idOf 229)) w2 le3)) = some (.Vptr B.j (ofs (so + 28))) := by
    rw [temps_gso _ _ (by decide)]; show PTree.get INS (PTree.set _ _ _) = _; rw [temps_gso _ _ (by decide)]; exact gI
  generalize PTree.set (idOf 228) w1 (set_opttemp (some (idOf 229)) w2 le3) = le5 at hp5 gI5 ⊢
  -- does it apply?
  have hP := at8_lt s 0
  have hD := at8_lt s 8
  have hT := T.keep H.text (Mem.unchanged_on_implies _ _ _ _ hO.rest fun b _ hf _ ho => H.clear b (.inl ho) hf)
  have hTl := T.short H.text
  have gT5 : ∀ {le'}, Params le le' → PTree.get TP le' = some (.Vptr B.t (ofs B.to)) := fun h => by rw [h TP (by decide)]; exact gT
  have tp5 : Mem.load Mptr m' B.t (zOfInt B.to) = some (.Vptr B.x (ofs 0)) := hO.load H.tp (n := 8) rfl fun i _ h => ha.t h
  apply wp_seq; apply wp_seq; apply wp_seq
  refine wp_calls (T.len B.x t) (hv.none _ (by decide)) (args1 (eval_tX (gT5 hp5) (by have := ha.tfit; omega) tp5) rfl) ⟨rfl, hT.1⟩ ?_
  rintro tr v m' ⟨rfl, rfl, rfl⟩
  have hp6 : Params le (set_opttemp (some (idOf 230)) (.Vlong (lr t.length)) le5) := hp5.set _ (by decide)
  have gI6 : PTree.get INS (set_opttemp (some (idOf 230)) (.Vlong (lr t.length)) le5) = some (.Vptr B.j (ofs (so + 28))) := by
    show PTree.get INS (PTree.set _ _ _) = _; rw [temps_gso _ _ (by decide)]; exact gI5
  refine wp_if (v := Val.of_bool (decide (t.length < ePos s))) (b := decide (t.length < ePos s))
    (eval_bin (e5 _ 0 (by omega)) (eval_tmp (temps_gss _ _ _)) (by simp only [typeof, Exec.gt_ll]; rw [lr_ltu hTl hP])) (by simp [typeof]) ?_
  generalize set_opttemp (some (idOf 230)) (.Vlong (lr t.length)) le5 = le6 at hp6 gI6 ⊢
  by_cases hpos : t.length < ePos s
  · rw [decide_eq_true hpos]
    refine wp_set (v := .Vint (ir 1)) (by simp only [Exec.evalExpr]) ?_
    exact wp_thenRet (p := true) (temps_gss _ _ _) (fun _ => wp_ret hf (by simp only [Exec.evalExpr]) rfl
      (hstop _ (fun h => by have := h.pos; omega) hO)) (fun h => by cases h)
  rw [decide_eq_false hpos]
  apply wp_seq
  refine wp_calls (T.len B.x t) (hv.none _ (by decide)) (args1 (eval_tX (gT5 hp6) (by have := ha.tfit; omega) tp5) rfl) ⟨rfl, hT.1⟩ ?_
  rintro tr v m' ⟨rfl, rfl, rfl⟩
  refine wp_set (v := Val.of_bool (decide (t.length - ePos s < eDel s))) (eval_cast (eval_bin (e5 _ 1 (by omega))
    (eval_bin (x := .Vlong (lr (t.length - ePos s : Nat))) (eval_tmp (temps_gss _ _ _)) (e5 _ 0 (by omega)) (by
      simp only [typeof, sub_ll, lr_sub]; rw [Int.ofNat_sub (Nat.le_of_not_lt hpos)]))
    (by simp only [typeof, Exec.gt_ll]; rw [lr_ltu (by omega) hD]))
    (by cases decide (t.length - ePos s < eDel s) <;> rfl)) ?_
  refine wp_thenRet (temps_gss _ _ _) (fun h => wp_ret hf (by simp only [Exec.evalExpr]) rfl
      (hstop _ (fun h' => by have := h'.del; have := of_decide_eq_true h; omega) hO)) (fun h => ?_)
  have hdel : ¬ t.length - ePos s < eDel s := of_decide_eq_false h
  have hE : Edit s t := ⟨h4, hsumok, by omega, by omega⟩
  clear h
  generalize Val.of_bool (decide (t.length - ePos s < eDel s)) = w1
  generalize Common.Values.val.Vlong (lr t.length) = w2
  have hp7 : Params le (PTree.set (idOf 231) w1 (set_opttemp (some (idOf 232)) w2 le6)) := (hp6.set _ (by decide)).set _ (by decide)
  have gI7 : PTree.get INS (PTree.set (idOf 231) w1 (set_opttemp (some (idOf 232)) w2 le6)) = some (.Vptr B.j (ofs (so + 28))) := by
    rw [temps_gso _ _ (by decide)]; show PTree.get INS (PTree.set _ _ _) = _; rw [temps_gso _ _ (by decide)]; exact gI6
  generalize PTree.set (idOf 231) w1 (set_opttemp (some (idOf 232)) w2 le6) = le7 at hp7 gI7 ⊢
  -- text_delete
  have hM5 : Moved T B m m' := Moved.ofOurs T hO H.text rfl fun b hb => H.clear b (.inl hb)
  have cl5 : ∀ b, B.ours b ∨ b = B.j ∨ b = B.t ∨ b = B.u → ¬ T.foot m' B.x b := fun b hb hf => H.clear b hb ((hT.2 b).1 hf)
  have vj : Mem.valid_block m' B.j := by
    have := hsrc.byte_at (i := 0) (by rw [hlen]; omega); exact valid_load this
  have vof : ∀ {b}, B.ours b ∨ b = B.j ∨ b = B.t ∨ b = B.u → Mem.valid_block m' b := by
    have hR := valid_room (hr5.room) (by omega)
    have hE := valid_room (H.re.keep hO) (by omega)
    have hS := valid_room (H.rst.keep hO) (by omega)
    have hZ := valid_room (H.rs.keep hO) (by omega)
    have hU := valid_room (H.ru.keep hO) (by omega)
    rintro b ((rfl | rfl | rfl | rfl) | rfl | rfl | rfl) <;> first | assumption | exact valid_load tp5
  have hins5 : Held m' B.j (so + 28) (eIns s) := (H.rd.src.sub 28 (eLen s) (by omega)).only hO fun i _ h => ha.j h
  apply wp_seq; apply wp_seq; apply wp_seq
  refine wp_calls (T.delete B.x t (ePos s) (eDel s)) (hv.none _ (by decide)) (argsC (eval_tX (gT5 hp7) (by have := ha.tfit; omega) tp5) rfl
    (argsC (eval_cast (e5 _ 0 (by omega)) rfl) rfl (args1 (eval_cast (e5 _ 1 (by omega)) rfl) rfl))) ⟨rfl, hT.1, by omega, by omega⟩ ?_
  rintro tr v m6 ⟨rfl, hU6, hg6, hres⟩
  have hM6 : Moved T B m m6 := by
    refine ⟨Mem.unchanged_on_trans _ _ _ _ hM5.rest (Mem.unchanged_on_implies _ _ _ _ hU6 fun b i hb _ hf => hb.2.2.1 ((hT.2 b).1 hf)),
      fun b i k p hv hb hp => Mem.perm_unchanged_on _ _ _ _ _ _ _ hU6 (fun h => (hM5.grown b h).elim hb fun h => h hv) (hM5.perm b i k p hv hb hp), fun b hb => ?_⟩
    rcases hg6 b hb with h | h
    · exact .inl ((hT.2 b).1 h)
    · exact .inr fun hv => h (Mem.valid_block_unchanged_on _ _ _ _ hM5.rest hv)
  have cl6 : ∀ b, B.ours b ∨ b = B.j ∨ b = B.t ∨ b = B.u → ¬ T.foot m6 B.x b := fun b hb hf =>
    (hg6 b hf).elim (cl5 b hb) fun h => h (vof hb)
  have cl5' := fun b hb (_ : Z) => cl5 b hb
  have hr6 := hr5.keep hU6 (cl5' _ (.inl (.inl rfl))) (cl5' _ (.inr (.inl rfl)))
  have he6 : Held m6 B.e 0 (s.take 24) := he5.keep hU6 fun i _ => cl5' _ (.inl (.inr (.inl rfl))) i
  have hst6 : Held m6 B.st 0 ((s.drop 24).take 4) := hst5.keep hU6 fun i _ => cl5' _ (.inl (.inr (.inr (.inl rfl)))) i
  have hins6 : Held m6 B.j (so + 28) (eIns s) := hins5.keep hU6 fun i _ => cl5' _ (.inr (.inl rfl)) i
  have tp6 := load_keep tp5 hU6 (cl5' _ (.inr (.inr (.inl rfl))))
  have hp8 : Params le (set_opttemp (some (idOf 233)) v le7) := hp7.set _ (by decide)
  have gI8 : PTree.get INS (set_opttemp (some (idOf 233)) v le7) = some (.Vptr B.j (ofs (so + 28))) := by
    show PTree.get INS (PTree.set _ _ _) = _; rw [temps_gso _ _ (by decide)]; exact gI7
  have gv : PTree.get (idOf 233) (set_opttemp (some (idOf 233)) v le7) = some v := temps_gss _ _ _
  generalize set_opttemp (some (idOf 233)) v le7 = le8 at hp8 gI8 gv ⊢
  rcases hres with ⟨rfl, hI6⟩ | ⟨rfl, hbad⟩
  case inr =>
    refine wp_if (v := .Vint (ir (-1))) (b := true) (eval_tmp gv) rfl ?_
    refine wp_set (v := .Vint (ir 1)) (by simp only [Exec.evalExpr]) ?_
    exact wp_thenRet (p := true) (temps_gss _ _ _) (fun _ => wp_ret hf (by simp only [Exec.evalExpr]; rfl) rfl (hfail _ hE hM6 ⟨_, hbad⟩)) (fun h => by cases h)
  refine wp_if (v := .Vint (ir 0)) (b := false) (eval_tmp gv) rfl ?_
  -- text_insert
  have hil : (eIns s).length = eLen s := by simp; omega
  have hpt : (t.take (ePos s)).length = ePos s := by simp; omega
  apply wp_seq
  refine wp_calls (T.insert B.x (t.take (ePos s) ++ t.drop (ePos s + eDel s)) (ePos s) B.j (so + 28) (eIns s)) (hv.none _ (by decide))
    (argsC (eval_tX (gT5 hp8) (by have := ha.tfit; omega) tp6) rfl (argsC (eval_cast (e_at hv.arr he6 h28 0 (by omega)) rfl) rfl
      (argsC (eval_tmp gI8) rfl (args1 (eval_cast (e_at hv.arr he6 h28 2 (by omega)) rfl) (by rw [hil]; rfl)))))
    ⟨rfl, hI6, by rw [List.length_append, hpt]; omega, hins6, cl6 _ (.inr (.inl rfl)), by omega⟩ ?_
  rintro tr v m7 ⟨rfl, hU7, hg7, hres⟩
  have hM7 : Moved T B m m7 := by
    refine ⟨Mem.unchanged_on_trans _ _ _ _ hM6.rest (Mem.unchanged_on_implies _ _ _ _ hU7 fun b i hb _ hf => (hM6.grown b hf).elim hb.2.2.1 fun h => h hb.1),
      fun b i k p hv hb hp => Mem.perm_unchanged_on _ _ _ _ _ _ _ hU7 (fun h => (hM6.grown b h).elim hb fun h => h hv) (hM6.perm b i k p hv hb hp), fun b hb => ?_⟩
    rcases hg7 b hb with h | h
    · exact hM6.grown b h
    · exact .inr fun hv => h (Mem.valid_block_unchanged_on _ _ _ _ hM6.rest hv)
  have cl7 : ∀ b, B.ours b ∨ b = B.j ∨ b = B.t ∨ b = B.u → ¬ T.foot m7 B.x b := fun b hb hf =>
    (hg7 b hf).elim (cl6 b hb) fun h => h (Mem.valid_block_unchanged_on _ _ _ _ hU6 (vof hb))
  have hUU : Mem.unchanged_on (fun b _ => B.ours b ∨ b = B.j ∨ b = B.t ∨ b = B.u) m' m7 :=
    Mem.unchanged_on_trans _ _ _ _ (Mem.unchanged_on_implies _ _ _ _ hU6 fun b _ hb _ => cl5 b hb)
      (Mem.unchanged_on_implies _ _ _ _ hU7 fun b _ hb _ => cl6 b hb)
  have hr7 := hr5.keep hUU (fun _ => .inl (.inl rfl)) (fun _ => .inr (.inl rfl))
  have hst7 : Held m7 B.st 0 ((s.drop 24).take 4) := hst5.keep hUU fun i _ => .inl (.inr (.inr (.inl rfl)))
  have tp7 := load_keep tp5 hUU (fun _ => .inr (.inr (.inl rfl)))
  have re7 := Room.keep' (H.re.keep hO) hUU (fun _ => .inl (.inr (.inl rfl)))
  have rt7 := Room.keep' (H.rst.keep hO) hUU (fun _ => .inl (.inr (.inr (.inl rfl))))
  have rs7 := Room.keep' (H.rs.keep hO) hUU (fun _ => .inl (.inr (.inr (.inr rfl))))
  have ru7 := Room.keep' (H.ru.keep hO) hUU (fun _ => .inr (.inr (.inr rfl)))
  have hp9 : Params le (set_opttemp (some (idOf 235)) v le8) := hp8.set _ (by decide)
  have gv : PTree.get (idOf 235) (set_opttemp (some (idOf 235)) v le8) = some v := temps_gss _ _ _
  generalize set_opttemp (some (idOf 235)) v le8 = le9 at hp9 gv ⊢
  rcases hres with ⟨rfl, hI7⟩ | ⟨rfl, hbad⟩
  case inr =>
    refine wp_set (v := .Vint (ir 1)) (eval_cast (eval_tmp gv) rfl) ?_
    exact wp_thenRet (p := true) (temps_gss _ _ _) (fun _ => wp_ret hf (by simp only [Exec.evalExpr]; rfl) rfl (hfail _ hE hM7 ⟨_, hbad⟩)) (fun h => by cases h)
  refine wp_set (v := .Vint (ir 0)) (eval_cast (eval_tmp gv) rfl) ?_
  refine wp_thenRet (p := false) (temps_gss _ _ _) (fun h => by cases h) (fun _ => ?_)
  replace hp9 := hp9.set (i := idOf 234) (.Vint (ir 0)) (by decide)
  generalize PTree.set (idOf 234) (.Vint (ir 0)) le9 = le10 at hp9 ⊢
  rw [List.take_left' hpt, List.drop_left' hpt] at hI7
  -- *state = st
  obtain ⟨m8, hs8, hW8, hL8, -⟩ := store_ok .Mint32 (.Vint (ir (eSt s))) (n := 4) rfl ru7 ha.ualign
  have huf := ha.ufit
  apply wp_seq; apply wp_skip
  refine wp_assign (loc := B.u) (ofs := ofs B.uo) (bf := .Full) (v2 := .Vint (ir (eSt s))) (v := .Vint (ir (eSt s))) (m' := m8) ?_ ?_ rfl ?_ ?_
  · simp only [Exec.evalLvalue, Exec.evalExpr, show PTree.get jr.id.state le10 = _ from (hp9 _ (by decide)).trans gU]
  · rw [eval_var hv.st]; exact hst7.load32 (by simp; omega) rfl
  · show Mem.store _ _ _ (Ptrofs.unsigned _) _ = _
    rw [unsigned_ofs (by omega)]; exact hs8
  have nu : ∀ {b : block}, b ≠ B.u → ∀ i, ¬ Span B.u B.uo 4 b i := fun h i hs => h hs.1
  have ou : ∀ {b}, B.ours b → b ≠ B.u := fun h e => ha.u (e ▸ h)
  have hK := T.keep hI7 (Mem.unchanged_on_implies _ _ _ _ hW8.rest fun b i hf _ hs => cl7 b (.inr (.inr (.inr hs.1))) hf)
  have hM8 : Moved T B m m8 := ⟨Mem.unchanged_on_trans _ _ _ _ hM7.rest (Mem.unchanged_on_implies _ _ _ _ hW8.rest fun b i hb _ => hb.2.2.2),
    fun b i k p hv hb hp => hW8.perm _ _ _ _ (hM7.perm b i k p hv hb hp), fun b hb => hM7.grown b ((hK.2 b).1 hb)⟩
  refine hdone le10 m8 hE hp9 hM8 ⟨?_, re7.keep hW8, rt7.keep hW8, rs7.keep hW8, ru7.keep hW8, load_keep tp7 hW8.rest (nu ha.tu), hK.1,
    fun b hb hf => cl7 b hb ((hK.2 b).1 hf)⟩ hL8
  have := hr7.keep hW8.rest (nu (ou (.inl rfl))) (nu ha.ju)
  rw [show so + (28 + eLen s + 4) = so + 28 + eLen s + 4 by omega]; exact this

#print axioms edit_ok

end Homeros.Reader
