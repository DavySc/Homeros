import HomerosProof.Frames

/-! # `sum_text`: the base's text, 32 bytes at a time (src/file/journal.c) -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

/-! ## The specification -/

/-- XXH64's round. -/
def rnd (h w : BitVec 64) : BitVec 64 :=
  let x := h + w * 14029467366897019727#64
  (x <<< 31 ||| x >>> 33) * 11400714785074694791#64

/-- Lane `l` of the sum `H` (four numbers, as 32 bytes) after the block `b`. -/
def lane (H b : List UInt8) (l : Nat) : Nat := (rnd (BitVec.ofNat 64 (at8 H (8 * l))) (BitVec.ofNat 64 (at8 b (8 * l)))).toNat

/-- The first `k` lanes. -/
def lanes (H b : List UInt8) : Nat → List UInt8
  | 0 => []
  | k + 1 => lanes H b k ++ le 8 (lane H b k)

/-- Up to 32 bytes, filled up with zeros. -/
def blk (s : List UInt8) : List UInt8 := s.take 32 ++ List.replicate (32 - s.length) 0

def sumText (H s : List UInt8) : List UInt8 :=
  if _h : s = [] then H else sumText (lanes H (blk s) 4) (s.drop 32)
termination_by s.length
decreasing_by
  have : 0 < s.length := List.length_pos_iff.2 ‹_›
  simp; omega

@[simp] theorem lanes_length (H b : List UInt8) (k : Nat) : (lanes H b k).length = 8 * k := by
  induction k with
  | zero => rfl
  | succ k ih => simp [lanes, ih]; omega

theorem blk_length (s : List UInt8) : (blk s).length = 32 := by simp [blk]; omega

/-! ## The body -/

abbrev W := jr.id.w
abbrev HH := jr.id.h
abbrev PP := idOf 25
abbrev IX := jr.id.i
abbrev LX := jr.id.l
abbrev XX := jr.id.x
abbrev wA : expr := .Evar W (tarray tulong 4)
abbrev hT : expr := .Etempvar HH (tptr tulong)
abbrev ixT : expr := .Etempvar IX tulong
abbrev lxT : expr := .Etempvar LX tint
abbrev xT : expr := .Etempvar XX tulong
abbrev at_ (p : expr) (i : expr) : expr := .Ederef (.Ebinop .Oadd p i (tptr tulong)) tulong
abbrev zeroW (k : Int) : statement := skip1 (.Sassign (at_ wA (ci k tint)) (ci 0 tint))
abbrev restE : expr := .Ebinop .Osub nT ixT tulong
abbrev copyW : statement := .Ssequence (skip1 (.Sifthenelse (.Ebinop .Olt restE (ci 32 tint) tint)
    (skip1 (.Sset (idOf 224) (.Ecast restE tulong))) (skip1 (.Sset (idOf 224) (.Ecast (ci 32 tint) tulong)))))
  (.Scall none (.Evar jr.id.memcpy (tfun [tptr .Tvoid, tptr .Tvoid, tulong] (tptr .Tvoid)))
    [wA, .Ebinop .Oadd (.Etempvar PP (tptr tschar)) ixT (tptr tschar), tmp 224 tulong])
abbrev setX : statement := skip1 (.Sset XX (.Ebinop .Oadd (at_ hT lxT) (.Ebinop .Omul (at_ wA lxT) (cl 14029467366897019727 tulong) tulong) tulong))
abbrev setH : statement := skip1 (.Sassign (at_ hT lxT) (.Ebinop .Omul (.Ebinop .Oor (.Ebinop .Oshl xT (ci 31 tint) tulong)
  (.Ebinop .Oshr xT (ci 33 tint) tulong) tulong) (cl 11400714785074694791 tulong) tulong))
abbrev lanesS : statement := .Ssequence (skip1 (.Sset LX (ci 0 tint)))
  (.Sloop (.Ssequence (skip1 (.Sifthenelse (.Ebinop .Olt lxT (ci 4 tint) tint) .Sskip .Sbreak)) (.Ssequence setX setH))
    (skip1 (.Sset LX (.Ebinop .Oadd lxT (ci 1 tint) tint))))

kernel_rfl sum_body : jr.body.sum_text = .Ssequence (skip1 (.Sset IX (.Ecast (ci 0 tint) tulong)))
  (.Sloop (.Ssequence (skip1 (.Sifthenelse (.Ebinop .Olt ixT nT tint) .Sskip .Sbreak))
      (.Ssequence (zeroW 0) (.Ssequence (zeroW 1) (.Ssequence (zeroW 2) (.Ssequence (zeroW 3) (.Ssequence copyW lanesS))))))
    (skip1 (.Sset IX (.Ebinop .Oadd ixT (ci 32 tint) tulong))))

/-! ## Elements of an array of `uint64_t` -/

variable {xi : ExternalCalls} {ge : genv}

theorem ofs_mul8 (o k : Nat) (hk : k < 2 ^ 31) :
    Ptrofs.add (ofs o) (Ptrofs.mul (Ptrofs.repr (zOfInt 8)) (Ptrofs.of_ints (ir k))) = ofs (o + 8 * k) := by
  apply bvp_inj.1
  rw [bvp_add, bvp_mul, bvp_repr, bvp_repr, bvp_repr, bvp_of_ints, toInt_ir ⟨by omega, by omega⟩, intOfZ_zOfInt, intOfZ_zOfInt, intOfZ_zOfInt,
    ← BitVec.ofInt_mul, ← BitVec.ofInt_add]; congr 1

section
variable {e : env} {le' : temp_env} {m : mem} {b : block} {o k : Nat} {p i : expr}

/-- The address of `p[i]`. -/
theorem eval_ix (hp : Exec.evalExpr ge e le' m p = some (.Vptr b (ofs o))) (ht : typeof p = tptr tulong ∨ typeof p = tarray tulong 4)
    (hi : Exec.evalExpr ge e le' m i = some (.Vint (ir k))) (hti : typeof i = tint) (hk : k < 2 ^ 31) :
    Exec.evalExpr ge e le' m (.Ebinop .Oadd p i (tptr tulong)) = some (.Vptr b (ofs (o + 8 * k))) := by
  refine eval_bin hp hi ?_
  rw [← ofs_mul8 o k hk, hti]
  rcases ht with ht | ht <;> rw [ht] <;> rfl

theorem eval_at (h : Exec.evalExpr ge e le' m (.Ebinop .Oadd p i (tptr tulong)) = some (.Vptr b (ofs o))) (hf : o < 2 ^ 64) :
    Exec.evalExpr ge e le' m (at_ p i) = Mem.load .Mint64 m b (zOfInt o) := by
  simp only [Exec.evalExpr] at h ⊢
  simp only [h]
  show Mem.load _ _ _ (Ptrofs.unsigned _) = _
  rw [unsigned_ofs hf]

/-- `p[i] = a`. -/
theorem wp_put {f : function} {Q : Post} {a : expr} {v w : val} {m' : mem}
    (h : Exec.evalExpr ge e le' m (.Ebinop .Oadd p i (tptr tulong)) = some (.Vptr b (ofs o))) (hf : o < 2 ^ 64)
    (ha : Exec.evalExpr ge e le' m a = some w) (hw : sem_cast w (typeof a) tulong m = some v)
    (hs : Mem.store .Mint64 m b (zOfInt o) v = some m') (hq : Q.normal E0 e le' m') : Wp xi ge f (skip1 (.Sassign (at_ p i) a)) Q e le' m := by
  apply wp_seq; apply wp_skip
  refine wp_assign (loc := b) (ofs := ofs o) (bf := .Full) (v := v) (m' := m') ?_ ha hw ?_ hq
  · simp only [Exec.evalLvalue, h]
  · show Mem.store _ _ _ (Ptrofs.unsigned _) _ = _
    rw [unsigned_ofs hf]; exact hs
end

/-! ## One round -/

theorem bv64_lr (n : Nat) : bv64 (lr n) = BitVec.ofNat 64 n := by
  rw [bv64_repr, intOfZ_zOfInt, BitVec.ofInt_natCast]

theorem lr_round {x : Lib.Integers.int64} {H B : Nat} (k1 k2 : Nat) (h : x = Lib.Integers.Int64.add (lr H) (Lib.Integers.Int64.mul (lr B) (lr k1))) :
    Lib.Integers.Int64.mul (Lib.Integers.Int64.or (Lib.Integers.Int64.shl x (lr (31 : Nat))) (Lib.Integers.Int64.shru x (lr (33 : Nat)))) (lr k2) =
      lr (((BitVec.ofNat 64 H + BitVec.ofNat 64 B * BitVec.ofNat 64 k1) <<< 31 ||| (BitVec.ofNat 64 H + BitVec.ofNat 64 B * BitVec.ofNat 64 k1) >>> 33) *
        BitVec.ofNat 64 k2).toNat := by
  apply bv64_inj.1
  rw [bv64_mul, bv64_or, bv64_shl, bv64_shru, h, bv64_add, bv64_mul]
  simp only [bv64_lr, BitVec.ofNat_toNat, BitVec.setWidth_eq, BitVec.toNat_ofNat]

/-- `num` of bytes put back with `le` in the middle. -/
theorem at8_mid (x y : List UInt8) (n : Nat) (hn : n < 2 ^ 64) : at8 (x ++ (le 8 n ++ y)) x.length = n := by
  rw [at8, List.drop_left, List.take_left' (le_length 8 n)]; exact num_le 8 n hn

theorem at8_right (x y : List UInt8) (a : Nat) (h : x.length ≤ a) : at8 (x ++ y) a = at8 y (a - x.length) := by
  simp only [at8, List.drop_append, List.drop_eq_nil_of_le h, List.nil_append]

theorem lane_lt (H b : List UInt8) (l : Nat) : lane H b l < 2 ^ 64 := BitVec.isLt _

section
variable {f : function} {e : env} {m : mem} {hb wb : block} {ho : Nat} {H b : List UInt8}

/-- The four lanes, one by one. -/
theorem wp_lanes {Q : Post} {le1 : temp_env} (hv : PTree.get W e = some (wb, tarray tulong 4)) (gH : PTree.get HH le1 = some (.Vptr hb (ofs ho)))
    (hH : Held m hb ho H) (hHl : H.length = 32) (hB : Held m wb 0 b) (hBl : b.length = 32) (hne : hb ≠ wb) (hr : Room m hb ho 32)
    (hal : ho % 8 = 0) (hfit : ho + 32 < 2 ^ 64)
    (hq : ∀ le' m', (∀ i, i ≠ LX → i ≠ XX → PTree.get i le' = PTree.get i le1) → Wrote hb ho 32 m m' → Held m' hb ho (lanes H b 4) → Q.normal E0 e le' m') :
    Wp xi ge f lanesS Q e le1 m := by
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (v := .Vint (ir (0 : Nat))) (by simp only [Exec.evalExpr]; rfl) ?_
  let Inv := fun (l : Nat) (t : trace) (e' : env) (le' : temp_env) (m' : mem) => t = E0 ∧ e' = e ∧ l ≤ 4 ∧ PTree.get LX le' = some (.Vint (ir l)) ∧
    (∀ i, i ≠ LX → i ≠ XX → PTree.get i le' = PTree.get i le1) ∧ Wrote hb ho 32 m m' ∧ Held m' hb ho (lanes H b l ++ H.drop (8 * l))
  refine wp_loop (I := fun v t e' le' m' => ∃ l, v = 4 - l ∧ Inv l t e' le' m')
    (J := fun v t e' le' m' => ∃ l, v = 4 - l ∧ l < 4 ∧ PTree.get LX le' = some (.Vint (ir l)) ∧ t = E0 ∧ e' = e ∧
      (∀ i, i ≠ LX → i ≠ XX → PTree.get i le' = PTree.get i le1) ∧ Wrote hb ho 32 m m' ∧ Held m' hb ho (lanes H b (l + 1) ++ H.drop (8 * (l + 1)))) ?_ ?_
    (n := 4) ⟨0, rfl, rfl, rfl, by omega, temps_gss _ _ _, fun i h1 _ => temps_gso _ _ h1, Only.refl _ _, by simpa [lanes] using hH⟩
  · rintro v t e' le' m' ⟨l, rfl, rfl, rfl, hl, gl, hg, hW, hh⟩
    apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool (decide ((l : Int) < 4))) (b := decide ((l : Int) < 4)) (eval_bin (eval_tmp gl) (w := .Vint (ir 4)) (by simp only [Exec.evalExpr]) (by
      simp only [typeof, Exec.lt_ii]; rw [ir_lt ⟨by omega, by omega⟩ ⟨by omega, by omega⟩])) (by simp [typeof]) ?_
    by_cases hlt : l < 4
    case neg =>
      rw [decide_eq_false (by omega)]; apply wp_break
      have : l = 4 := by omega
      subst this
      refine hq le' m' hg hW ?_
      rw [List.drop_eq_nil_of_le (by omega), List.append_nil] at hh; exact hh
    rw [decide_eq_true (by omega)]; apply wp_skip
    have gh' : PTree.get HH le' = some (.Vptr hb (ofs ho)) := by rw [hg _ (by decide) (by decide)]; exact gH
    have hB' : Held m' wb 0 b := hB.only hW fun i _ h => hne h.1.symm
    have loadB : Mem.load .Mint64 m' wb (zOfInt (0 + 8 * l : Nat)) = some (.Vlong (lr (at8 b (8 * l)))) :=
      (hB'.sub (8 * l) 8 (by omega)).load64 (by simp; omega) (by omega)
    have loadH : Mem.load .Mint64 m' hb (zOfInt (ho + 8 * l : Nat)) = some (.Vlong (lr (at8 H (8 * l)))) := by
      have := (hh.sub (8 * l) 8 (by simp; omega)).load64 (by simp; omega) (by omega)
      have e : num (((lanes H b l ++ H.drop (8 * l)).drop (8 * l)).take 8) = at8 H (8 * l) := by
        rw [show (lanes H b l ++ H.drop (8 * l)).drop (8 * l) = H.drop (8 * l) from List.drop_left' (lanes_length H b l)]
      rw [e] at this; exact this
    have aH : ∀ {le''}, PTree.get HH le'' = some (.Vptr hb (ofs ho)) → PTree.get LX le'' = some (.Vint (ir l)) →
        Exec.evalExpr ge e' le'' m' (.Ebinop .Oadd hT lxT (tptr tulong)) = some (.Vptr hb (ofs (ho + 8 * l))) := fun h1 h2 =>
      eval_ix (eval_tmp h1) (.inl rfl) (eval_tmp h2) rfl (by omega)
    apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_set (v := .Vlong (Lib.Integers.Int64.add (lr (at8 H (8 * l))) (Lib.Integers.Int64.mul (lr (at8 b (8 * l))) (lr 14029467366897019727)))) ?_ ?_
    · refine eval_bin (v := .Vlong (lr (at8 H (8 * l)))) (by rw [eval_at (aH gh' gl) (by omega)]; exact loadH)
        (w := .Vlong (Lib.Integers.Int64.mul (lr (at8 b (8 * l))) (lr 14029467366897019727))) ?_ rfl
      refine eval_bin (v := .Vlong (lr (at8 b (8 * l)))) ?_ (w := .Vlong (lr 14029467366897019727)) (by simp only [Exec.evalExpr]) rfl
      rw [eval_at (eval_ix (o := 0) (by simp only [Exec.evalExpr, lval_var hv]; rfl) (.inr rfl) (eval_tmp gl) rfl (by omega)) (by omega)]
      exact loadB
    generalize hx : Lib.Integers.Int64.add (lr (at8 H (8 * l))) (Lib.Integers.Int64.mul (lr (at8 b (8 * l))) (lr 14029467366897019727)) = x
    have gl2 : PTree.get LX (PTree.set XX (.Vlong x) le') = some (.Vint (ir l)) := by rw [temps_gso _ _ (by decide)]; exact gl
    have gh2 : PTree.get HH (PTree.set XX (.Vlong x) le') = some (.Vptr hb (ofs ho)) := by rw [temps_gso _ _ (by decide)]; exact gh'
    have hrl : Room m' hb (ho + (lanes H b l).length) 8 := fun i hi => hr.keep hW i ⟨by have := hi.1; omega, by
      have := hi.2; rw [lanes_length] at this; omega⟩
    have hs : H.drop (8 * l) = (H.drop (8 * l)).take 8 ++ H.drop (8 * (l + 1)) := by
      rw [show 8 * (l + 1) = 8 * l + 8 by omega, ← List.drop_drop, List.take_append_drop]
    rw [hs] at hh
    obtain ⟨m2, hst, hW2, hh2⟩ := hh.set64 (n := lane H b l) (by simp; omega) (lane_lt H b l) hrl (by rw [lanes_length]; omega)
    rw [lanes_length] at hst hW2
    refine wp_put (aH gh2 gl2) (by omega) (v := .Vlong (lr (lane H b l))) (w := .Vlong (lr (lane H b l))) ?_ rfl hst ?_
    · refine eval_bin (v := .Vlong (Lib.Integers.Int64.or (Lib.Integers.Int64.shl x (lr 31)) (Lib.Integers.Int64.shru x (lr 33))))
        (eval_bin (v := .Vlong (Lib.Integers.Int64.shl x (lr 31))) (eval_bin (eval_tmp (temps_gss _ _ _)) (w := .Vint (ir 31)) (by simp only [Exec.evalExpr]) rfl)
          (w := .Vlong (Lib.Integers.Int64.shru x (lr 33))) (eval_bin (eval_tmp (temps_gss _ _ _)) (w := .Vint (ir 33)) (by simp only [Exec.evalExpr]) rfl) rfl)
        (w := .Vlong (lr 11400714785074694791)) (by simp only [Exec.evalExpr]) ?_
      exact congrArg (fun v => some (val.Vlong v)) (lr_round 14029467366897019727 11400714785074694791 hx.symm)
    refine ⟨l, rfl, hlt, gl2, rfl, rfl, fun i h1 h2 => by rw [temps_gso _ _ h2]; exact hg i h1 h2, hW.trans (hW2.mono fun b i h => ⟨h.1, ?_⟩), ?_⟩
    · have := h.2.1; have := h.2.2; exact ⟨by omega, by omega⟩
    · rw [lanes, List.append_assoc]; exact hh2
  · rintro v t e' le' m' ⟨l, rfl, hl, gl, rfl, rfl, hg, hW, hh⟩
    apply wp_seq; apply wp_skip
    refine wp_set (v := .Vint (ir (l + 1 : Nat))) (eval_bin (eval_tmp gl) (w := .Vint (ir 1)) (by simp only [Exec.evalExpr]) (by
      simp only [typeof, Exec.add_ii, ir_add]; rfl)) ?_
    exact ⟨4 - (l + 1), by omega, l + 1, rfl, rfl, rfl, by omega, temps_gss _ _ _, fun i h1 h2 => by rw [temps_gso _ _ h1]; exact hg i h1 h2, hW, hh⟩
end

/-! ## The block -/

theorem Held.nil (m : mem) (b : block) (o : Nat) : Held m b o [] :=
  Mem.loadbytes_empty _ _ _ _ (by show intOfZ _ ≤ intOfZ _; decide)

theorem le_zero : ∀ k, le k 0 = List.replicate k 0
  | 0 => rfl
  | k + 1 => by rw [le, List.replicate_succ]; exact congrArg _ (le_zero k)

section
variable {f : function} {e : env} {m : mem} {wb : block} {le1 : temp_env}

theorem eval_wA (hv : PTree.get W e = some (wb, tarray tulong 4)) {m : mem} : Exec.evalExpr ge e le1 m wA = some (.Vptr wb (ofs 0)) := by
  simp only [Exec.evalExpr, lval_var hv]; rfl

theorem wp_zeroW {Q : Post} (k : Nat) (hk : k < 4) (hv : PTree.get W e = some (wb, tarray tulong 4)) (hr : Room m wb 0 32)
    (hz : Held m wb 0 (List.replicate (8 * k) 0))
    (hq : ∀ m', Wrote wb 0 32 m m' → Held m' wb 0 (List.replicate (8 * (k + 1)) 0) → Q.normal E0 e le1 m') :
    Wp xi ge f (zeroW k) Q e le1 m := by
  obtain ⟨m', hs, hW, -, -⟩ := store_ok (o := 0 + 8 * k) .Mint64 (.Vlong (lr (0 : Nat))) (n := 8) rfl
    (fun i hi => hr i ⟨by have := hi.1; omega, by have := hi.2; omega⟩) (by show _ % 8 = 0; omega)
  refine wp_put (eval_ix (o := 0) (k := k) (eval_wA hv) (.inr rfl) (by simp only [Exec.evalExpr]) rfl (by omega)) (by omega)
    (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) rfl hs (hq m' (hW.mono fun b i h => ⟨h.1, ?_⟩) ?_)
  · have := h.2.1; have := h.2.2; exact ⟨by omega, by omega⟩
  · rw [show 8 * (k + 1) = 8 * k + 8 by omega, ← List.replicate_append_replicate]
    refine Held.append (hz.only hW fun i hi hs => ?_) ?_
    · have := hi.2; have := hs.2.1; simp at *; omega
    · rw [List.length_replicate, ← le_zero 8]; exact Held.of_store64 (by decide) hs

theorem wp_copyW {Q : Post} {sb : block} {so i : Nat} {s : List UInt8} (hc : Copies xi ge) (hv : PTree.get W e = some (wb, tarray tulong 4))
    (he : PTree.get jr.id.memcpy e = none) (gP : PTree.get PP le1 = some (.Vptr sb (ofs so))) (gN : PTree.get N le1 = some (.Vlong (lr s.length)))
    (gI : PTree.get IX le1 = some (.Vlong (lr i))) (hs : Held m sb so s) (hi : i < s.length) (hf : so + s.length + 32 < 2 ^ 64) (hne : wb ≠ sb)
    (hr : Room m wb 0 32) (hz : Held m wb 0 (List.replicate 32 0))
    (hq : ∀ le' m', (∀ i, i ≠ idOf 224 → PTree.get i le' = PTree.get i le1) → Wrote wb 0 32 m m' → Held m' wb 0 (blk (s.drop i)) → Q.normal E0 e le' m') :
    Wp xi ge f copyW Q e le1 m := by
  have hl : ((s.drop i).take 32).length = min 32 (s.length - i) := by simp
  have hsub : Lib.Integers.Int64.sub (lr s.length) (lr i) = lr ((s.length - i : Nat) : Int) := by
    rw [lr_sub, Int.ofNat_sub (by omega)]
  have hrest : ∀ {m}, Exec.evalExpr ge e le1 m restE = some (.Vlong (lr (s.length - i : Nat))) := fun {m} =>
    eval_bin (eval_tmp gN) (eval_tmp gI) (by simp only [typeof, sub_ll]; exact congrArg (fun v => some (val.Vlong v)) hsub)
  apply wp_seq
  suffices h : ∀ {Q : Post}, Q.normal E0 e (PTree.set (idOf 224) (.Vlong (lr ((s.drop i).take 32).length)) le1) m →
      Wp xi ge f (skip1 (.Sifthenelse (.Ebinop .Olt restE (ci 32 tint) tint)
        (skip1 (.Sset (idOf 224) (.Ecast restE tulong))) (skip1 (.Sset (idOf 224) (.Ecast (ci 32 tint) tulong))))) Q e le1 m by
    refine h ?_
    obtain ⟨b, fd, hsym, hfun, hty, hS⟩ := hc
    have g' : ∀ {j v}, j ≠ idOf 224 → PTree.get j le1 = some v → PTree.get j (PTree.set (idOf 224) (.Vlong (lr ((s.drop i).take 32).length)) le1) = some v := fun h h' => by
      rw [temps_gso _ _ h]; exact h'
    have hsrc : Held m sb (so + i) ((s.drop i).take 32) := by
      have := hs.sub i (min 32 (s.length - i)) (by omega)
      rwa [show (s.drop i).take (min 32 (s.length - i)) = (s.drop i).take 32 by rw [← List.length_drop, ← List.take_eq_take_min]] at this
    refine wp_call (vf := .Vptr b Ptrofs.zero) (vargs := [.Vptr wb (ofs 0), .Vptr sb (ofs (so + i)), .Vlong (lr ((s.drop i).take 32).length)]) fd _
      (hS wb 0 sb (so + i) ((s.drop i).take 32)) rfl ?_ ?_ hfun hty
      ⟨rfl, hsrc, fun i hi => hr i ⟨hi.1, by have := hi.2; omega⟩, hne, by omega, by omega⟩ ?_
    · simp only [Exec.evalExpr, Exec.lvalOfVar, he, hsym]; rfl
    · refine argsC (eval_wA hv) rfl (argsC (w := .Vptr sb (ofs (so + i))) (v := .Vptr sb (ofs (so + i))) ?_ rfl (args1 (eval_tmp (temps_gss _ _ _)) rfl))
      exact eval_bin (eval_tmp (g' (by decide) gP)) (eval_tmp (g' (by decide) gI)) (by
        simp only [typeof, Exec.add_pul]; exact congrArg (fun x => some (Vptr sb x)) (plus_ofs so i))
    · rintro t v m1 ⟨rfl, -, h1, hW⟩
      refine hq _ m1 (fun i hi => temps_gso _ _ hi) (hW.mono fun b i h => ⟨h.1, h.2.1, by have := h.2.2; omega⟩) ?_
      refine h1.append ?_
      rw [show 32 = ((s.drop i).take 32).length + (32 - (s.drop i).length) by simp; omega, ← List.replicate_append_replicate] at hz
      have h2 := hz.split.2
      rw [List.length_replicate] at h2
      exact h2.only hW fun i hi hs => by have := hi.1; have := hs.2.2; omega
  intro Q hQ
  apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (decide (s.length - i < 32))) (b := decide (s.length - i < 32)) (eval_bin hrest (w := .Vint (ir 32)) (by simp only [Exec.evalExpr]) ?_)
    (by simp [typeof]) ?_
  · exact congrArg (fun b => some (Val.of_bool b)) (lr_ltu (a := s.length - i) (b := 32) (by omega) (by decide))
  rw [hl] at hQ
  by_cases h : s.length - i < 32
  · rw [decide_eq_true h]; apply wp_seq; apply wp_skip
    refine wp_set (eval_cast hrest rfl) ?_
    rwa [Nat.min_eq_right (by omega)] at hQ
  · rw [decide_eq_false h]; apply wp_seq; apply wp_skip
    refine wp_set (v := .Vlong (lr (32 : Nat))) (eval_cast (v := .Vint (ir 32)) (by simp only [Exec.evalExpr]) rfl) ?_
    rwa [Nat.min_eq_left (by omega)] at hQ
end

/-! ## All blocks -/

/-- `sum_text` writes the lanes and nothing that was there before. -/
def sumSpec (hb : block) (ho : Nat) (sb : block) (so : Nat) (H s : List UInt8) : FunSpec where
  pre args m := args = [.Vptr hb (ofs ho), .Vptr sb (ofs so), .Vlong (lr s.length)] ∧ Held m hb ho H ∧ H.length = 32 ∧ Held m sb so s ∧
    Room m hb ho 32 ∧ hb ≠ sb ∧ Mem.valid_block m sb ∧ ho % 8 = 0 ∧ ho + 32 < 2 ^ 64 ∧ so + s.length + 32 < 2 ^ 64
  post _ m t _ m' := t = E0 ∧ Held m' hb ho (sumText H s) ∧ Mem.unchanged_on (fun b i => ¬ Span hb ho 32 b i ∧ Mem.valid_block m b) m m' ∧
    ∀ b i k p, Mem.valid_block m b → Mem.perm m b i k p → Mem.perm m' b i k p

theorem sumText_length (H s : List UInt8) (h : H.length = 32) : (sumText H s).length = 32 := by
  rw [sumText]
  split
  · exact h
  · exact sumText_length _ _ (by simp)
termination_by s.length
decreasing_by
  have : 0 < s.length := List.length_pos_iff.2 ‹_›
  simp; omega

section
variable {f : function} {e : env} {m : mem} {hb wb sb : block} {ho so : Nat} {H s : List UInt8}

theorem wp_blocks {Q : Post} {le1 : temp_env} (hc : Copies xi ge) (hv : PTree.get W e = some (wb, tarray tulong 4)) (he : PTree.get jr.id.memcpy e = none)
    (gH : PTree.get HH le1 = some (.Vptr hb (ofs ho))) (gP : PTree.get PP le1 = some (.Vptr sb (ofs so))) (gN : PTree.get N le1 = some (.Vlong (lr s.length)))
    (hH : Held m hb ho H) (hHl : H.length = 32) (hs : Held m sb so s) (hr : Room m hb ho 32) (hw : Room m wb 0 32) (hne : hb ≠ wb) (hns : wb ≠ sb) (hhs : hb ≠ sb)
    (hal : ho % 8 = 0) (hfit : ho + 32 < 2 ^ 64) (hf : so + s.length + 32 < 2 ^ 64)
    (hq : ∀ le' m', Only (fun b i => Span hb ho 32 b i ∨ Span wb 0 32 b i) m m' → Held m' hb ho (sumText H s) → Q.normal E0 e le' m') :
    Wp xi ge f jr.body.sum_text Q e le1 m := by
  rw [sum_body]
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (v := .Vlong (lr (0 : Nat))) (eval_cast (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) rfl) ?_
  let Same := fun (le' : temp_env) (m' : mem) (G : List UInt8) => PTree.get HH le' = some (.Vptr hb (ofs ho)) ∧ PTree.get PP le' = some (.Vptr sb (ofs so)) ∧
    PTree.get N le' = some (.Vlong (lr s.length)) ∧ Only (fun b i => Span hb ho 32 b i ∨ Span wb 0 32 b i) m m' ∧ Held m' hb ho G ∧ G.length = 32
  refine wp_loop (I := fun v t e' le' m' => ∃ i G, v = s.length - i ∧ t = E0 ∧ e' = e ∧ PTree.get IX le' = some (.Vlong (lr i)) ∧ i < s.length + 32 ∧
      Same le' m' G ∧ sumText G (s.drop i) = sumText H s)
    (J := fun v t e' le' m' => ∃ i G, v = s.length - i ∧ t = E0 ∧ e' = e ∧ PTree.get IX le' = some (.Vlong (lr i)) ∧ i < s.length ∧
      Same le' m' G ∧ sumText G (s.drop (i + 32)) = sumText H s) ?_ ?_
    (n := s.length) ⟨0, H, rfl, rfl, rfl, temps_gss _ _ _, by omega, ⟨by rw [temps_gso _ _ (by decide)]; exact gH, by rw [temps_gso _ _ (by decide)]; exact gP,
      by rw [temps_gso _ _ (by decide)]; exact gN, Only.refl _ _, hH, hHl⟩, rfl⟩
  · rintro v t e' le' m' ⟨i, G, rfl, rfl, rfl, gI, hib, ⟨gh, gp, gn, hO, hG, hGl⟩, hsum⟩
    apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool (decide (i < s.length))) (b := decide (i < s.length)) (eval_bin (eval_tmp gI) (eval_tmp gn) (by
      simp only [typeof, Exec.lt_ll]; rw [lr_ltu (by omega) (by omega)])) (by simp [typeof]) ?_
    by_cases hlt : i < s.length
    case neg =>
      rw [decide_eq_false hlt]; apply wp_break
      refine hq le' m' hO ?_
      rw [← hsum, List.drop_eq_nil_of_le (by omega), sumText]; simpa using hG
    rw [decide_eq_true hlt]; apply wp_skip
    have toO : ∀ {a b}, Wrote wb 0 32 a b → Only (fun b i => Span hb ho 32 b i ∨ Span wb 0 32 b i) a b := fun h => h.mono fun _ _ h => .inr h
    apply wp_seq
    refine wp_zeroW 0 (by decide) hv (hw.keep hO) (Held.nil _ _ _) fun m1 w1 z1 => ?_
    apply wp_seq
    refine wp_zeroW 1 (by decide) hv ((hw.keep hO).keep w1) z1 fun m2 w2 z2 => ?_
    replace w2 := w1.trans w2
    apply wp_seq
    refine wp_zeroW 2 (by decide) hv ((hw.keep hO).keep w2) z2 fun m3 w3 z3 => ?_
    replace w3 := w2.trans w3
    apply wp_seq
    refine wp_zeroW 3 (by decide) hv ((hw.keep hO).keep w3) z3 fun m4 w4 z4 => ?_
    replace w4 := w3.trans w4
    apply wp_seq
    have hs4 : Held m4 sb so s := (hs.only hO fun i _ h => h.elim (fun h => hhs h.1.symm) fun h => hns h.1.symm).only w4 fun i _ h => hns h.1.symm
    refine wp_copyW hc hv he gp gn gI hs4 hlt hf hns ((hw.keep hO).keep w4) z4 fun le5 m5 h5 w5 b5 => ?_
    replace w5 := w4.trans w5
    refine wp_lanes hv (by rw [h5 _ (by decide)]; exact gh) (hG.only w5 fun i _ h => hne h.1) hGl b5 (blk_length _) hne ((hr.keep hO).keep w5) hal hfit
      fun le6 m6 h6 w6 g6 => ?_
    have g : ∀ {i}, i ≠ LX → i ≠ XX → i ≠ idOf 224 → PTree.get i le6 = PTree.get i le' := fun a b c => by rw [h6 _ a b, h5 _ c]
    refine ⟨i, _, rfl, rfl, rfl, by rw [g (by decide) (by decide) (by decide)]; exact gI, hlt,
      ⟨by rw [g (by decide) (by decide) (by decide)]; exact gh, by rw [g (by decide) (by decide) (by decide)]; exact gp,
        by rw [g (by decide) (by decide) (by decide)]; exact gn, (hO.trans (toO w5)).trans (w6.mono fun _ _ h => .inl h), g6, by simp⟩, ?_⟩
    rw [← hsum]
    conv => rhs; rw [sumText]
    rw [dite_eq_right (by simp; omega), List.drop_drop]
  · rintro v t e' le' m' ⟨i, G, rfl, rfl, rfl, gI, hlt, ⟨gh, gp, gn, hO, hG, hGl⟩, hsum⟩
    apply wp_seq; apply wp_skip
    refine wp_set (v := .Vlong (lr (i + 32 : Nat))) (eval_bin (eval_tmp gI) (w := .Vint (ir 32)) (by simp only [Exec.evalExpr]) (by
      simp only [typeof, Exec.add_li]; exact congrArg (fun v => some (val.Vlong v)) (lr_add i 32))) ?_
    exact ⟨s.length - (i + 32), by omega, i + 32, G, rfl, rfl, rfl, temps_gss _ _ _, by omega,
      ⟨by rw [temps_gso _ _ (by decide)]; exact gh, by rw [temps_gso _ _ (by decide)]; exact gp, by rw [temps_gso _ _ (by decide)]; exact gn, hO, hG, hGl⟩, hsum⟩
end

theorem sum_ok (hc : Copies xi ge) (hb : block) (ho : Nat) (sb : block) (so : Nat) (H s : List UInt8) :
    Satisfies xi ge (.Internal jr.fn.sum_text) (sumSpec hb ho sb so H s) := by
  let le0 := PTree.set N (.Vlong (lr s.length)) (PTree.set PP (.Vptr sb (ofs so))
    (PTree.set HH (.Vptr hb (ofs ho)) (create_undef_temps jr.fn.sum_text.fn_temps)))
  have hnd : (jr.fn.sum_text.fn_vars.map Prod.fst).Nodup := by decide
  refine satisfies_internal (Entry := fun _ m₀ e le m => Entered ge m₀ jr.fn.sum_text.fn_vars empty_env e m ∧ le = le0) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    obtain ⟨e, m1, ha, h⟩ := enter ge jr.fn.sum_text.fn_vars m empty_env hnd
    exact ⟨e, le0, m1, ⟨norepet_of_nodup hnd, norepet_of_nodup (by decide),
      fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, ha, rfl⟩, h, rfl⟩
  · rintro args m₀ ⟨rfl, hH, hHl, hs, hr, hhs, hvs, hal, hfit, hf⟩
    rw [triple_iff_wp]
    rintro e le m ⟨hE, rfl⟩
    rw [jr.fn.sum_text.fn_body_eq]
    obtain ⟨wb, t, ht, hv, hfr, -, hown⟩ := hE.new W (by decide)
    have ht : t = tarray tulong 4 := by
      simp only [jr.fn.sum_text, List.mem_singleton, Prod.mk.injEq] at ht; exact ht.2
    subst ht
    have hvh := valid_room hr (by decide)
    refine wp_blocks hc hv ?_ ?_ ?_ (temps_gss _ _ _) (hH.only hE.only fun _ _ h => h) hHl (hs.only hE.only fun _ _ h => h) (hr.keep hE.only)
      (hown.room (n := 32) rfl) (fun h => hfr (h ▸ hvh)) (fun h => hfr (h ▸ hvs)) hhs hal hfit hf fun le' m' hO hG => ?_
    · rw [hE.old _ (by decide)]; exact PTree.gempty _ _
    · simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
    · simp (config := {decide := true}) only [le0, temps_gso, temps_gss]
    obtain ⟨m3, h1, h2, h3⟩ := leave hE m' fun i b t hi => by
      by_cases hx : i ∈ jr.fn.sum_text.fn_vars.map Prod.fst
      · obtain ⟨b', t', -, h1, -, -, h4⟩ := hE.new i hx
        rw [hi] at h1; cases h1
        exact fun o ho => hO.perm _ _ _ _ (h4 o ho)
      · rw [hE.old i hx] at hi; exact absurd (hi.symm.trans (PTree.gempty _ _)) (by simp)
    refine ⟨m3, h1, rfl, hG.keep h2 fun _ _ => hvh, ?_, fun b i k p hb hp => h3 b i k p hb (hO.perm _ _ _ _ (hE.only.perm _ _ _ _ hp))⟩
    refine Mem.unchanged_on_trans _ _ _ _ (Mem.unchanged_on_implies _ _ _ _ hE.only.rest fun _ _ _ _ h => h)
      (Mem.unchanged_on_trans _ _ _ _ (Mem.unchanged_on_implies _ _ _ _ hO.rest fun b i h _ h' => ?_) (Mem.unchanged_on_implies _ _ _ _ h2 fun _ _ h _ => h.2))
    exact h'.elim h.1 fun h' => hfr (h'.1 ▸ h.2)

#print axioms sum_ok
end Homeros.Reader
