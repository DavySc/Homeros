import HomerosProof.Journal
import HomerosProof.Replay

/-! # What the C's `replay` reads is what the journal's model reads -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

/-- The C's sums. -/
def ckB (h t : List UInt8) : Nat := (baseSum (bOld h) (h ++ t) h.length t.length).toNat
def ckE (b : List UInt8) : Nat := (sum0 b).toNat

theorem num_eq (s : List UInt8) : Journal.num s = num s := by
  induction s with
  | nil => rfl
  | cons a r ih => simp only [Journal.num, num, ih]

theorem take_at (s : List UInt8) (a k : Nat) : Journal.take k (s.drop a) = if s.length - a < k then none else some ((s.drop a).take k, s.drop (a + k)) := by
  simp only [Journal.take, List.length_drop, List.drop_drop]

theorem piece2 (s : List UInt8) (a k l : Nat) : (s.drop a).take k ++ (s.drop (a + k)).take l = (s.drop a).take (k + l) := by
  rw [List.take_add, List.drop_drop]

/-- The identity's 40 bytes, as the C keeps them. -/
def ofJ (g : Journal.Got) : Got := ⟨g.file, g.text, g.state, idFlds (g.id.take 32) (g.id.drop 32)⟩

theorem newer_iff {mb : List UInt8} (h : mb.length = 8) :
    (mb.take 7 = Journal.name ∧ 2 < Journal.num (mb.drop 7) ∧ Journal.num (mb.drop 7) < 128) ↔ newerM mb = true := by
  match mb, h with
  | [a, b, c, d, e, f, g, h], _ =>
    have := h.toNat_lt
    unfold newerM
    rw [Bool.and_eq_true, decide_eq_true_iff, decide_eq_true_iff]
    refine and_congr Iff.rfl ?_
    show 2 < h.toNat + 256 * 0 ∧ h.toNat + 256 * 0 < 128 ↔ (2 : Int) < (if h.toNat < 128 then (h.toNat : Int) else (h.toNat : Int) - 256)
    split <;> omega

theorem magic_iff (mb : List UInt8) : (mb ≠ Journal.magic ∧ mb ≠ Journal.name ++ [1]) ↔ magicM mb = false := by
  show (mb ≠ NAME ++ [2] ∧ mb ≠ NAME ++ [1]) ↔ _
  simp [magicM]

/-- What `readBase` does. -/
inductive BaseRead (fn s : List UInt8) : Journal.Step → Prop
  | stop : ¬ Newer s → ¬ Whole s → BaseRead fn s .stop
  | refused : Newer s ∨ Whole s ∧ ¬ Named fn (bName s) → BaseRead fn s .refused
  | ok {g : Journal.Got} : Whole s → ¬ Newer s → Named fn (bName s) → ofJ g = ⟨bName s, bText s, bSt s, bId s⟩ → BaseRead fn s (.ok g (s.drop (bA s + bN s + 4)))

theorem readBase_is (fn s : List UInt8) : BaseRead fn s (Journal.readBase ckB fn s) := by
  have t := take_at s
  have t0 := t 0; rw [List.drop_zero] at t0
  unfold Journal.readBase
  rw [t0]
  by_cases h1 : s.length - 0 < 8
  · rw [ite_eq_left h1]; exact .stop (fun h => by have := h.1; omega) fun h => by have := h.head; omega
  rw [ite_eq_right h1]; dsimp only
  rw [t]
  by_cases h2 : s.length - (0 + 8) < 8
  · rw [ite_eq_left h2]; exact .stop (fun h => by have := h.1; omega) fun h => by have := h.head; omega
  rw [ite_eq_right h2]; dsimp only
  have h16 : 16 ≤ s.length := by omega
  have hl8 : (s.take 8).length = 8 := by rw [List.length_take]; omega
  have hN : Newer s ↔ newerM (s.take 8) = true := ⟨fun h => h.2, fun h => ⟨h16, h⟩⟩
  by_cases h3 : newerM (s.take 8) = true
  · rw [ite_eq_left ((newer_iff hl8).2 h3)]; exact .refused (.inl (hN.2 h3))
  rw [ite_eq_right fun h => h3 ((newer_iff hl8).1 h)]
  have hN' : ¬ Newer s := fun h => h3 (hN.1 h)
  by_cases h4 : magicM (s.take 8) = true
  case neg => rw [ite_eq_left ((magic_iff _).2 (by simpa using h4))]; exact .stop hN' fun h => h4 h.magic
  rw [ite_eq_right fun h => by rw [(magic_iff _).1 h] at h4; cases h4]
  have eP : Journal.num ((s.drop (0 + 8)).take 8) = bP s := num_eq _
  have fits : ∀ {k}, s.length < k → k ≤ bA s + bN s + 4 → ¬ Whole s := fun h1 h2 h => by have := h.fits; omega
  have hA : bA s = 16 + (bP s + 52) := rfl
  rw [eP, t]
  by_cases h5 : s.length - (0 + 8 + 8) < bP s
  · rw [ite_eq_left h5]; exact .stop hN' (fits (k := 16 + bP s) (by omega) (by omega))
  rw [ite_eq_right h5]; dsimp only
  rw [t]
  by_cases h6 : s.length - (0 + 8 + 8 + bP s) < 40
  · rw [ite_eq_left h6]; exact .stop hN' (fits (k := 16 + bP s + 40) (by omega) (by omega))
  rw [ite_eq_right h6]; dsimp only
  rw [t]
  by_cases h7 : s.length - (0 + 8 + 8 + bP s + 40) < 4
  · rw [ite_eq_left h7]; exact .stop hN' (fits (k := 16 + bP s + 44) (by omega) (by omega))
  rw [ite_eq_right h7]; dsimp only
  rw [t]
  by_cases h8 : s.length - (0 + 8 + 8 + bP s + 40 + 4) < 8
  · rw [ite_eq_left h8]; exact .stop hN' (fits (k := 16 + bP s + 52) (by omega) (by omega))
  rw [ite_eq_right h8]; dsimp only
  have eN : Journal.num ((s.drop (0 + 8 + 8 + bP s + 40 + 4)).take 8) = bN s := by rw [num_eq, show 0 + 8 + 8 + bP s + 40 + 4 = 16 + (bP s + 44) by omega]
  rw [eN, t]
  by_cases h9 : s.length - (0 + 8 + 8 + bP s + 40 + 4 + 8) < bN s
  · rw [ite_eq_left h9]; exact .stop hN' (fits (k := bA s + bN s) (by omega) (by omega))
  rw [ite_eq_right h9]; dsimp only
  rw [t]
  by_cases h10 : s.length - (0 + 8 + 8 + bP s + 40 + 4 + 8 + bN s) < 4
  · rw [ite_eq_left h10]; exact .stop hN' (fits (k := bA s + bN s + 4) (by omega) (by omega))
  rw [ite_eq_right h10]; dsimp only
  have eH : s.take 8 ++ ((s.drop (0 + 8)).take 8 ++ ((s.drop (0 + 8 + 8)).take (bP s) ++ ((s.drop (0 + 8 + 8 + bP s)).take 40 ++
      ((s.drop (0 + 8 + 8 + bP s + 40)).take 4 ++ (s.drop (0 + 8 + 8 + bP s + 40 + 4)).take 8)))) = s.take (bA s) := by
    have := piece2 s 0
    rw [piece2, piece2, piece2, piece2]
    simp only [List.drop_zero] at this
    rw [this]; congr 1; omega
  have eA : 0 + 8 + 8 + bP s + 40 + 4 + 8 = bA s := by omega
  rw [eH, eA]
  have hlA : (s.take (bA s)).length = bA s := by rw [List.length_take]; omega
  have hlN : ((s.drop (bA s)).take (bN s)).length = bN s := by rw [List.length_take, List.length_drop]; omega
  have eS : ckB (s.take (bA s)) ((s.drop (bA s)).take (bN s)) = (baseSum (bOld s) s (bA s) (bN s)).toNat := by
    have e8 : bOld (s.take (bA s)) = bOld s := by
      show decide (ver ((s.take (bA s)).take 8) = 1) = _
      rw [List.take_take, show min 8 (bA s) = 8 by omega]
    unfold ckB
    rw [e8, hlA, hlN]
    have e1 : s.take (bA s) ++ (s.drop (bA s)).take (bN s) = s.take (bA s + bN s) := (List.take_add ..).symm
    rw [e1]
    unfold baseSum
    rw [List.take_take, List.take_take, Nat.min_self, show min (bA s) (bA s + bN s) = bA s by omega, List.drop_take, List.take_take,
      show min (bN s) (bA s + bN s - bA s) = bN s by omega]
  have hW : Whole s ↔ Journal.num ((s.drop (bA s + bN s)).take 4) = ckB (s.take (bA s)) ((s.drop (bA s)).take (bN s)) := by
    rw [eS, num_eq]
    have h32 : at4 s (bA s + bN s) < 2 ^ 32 := at4_lt s _
    refine ⟨fun h => ?_, fun h => ⟨h16, h4, by omega, BitVec.eq_of_toNat_eq ?_⟩⟩
    · rw [← h.sum, BitVec.toNat_ofNat, Nat.mod_eq_of_lt h32]
    · rw [← h, BitVec.toNat_ofNat, Nat.mod_eq_of_lt h32]
  by_cases h11 : Whole s
  case neg => rw [ite_eq_left fun h => h11 (hW.2 h)]; exact .stop hN' h11
  rw [ite_eq_right fun h => h (hW.1 h11)]
  have eNm : (s.drop (0 + 8 + 8)).take (bP s) = bName s := rfl
  rw [eNm]
  by_cases h12 : Named fn (bName s)
  · rw [ite_eq_right (by rintro ⟨h, h'⟩; exact h12.elim h h')]
    refine .ok h11 hN' h12 ?_
    show Got.mk _ _ (Journal.num _) _ = _
    rw [num_eq, List.take_take, List.drop_take, List.drop_drop]
    congr 1
  · rw [ite_eq_left ⟨fun h => h12 (.inl h), fun h => h12 (.inr h)⟩]
    exact .refused (.inr ⟨h11, h12⟩)

theorem readEdit_is (g : Journal.Got) (s : List UInt8) :
    (¬ Edit s g.text ∧ Journal.readEdit ckE g s = .stop) ∨
    (Edit s g.text ∧ Journal.readEdit ckE g s = .ok { g with text := splice g.text (ePos s) (eDel s) (eIns s), state := eSt s } (s.drop (28 + eLen s + 4))) := by
  have t := take_at s
  have t0 := t 0; rw [List.drop_zero] at t0
  have fits : ∀ {k}, s.length < k → k ≤ 28 + eLen s + 4 → ¬ Edit s g.text := fun h1 h2 h => by have := h.whole; omega
  unfold Journal.readEdit
  rw [t0]
  by_cases h1 : s.length - 0 < 8
  · rw [ite_eq_left h1]; exact .inl ⟨fits (k := 8) (by omega) (by omega), rfl⟩
  rw [ite_eq_right h1]; dsimp only
  rw [t]
  by_cases h2 : s.length - (0 + 8) < 8
  · rw [ite_eq_left h2]; exact .inl ⟨fits (k := 16) (by omega) (by omega), rfl⟩
  rw [ite_eq_right h2]; dsimp only
  rw [t]
  by_cases h3 : s.length - (0 + 8 + 8) < 8
  · rw [ite_eq_left h3]; exact .inl ⟨fits (k := 24) (by omega) (by omega), rfl⟩
  rw [ite_eq_right h3]; dsimp only
  rw [t]
  by_cases h4 : s.length - (0 + 8 + 8 + 8) < 4
  · rw [ite_eq_left h4]; exact .inl ⟨fits (k := 28) (by omega) (by omega), rfl⟩
  rw [ite_eq_right h4]; dsimp only
  have eL : Journal.num ((s.drop (0 + 8 + 8)).take 8) = eLen s := num_eq _
  rw [eL, t]
  by_cases h5 : s.length - (0 + 8 + 8 + 8 + 4) < eLen s
  · rw [ite_eq_left h5]; exact .inl ⟨fits (k := 28 + eLen s) (by omega) (by omega), rfl⟩
  rw [ite_eq_right h5]; dsimp only
  rw [t]
  by_cases h6 : s.length - (0 + 8 + 8 + 8 + 4 + eLen s) < 4
  · rw [ite_eq_left h6]; exact .inl ⟨fits (k := 28 + eLen s + 4) (by omega) (by omega), rfl⟩
  rw [ite_eq_right h6]; dsimp only
  have eH : s.take 8 ++ ((s.drop (0 + 8)).take 8 ++ ((s.drop (0 + 8 + 8)).take 8 ++ ((s.drop (0 + 8 + 8 + 8)).take 4 ++ (s.drop (0 + 8 + 8 + 8 + 4)).take (eLen s)))) =
      s.take (28 + eLen s) := by
    have := piece2 s 0
    rw [piece2, piece2, piece2]
    simp only [List.drop_zero] at this
    rw [this]; congr 1; omega
  have eA : 0 + 8 + 8 + 8 + 4 + eLen s = 28 + eLen s := by omega
  have eP : Journal.num (s.take 8) = ePos s := by rw [num_eq]; rfl
  have eD : Journal.num ((s.drop (0 + 8)).take 8) = eDel s := num_eq _
  have eT : Journal.num ((s.drop (0 + 8 + 8 + 8)).take 4) = eSt s := num_eq _
  rw [eH, eA, eP, eD, eT, num_eq]
  have h32 : at4 s (28 + eLen s) < 2 ^ 32 := at4_lt s _
  have hS : at4 s (28 + eLen s) = ckE (s.take (28 + eLen s)) ↔ BitVec.ofNat 32 (at4 s (28 + eLen s)) = sum0 (s.take (28 + eLen s)) :=
    ⟨fun h => BitVec.eq_of_toNat_eq (by rw [BitVec.toNat_ofNat, Nat.mod_eq_of_lt h32]; exact h), fun h => by unfold ckE; rw [← h, BitVec.toNat_ofNat, Nat.mod_eq_of_lt h32]⟩
  by_cases h7 : at4 s (28 + eLen s) = ckE (s.take (28 + eLen s))
  case neg => rw [ite_eq_left h7]; exact .inl ⟨fun h => h7 (hS.2 h.sum), rfl⟩
  rw [ite_eq_right fun h => h h7]
  by_cases h8 : ePos s > g.text.length ∨ eDel s > g.text.length - ePos s
  · rw [ite_eq_left h8]; exact .inl ⟨fun h => by have := h.pos; have := h.del; omega, rfl⟩
  · rw [ite_eq_right h8]; exact .inr ⟨⟨by omega, hS.1 h7, by omega, by omega⟩, rfl⟩

/-- A turn of the model is one of the C's. -/
inductive TurnRead (fn : List UInt8) (o : Option Journal.Got) (s : List UInt8) : Journal.Step → Prop
  | stop : Stuck (o.map ofJ) s → TurnRead fn o s .stop
  | refused : Refused fn (o.map ofJ) s → TurnRead fn o s .refused
  | ok {g n} : Turn fn (o.map ofJ) s (ofJ g) n → TurnRead fn o s (.ok g (s.drop n))

theorem isB_iff (g : Got) (s : List UInt8) : isB (some g) s = true ↔ 8 ≤ s.length ∧ s.take 7 = Journal.name := by
  show (false || (decide (8 ≤ s.length) && decide (s.take 7 = NAME))) = true ↔ _
  rw [Bool.false_or, Bool.and_eq_true, decide_eq_true_iff, decide_eq_true_iff]; exact Iff.rfl

theorem turn_is (fn : List UInt8) (o : Option Journal.Got) (s : List UInt8) : TurnRead fn o s (Journal.read ckB ckE fn o s) := by
  have base : isB (o.map ofJ) s = true → TurnRead fn o s (Journal.readBase ckB (nameOf fn (o.map ofJ)) s) := fun hb => by
    have h := readBase_is (nameOf fn (o.map ofJ)) s
    generalize Journal.readBase ckB (nameOf fn (o.map ofJ)) s = x at h
    cases h with
    | stop h1 h2 => exact .stop (by unfold Stuck; rw [ite_eq_left hb]; exact ⟨h1, h2⟩)
    | refused h => exact .refused ⟨hb, h⟩
    | ok h1 h2 h3 h4 => exact .ok (h4 ▸ .base hb h1 h3)
  cases o with
  | none => exact base rfl
  | some g =>
    unfold Journal.read; dsimp only
    by_cases h : 8 ≤ s.length ∧ s.take 7 = Journal.name
    · rw [ite_eq_left h]; exact base ((isB_iff _ s).2 h)
    · have hb : isB (some (ofJ g)) s = false := by cases e : isB (some (ofJ g)) s with | false => rfl | true => exact absurd ((isB_iff _ s).1 e) h
      rw [ite_eq_right h]
      rcases readEdit_is g s with ⟨h1, h2⟩ | ⟨h1, h2⟩ <;> rw [h2]
      · exact .stop (by unfold Stuck; rw [show isB (Option.map ofJ (some g)) s = false from hb]; intro g₀ e; cases e; exact h1)
      · exact .ok (.edit (g := ofJ g) hb h1)

theorem Newer.notWhole {s} (h : Newer s) : ¬ Whole s := fun w => by
  have h1 := h.2; have h2 := w.magic
  unfold magicM at h2; unfold newerM at h1
  rcases Bool.or_eq_true _ _ ▸ h2 with e | e <;> rw [of_decide_eq_true e] at h1 <;> revert h1 <;> decide

/-- What follows says one thing. -/
theorem Turn.one {fn g s g₁ n₁ g₂ n₂} (h : Turn fn g s g₁ n₁) (h' : Turn fn g s g₂ n₂) : g₁ = g₂ ∧ n₁ = n₂ := by
  cases h with
  | base b => cases h' with
    | base => exact ⟨rfl, rfl⟩
    | edit b' => rw [b] at b'; cases b'
  | edit b => cases h' with
    | base b' => rw [b] at b'; cases b'
    | edit => exact ⟨rfl, rfl⟩
theorem Turn.notStuck {fn g s g' n} (h : Turn fn g s g' n) : ¬ Stuck g s := fun h' => by
  unfold Stuck at h'
  cases h with
  | base b w => rw [ite_eq_left b] at h'; exact h'.2 w
  | edit b w => rw [b] at h'; exact h' _ rfl w
theorem Turn.notRefused {fn g s g' n} (h : Turn fn g s g' n) : ¬ Refused fn g s := fun ⟨b', h'⟩ => by
  cases h with
  | base b w m => exact h'.elim (fun h => h.notWhole w) fun h => h.2 m
  | edit b => rw [b] at b'; cases b'
theorem Refused.notStuck {fn g s} (h : Refused fn g s) : ¬ Stuck g s := fun h' => by
  unfold Stuck at h'
  rw [ite_eq_left h.1] at h'
  exact h.2.elim h'.1 fun h => h'.2 h.1

/-- The model's `replay` of the whole journal. -/
abbrev said (fn s : List UInt8) : Option (Option Journal.Got × List UInt8) := Journal.replay ckB ckE (s.length + 1) fn none s

theorem Path.model {fn s g k} (h : Path fn s g k) : ∃ o n, o.map ofJ = g ∧ s.length - k < n ∧ said fn s = Journal.replay ckB ckE n fn o (s.drop k) := by
  induction h with
  | nil => exact ⟨none, s.length + 1, rfl, by omega, rfl⟩
  | @turn g k g' n p t ih =>
    obtain ⟨o, f, rfl, hf, e⟩ := ih
    have hn := t.fits
    rw [List.length_drop] at hn
    match f, hf with
    | f + 1, hf =>
      have h := turn_is fn o (s.drop k)
      rw [e]
      conv => enter [1, o, 1, n]; rhs; rhs; lhs; unfold Journal.replay
      generalize Journal.read ckB ckE fn o (s.drop k) = x at h
      cases h with
      | stop h => exact absurd h t.notStuck
      | refused h => exact absurd h t.notRefused
      | ok h =>
        obtain ⟨rfl, rfl⟩ := h.one t
        exact ⟨some _, f, rfl, by omega, by rw [List.drop_drop]⟩

/-- **The link**: 0 comes with exactly what the model reads, and where it stopped. -/
theorem Path.stops {fn s g k} (h : Path fn s g k) (hs : Stuck g (s.drop k)) : ∃ o, o.map ofJ = g ∧ said fn s = some (o, s.drop k) := by
  obtain ⟨o, n, rfl, hn, e⟩ := h.model
  match n, hn with
  | n + 1, _ =>
    refine ⟨o, rfl, e.trans ?_⟩
    have h := turn_is fn o (s.drop k)
    unfold Journal.replay
    generalize Journal.read ckB ckE fn o (s.drop k) = x at h
    cases h with
    | stop => rfl
    | refused h => exact absurd hs h.notStuck
    | ok h => exact absurd hs h.notStuck

/-- And -1, with memory left, comes when the model refuses. -/
theorem Path.refuses {fn s g k} (h : Path fn s g k) (hs : Refused fn g (s.drop k)) : said fn s = none := by
  obtain ⟨o, n, rfl, hn, e⟩ := h.model
  match n, hn with
  | n + 1, _ =>
    refine e.trans ?_
    have h := turn_is fn o (s.drop k)
    unfold Journal.replay
    generalize Journal.read ckB ckE fn o (s.drop k) = x at h
    cases h with
    | stop h => exact absurd h hs.notStuck
    | refused => rfl
    | ok h => exact absurd hs h.notRefused

/-- What the C's `replay` returns, in the model's words. -/
theorem Fin'.model {xi ge} {T : TextLib xi ge} {N P s fn i} {m₀ m : mem} (h : Fin' T N m₀ P s fn i m) :
    (i = 0 ∧ ∃ o k, k ≤ s.length ∧ said fn s = some (o, s.drop k) ∧ Shows T N m P (o.map ofJ) ∧ (o ≠ none → Mem.load .Mint64 m P.z (zOfInt P.zo) = some (.Vlong (lr k)))) ∨
    (i = -1 ∧ said fn s = none) ∨
    (i = -1 ∧ (Mem.load Mptr m P.t (zOfInt P.to) = some NULL ∨ ∃ x t, Mem.load Mptr m P.t (zOfInt P.to) = some (.Vptr x (ofs 0)) ∧ T.Is m x t ∧ ∀ b, T.foot m x b → N b)) := by
  rcases h with ⟨h1, h2, h3, h4, h5, h6⟩ | ⟨h1, h2, h3, h4⟩ | ⟨h1, h2, h3, h4⟩
  · obtain ⟨o, rfl, h⟩ := h1.stops h2
    exact .inl ⟨rfl, o, _, h1.le, h, h4, fun ho => h5 (by cases o <;> simp_all)⟩
  · exact .inr (.inl ⟨rfl, h1.refuses h2⟩)
  · exact .inr (.inr ⟨rfl, h3⟩)

theorem ckB_lt (a b) : ckB a b < 2 ^ 32 := BitVec.isLt _
theorem ckE_lt (a) : ckE a < 2 ^ 32 := BitVec.isLt _

/-- **After a kill the C's `replay` gives back the last text**: a journal the
model's writer left, read by the C, which finds memory enough. -/
theorem gives {xi ge} {T : TextLib xi ge} {N P d i g} {m₀ m : mem} (hg : Journal.given ckB ckE d = some (some g)) (h : Fin' T N m₀ P d [] i m) :
    (i = 0 ∧ ∃ x, Mem.load Mptr m P.t (zOfInt P.to) = some (.Vptr x (ofs 0)) ∧ T.Is m x g.text) ∨
    (i = -1 ∧ (Mem.load Mptr m P.t (zOfInt P.to) = some NULL ∨ ∃ x t, Mem.load Mptr m P.t (zOfInt P.to) = some (.Vptr x (ofs 0)) ∧ T.Is m x t ∧ ∀ b, T.foot m x b → N b)) := by
  have hg' : (said [] d).map (·.1) = some (some g) := hg
  rcases h.model with ⟨rfl, o, k, -, h1, h2, -⟩ | ⟨rfl, h1⟩ | h
  · rw [h1] at hg'; cases hg'
    obtain ⟨x, h3, h4, -⟩ := h2
    exact .inl ⟨rfl, x, h3, h4⟩
  · rw [h1] at hg'; cases hg'
  · exact .inr h

/-- **A kill, from the journal's bytes to the C's answer**: the editor worked, and was killed between any two
bytes it wrote; `replay` on what the journal then holds gives the last text, or finds nothing and the file is
it, or says that there was no memory. -/
theorem kill_c {xi ge} {T : TextLib xi ge} {N P s file i} {m₀ m : mem} (h : Journal.Run ckB ckE file s) (hF : Fin' T N m₀ P s.disk [] i m) :
    (i = 0 ∧ (Mem.load Mptr m P.t (zOfInt P.to) = some NULL ∧ s.file = s.last ∨ ∃ x, Mem.load Mptr m P.t (zOfInt P.to) = some (.Vptr x (ofs 0)) ∧ T.Is m x s.last)) ∨
    (i = -1 ∧ (Mem.load Mptr m P.t (zOfInt P.to) = some NULL ∨ ∃ x t, Mem.load Mptr m P.t (zOfInt P.to) = some (.Vptr x (ofs 0)) ∧ T.Is m x t ∧ ∀ b, T.foot m x b → N b)) := by
  have hk : (said [] s.disk).map (fun (g, _) => (g.map (·.text)).getD s.file) = some s.last := Journal.kill ckB_lt ckE_lt h
  rcases hF.model with ⟨rfl, o, k, -, h1, h2, -⟩ | ⟨rfl, h1⟩ | h
  · rw [h1] at hk
    cases o with
    | none => exact .inl ⟨rfl, .inl ⟨h2, Option.some.inj hk⟩⟩
    | some g =>
      obtain ⟨x, h3, h4, -⟩ := h2
      have e : g.text = s.last := Option.some.inj hk
      exact .inl ⟨rfl, .inr ⟨x, h3, e ▸ h4⟩⟩
  · rw [h1] at hk; cases hk
  · exact .inr h

#print axioms Fin'.model
#print axioms gives
#print axioms kill_c

end Homeros.Reader
