import HomerosProof.Logic
import CompCert4Lean.Common.Memory

/-! # Bytes in memory, as `memcpy` moves them and as numbers are read from them -/

namespace Homeros

open CompCert4Lean CompCert4Lean.Common.Values CompCert4Lean.Common.Memory CompCert4Lean.Common.AST
open CompCert4Lean.Common.Memdata CompCert4Lean.Common.Memtype
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word

/-- A byte as memory holds it. -/
def mv (a : UInt8) : memval := .Byte (Lib.Integers.Byte.repr (zOfInt a.toNat))

/-- Block `b` holds the bytes `s` from offset `o`. -/
def Held (m : mem) (b : block) (o : Nat) (s : List UInt8) : Prop :=
  Mem.loadbytes m b (zOfInt o) (zOfInt s.length) = some (s.map mv)

/-- The number little-endian bytes make (Journal.lean's `num`). -/
def num : List UInt8 → Nat
  | [] => 0
  | a :: r => a.toNat + 256 * num r

theorem num_lt (s : List UInt8) : num s < 256 ^ s.length := by
  induction s with
  | nil => simp [num]
  | cons a r ih => have := a.toNat_lt; simp only [num, List.length_cons, Nat.pow_succ]; omega

theorem unsigned_byte (a : UInt8) : intOfZ (Lib.Integers.Byte.unsigned (Lib.Integers.Byte.repr (zOfInt a.toNat))) = a.toNat := by
  have := a.toNat_lt
  have h : intOfZ (Lib.Integers.Byte.unsigned (Lib.Integers.Byte.repr (zOfInt a.toNat))) =
      ((BitVec.ofInt 8 (intOfZ (zOfInt a.toNat))).toNat : Int) := by
    rw [← toBV_repr]; exact intOfZ_unsigned _
  rw [h, intOfZ_zOfInt, BitVec.toNat_ofInt]; omega

theorem proj_mv (s : List UInt8) : ∃ bl, proj_bytes (s.map mv) = some bl ∧ intOfZ (int_of_bytes bl) = num s := by
  induction s with
  | nil => exact ⟨[], rfl, rfl⟩
  | cons a r ih =>
    obtain ⟨bl, h, e⟩ := ih
    refine ⟨Lib.Integers.Byte.repr (zOfInt a.toNat) :: bl, by
      show (match proj_bytes (r.map mv) with | none => none | some bl => some (_ :: bl)) = _; rw [h], ?_⟩
    have : ∀ a l, int_of_bytes (a :: l) = ZArith.BinInt.Z.add (Lib.Integers.Byte.unsigned a)
        (ZArith.BinInt.Z.mul (int_of_bytes l) (zOfInt 256)) := fun _ _ => rfl
    rw [this, intOfZ_add, intOfZ_mul, e, unsigned_byte, num, intOfZ_zOfInt]; omega

theorem eq_zOfInt {z : Z} {i : Int} (h : intOfZ z = i) : z = zOfInt i := intOfZ_injective (by rw [h, intOfZ_zOfInt])

/-- `i` lies in `n` bytes from `o`. -/
abbrev Within (o n : Nat) (i : Z) : Prop := (o : Int) ≤ intOfZ i ∧ intOfZ i < o + n

/-- Eight bytes read as a `uint64_t`. -/
theorem Held.load64 {m : mem} {b : block} {o : Nat} {s : List UInt8} (h : Held m b o s) (hl : s.length = 8) (ho : o % 8 = 0) :
    Mem.load .Mint64 m b (zOfInt o) = some (.Vlong (lr (num s))) := by
  unfold Held at h; rw [hl] at h
  rw [Mem.loadbytes_load .Mint64 m b (zOfInt o) _ h ⟨zOfInt (o / 8 : Nat), intOfZ_injective (by
    rw [intOfZ_mul, intOfZ_zOfInt, intOfZ_zOfInt, show intOfZ (align_chunk .Mint64) = 8 from rfl]; omega)⟩]
  obtain ⟨bl, hb, e⟩ := proj_mv s
  simp only [decode_val, hb]
  rw [show decode_int bl = int_of_bytes bl from rfl, eq_zOfInt e]

/-- Four bytes read as a `uint32_t`. -/
theorem Held.load32 {m : mem} {b : block} {o : Nat} {s : List UInt8} (h : Held m b o s) (hl : s.length = 4) (ho : o % 4 = 0) :
    Mem.load .Mint32 m b (zOfInt o) = some (.Vint (ir (num s))) := by
  unfold Held at h; rw [hl] at h
  rw [Mem.loadbytes_load .Mint32 m b (zOfInt o) _ h ⟨zOfInt (o / 4 : Nat), intOfZ_injective (by
    rw [intOfZ_mul, intOfZ_zOfInt, intOfZ_zOfInt, show intOfZ (align_chunk .Mint32) = 4 from rfl]; omega)⟩]
  obtain ⟨bl, hb, e⟩ := proj_mv s
  simp only [decode_val, hb]
  rw [show decode_int bl = int_of_bytes bl from rfl, eq_zOfInt e]

theorem Held.split {m : mem} {b : block} {o : Nat} {s t : List UInt8} (h : Held m b o (s ++ t)) :
    Held m b o s ∧ Held m b (o + s.length) t := by
  unfold Held at h
  rw [show zOfInt ((s ++ t).length : Nat) = ZArith.BinInt.Z.add (zOfInt s.length) (zOfInt t.length) from
    intOfZ_injective (by simp [intOfZ_zOfInt])] at h
  obtain ⟨u, v, hu, hv, e⟩ := Mem.loadbytes_split _ _ _ _ _ _ h
    (by show (0 : Int) ≤ intOfZ _; rw [intOfZ_zOfInt]; omega) (by show (0 : Int) ≤ intOfZ _; rw [intOfZ_zOfInt]; omega)
  have hlen : u.length = s.length := by
    rw [Mem.loadbytes_length _ _ _ _ _ hu]; show Int.toNat (intOfZ _) = _; rw [intOfZ_zOfInt]; omega
  rw [List.map_append] at e
  obtain ⟨rfl, rfl⟩ := List.append_inj e.symm (by simpa using hlen)
  exact ⟨hu, by unfold Held; rw [← hv]; congr 1; exact intOfZ_injective (by simp [intOfZ_zOfInt])⟩

/-- Bytes keep where nothing was written. -/
theorem Held.keep {m m' : mem} {b : block} {o : Nat} {s : List UInt8} {P : block → Z → Prop} (h : Held m b o s)
    (hu : Mem.unchanged_on P m m') (hp : ∀ i, Within o s.length i → P b i) : Held m' b o s :=
  Mem.loadbytes_unchanged_on P _ _ _ _ _ _ hu (fun i ⟨h1, h2⟩ => hp i ⟨by simpa [intOfZ_zOfInt] using h1, by
    have h2 : intOfZ i < intOfZ (ZArith.BinInt.Z.add _ _) := h2
    simpa [intOfZ_zOfInt] using h2⟩) h

/-- The bytes, one at a time. -/
theorem Held.byte_at {m : mem} {b : block} {o : Nat} {s : List UInt8} (h : Held m b o s) {i : Nat} (hi : i < s.length) :
    Mem.load .Mint8unsigned m b (zOfInt (o + i : Nat)) = some (.Vint (ir (byte s i))) := by
  have h1 : Held m b (o + i) [s[i]] := by
    have : s = s.take i ++ ([s[i]] ++ s.drop (i + 1)) := by simp
    rw [this] at h
    have := h.split.2.split.1
    simpa [Nat.min_eq_left (Nat.le_of_lt hi)] using this
  rw [Mem.loadbytes_load .Mint8unsigned m b _ _ h1 ⟨zOfInt (o + i : Nat), intOfZ_injective (by
    rw [intOfZ_mul, intOfZ_zOfInt, show intOfZ (align_chunk .Mint8unsigned) = 1 from rfl]; omega)⟩]
  have hb : byte s i = s[i].toNat := by simp [byte, hi]
  rw [hb]
  generalize s[i] = a
  have key : ∀ n : Fin 256, bv32 (Lib.Integers.Int.zero_ext (zOfInt 8) (Lib.Integers.Int.repr
      (int_of_bytes [Lib.Integers.Byte.repr (zOfInt (n.val : Nat))]))) = bv32 (ir (n.val : Nat)) := by decide +kernel
  exact congrArg (fun x => some (Common.Values.val.Vint x)) (bv32_inj.1 (key ⟨a.toNat, a.toNat_lt⟩))

theorem unsigned_ofs {o : Nat} (h : o < 2 ^ 64) : Ptrofs.unsigned (Ptrofs.repr (zOfInt o)) = zOfInt o := by
  apply intOfZ_injective
  rw [intOfZ_Ptrofs_unsigned, bvp_repr, intOfZ_zOfInt, BitVec.toNat_ofInt]; omega

theorem plus_ofs (o i : Nat) : plus (Ptrofs.repr (zOfInt o)) i = Ptrofs.repr (zOfInt (o + i : Nat)) := by
  apply bvp_inj.1
  rw [plus, bvp_add, bvp_mul, bvp_repr, bvp_repr, bvp_of_int64, bv64_repr, bvp_repr, intOfZ_zOfInt, intOfZ_zOfInt, intOfZ_zOfInt,
    intOfZ_zOfInt, ← BitVec.ofInt_mul, ← BitVec.ofInt_add]; congr 1; omega

/-- What a C function that takes `const char *` is given. -/
theorem Held.bytes {m : mem} {b : block} {o : Nat} {s : List UInt8} (h : Held m b o s) (hf : o + s.length < 2 ^ 64) :
    Bytes m b (Ptrofs.repr (zOfInt o)) s := fun i hi => by
  rw [plus_ofs]
  show Mem.load _ _ _ (Ptrofs.unsigned _) = _
  rw [unsigned_ofs (by omega)]; exact h.byte_at hi

/-- `n` bytes from `o` in `b`. -/
def Span (b : block) (o n : Nat) (b' : block) (i : Z) : Prop := b' = b ∧ Within o n i

/-- From `m` to `m'` only places in `W` were written, and nothing was locked. -/
structure Only (W : block → Z → Prop) (m m' : mem) : Prop where
  rest : Mem.unchanged_on (fun b i => ¬ W b i) m m'
  perm : ∀ b i k p, Mem.perm m b i k p → Mem.perm m' b i k p

abbrev Wrote (b : block) (o n : Nat) : mem → mem → Prop := Only (Span b o n)

theorem Only.refl (W m) : Only W m m := ⟨Mem.unchanged_on_refl _ _, fun _ _ _ _ h => h⟩

theorem Only.mono {W W' : block → Z → Prop} {m m'} (h : Only W m m') (hw : ∀ b i, W b i → W' b i) : Only W' m m' :=
  ⟨Mem.unchanged_on_implies _ _ _ _ h.rest fun b i hn _ hw' => hn (hw b i hw'), h.perm⟩

theorem Only.trans {W m₁ m₂ m₃} (h : Only W m₁ m₂) (h' : Only W m₂ m₃) : Only W m₁ m₃ :=
  ⟨Mem.unchanged_on_trans _ _ _ _ h.rest h'.rest, fun _ _ _ _ hp => h'.perm _ _ _ _ (h.perm _ _ _ _ hp)⟩

/-- `n` bytes from `o` in `b` can be written. -/
def Room (m : mem) (b : block) (o n : Nat) : Prop := ∀ i, Within o n i → Mem.perm m b i .Cur .Writable

theorem Room.keep {m m' b o n W} (h : Room m b o n) (w : Only W m m') : Room m' b o n :=
  fun i hi => w.perm _ _ _ _ (h i hi)

theorem Held.only {m m' : mem} {b : block} {o : Nat} {s : List UInt8} {W} (h : Held m b o s)
    (w : Only W m m') (hd : ∀ i, Within o s.length i → ¬ W b i) : Held m' b o s := h.keep w.rest hd

theorem Only.load {W m m'} (w : Only W m m') {c : memory_chunk} {b : block} {o : Nat} {v : val} {n : Nat}
    (h : Mem.load c m b (zOfInt o) = some v) (hn : intOfZ (size_chunk c) = n) (hd : ∀ i, Within o n i → ¬ W b i) :
    Mem.load c m' b (zOfInt o) = some v :=
  Mem.load_unchanged_on _ _ _ _ _ _ _ w.rest (fun i ⟨h1, h2⟩ => hd i ⟨by simpa [intOfZ_zOfInt] using h1, by
    have h2 : intOfZ i < intOfZ (ZArith.BinInt.Z.add _ _) := h2
    simpa [intOfZ_zOfInt, hn] using h2⟩) h

/-- A value stored in one of a struct's fields. -/
theorem store_ok {m : mem} {b : block} {o : Nat} (c : memory_chunk) (v : val) {n : Nat} (hn : intOfZ (size_chunk c) = n)
    (hw : Room m b o n) (ha : o % (intOfZ (align_chunk c)).toNat = 0) :
    ∃ m', Mem.store c m b (zOfInt o) v = some m' ∧ Wrote b o n m m' ∧
      Mem.load c m' b (zOfInt o) = some (Val.load_result c v) ∧
      ∀ c' b' o', (b' ≠ b ∨ intOfZ o' + intOfZ (size_chunk c') ≤ o ∨ (o : Int) + n ≤ intOfZ o') →
        Mem.load c' m' b' o' = Mem.load c' m b' o' := by
  have hacc : Mem.valid_access m c b (zOfInt o) .Writable := by
    refine ⟨fun i ⟨h1, h2⟩ => hw i ⟨by simpa [intOfZ_zOfInt] using h1, ?_⟩,
      ⟨zOfInt ((o / (intOfZ (align_chunk c)).toNat : Nat)), intOfZ_injective ?_⟩⟩
    · have h2 : intOfZ i < intOfZ (ZArith.BinInt.Z.add _ _) := h2
      simpa [intOfZ_zOfInt, hn] using h2
    · have hd := Nat.div_add_mod o (intOfZ (align_chunk c)).toNat
      rw [ha] at hd
      have hp : 0 < intOfZ (align_chunk c) := by cases c <;> decide
      rw [intOfZ_mul, intOfZ_zOfInt, intOfZ_zOfInt]
      conv => lhs; rw [← hd]
      rw [Nat.add_zero, Int.natCast_mul, Int.toNat_of_nonneg (by omega), Int.mul_comm]
  obtain ⟨m', hs⟩ := Mem.valid_access_store m c b _ v hacc
  refine ⟨m', hs, ⟨Mem.store_unchanged_on _ _ _ _ _ _ _ hs fun i ⟨h1, h2⟩ hc => hc ⟨rfl, by simpa [intOfZ_zOfInt] using h1, ?_⟩,
    Mem.perm_store_1 _ _ _ _ _ _ hs⟩, Mem.load_store_same _ _ _ _ _ _ hs, fun c' b' o' h => ?_⟩
  · have h2 : intOfZ i < intOfZ (ZArith.BinInt.Z.add _ _) := h2
    simpa [intOfZ_zOfInt, hn] using h2
  · refine Mem.load_store_other _ _ _ _ _ _ hs _ _ _ (h.imp id (Or.imp ?_ ?_)) <;> intro h
    · show intOfZ (ZArith.BinInt.Z.add _ _) ≤ intOfZ _; rw [intOfZ_add, intOfZ_zOfInt]; exact h
    · show intOfZ (ZArith.BinInt.Z.add _ _) ≤ intOfZ _; rw [intOfZ_add, intOfZ_zOfInt, hn]; exact h

end Homeros
