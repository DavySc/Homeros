import HomerosProof.BaseNew

/-! # `replay_base`, whole -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

/-! ## The format of a base -/

/-- The name's length, where the text starts, its length. -/
abbrev bP (s : List UInt8) : Nat := at8 s 8
abbrev bA (s : List UInt8) : Nat := 16 + (bP s + 52)
abbrev bN (s : List UInt8) : Nat := at8 s (16 + (bP s + 44))
abbrev bOld (s : List UInt8) : Bool := decide (ver (s.take 8) = 1)
/-- The file's name, its identity, the state and the text. -/
abbrev bName (s : List UInt8) : List UInt8 := (s.drop 16).take (bP s)
abbrev bId (s : List UInt8) : List (memory_chunk × Nat × val) := idFlds ((s.drop (16 + bP s)).take 32) ((s.drop (16 + (bP s + 32))).take 8)
abbrev bSt (s : List UInt8) : Nat := at4 s (16 + (bP s + 40))
abbrev bText (s : List UInt8) : List UInt8 := (s.drop (bA s)).take (bN s)

/-- A base of a newer build. -/
def Newer (s : List UInt8) : Prop := 16 ≤ s.length ∧ newerM (s.take 8) = true

/-- A whole base starts `s`. -/
structure Whole (s : List UInt8) : Prop where
  head : 16 ≤ s.length
  magic : magicM (s.take 8) = true
  fits : bA s + bN s + 4 ≤ s.length
  sum : BitVec.ofNat 32 (at4 s (bA s + bN s)) = baseSum (bOld s) s (bA s) (bN s)

/-- The places are apart, and none of them is in the old text's blocks `F`. -/
structure Sep (D : Dst) (V : Vr → block) (O : Out) (fb : block) (F : block → Prop) : Prop where
  ok : DstOk D V O
  err : O.err ≠ D.t ∧ O.err ≠ D.i ∧ O.err ≠ D.u
  file : fb ≠ D.t ∧ fb ≠ D.i ∧ fb ≠ D.u
  fe : fb ≠ O.err
  fv : ∀ v, ¬ F (V v)
  ft : ¬ F D.t
  fi : ¬ F D.i
  fu : ¬ F D.u
  fj : ¬ F O.j
  fr : ¬ F O.r
  ff : ¬ F fb
  fE : ¬ F O.err

section
variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m₁ : mem} {V : Vr → block} {O : Out} {so : Nat} {s : List UInt8}

/-- The parameters. -/
abbrev params (O : Out) (D : Dst) (fb : block) (fo : Nat) : List (ident × val) :=
  [(R, .Vptr O.r (ofs O.ro)), (TFILE, .Vptr fb (ofs fo)), (TP, .Vptr D.t (ofs D.to)), (TSTATE, .Vptr D.u (ofs D.uo)), (TID, .Vptr D.i (ofs D.io))]

theorem wp_base {T : TextLib xi ge} (K : TextMake T) {D : Dst} {fb : block} {fo : Nat} {F : block → Prop} {fn : List UInt8} {p : val} (C : Ctx xi ge e V O m₁) (hX : ∀ b i, ¬ O.X b i)
    (C' : Ctx xi ge e V (O.named fb fo) m₁) (hI : IdLayout ge) (hc : Copies xi ge) (hsum : sumFn xi ge) (hhash : hashFn xi ge) (hlen : lenFn xi ge) (hf : f.fn_return = tint)
    (h : St m₁ V O m₁ so s true []) (S : Src m₁ O so s) (hFl : File m₁ fb fo fn) (hS : Sep D V O fb F) (hp : Mem.load Mptr m₁ D.t (zOfInt D.to) = some p) (hw : Was T m₁ p F)
    (rt : Room m₁ D.t D.to 8) (ri : Room m₁ D.i D.io 40) (ru : Room m₁ D.u D.uo 4) (g : Tmp le (params O D fb fo))
    (h0 : ∀ m, Only (Mine V O) m₁ m → ¬ Newer s → ¬ Whole s → Rets ge e Q 0 m)
    (hnew : ∀ m, Only (Mine V O) m₁ m → Newer s → Rets ge e Q (-1) m)
    (hname : ∀ m, Only (Mine V (O.named fb fo)) m₁ m → Whole s → ¬ Named fn (bName s) → Rets ge e Q (-1) m)
    (hfail : ∀ m m', Only (Mine V (O.named fb fo)) m₁ m → Thru F (D.W V) m m' → Whole s → Named fn (bName s) → Mem.load Mptr m' D.t (zOfInt D.to) = some NULL → Rets ge e Q (-1) m')
    (hdone : ∀ m m' x, Only (Mine V (O.named fb fo)) m₁ m → Thru F (D.W V) m m' → Whole s → Named fn (bName s) →
      Rd m' O.r O.ro O.j (so + (bA s + bN s + 4)) (s.drop (bA s + bN s + 4)) true → (∃ y, Held m' fb fo (bName s ++ 0 :: y)) →
      Mem.load Mptr m' D.t (zOfInt D.to) = some (.Vptr x (ofs 0)) → T.Is m' x (bText s) → (∀ b, T.foot m' x b → ¬ Mem.valid_block m b) →
      Flds m' D.i D.io (bId s) → Mem.load .Mint32 m' D.u (zOfInt D.uo) = some (.Vint (ir (bSt s))) → Rets ge e Q 1 m') :
    Wp xi ge f jr.body.replay_base Q e le m₁ := by
  have fit := S.fit
  have hbA : bA s = 16 + (bP s + 52) := rfl
  rw [base_body]
  refine wp_headB C h g (.head _) rfl fun le1 m1 h1 g1 => ?_
  simp only [seqs]
  -- too short a head, from errno on
  have short : ∀ {le m so' s' mb}, s.length < 16 → mb.length = 8 → St m₁ V O m so' s' false [(.m, mb)] → Tmp le ((TB, .Vptr O.j (ofs so)) :: params O D fb fo) →
      Wp xi ge f (.Ssequence (errS 224) (.Ssequence newerS (.Ssequence oldS (.Ssequence magicS metaB)))) Q e le m := fun {le m so' s' mb} hlt hmb h g => by
    refine wp_errS C (t := 224) h g rfl fun le m _ h g => ?_
    refine wp_newerS C hf h (.head _) hmb g (.tail _ (.head _)) rfl rfl rfl (fun h => by cases h) fun le _ g => ?_
    refine wp_oldS C h (.head _) hmb g rfl fun le g => ?_
    exact wp_magicS C hf h (pl := []) (.head _) hmb (fun h => by cases h) g (.tail _ (.tail _ (.head _))) (.head _) rfl rfl rfl
      (fun _ => h0 _ h.only (fun h => by have := h.1; omega) fun h => by have := h.head; omega) fun _ h => by cases h
  have h1' := h1.sub (ws := [(.h, List.replicate 32 0)]) (by simp)
  refine wp_takeV (v := .m) C h1' (g1 _ (.tail _ (.head _))) rfl (fun m2 _ hl2 h2 => ?_) fun m2 ha h2 hk => ?_
  case refine_2 =>
    have hz : Held m2 (V .m) 0 (List.replicate 8 0) := hk _ (h1.vs (.m, _) (by simp))
    have hlt : s.length < 8 := by have := of_decide_eq_false (show decide (8 ≤ s.length) = false from ha); omega
    refine wp_takeV (v := .pl) C (h2.add hz) (g1 _ (.tail _ (.head _))) rfl (fun _ h => by cases h) fun m3 _ h3 _ => ?_
    exact short (mb := List.replicate 8 0) (by omega) (by simp) (h3.sub (by simp)) g1
  refine wp_takeV (v := .pl) C h2 (g1 _ (.tail _ (.head _))) rfl (fun m3 _ hl3 h3 => ?_) fun m3 ha h3 _ => ?_
  case refine_2 =>
    simp [after, Vr.size] at ha hl2
    exact short (mb := s.take 8) (by omega) (by simp; omega) (h3.sub (by simp [Vr.size])) g1
  have h16 : 16 ≤ s.length := by simp [Vr.size] at hl3; omega
  replace h3 : St m₁ V O m3 (so + 16) (s.drop 16) true [(.pl, (s.drop 8).take 8), (.m, s.take 8), (.h, List.replicate 32 0)] := by
    simpa [Vr.size, List.drop_drop, Nat.add_assoc] using h3
  have hmb : (s.take 8).length = 8 := by simp; omega
  have hpb : ((s.drop 8).take 8).length = 8 := by simp; omega
  -- errno = EEXIST; and the three checks of the head
  refine wp_errS C (t := 224) h3 g1 rfl fun le2 m4 _ h4 g2 => ?_
  refine wp_newerS C hf h4 (.tail _ (.head _)) hmb g2 (.tail _ (.head _)) rfl rfl rfl (fun _ hn => hnew _ h4.only ⟨h16, hn⟩) fun le3 hnn g3 => ?_
  have hnn : ¬ Newer s := fun h => by have := hnn rfl; rw [h.2] at this; cases this
  refine wp_oldS C h4 (.tail _ (.head _)) hmb g3 rfl fun le4 g4 => ?_
  refine wp_magicS C hf h4 (.tail _ (.head _)) hmb (fun _ => ⟨.head _, hpb⟩) g4 (.tail _ (.tail _ (.head _))) (.head _) rfl rfl rfl
    (fun hno => h0 _ h4.only hnn fun hW => hno ⟨rfl, hW.magic, by have := hW.fits; rw [List.length_drop]; show bP s ≤ _; omega⟩) fun le5 _ hmag hple g5 => ?_
  have dd : ∀ i, (s.drop 16).drop i = s.drop (16 + i) := fun i => by rw [List.drop_drop]
  have hN : at8 (s.drop 16) (bP s + 44) = bN s := by unfold at8; rw [dd]
  -- the metadata
  refine wp_metaB C hf h4 rfl (.head _) hpb hple g5 (.tail _ (.tail _ (.head _))) rfl rfl rfl
    (fun m hO hno => h0 m hO hnn fun hW => hno ?_) fun le6 m5 hfit h5 g6 => ?_
  · have := hW.fits
    show bP s + 52 + at8 (s.drop 16) (bP s + 44) + 4 ≤ _
    rw [hN, List.length_drop]; omega
  change bP s + 52 + at8 (s.drop 16) (bP s + 44) + 4 ≤ _ at hfit
  change St m₁ V O m5 (so + 16 + (bP s + 52 + at8 (s.drop 16) (bP s + 44) + 4)) ((s.drop 16).drop (bP s + 52 + at8 (s.drop 16) (bP s + 44) + 4)) true
    ((.s, ((s.drop 16).drop (bP s + 52 + at8 (s.drop 16) (bP s + 44))).take 4) :: (.len, ((s.drop 16).drop (bP s + 44)).take 8) :: (.st, ((s.drop 16).drop (bP s + 40)).take 4) ::
      (.mt, ((s.drop 16).drop (bP s + 32)).take 8) :: (.f, ((s.drop 16).drop (bP s)).take 32) :: _) at h5
  change Tmp le6 ((TBASE, .Vptr O.j (ofs (so + 16 + (bP s + 52)))) :: _) at g6
  rw [hN, List.length_drop] at hfit
  rw [hN, dd, dd, dd, dd, dd, dd, show so + 16 + (bP s + 52 + bN s + 4) = so + (bA s + bN s + 4) by omega, show 16 + (bP s + 52 + bN s + 4) = bA s + bN s + 4 by omega,
    show 16 + (bP s + 52 + bN s) = bA s + bN s by omega] at h5
  rw [show so + 16 + (bP s + 52) = so + bA s by omega] at g6
  have hfits : bA s + bN s + 4 ≤ s.length := by omega
  have h5 := h5.sub (ws := (.h, List.replicate 32 0) :: [(.s, (s.drop (bA s + bN s)).take 4), (.len, (s.drop (16 + (bP s + 44))).take 8), (.st, (s.drop (16 + (bP s + 40))).take 4),
    (.mt, (s.drop (16 + (bP s + 32))).take 8), (.f, (s.drop (16 + bP s)).take 32), (.pl, (s.drop 8).take 8)]) (by simp)
  have lens : ∀ i n, i + n ≤ s.length → ((s.drop i).take n).length = n := fun i n h => by rw [List.length_take, List.length_drop]; omega
  have g6 : Tmp le6 ((TBASE, .Vptr O.j (ofs (so + bA s))) :: (FP, .Vptr O.j (ofs (so + 16))) :: (TOLD, Val.of_bool (bOld s)) :: (TB, .Vptr O.j (ofs so)) :: params O D fb fo) := g6
  simp only [judgeB, seqs]
  -- the sum
  refine wp_sumB (old := bOld s) (n := bN s) C hsum S h5 rfl (.tail _ (.head _)) (lens _ _ (by omega)) rfl (by omega) g6 (.tail _ (.tail _ (.head _))) (.head _) (by omega) fun m6 h6 => ?_
  refine wp_wantS (old := bOld s) (a := bA s) (n := bN s) C hhash S h6 hfits g6 (.tail _ (.tail _ (.tail _ (.tail _ (.head _))))) (.tail _ (.tail _ (.head _))) (.head _) (.tail _ (.tail _ (.tail _ (.head _))))
    rfl rfl rfl fun le7 g7 => ?_
  have hsumEq : (if bOld s then sum0 (s.take (if bOld s then bA s + bN s else bA s)) else Hash.hash (sum0 (s.take (if bOld s then bA s + bN s else bA s)))
      (if bOld s then List.replicate 32 0 else sumText (List.replicate 32 0) ((s.drop (bA s)).take (bN s)))) = baseSum (bOld s) s (bA s) (bN s) := by
    unfold baseSum; cases bOld s <;> simp only [reduceIte, Bool.false_eq_true]
  refine wp_checkS (old := bOld s) C hf hhash h6 (.tail _ (.head _)) (lens _ _ (by omega)) (.head _) ?_ g7 (.tail _ (.tail _ (.tail _ (.head _)))) (.head _) rfl rfl
    (fun hne => h0 _ h6.only hnn fun hW => hne ?_) fun le8 heq g8 => ?_
  · cases bOld s <;> simp [sumText_length]
  · rw [hsumEq]; exact hW.sum
  rw [hsumEq] at heq
  have hWh : Whole s := ⟨h16, hmag, hfits, heq⟩
  -- the file's name
  have hO' : ∀ {m}, Only (Mine V O) m₁ m → Only (Mine V (O.named fb fo)) m₁ m := fun h => h.mono fun b i h => h.elim .inl fun h => h.elim (fun h => .inr (.inl h)) fun h =>
    h.elim (fun h => .inr (.inr (.inl h))) fun h => absurd h (hX b i)
  have hbn : (bName s).length = bP s := by rw [List.length_take, List.length_drop]; omega
  have hNm : ∀ {m}, Only (Mine V (O.named fb fo)) m₁ m → Held m O.j (so + 16) (bName s) := fun hO =>
    have S' : Src m₁ (O.named fb fo) so s := ⟨S.held, S.apart, S.fit⟩
    (S'.at' C'.far hO).sub 16 (bP s) (by omega)
  have hfb : ∀ b i, Mine V O b i → b ≠ fb := fun b i hm hb => by
    have := hFl.fit
    have hx := C'.far.x fb (zOfInt fo) ⟨rfl, by rw [Within, intOfZ_zOfInt]; omega⟩
    rcases hm with ⟨v, h⟩ | h | h | h
    · exact hx.2.2.2 v (h.symm.trans hb)
    · exact hx.2.2.1 (hb.symm.trans h.1)
    · exact hS.fe (hb.symm.trans h)
    · exact hX _ _ h
  have hFl6 : File m6 fb fo fn := ⟨hFl.held.only h6.only fun i _ h => hfb _ _ h rfl, hFl.str, fun h => (hFl.room h).keep h6.only, hFl.short, hFl.fit⟩
  have hfr : fb ≠ O.r := by
    have := hFl.fit
    exact (C'.far.x fb (zOfInt fo) ⟨rfl, by rw [Within, intOfZ_zOfInt]; omega⟩).2.2.1
  refine wp_fileS (po := so + 16) (p := bName s) (lb := (s.drop 8).take 8) C hc h6 hX C' hFl6 (by simp) hpb hbn.symm (hNm (hO' h6.only)) (by omega) g8
    (.tail _ (.tail _ (.tail _ (.tail _ (.tail _ (.tail _ (.head _))))))) (.tail _ (.tail _ (.head _))) hfr rfl fun le9 m7 h7 ⟨x, y, hx, hx0, hxl, hxn⟩ g9 => ?_
  refine wp_errS C' (t := 237) h7 g9 rfl fun le10 m8 w8 h8 g10 => ?_
  have hx8 : Held m8 fb fo (x ++ 0 :: y) := hx.only w8 fun _ _ h => hS.fe h.1
  refine wp_nameS (p := bName s) (lb := (s.drop 8).take 8) C' hlen hf h8 (by simp) hpb hbn.symm (hNm h8.only) g10 (.tail _ (.tail _ (.tail _ (.tail _ (.tail _ (.tail _ (.head _))))))) (.tail _ (.tail _ (.head _)))
    hx8 hx0 hxl rfl rfl rfl (fun hne => hname _ h8.only hWh fun h => hne (hxn.2 h)) fun le11 heqx g11 => ?_
  have hNd : Named fn (bName s) := hxn.1 heqx
  -- the text
  have away : ∀ b, b ≠ O.r → b ≠ O.err → b ≠ fb → (∀ v, V v ≠ b) → ∀ i, ¬ Mine V (O.named fb fo) b i := fun b h1 h2 h3 h4 i h => by
    rcases h with ⟨v, h⟩ | h | h | h
    · exact h4 v h.symm
    · exact h1 h.1
    · exact h2 h
    · exact h3 h.1
  have hok := hS.ok
  have hw8 : Was T m8 p F := hw.elim .inl fun ⟨x, t, h1, h2, h3⟩ => by
    subst h3
    obtain ⟨h4, h5⟩ := T.keep h2 (Mem.unchanged_on_implies _ _ _ _ h8.only.rest fun b i h _ => away b (fun e => hS.fr (e ▸ h)) (fun e => hS.fE (e ▸ h)) (fun e => hS.ff (e ▸ h))
      (fun v e => hS.fv v (e ▸ h)) i)
    exact .inr ⟨x, t, h1, h4, funext fun b => propext (h5 b).symm⟩
  have ht8 := h8.only.load hp (n := 8) rfl fun i _ => away D.t hok.r.1.symm hS.err.1.symm hS.file.1.symm (fun v => (hok.v v).1) i
  have hbase : Held m8 O.j (so + bA s) (bText s) := by
    have S' : Src m₁ (O.named fb fo) so s := ⟨S.held, S.apart, S.fit⟩
    exact (S'.at' C'.far h8.only).sub (bA s) (bN s) (by omega)
  have hbl : (bText s).length = bN s := lens _ _ (by omega)
  refine wp_lastB K hok C'.inE hI hf ht8 hw8 hS.fv hS.ft hS.fi hS.fu hS.fj (rt.keep h8.only) (ri.keep h8.only) (ru.keep h8.only) ((C'.rooms.v .c).keep h8.only)
    (h8.vs (.f, (s.drop (16 + bP s)).take 32) (by simp)) (lens _ _ (by omega)) (h8.vs (.mt, (s.drop (16 + (bP s + 32))).take 8) (by simp)) (lens _ _ (by omega)) (h8.vs (.st, (s.drop (16 + (bP s + 40))).take 4) (by simp)) (lens _ _ (by omega))
    (h8.vs (.len, (s.drop (16 + (bP s + 44))).take 8) (by simp)) (lens _ _ (by omega)) hbl.symm hbase (by rw [hbl]; omega) (g11 _ (.tail _ (.tail _ (.tail _ (.tail _ (.tail _ (.tail _ (.tail _ (.head _))))))))) (g11 _ (.tail _ (.head _))) (g11 _ (.tail _ (.tail _ (.tail _ (.tail _ (.tail _ (.tail _ (.tail _ (.tail _ (.tail _ (.head _)))))))))))
    (g11 _ (.tail _ (.tail _ (.tail _ (.tail _ (.tail _ (.tail _ (.tail _ (.tail _ (.head _)))))))))) (fun m' t l => hfail m8 m' h8.only t hWh hNd l) fun m' x' t l i n fl st => ?_
  have hD : ∀ b i, D.W V b i → b = D.t ∨ b = D.i ∨ b = D.u ∨ b = V .c := fun b i h => by
    rcases h with (h | h | h) | h
    · exact .inl h.1
    · exact .inr (.inl h.1)
    · exact .inr (.inr (.inl h.1))
    · exact .inr (.inr (.inr h))
  have notW : ∀ b, b ≠ D.t → b ≠ D.i → b ≠ D.u → b ≠ V .c → ∀ i, ¬ D.W V b i := fun b h1 h2 h3 h4 i h => by
    rcases hD b i h with h | h | h | h
    · exact h1 h
    · exact h2 h
    · exact h3 h
    · exact h4 h
  refine hdone m8 m' x' h8.only t hWh hNd (h8.rd.keep t.rest (fun i => ⟨valid_room h8.rd.room (by omega), hS.fr, notW _ hok.r.1 hok.r.2.1 hok.r.2.2 (C.far.r _).symm i⟩)
    fun i => ⟨?_, hS.fj, notW _ hok.j.1 hok.j.2.1 hok.j.2.2 (C.far.j _).symm i⟩) ⟨y, ?_⟩ l i n fl st
  · exact (Src.at' (O := O.named fb fo) ⟨S.held, S.apart, S.fit⟩ C'.far h8.only).valid (by omega)
  · rw [heqx]; exact t.held hx8 (hx8.valid (by rw [List.length_append, List.length_cons]; omega)) hS.ff (notW _ hS.file.1 hS.file.2.1 hS.file.2.2 (fun h => hfb _ (zOfInt 0) (.inl ⟨.c, rfl⟩) h.symm))
end

end Homeros.Reader
