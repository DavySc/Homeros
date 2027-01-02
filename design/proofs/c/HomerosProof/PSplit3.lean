import HomerosProof.PSplit2

/-! # `sql_split`: the loop's start, and the whole -/

namespace Homeros.Reader.Sp

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open Homeros.Split
open Homeros.Reader.Sv (nullP ld8)
open Homeros.Reader.Sq (ev_neg ev_ci Dat vp cp notP)

variable {xi : ExternalCalls} {ge : genv} {A : Sq.Out xi} {tb rb kb gb ob s1 s2 : block} {s : List UInt8} {e : env} {le : temp_env} {m m' m₀ m₁ : mem} {d d₀ : Dat} {cap : Nat} {bs : List Batch}
variable {l l' : List (ident × V)} {x x' : Xs} {t t1 t2 c : statement} {b : expr} {f : function} {N B : temp_env → mem → Prop} {R : val → mem → Prop}
variable {z p q start line n g : Nat} {lead com : Bool} {c : Int} {R0 : List Batch × Nat}


/-- What the body knows once the token is read. -/
structure Tk (s : List UInt8) (z p q : Nat) (k : Kind) : Prop where
  hk : k = (token s p).1
  hqe : q = min (token s p).2 z
  hq : p < q
  hqz : q ≤ z

/-- What the line of the token is to the split. -/
def rest (s : List UInt8) (z p q : Nat) (k : Kind) (lead : Bool) : Split.Go := if lead ∧ k = .word ∧ isGo s p q then goLine s (p + 2) z else .sql

set_option maxHeartbeats 1000000 in
theorem c8 (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (F : Fin A tb rb kb gb ob s1 s2 s R0 m₁ d₀ ge e R) (hz : z ≤ s.length) (hsm : s.length < 2 ^ 31) (T : Pos s z R0 p start line lead bs) {k : Kind} (K : Tk s z p q k)
    (hnr : rest s z p q k lead ≠ .refused)
    (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs ((idOf 13, .q (res (rest s z p q k lead)).1) :: (idOf 70, .l q) :: Lq z p start line lead) (Xg (code k) (res (rest s z p q k lead)).2) le m) :
    Go A ge sp.fn.sql_split (C 8) (Jn A tb rb kb gb ob s1 s2 s z R0 m₁ d₀ p) B R e le m := by
  have hpz := T.pz
  have hc := code_in k
  have c9' := fun le m h => c9 (B := B) (le := le) (m := m) S F hz hsm T K.hq K.hqz K.hk K.hqe (r := rest s z p q k lead) rfl hnr h
  generalize res (rest s z p q k lead) = r at h c9'
  ctm 8 9
  refine go_seq (go_seq (aq_to S h (l' := (idOf 204, bi (decide (code k = 8) && decide (ch s p = 47))) :: (idOf 13, .q r.1) :: (idOf 70, .l q) :: Lq z p start line lead) (x' := Xg (code k) r.2) ?_ fun le m h =>
    aq_to S h (l' := (idOf 97, bi (decide (code k = 8) && decide (ch s p = 47))) :: (idOf 13, .q r.1) :: (idOf 70, .l q) :: Lq z p start line lead) (x' := Xg (code k) r.2) ?_ fun le m h => c9' le m (h.keep (by lks))))
  · by_cases h8 : code k = 8
    · rw [h8]; ts []
    · ts [h8]
  · ts []

set_option maxHeartbeats 1000000 in
theorem c7 (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (F : Fin A tb rb kb gb ob s1 s2 s R0 m₁ d₀ ge e R) (hz : z ≤ s.length) (hsm : s.length < 2 ^ 31) (T : Pos s z R0 p start line lead bs) {k : Kind} (K : Tk s z p q k)
    (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs ((idOf 13, .q (res (rest s z p q k lead)).1) :: (idOf 70, .l q) :: Lq z p start line lead) (Xg (code k) (res (rest s z p q k lead)).2) le m) :
    Go A ge sp.fn.sql_split (C 7) (Jn A tb rb kb gb ob s1 s2 s z R0 m₁ d₀ p) B R e le m := by
  have hpz := T.pz
  have hlp := T.lp
  by_cases hr : rest s z p q k lead = .refused
  · have eq := T.eq
    rw [split.eq_def, ite_eq_left (by have := K.hq; have := K.hqz; omega)] at eq
    simp only [← K.hk, ← K.hqe] at eq
    rw [show (if lead = true ∧ k = .word ∧ isGo s p q then goLine s (p + 2) z else .sql) = .refused from hr] at eq
    rw [hr] at h
    simp only [C, P, un1, sp.body.sql_split, fst', snd']
    refine go_seq (go_s (go_ifb (p := true) (aq_tr S h (by rs [res]; rfl)) (fun _ => go_s ?_) nofun))
    obtain ⟨d, cap, h, t, hx⟩ := h.ms S.N
    have t93 : Is (Es rb kb gb ob) (.l line) _ := t (idOf 93)
    have h1 := T.l1
    obtain ⟨m', hf, hr⟩ := F (.Vlong (lr line)) _ _ _ _ h (.inr (.inl (by rw [eq]; exact ⟨by show line ≠ 0; omega, rfl⟩)))
    exact go_ret (v := .Vlong (lr line)) (eval_cast (eval_tmp t93.q_l) rfl) rfl hf hr
  · have hn : 0 ≤ (res (rest s z p q k lead)).1 := by revert hr; cases rest s z p q k lead <;> intro hr <;> first | exact absurd rfl hr | (show (0 : Int) ≤ _; simp [res])
    have c8' := fun le m h => c8 (B := B) (le := le) (m := m) S F hz hsm T K hr h
    generalize res (rest s z p q k lead) = r at h c8' hn
    show Go _ _ _ (.Ssequence (fst' (C 7)) (C 8)) _ _ _ _ _ _
    simp only [C, P, un1, sp.body.sql_split, fst', snd'] at c8' ⊢
    exact go_seq (go_s (go_ifb (p := false) (aq_tr S h (by rs []; exact decide_eq_false (by omega))) nofun fun _ => go_skip (c8' _ _ h)))

/-- `g` and `o`. -/
def gch (s : List UInt8) (p q : Nat) : Int := if p + 2 ≤ q then ch s p else 0
def och (s : List UInt8) (p q : Nat) : Int := if gch s p q ≠ 0 then ch s (p + 1) else 0
theorem gch_in : InInt (gch s p q) := by unfold gch; split; exact ch_in; exact ⟨by decide, by decide⟩
theorem och_in : InInt (och s p q) := by unfold och; split; exact ch_in; exact ⟨by decide, by decide⟩

theorem go_bool {k : Kind} : (((((lead && decide (code k = 1)) && (decide (gch s p q = 103) || decide (gch s p q = 71))) && (decide (och s p q = 111) || decide (och s p q = 79)))) && (decide (q - p = 2) || decide (ch s (p + 2) = 36))) =
    decide (lead = true ∧ k = .word ∧ isGo s p q) := by
  have hk : code k = 1 ↔ k = .word := by cases k <;> simp [code]
  rw [Bool.eq_iff_iff, decide_eq_true_iff]
  simp only [Bool.and_eq_true, Bool.or_eq_true, decide_eq_true_eq, hk, isGo]
  by_cases h : p + 2 ≤ q
  · have h2 : q - p = 2 ↔ q = p + 2 := by omega
    have hg : gch s p q = ch s p := ite_eq_left h
    rw [hg, h2]
    constructor
    · rintro ⟨⟨⟨⟨h1, h2⟩, h3⟩, h4⟩, h5⟩
      have : ch s p ≠ 0 := by rcases h3 with h3 | h3 <;> rw [h3] <;> decide
      rw [och, hg, ite_eq_left this] at h4
      exact ⟨h1, h2, h, h3, h4, h5⟩
    · rintro ⟨h1, h2, -, h3, h4, h5⟩
      have : ch s p ≠ 0 := by rcases h3 with h3 | h3 <;> rw [h3] <;> decide
      rw [och, hg, ite_eq_left this]
      exact ⟨⟨⟨⟨h1, h2⟩, h3⟩, h4⟩, h5⟩
  · have hg : gch s p q = 0 := ite_eq_right h
    rw [hg]
    constructor
    · rintro ⟨⟨⟨-, h3⟩, -⟩, -⟩; rcases h3 with h3 | h3 <;> cases h3
    · rintro ⟨-, -, h3, -⟩; exact absurd h3 h

abbrev L6 (s : List UInt8) (z p q start line : Nat) (lead : Bool) : List (ident × V) := (idOf 13, .q 0) :: (idOf 96, .i (gch s p q)) :: (idOf 83, .i (och s p q)) :: (idOf 70, .l q) :: Lq z p start line lead

end Homeros.Reader.Sp
