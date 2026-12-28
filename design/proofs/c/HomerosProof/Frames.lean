import HomerosProof.Words

/-! # Local variables in memory: made on entry, freed on return -/

namespace Homeros

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Ctypes CompCert4Lean.Common.Values CompCert4Lean.Common.Memory
open CompCert4Lean.Common.AST CompCert4Lean.Common.Memdata CompCert4Lean.Common.Memtype
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Integers CompCert4Lean.Lib.Maps
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs

/-- `n` bytes from 0 in `b` can be freed. -/
def Own (m : mem) (b : block) (n : Z) : Prop := Mem.range_perm m b .Z0 n .Cur .Freeable

theorem Own.room {m b z} {n : Nat} (h : Own m b z) (hn : intOfZ z = n) : Room m b 0 n := fun i hi =>
  Mem.perm_implies _ _ _ _ _ _ (h i ⟨by show (0 : Int) ≤ intOfZ i; exact hi.1, by show intOfZ i < intOfZ z; have := hi.2; omega⟩) (.perm_F_any _)

/-- What entering a function with the variables `vars` gives. -/
structure Entered (ge : genv) (m : mem) (vars : List (ident × type)) (e e' : env) (m' : mem) : Prop where
  only : Only (fun _ _ => False) m m'
  new : ∀ i ∈ vars.map Prod.fst, ∃ b t, (i, t) ∈ vars ∧ PTree.get i e' = some (b, t) ∧ ¬ Mem.valid_block m b ∧ Mem.valid_block m' b ∧
    Own m' b (sizeof ge.genv_cenv t)
  old : ∀ i, i ∉ vars.map Prod.fst → PTree.get i e' = PTree.get i e
  apart : ∀ i j b t u, i ∈ vars.map Prod.fst → PTree.get i e' = some (b, t) → PTree.get j e' = some (b, u) →
    (∀ k b t, PTree.get k e = some (b, t) → Mem.valid_block m b) → i = j

theorem enter (ge : genv) : ∀ (vars : List (ident × type)) (m : mem) (e : env), (vars.map Prod.fst).Nodup →
    ∃ e' m', alloc_variables ge e m vars e' m' ∧ Entered ge m vars e e' m'
  | [], m, e, _ => ⟨e, m, .nil _ _, Only.refl _ _, fun _ h => by simp at h, fun _ _ => rfl, fun _ _ _ _ _ h => by simp at h⟩
  | (x, t) :: vars, m, e, hn => by
    rcases ha : Mem.alloc m .Z0 (sizeof ge.genv_cenv t) with ⟨m1, b⟩
    have hx : x ∉ vars.map Prod.fst := (List.nodup_cons.1 hn).1
    obtain ⟨e', m', hs, h⟩ := enter ge vars m1 (PTree.set x (b, t) e) (List.nodup_cons.1 hn).2
    have hb1 : ¬ Mem.valid_block m b := Mem.fresh_block_alloc _ _ _ _ _ ha
    have hb2 : Mem.valid_block m1 b := Mem.valid_new_block _ _ _ _ _ ha
    have hO : Only (fun _ _ => False) m m1 := ⟨Mem.alloc_unchanged_on _ _ _ _ _ _ ha, fun b' i k p hp => Mem.perm_alloc_1 _ _ _ _ _ ha b' i k p hp⟩
    have hv : ∀ {b}, Mem.valid_block m b → Mem.valid_block m1 b := fun h => Mem.valid_block_unchanged_on _ _ _ _ hO.rest h
    have hgx : PTree.get x e' = some (b, t) := by rw [h.old x hx, PTree.gss]
    refine ⟨e', m', .cons _ _ _ _ _ _ _ _ _ ha hs, hO.trans h.only, fun i hi => ?_, fun i hi => ?_, fun i j c u w hi h1 h2 he => ?_⟩
    · by_cases hix : i = x
      · subst hix
        exact ⟨b, t, .head _, hgx, hb1, Mem.valid_block_unchanged_on _ _ _ _ h.only.rest hb2, fun o ho =>
          h.only.perm _ _ _ _ (Mem.perm_alloc_2 _ _ _ _ _ ha o .Cur ho)⟩
      · obtain ⟨c, u, h1, h2, h3, h4⟩ := h.new i (by simpa [hix] using hi)
        exact ⟨c, u, .tail _ h1, h2, fun hc => h3 (hv hc), h4⟩
    · simp only [List.map_cons, List.mem_cons, not_or] at hi
      rw [h.old i hi.2, PTree.gso _ _ hi.1]
    · have he' : ∀ k b' t', PTree.get k (PTree.set x (b, t) e) = some (b', t') → Mem.valid_block m1 b' := fun k b' t' hk => by
        by_cases hkx : k = x
        · subst hkx; rw [PTree.gss] at hk; cases hk; exact hb2
        · rw [PTree.gso _ _ hkx] at hk; exact hv (he k b' t' hk)
      by_cases hix : i ∈ vars.map Prod.fst
      · exact h.apart i j c u w hix h1 h2 he'
      have hix : i = x := by simpa [hix] using hi
      subst hix
      by_cases hj : j ∈ vars.map Prod.fst
      · exact (h.apart j i c w u hj h2 h1 he').symm
      · rw [hgx] at h1; cases h1
        rw [h.old j hj] at h2
        by_cases hjx : j = i
        · exact hjx.symm
        · rw [PTree.gso _ _ hjx] at h2; exact absurd (he j b w h2) hb1

theorem free_ok : ∀ (l : List (block × Z × Z)) (m : mem), (l.map Prod.fst).Nodup →
    (∀ x ∈ l, Mem.range_perm m x.1 x.2.1 x.2.2 .Cur .Freeable) →
    ∃ m', Mem.free_list m l = some m' ∧ Mem.unchanged_on (fun b _ => b ∉ l.map Prod.fst) m m' ∧
      ∀ b i k p, b ∉ l.map Prod.fst → Mem.perm m b i k p → Mem.perm m' b i k p
  | [], m, _, _ => ⟨m, rfl, Mem.unchanged_on_refl _ _, fun _ _ _ _ _ h => h⟩
  | (b, lo, hi) :: l, m, hn, hp => by
    obtain ⟨m1, hf⟩ := Mem.range_perm_free m b lo hi (hp _ (.head _))
    have hb : b ∉ l.map Prod.fst := (List.nodup_cons.1 hn).1
    have hk : ∀ b' i k p, b' ≠ b → Mem.perm m b' i k p → Mem.perm m1 b' i k p := fun b' i k p h hp =>
      Mem.perm_free_1 _ _ _ _ _ hf b' i k p (.inl h) hp
    obtain ⟨m', h1, h2, h3⟩ := free_ok l m1 (List.nodup_cons.1 hn).2 fun x hx i hi =>
      hk _ _ _ _ (fun e => hb (by rw [← e]; exact List.mem_map_of_mem hx)) (hp x (.tail _ hx) i hi)
    refine ⟨m', by simp only [Mem.free_list, hf]; exact h1, ?_, fun b' i k p h hp => ?_⟩
    · refine Mem.unchanged_on_trans _ _ _ _ (Mem.free_unchanged_on _ _ _ _ _ _ hf fun i _ h => h (by simp)) ?_
      exact Mem.unchanged_on_implies _ _ _ _ h2 fun b i h _ => by simp at h ⊢; exact h.2
    · simp only [List.map_cons, List.mem_cons, not_or] at h
      exact h3 b' i k p h.2 (hk b' i k p h.1 hp)

/-- Returning frees them, and leaves every other block alone. -/
theorem leave' {ge : genv} {m : mem} {vars : List (ident × type)} {e : env} {m1 : mem} (h : Entered ge m vars empty_env e m1) (m2 : mem)
    (hO : ∀ i b t, PTree.get i e = some (b, t) → Own m2 b (sizeof ge.genv_cenv t)) :
    ∃ m3, Mem.free_list m2 (blocks_of_env ge e) = some m3 ∧ Mem.unchanged_on (fun b _ => ∀ i t, PTree.get i e ≠ some (b, t)) m2 m3 ∧
      ∀ b i k p, (∀ i t, PTree.get i e ≠ some (b, t)) → Mem.perm m2 b i k p → Mem.perm m3 b i k p := by
  have hg : ∀ x ∈ PTree.elements e, PTree.get x.1 e = some x.2 := fun x hx => PTree.elements_complete_proof e x.1 x.2 hx
  have he : ∀ i, PTree.get i (empty_env : env) = none := fun i => PTree.gempty _ _
  have hin : ∀ i b t, PTree.get i e = some (b, t) → i ∈ vars.map Prod.fst := fun i b t hi => by
    refine Classical.byContradiction fun hn => ?_
    rw [h.old i hn, he] at hi; cases hi
  have hap : ∀ i j b t u, PTree.get i e = some (b, t) → PTree.get j e = some (b, u) → i = j := fun i j b t u h1 h2 =>
    h.apart i j b t u (hin _ _ _ h1) h1 h2 fun k b t hk => by rw [he] at hk; cases hk
  have hnew : ∀ b, b ∈ (blocks_of_env ge e).map Prod.fst → ∃ i t, PTree.get i e = some (b, t) := fun b hb => by
    obtain ⟨y, hy, rfl⟩ := List.mem_map.1 hb
    obtain ⟨x, hx, rfl⟩ := List.mem_map.1 hy
    exact ⟨x.1, x.2.2, hg x hx⟩
  have hnd : ((blocks_of_env ge e).map Prod.fst).Nodup := by
    have hk : ((PTree.elements e).map Prod.fst).Nodup := by
      have := PTree.elements_keys_norepet e
      generalize (PTree.elements e).map Prod.fst = l at this
      induction this with
      | nil => exact .nil
      | cons _ h _ ih => exact List.nodup_cons.2 ⟨h, ih⟩
    show (((PTree.elements e).map (block_of_binding ge)).map Prod.fst).Nodup
    rw [List.map_map]
    revert hk hg
    generalize PTree.elements e = l
    intro hg hk
    induction l with
    | nil => exact .nil
    | cons x l ih =>
      rw [List.map_cons, List.nodup_cons] at hk ⊢
      refine ⟨fun hx => ?_, ih (fun y hy => hg y (.tail _ hy)) hk.2⟩
      obtain ⟨y, hy, hxy⟩ := List.mem_map.1 hx
      have hxy : y.2.1 = x.2.1 := hxy
      have h1 : PTree.get y.1 e = some (x.2.1, y.2.2) := by rw [hg y (.tail _ hy), ← hxy]
      exact hk.1 (by rw [← hap _ _ _ _ _ h1 (hg x (.head _))]; exact List.mem_map_of_mem hy)
  obtain ⟨m3, h1, h2, h3⟩ := free_ok (blocks_of_env ge e) m2 hnd fun y hy => by
    obtain ⟨x, hx, rfl⟩ := List.mem_map.1 hy
    exact hO x.1 x.2.1 x.2.2 (hg x hx)
  have hnot : ∀ {b}, (∀ i t, PTree.get i e ≠ some (b, t)) → b ∉ (blocks_of_env ge e).map Prod.fst := fun h hb => by obtain ⟨i, t, hi⟩ := hnew _ hb; exact h i t hi
  exact ⟨m3, h1, Mem.unchanged_on_implies _ _ _ _ h2 fun b _ hv _ => hnot hv, fun b i k p hv hp => h3 b i k p (hnot hv) hp⟩

/-- A block that was there on entry holds none of them. -/
theorem Entered.older {ge : genv} {m : mem} {vars : List (ident × type)} {e : env} {m1 : mem} (h : Entered ge m vars empty_env e m1) {b : block} (hb : Mem.valid_block m b) :
    ∀ i t, PTree.get i e ≠ some (b, t) := fun i t hi => by
  by_cases hx : i ∈ vars.map Prod.fst
  · obtain ⟨c, u, -, h1, h2, -⟩ := h.new i hx
    rw [hi] at h1; cases h1; exact h2 hb
  · rw [h.old i hx] at hi; exact absurd (hi.symm.trans (PTree.gempty _ _)) (by simp)

/-- Older blocks are left alone. -/
theorem leave {ge : genv} {m : mem} {vars : List (ident × type)} {e : env} {m1 : mem} (h : Entered ge m vars empty_env e m1) (m2 : mem)
    (hO : ∀ i b t, PTree.get i e = some (b, t) → Own m2 b (sizeof ge.genv_cenv t)) :
    ∃ m3, Mem.free_list m2 (blocks_of_env ge e) = some m3 ∧ Mem.unchanged_on (fun b _ => Mem.valid_block m b) m2 m3 ∧
      ∀ b i k p, Mem.valid_block m b → Mem.perm m2 b i k p → Mem.perm m3 b i k p := by
  obtain ⟨m3, h1, h2, h3⟩ := leave' h m2 hO
  exact ⟨m3, h1, Mem.unchanged_on_implies _ _ _ _ h2 fun b _ hv _ => h.older hv, fun b i k p hv => h3 b i k p (h.older hv)⟩

end Homeros
