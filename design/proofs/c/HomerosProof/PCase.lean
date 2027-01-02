import HomerosProof.PTok

namespace Homeros.Reader.Sp

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open Homeros.Split
open Homeros.Reader.Sv (nullP ld8)
open Homeros.Reader.Sq (ev_neg)

variable {xi : ExternalCalls} {ge : genv} {A : Sq.Out xi} {tb rb : block} {s : List UInt8} {le : temp_env} {m m' : mem}

/-- The function from its `n`th statement on. -/
def S : Nat → statement | 0 => sp.body.tsql_token | n + 1 => snd' (S n)
abbrev Tail (xi : ExternalCalls) (ge : genv) (A : Sq.Out xi) (tb rb kb sb : block) (s : List UInt8) (m₀ : mem) (t : Kind × Nat) (le : temp_env) (m : mem) (n : Nat) : Prop :=
  Go A ge sp.fn.tsql_token (S n) (fun _ _ => False) (fun _ _ => False) (Rtk A tb rb kb s m₀ t) empty_env le m

/-- What is done when the test holds. -/
def th : statement → statement | .Ssequence _ t => th t | .Sifthenelse _ a _ => a | t => t

/-- Before each test of `tsql_token`. -/
structure At (xi : ExternalCalls) (ge : genv) (A : Sq.Out xi) (tb rb kb sb : block) (s : List UInt8) (m₀ : mem) (p : Nat) (c d : Int) (le : temp_env) (m : mem) : Prop where
  H : RunT xi ge A tb rb kb sb s m₀
  k : K (Et rb kb sb) (Jt A tb rb kb sb s m₀) (Bt c d p) Xt le m
  small : s.length < 2 ^ 31
  hp1 : p + 1 ≤ s.length
  hcv : ch s p = c
  hdv : ch s (p + 1) = d
  h0 : 0 ≤ c
  hc : InInt c
  hd : InInt d

/-- Goes on with the `n`th statement: its parts, written out. -/
macro "stm" n:num m:num : tactic => `(tactic| (show Go _ _ _ (S $n) _ _ _ _ _ _; rw [show S $n = .Ssequence (fst' (S $n)) (S $m) from rfl]; simp only [S, sp.body.tsql_token, fst', snd']))

theorem r_b {p : Bool} : rd tint (bi p) = bi p := by cases p <;> rfl
theorem s0 : (if 0 < (ops ++ [0]).length then V.s 0 else V.u) = V.s 0 := rfl
theorem chr_b {l : List UInt8} {p : UInt8 → Bool} : cst (tptr tschar) tbl (match l.findIdx? p with | some n => V.s n | none => V.nul) = bi (l.any p) := by
  rw [← List.findIdx?_isSome]; cases l.findIdx? p <;> rfl
theorem ch_lt256 {i : Nat} : ch s i < 256 := by
  unfold ch; split
  · have := s[i].toNat_lt; omega
  · decide

variable {p : Nat} {c d : Int} {t : Kind × Nat} {kb sb : block} {m₀ : mem}

set_option maxRecDepth 100000 in
theorem op_ok (a : At xi ge A tb rb kb sb s m₀ p c d le m) (T : t = (.op, if two c d then p + 2 else p + 1)) : Tail xi ge A tb rb kb sb s m₀ t le m 13 := by
  obtain ⟨H, k, small, hp1, hcv, hdv, h0, hc, hd⟩ := a
  have hL : ∀ {j}, 0 ≤ ch s j → j < s.length := ch_lt
  have hp2 : p + 2 < 2 ^ 32 := by omega
  stm 13 14
  refine go_seq (go_to H k (l' := Bt c d p) (x' := put Xt (1, k0) (.i 6)) ?_ fun le m' k => ?_)
  · to []
  have h2 : two c d = decide ((d = 61 ∧ (c = 60 ∨ c = 62 ∨ c = 33 ∨ c = 43 ∨ c = 45 ∨ c = 42 ∨ c = 47 ∨ c = 37 ∨ c = 38 ∨ c = 124 ∨ c = 94)) ∨ ((c = 60 ∨ c = 62) ∧ d = c) ∨ (c = 60 ∧ d = 62) ∨ (c = 33 ∧ (d = 60 ∨ d = 62)) ∨ (c = 58 ∧ d = 58) ∨ (c = 124 ∧ d = 124)) := by rw [Bool.eq_iff_iff]; simp [two, or_assoc]
  refine go_seq (go_seq (go_seq (go_seq (go_seq (go_seq (go_seq (go_seq (go_to H k (l' := (idOf 245, bi (decide (d = 61 ∧ c ≠ 0))) :: Bt c d p) (x' := put Xt (1, k0) (.i 6)) ?_ fun le m' k => go_to H k (l' := (idOf 246, bi (decide (d = 61 ∧ (c = 60 ∨ c = 62 ∨ c = 33 ∨ c = 43 ∨ c = 45 ∨ c = 42 ∨ c = 47 ∨ c = 37 ∨ c = 38 ∨ c = 124 ∨ c = 94)))) :: Bt c d p) (x' := put Xt (1, k0) (.i 6)) ?_ fun le m' k => go_to H k (l' := (idOf 248, bi (decide ((d = 61 ∧ (c = 60 ∨ c = 62 ∨ c = 33 ∨ c = 43 ∨ c = 45 ∨ c = 42 ∨ c = 47 ∨ c = 37 ∨ c = 38 ∨ c = 124 ∨ c = 94)) ∨ ((c = 60 ∨ c = 62) ∧ d = c)))) :: Bt c d p) (x' := put Xt (1, k0) (.i 6)) ?_ fun le m' k => go_to H k (l' := (idOf 250, bi (decide ((d = 61 ∧ (c = 60 ∨ c = 62 ∨ c = 33 ∨ c = 43 ∨ c = 45 ∨ c = 42 ∨ c = 47 ∨ c = 37 ∨ c = 38 ∨ c = 124 ∨ c = 94)) ∨ ((c = 60 ∨ c = 62) ∧ d = c) ∨ (c = 60 ∧ d = 62)))) :: Bt c d p) (x' := put Xt (1, k0) (.i 6)) ?_ fun le m' k => go_to H k (l' := (idOf 251, bi (decide ((d = 61 ∧ (c = 60 ∨ c = 62 ∨ c = 33 ∨ c = 43 ∨ c = 45 ∨ c = 42 ∨ c = 47 ∨ c = 37 ∨ c = 38 ∨ c = 124 ∨ c = 94)) ∨ ((c = 60 ∨ c = 62) ∧ d = c) ∨ (c = 60 ∧ d = 62) ∨ (c = 33 ∧ (d = 60 ∨ d = 62))))) :: Bt c d p) (x' := put Xt (1, k0) (.i 6)) ?_ fun le m' k => go_to H k (l' := (idOf 252, bi (decide ((d = 61 ∧ (c = 60 ∨ c = 62 ∨ c = 33 ∨ c = 43 ∨ c = 45 ∨ c = 42 ∨ c = 47 ∨ c = 37 ∨ c = 38 ∨ c = 124 ∨ c = 94)) ∨ ((c = 60 ∨ c = 62) ∧ d = c) ∨ (c = 60 ∧ d = 62) ∨ (c = 33 ∧ (d = 60 ∨ d = 62)) ∨ (c = 58 ∧ d = 58)))) :: Bt c d p) (x' := put Xt (1, k0) (.i 6)) ?_ fun le m' k => go_to H k (l' := (idOf 253, bi (decide ((d = 61 ∧ (c = 60 ∨ c = 62 ∨ c = 33 ∨ c = 43 ∨ c = 45 ∨ c = 42 ∨ c = 47 ∨ c = 37 ∨ c = 38 ∨ c = 124 ∨ c = 94)) ∨ ((c = 60 ∨ c = 62) ∧ d = c) ∨ (c = 60 ∧ d = 62) ∨ (c = 33 ∧ (d = 60 ∨ d = 62)) ∨ (c = 58 ∧ d = 58) ∨ (c = 124 ∧ d = 124)))) :: Bt c d p) (x' := put Xt (1, k0) (.i 6)) ?_ fun le m' k => go_ifb (p := two c d) (tr_ok (ev_ok H.fits (H.rx k.i) k.t _) ?_) (fun h => ?_) fun h => go_skip ?_))))))))
  · to [Bool.decide_and]
  · have h1 : decide (d = 61 ∧ (c = 60 ∨ c = 62 ∨ c = 33 ∨ c = 43 ∨ c = 45 ∨ c = 42 ∨ c = 47 ∨ c = 37 ∨ c = 38 ∨ c = 124 ∨ c = 94)) = (decide (d = 61 ∧ c ≠ 0) && (ops ++ [0]).any fun b => decide ((b.toNat : Int) = c)) := by
      rw [Bool.eq_iff_iff]; simp [ops]; constructor
      · rintro ⟨h, rfl | rfl | rfl | rfl | rfl | rfl | rfl | rfl | rfl | rfl | rfl⟩ <;> simp [h]
      · rintro ⟨⟨h, h'⟩, h2⟩; refine ⟨h, ?_⟩; omega
    rw [h1]
    have h3 : decide (d = 61 ∧ c ≠ 0) = true → 0 < c ∧ c < 256 := by have := hcv ▸ ch_lt256 (s := s) (i := p); simp; omega
    to [s0, c_as]
    · exact fun h => ⟨h3 h, ((congrArg V.known chr_b).trans kn_b).mpr trivial⟩
    · refine (congrArg (fun v => if decide (d = 61 ∧ ¬c = 0) = true then v else V.i 0) chr_b).trans ?_
      show _ = bi (decide (d = 61 ∧ ¬c = 0) && _)
      generalize decide (d = 61 ∧ ¬c = 0) = q; cases q <;> rfl
  · to []
    all_goals exact congrArg bi (by rw [Bool.eq_iff_iff]; simp [or_assoc])
  · to []
    all_goals exact congrArg bi (by rw [Bool.eq_iff_iff]; simp [or_assoc])
  · to []
    all_goals exact congrArg bi (by rw [Bool.eq_iff_iff]; simp [or_assoc])
  · to []
    all_goals exact congrArg bi (by rw [Bool.eq_iff_iff]; simp [or_assoc])
  · to []
    all_goals exact congrArg bi (by rw [Bool.eq_iff_iff]; simp [or_assoc])
  · rw [h2]; rt []
  · rw [ite_eq_left h] at T; rw [T]
    exact go_s (fin_ok H rfl (by rt [code]) k (by rt []))
  · rw [ite_eq_right (by simpa using h)] at T; rw [T]
    exact go_s (fin_ok H rfl (by rt [code]) k (by rt []))

set_option maxRecDepth 100000 in
theorem punct_ok (a : At xi ge A tb rb kb sb s m₀ p c d le m) (T : t = if c = 44 ∨ c = 40 ∨ c = 41 ∨ c = 59 ∨ c = 46 then (.punct, p + 1) else (.op, if two c d then p + 2 else p + 1)) : Tail xi ge A tb rb kb sb s m₀ t le m 12 := by
  obtain ⟨H, k, small, hp1, hcv, hdv, h0, hc, hd⟩ := a
  have hL : ∀ {j}, 0 ≤ ch s j → j < s.length := ch_lt
  stm 12 13
  refine go_seq (go_cnd H k (l' := (idOf 244, bi (decide (c = 44 ∨ c = 40 ∨ c = 41 ∨ c = 59 ∨ c = 46))) :: Bt c d p) (x' := Xt) (p := decide (c = 44 ∨ c = 40 ∨ c = 41 ∨ c = 59 ∨ c = 46)) ?_ ?_ (fun h le m' k => ?_) fun h le m' k => go_skip ?_)
  · to [Bool.decide_or, Bool.or_assoc]
  · rt []
  · rw [ite_eq_left (by simpa using h)] at T; rw [T]
    refine go_seq (go_to H k (l' := Bt c d p) (x' := put Xt (1, k0) (.i 7)) ?_ fun le m' k => fin_ok H rfl (by rt [code]) k (by rt []))
    to []
  · rw [ite_eq_right (by simpa using h)] at T
    exact op_ok ⟨H, ⟨k.t.keep (by rt []), k.i⟩, small, hp1, hcv, hdv, h0, hc, hd⟩ T

set_option maxRecDepth 100000 in
theorem word_ok (a : At xi ge A tb rb kb sb s m₀ p c d le m) (T : t = if isId c then (.word, past isId s (p + 1)) else if c = 44 ∨ c = 40 ∨ c = 41 ∨ c = 59 ∨ c = 46 then (.punct, p + 1) else (.op, if two c d then p + 2 else p + 1)) : Tail xi ge A tb rb kb sb s m₀ t le m 11 := by
  obtain ⟨H, k, small, hp1, hcv, hdv, h0, hc, hd⟩ := a
  have hL : ∀ {j}, 0 ≤ ch s j → j < s.length := ch_lt
  stm 11 12
  refine go_seq (go_cnd H k (l' := (idOf 240, bi (isId c)) :: Bt c d p) (x' := Xt) (p := isId c) ?_ ?_ (fun h le m' k => ?_) fun h le m' k => go_skip ?_)
  · to []
  · rt []
  · rw [ite_eq_left (by simpa using h)] at T; rw [T]
    refine go_seq (past_ok H (P := isId) (tt := 239) rfl (by rt []) hp1 k (fun j h1 h2 => ?_) (by simp only [Pt, List.forall_mem_cons]; decide) fun le m k => out_ok H rfl (t := (.word, past isId s (p + 1))) (n := 1) (by have := upto_le (P := isId) (s := s) hp1; show upto _ _ _ _ < _; omega) rfl k (by to []))
    have : j - 1 + 1 = j := by omega
    to [this]
  · rw [ite_eq_right (by simpa using h)] at T
    exact punct_ok ⟨H, ⟨k.t.keep (by rt []), k.i⟩, small, hp1, hcv, hdv, h0, hc, hd⟩ T

set_option maxRecDepth 100000 in
theorem var_ok (a : At xi ge A tb rb kb sb s m₀ p c d le m) (T : t = if c = 64 ∨ c = 35 then (.var, past isId s (p + 1)) else if isId c then (.word, past isId s (p + 1)) else if c = 44 ∨ c = 40 ∨ c = 41 ∨ c = 59 ∨ c = 46 then (.punct, p + 1) else (.op, if two c d then p + 2 else p + 1)) : Tail xi ge A tb rb kb sb s m₀ t le m 10 := by
  obtain ⟨H, k, small, hp1, hcv, hdv, h0, hc, hd⟩ := a
  have hL : ∀ {j}, 0 ≤ ch s j → j < s.length := ch_lt
  stm 10 11
  refine go_seq (go_cnd H k (l' := (idOf 236, bi (decide (c = 64) || decide (c = 35))) :: Bt c d p) (x' := Xt) (p := decide (c = 64) || decide (c = 35)) ?_ ?_ (fun h le m' k => ?_) fun h le m' k => go_skip ?_)
  · to []
  · rt []
  · rw [ite_eq_left (by simpa using h)] at T; rw [T]
    refine go_seq (past_ok H (P := isId) (tt := 235) rfl (by rt []) hp1 k (fun j h1 h2 => ?_) (by simp only [Pt, List.forall_mem_cons]; decide) fun le m k => out_ok H rfl (t := (.var, past isId s (p + 1))) (n := 3) (by have := upto_le (P := isId) (s := s) hp1; show upto _ _ _ _ < _; omega) rfl k (by to []))
    have : j - 1 + 1 = j := by omega
    to [this]
  · rw [ite_eq_right (by simpa using h)] at T
    exact word_ok ⟨H, ⟨k.t.keep (by rt []), k.i⟩, small, hp1, hcv, hdv, h0, hc, hd⟩ T

set_option maxRecDepth 100000 in
theorem number_tok (a : At xi ge A tb rb kb sb s m₀ p c d le m) (T : t = if isDigit c ∨ (c = 46 ∧ isDigit d) then (.number, if c = 48 ∧ (d = 120 ∨ d = 88) then past isHex s (p + 2) else number s p) else if c = 64 ∨ c = 35 then (.var, past isId s (p + 1)) else if isId c then (.word, past isId s (p + 1)) else if c = 44 ∨ c = 40 ∨ c = 41 ∨ c = 59 ∨ c = 46 then (.punct, p + 1) else (.op, if two c d then p + 2 else p + 1)) : Tail xi ge A tb rb kb sb s m₀ t le m 9 := by
  obtain ⟨H, k, small, hp1, hcv, hdv, h0, hc, hd⟩ := a
  have hL : ∀ {j}, 0 ≤ ch s j → j < s.length := ch_lt
  stm 9 10
  refine go_seq (go_cnd H k (l' := (idOf 231, bi (isDigit c || decide (c = 46) && isDigit d)) :: Bt c d p) (x' := Xt) (p := isDigit c || decide (c = 46) && isDigit d) ?_ ?_ (fun h le m' k => ?_) fun h le m' k => go_skip ?_)
  · to []
  · rt []
  · rw [ite_eq_left (by simpa using h)] at T; rw [T]
    refine go_seq (go_to H k (l' := Bt c d p) (x' := put Xt (1, k0) (.i 5)) ?_ fun le m' k => ?_)
    · to []
    refine go_seq (go_cnd H k (l' := (idOf 228, bi (decide (c = 48) && (decide (d = 120) || decide (d = 88)))) :: Bt c d p) (x' := put Xt (1, k0) (.i 5)) (p := decide (c = 48) && (decide (d = 120) || decide (d = 88))) ?_ ?_ (fun h le m' k => ?_) fun h le m' k => go_skip ?_)
    · to []
      all_goals simp
    · rt []
    · rw [ite_eq_left (by simpa using h)]
      have hp2 : p + 2 ≤ s.length := hL (j := p + 1) (by simp at h; omega)
      refine go_seq (go_seq (go_to H k (l' := Pt (p + 2)) (x' := put Xt (1, k0) (.i 5)) ?_ fun le m' k =>
        go_scan H (s := s) (z := s.length) (i := p + 2) hp2 (P := isHex) (L := Pt) (M := fun j => (idOf 227, bi (isHex (ch s j))) :: Pt j) k (fun j h1 h2 => ⟨?_, ?_⟩) (fun j h1 h2 => ?_) fun le m k => ?_))
      · to []
      · to []
        all_goals exact congrArg bi (by rw [Bool.eq_iff_iff]; simp [isHex])
      · rt []; rw [← endP rfl]
      · to []
      · exact go_s (fin_ok H rfl (by rt [code]) k (by rt []))
    · rw [ite_eq_right (by simpa using h)]
      have hp : p ≤ s.length := by omega
      refine go_seq (go_to H k (l' := [(idOf 229, .l (number s p))]) (x' := put Xt (1, k0) (.i 5)) ?_ fun le m' k => fin_ok H rfl (by rt [code]) k (by rt []))
      to [hp]
  · rw [ite_eq_right (by simpa using h)] at T
    exact var_ok ⟨H, ⟨k.t.keep (by rt []), k.i⟩, small, hp1, hcv, hdv, h0, hc, hd⟩ T

end Homeros.Reader.Sp
