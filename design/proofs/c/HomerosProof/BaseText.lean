import HomerosProof.BaseFile

/-! # `replay_base`: the old text goes, the new one comes, with its file's identity -/

namespace Homeros

open CompCert4Lean CompCert4Lean.Common.Values CompCert4Lean.Common.Memory CompCert4Lean.Common.AST
open CompCert4Lean.Common.Memdata CompCert4Lean.Common.Memtype
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word

/-- From `m` to `m'`, `F`'s blocks may be gone, places in `W` written and new
blocks made; the rest is as it was. -/
structure Thru (F : block → Prop) (W : block → Z → Prop) (m m' : mem) : Prop where
  rest : Mem.unchanged_on (fun b i => Mem.valid_block m b ∧ ¬ F b ∧ ¬ W b i) m m'
  perm : ∀ b i k p, Mem.valid_block m b → ¬ F b → Mem.perm m b i k p → Mem.perm m' b i k p

section
variable {F : block → Prop} {W W' : block → Z → Prop} {m m' m'' : mem} {b : block} {o n : Nat}

theorem Thru.valid (h : Thru F W m m') (hb : Mem.valid_block m b) : Mem.valid_block m' b := Mem.valid_block_unchanged_on _ _ _ _ h.rest hb

theorem Thru.of (h : Mem.unchanged_on (fun b _ => ¬ F b) m m') : Thru F W m m' :=
  ⟨Mem.unchanged_on_implies _ _ _ _ h fun _ _ h _ => h.2.1, fun b i k p hv hF hp => (h.unchanged_on_perm b i k p hF hv).1 hp⟩

theorem Thru.new (h : Thru F W m m') (hn : Mem.unchanged_on (fun b _ => Mem.valid_block m' b) m' m'') : Thru F W m m'' :=
  ⟨Mem.unchanged_on_trans _ _ _ _ h.rest (Mem.unchanged_on_implies _ _ _ _ hn fun _ _ hp _ => h.valid hp.1),
    fun b i k p hv hF hp => (hn.unchanged_on_perm b i k p (h.valid hv) (h.valid hv)).1 (h.perm _ _ _ _ hv hF hp)⟩

theorem Thru.only (h : Thru F W m m') (w : Only W' m' m'') (hw : ∀ b i, W' b i → W b i) : Thru F W m m'' :=
  ⟨Mem.unchanged_on_trans _ _ _ _ h.rest (Mem.unchanged_on_implies _ _ _ _ w.rest fun _ _ hp _ h' => hp.2.2 (hw _ _ h')),
    fun _ _ _ _ hv hF hp => w.perm _ _ _ _ (h.perm _ _ _ _ hv hF hp)⟩

theorem Thru.held (h : Thru F W m m') {s : List UInt8} (hh : Held m b o s) (hv : Mem.valid_block m b) (hF : ¬ F b) (hW : ∀ i, ¬ W b i) : Held m' b o s :=
  hh.keep h.rest fun i _ => ⟨hv, hF, hW i⟩

theorem Thru.room (h : Thru F W m m') (hr : Room m b o n) (hv : Mem.valid_block m b) (hF : ¬ F b) : Room m' b o n :=
  fun i hi => h.perm _ _ _ _ hv hF (hr i hi)
end

/-! ## A structure copied -/

/-- What a structure's fields hold: how each is read, where, and its value. -/
abbrev Flds (m : mem) (b : block) (o : Nat) (l : List (memory_chunk × Nat × val)) : Prop :=
  ∀ x ∈ l, Mem.load x.1 m b (zOfInt (o + x.2.1 : Nat)) = some x.2.2

theorem piece {m : mem} {b : block} {o n d k : Nat} {bs : List memval} (h : Mem.loadbytes m b (zOfInt o) (zOfInt n) = some bs) (hk : d + k ≤ n) :
    Mem.loadbytes m b (zOfInt (o + d : Nat)) (zOfInt k) = some ((bs.drop d).take k) := by
  have len : ∀ {o n : Nat} {l}, Mem.loadbytes m b (zOfInt o) (zOfInt n) = some l → l.length = n := fun {o n l} h => by
    rw [Mem.loadbytes_length _ _ _ _ _ h]
    show (intOfZ (zOfInt n)).toNat = n
    rw [intOfZ_zOfInt]; rfl
  have cut : ∀ {o a c : Nat} {l}, Mem.loadbytes m b (zOfInt o) (zOfInt (a + c : Nat)) = some l →
      Mem.loadbytes m b (zOfInt o) (zOfInt a) = some (l.take a) ∧ Mem.loadbytes m b (zOfInt (o + a : Nat)) (zOfInt c) = some (l.drop a) := fun {o a c l} h => by
    rw [show zOfInt (a + c : Nat) = ZArith.BinInt.Z.add (zOfInt a) (zOfInt c) from intOfZ_injective (by simp [intOfZ_zOfInt])] at h
    obtain ⟨u, v, hu, hv, e⟩ := Mem.loadbytes_split _ _ _ _ _ _ h (by show (0 : Int) ≤ intOfZ _; rw [intOfZ_zOfInt]; omega) (by show (0 : Int) ≤ intOfZ _; rw [intOfZ_zOfInt]; omega)
    have hv : Mem.loadbytes m b (zOfInt (o + a : Nat)) (zOfInt c) = some v := by
      rw [show zOfInt (o + a : Nat) = ZArith.BinInt.Z.add (zOfInt o) (zOfInt a) from intOfZ_injective (by simp [intOfZ_zOfInt])]; exact hv
    have hl := len hu
    subst e
    exact ⟨by rw [List.take_left' hl]; exact hu, by rw [List.drop_left' hl]; exact hv⟩
  obtain ⟨r, rfl⟩ : ∃ r, n = d + (k + r) := ⟨n - (d + k), by omega⟩
  exact (cut (cut h).2).1

/-- `*q = *p`: the fields of `q` are read as those of `p`. -/
theorem copied {m m' : mem} {b b' : block} {o o' n : Nat} {bs : List memval} {l : List (memory_chunk × Nat × val)} (hl : Flds m b o l)
    (h : Mem.loadbytes m b (zOfInt o) (zOfInt n) = some bs) (h' : Mem.loadbytes m' b' (zOfInt o') (zOfInt n) = some bs)
    (hs : ∀ x ∈ l, x.2.1 % 8 = 0 ∧ x.2.1 + (intOfZ (size_chunk x.1)).toNat ≤ n ∧ 0 ≤ intOfZ (size_chunk x.1) ∧ (align_chunk x.1 = zOfInt 8 ∨ align_chunk x.1 = zOfInt 4)) (ho : o' % 8 = 0) :
    Flds m' b' o' l := fun x hx => by
  obtain ⟨h8, hle, h0, ha⟩ := hs x hx
  have hsz : zOfInt (intOfZ (size_chunk x.1)).toNat = size_chunk x.1 := intOfZ_injective (by rw [intOfZ_zOfInt]; omega)
  have e := piece h hle
  have e' := piece h' hle
  rw [hsz] at e e'
  obtain ⟨bl, hb, hv⟩ := Mem.load_loadbytes _ _ _ _ _ (hl x hx)
  rw [e] at hb
  rw [hv, ← Option.some.inj hb]
  refine Mem.loadbytes_load _ _ _ _ _ e' ?_
  rcases ha with ha | ha <;> rw [ha]
  · exact ⟨zOfInt ((o' + x.2.1) / 8 : Nat), intOfZ_injective (by rw [intOfZ_mul, intOfZ_zOfInt, intOfZ_zOfInt, intOfZ_zOfInt]; omega)⟩
  · exact ⟨zOfInt ((o' + x.2.1) / 4 : Nat), intOfZ_injective (by rw [intOfZ_mul, intOfZ_zOfInt, intOfZ_zOfInt, intOfZ_zOfInt]; omega)⟩

/-- `n` bytes read in one place and written in another. -/
theorem copy_ok {m : mem} {b b' : block} {o o' n : Nat} (h : Room m b o n) (h' : Room m b' o' n) :
    ∃ bs m', Mem.loadbytes m b (zOfInt o) (zOfInt n) = some bs ∧ Mem.storebytes m b' (zOfInt o') bs = some m' ∧
      Mem.loadbytes m' b' (zOfInt o') (zOfInt n) = some bs ∧ Wrote b' o' n m m' := by
  have rng : ∀ {b : block} {o : Nat}, Room m b o n → Mem.range_perm m b (zOfInt o) (ZArith.BinInt.Z.add (zOfInt o) (zOfInt n)) .Cur .Writable := fun h i ⟨h1, h2⟩ =>
    h i ⟨by simpa [intOfZ_zOfInt] using h1, by
      have h2 : intOfZ i < intOfZ (ZArith.BinInt.Z.add _ _) := h2
      simpa [intOfZ_zOfInt] using h2⟩
  have hr : Mem.range_perm m b (zOfInt o) (ZArith.BinInt.Z.add (zOfInt o) (zOfInt n)) .Cur .Readable := fun i hi => Mem.perm_implies _ _ _ _ _ _ (rng h i hi) .perm_W_R
  obtain ⟨bs, hbs⟩ : ∃ bs, Mem.loadbytes m b (zOfInt o) (zOfInt n) = some bs := by
    unfold Mem.loadbytes
    cases Mem.range_perm_dec m b (zOfInt o) (ZArith.BinInt.Z.add (zOfInt o) (zOfInt n)) .Cur .Readable with
    | left _ => exact ⟨_, rfl⟩
    | right h => exact absurd hr h
  have hl : bs.length = n := by
    rw [Mem.loadbytes_length _ _ _ _ _ hbs]
    show (intOfZ (zOfInt n)).toNat = n
    rw [intOfZ_zOfInt]; rfl
  obtain ⟨m', hs⟩ := Mem.range_perm_storebytes m b' (zOfInt o') bs (by rw [hl]; exact rng h')
  refine ⟨bs, m', hbs, hs, ?_, ?_, Mem.perm_storebytes_1 _ _ _ _ _ hs⟩
  · have := Mem.loadbytes_storebytes_same _ _ _ _ _ hs
    rwa [hl] at this
  · refine Mem.storebytes_unchanged_on _ _ _ _ _ _ hs fun i ⟨h1, h2⟩ hn => hn ⟨rfl, by simpa [intOfZ_zOfInt] using h1, ?_⟩
    rw [hl] at h2
    have h2 : intOfZ i < intOfZ (ZArith.BinInt.Z.add (zOfInt o') (zOfInt n)) := h2
    simpa [intOfZ_zOfInt] using h2

end Homeros
