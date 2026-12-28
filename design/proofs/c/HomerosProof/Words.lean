import HomerosProof.EditEnd

/-! # Numbers stored as bytes -/

namespace Homeros

open CompCert4Lean CompCert4Lean.Common.Values CompCert4Lean.Common.Memory CompCert4Lean.Common.AST
open CompCert4Lean.Common.Memdata CompCert4Lean.Common.Memtype
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word

/-- A number as `k` bytes, the low one first (Journal.lean's `le`). -/
def le : Nat → Nat → List UInt8
  | 0, _ => []
  | k + 1, n => UInt8.ofNat n :: le k (n / 256)

@[simp] theorem le_length (k n : Nat) : (le k n).length = k := by
  induction k generalizing n with
  | zero => rfl
  | succ k ih => simp [le, ih]

theorem num_le (k n : Nat) (h : n < 256 ^ k) : num (le k n) = n := by
  induction k generalizing n with
  | zero => simp [le, num]; simp at h; omega
  | succ k ih =>
    have : n / 256 < 256 ^ k := by rw [Nat.div_lt_iff_lt_mul (by decide)]; rw [Nat.pow_succ] at h; exact h
    simp only [le, num, ih _ this, UInt8.toNat_ofNat']
    omega

theorem mv_ofNat (n : Nat) : memval.Byte (Lib.Integers.Byte.repr (zOfInt n)) = mv (UInt8.ofNat n) := by
  have : ∀ z, toBV (Lib.Integers.Byte.repr z) = BitVec.ofInt 8 (intOfZ z) := toBV_repr
  have h : Lib.Integers.Byte.repr (zOfInt n) = Lib.Integers.Byte.repr (zOfInt (UInt8.ofNat n).toNat) := by
    apply toBV_inj.1
    refine (this _).trans (Eq.trans ?_ (this _).symm)
    rw [intOfZ_zOfInt, intOfZ_zOfInt, UInt8.toNat_ofNat']
    apply BitVec.eq_of_toNat_eq
    simp only [BitVec.toNat_ofInt]; omega
  rw [mv, h]

theorem bytes_le (k n : Nat) : inj_bytes (bytes_of_int k (zOfInt n)) = (le k n).map mv := by
  induction k generalizing n with
  | zero => rfl
  | succ k ih =>
    have hd : ZArith.BinInt.Z.div (zOfInt n) (zOfInt 256) = zOfInt (n / 256 : Nat) := by
      apply intOfZ_injective
      simp only [ZArith.BinInt.Z.div, intOfZ_zOfInt]
      show (n : Int) / 256 = _
      omega
    show memval.Byte _ :: inj_bytes (bytes_of_int k (ZArith.BinInt.Z.div (zOfInt n) (zOfInt 256))) = _
    rw [hd, ih, le, List.map_cons, ← mv_ofNat]

theorem Held.of_store64 {m m' : mem} {b : block} {o n : Nat} (hn : n < 2 ^ 64)
    (h : Mem.store .Mint64 m b (zOfInt o) (.Vlong (lr n)) = some m') : Held m' b o (le 8 n) := by
  have := Mem.loadbytes_store_same _ _ _ _ _ _ h
  unfold Held
  rw [le_length, ← bytes_le]
  refine this.trans ?_
  show some (inj_bytes (bytes_of_int 8 (Lib.Integers.Int64.unsigned (lr n)))) = _
  congr 3
  apply intOfZ_injective; rw [intOfZ_Int64_unsigned, lr_nat n hn, intOfZ_zOfInt]

theorem Held.append {m : mem} {b : block} {o : Nat} {s t : List UInt8} (h : Held m b o s) (h' : Held m b (o + s.length) t) :
    Held m b o (s ++ t) := by
  unfold Held at *
  have e1 : ZArith.BinInt.Z.add (zOfInt o) (zOfInt s.length) = zOfInt (o + s.length : Nat) := intOfZ_injective (by simp [intOfZ_zOfInt])
  have e2 : ZArith.BinInt.Z.add (zOfInt s.length) (zOfInt t.length) = zOfInt ((s ++ t).length : Nat) := intOfZ_injective (by simp [intOfZ_zOfInt])
  have := Mem.loadbytes_concat m b (zOfInt o) (zOfInt s.length) (zOfInt t.length) _ _ h (by show Mem.loadbytes _ _ (ZArith.BinInt.Z.add _ _) _ = _; rw [e1]; exact h')
    (by show (0 : Int) ≤ intOfZ _; rw [intOfZ_zOfInt]; omega) (by show (0 : Int) ≤ intOfZ _; rw [intOfZ_zOfInt]; omega)
  rw [List.map_append, ← this]; exact congrArg _ e2.symm

/-- Eight of the bytes become a number. -/
theorem Held.set64 {m : mem} {b : block} {o n : Nat} {x y z : List UInt8} (h : Held m b o (x ++ (y ++ z))) (hy : y.length = 8)
    (hn : n < 2 ^ 64) (hr : Room m b (o + x.length) 8) (ho : (o + x.length) % 8 = 0) :
    ∃ m', Mem.store .Mint64 m b (zOfInt (o + x.length : Nat)) (.Vlong (lr n)) = some m' ∧ Wrote b (o + x.length) 8 m m' ∧
      Held m' b o (x ++ (le 8 n ++ z)) := by
  obtain ⟨m', hs, hW, -, -⟩ := store_ok .Mint64 (.Vlong (lr n)) (n := 8) rfl hr ho
  refine ⟨m', hs, hW, ?_⟩
  have h1 := h.split.1
  have h2 := h.split.2.split.2
  rw [hy] at h2
  have k1 : Held m' b o x := h1.only hW fun i hi hs => by have := hi.2; have := hs.2.1; omega
  have k2 : Held m' b (o + x.length + 8) z := h2.only hW fun i hi hs => by have := hi.1; have := hs.2.2; omega
  exact k1.append ((Held.of_store64 hn hs).append (by rw [le_length]; exact k2))

end Homeros
