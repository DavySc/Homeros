import HomerosProof.PCase2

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

variable {p : Nat} {c d : Int} {t : Kind × Nat} {kb sb : block} {m₀ : mem}


set_option maxRecDepth 100000 in
theorem quote_tok (a : At xi ge A tb rb kb sb s m₀ p c d le m) (T : t = if c = 39 then (.string, quoted s 39 (p + 1)) else if c = 34 then (.ident, quoted s 34 (p + 1)) else if c = 91 then (.ident, quoted s 93 (p + 1)) else if isDigit c ∨ (c = 46 ∧ isDigit d) then (.number, if c = 48 ∧ (d = 120 ∨ d = 88) then past isHex s (p + 2) else number s p) else if c = 64 ∨ c = 35 then (.var, past isId s (p + 1)) else if isId c then (.word, past isId s (p + 1)) else if c = 44 ∨ c = 40 ∨ c = 41 ∨ c = 59 ∨ c = 46 then (.punct, p + 1) else (.op, if two c d then p + 2 else p + 1)) : Tail xi ge A tb rb kb sb s m₀ t le m 8 := by
  obtain ⟨H, k, small, hp1, hcv, hdv, h0, hc, hd⟩ := a
  have hL : ∀ {j}, 0 ≤ ch s j → j < s.length := ch_lt
  by_cases h : c = 39 ∨ c = 34 ∨ c = 91
  · have : t = (kq c, quoted s (eq' c) (p + 1)) := by rw [T]; rcases h with rfl | rfl | rfl <;> rfl
    rw [this]; exact quote_ok H k small hp1 h
  · rw [ite_eq_right (by omega), ite_eq_right (by omega), ite_eq_right (by omega)] at T
    stm 8 9
    refine go_seq (go_cnd H k (l' := (idOf 222, bi false) :: Bt c d p) (x' := Xt) (p := false) ?_ ?_ (fun h => nomatch h) fun _ le m' k => go_skip ?_)
    · to []
      all_goals exact congrArg bi (by rw [Bool.eq_iff_iff]; simp; omega)
    · rt []
    · exact number_tok ⟨H, ⟨k.t.keep (by rt []), k.i⟩, small, hp1, hcv, hdv, h0, hc, hd⟩ T

set_option maxRecDepth 100000 in
theorem nstr_tok (a : At xi ge A tb rb kb sb s m₀ p c d le m) (T : t = if (c = 78 ∨ c = 110) ∧ d = 39 then (.string, quoted s 39 (p + 2)) else if c = 39 then (.string, quoted s 39 (p + 1)) else if c = 34 then (.ident, quoted s 34 (p + 1)) else if c = 91 then (.ident, quoted s 93 (p + 1)) else if isDigit c ∨ (c = 46 ∧ isDigit d) then (.number, if c = 48 ∧ (d = 120 ∨ d = 88) then past isHex s (p + 2) else number s p) else if c = 64 ∨ c = 35 then (.var, past isId s (p + 1)) else if isId c then (.word, past isId s (p + 1)) else if c = 44 ∨ c = 40 ∨ c = 41 ∨ c = 59 ∨ c = 46 then (.punct, p + 1) else (.op, if two c d then p + 2 else p + 1)) : Tail xi ge A tb rb kb sb s m₀ t le m 7 := by
  obtain ⟨H, k, small, hp1, hcv, hdv, h0, hc, hd⟩ := a
  have hL : ∀ {j}, 0 ≤ ch s j → j < s.length := ch_lt
  stm 7 8
  refine go_seq (go_cnd H k (l' := (idOf 212, bi ((decide (c = 78) || decide (c = 110)) && decide (d = 39))) :: Bt c d p) (x' := Xt) (p := (decide (c = 78) || decide (c = 110)) && decide (d = 39)) ?_ ?_ (fun h le m' k => ?_) fun h le m' k => go_skip ?_)
  · to []
  · rt []
  · rw [ite_eq_left (by simpa using h)] at T; rw [T]
    have h2 : p + 1 + 1 ≤ s.length := hL (j := p + 1) (by simp at h; omega)
    refine go_to H k (l' := Bt 39 d (p + 1)) (x' := Xt) ?_ fun le m' k => quote_ok H k small h2 (.inl rfl)
    to []
  · rw [ite_eq_right (by simpa using h)] at T
    exact quote_tok ⟨H, ⟨k.t.keep (by rt []), k.i⟩, small, hp1, hcv, hdv, h0, hc, hd⟩ T

/-- The loop over a block comment: at `i`, `d` deep. -/
abbrev Kt (d i : Nat) : List (ident × V) := (idOf 74, .i d) :: Pt i
abbrev blockLoop : statement := snd' (fst' (snd' (th (fst' (S 6)))))

set_option maxRecDepth 100000 in
set_option maxHeartbeats 2000000 in
theorem block_loop (H : RunT xi ge A tb rb kb sb s m₀) {f : function} {N B : temp_env → mem → Prop} {R : val → mem → Prop} {x : Xs} (small : s.length < 2 ^ 31) {i₀ : Nat} (hi₀ : i₀ ≤ s.length) (h1 : 1 ≤ i₀)
    (k : K (Et rb kb sb) (Jt A tb rb kb sb s m₀) (Kt 1 i₀) x le m) (hN : ∀ le m d, d ≤ s.length → K (Et rb kb sb) (Jt A tb rb kb sb s m₀) (Kt d (block s 1 i₀)) x le m → N le m) :
    Go A ge f blockLoop N B R empty_env le m := by
  simp only [S, sp.body.tsql_token, fst', snd', th, blockLoop]
  refine go_loop (I := fun n le m => ∃ d i, n = s.length - i ∧ i ≤ s.length ∧ d ≤ i ∧ block s d i = block s 1 i₀ ∧ K (Et rb kb sb) (Jt A tb rb kb sb s m₀) (Kt d i) x le m)
    (J := fun n le m => ∃ d i, s.length - i < n ∧ i ≤ s.length ∧ d ≤ i ∧ block s d i = block s 1 i₀ ∧ K (Et rb kb sb) (Jt A tb rb kb sb s m₀) (Kt d i) x le m) ?_ ?_ ⟨1, i₀, rfl, hi₀, h1, rfl, k⟩
  · rintro n le m ⟨d, i, rfl, hi, hdi, hu, k⟩
    have hq := block.eq_def s d i
    have hL : ∀ {j}, 0 ≤ ch s j → j < s.length := ch_lt
    have hc := ch_in (s := s) (i := i)
    have hnn : i < s.length → 0 ≤ ch s i := ch_nn
    have hlt : 0 ≤ ch s i → i < s.length := ch_lt
    generalize hcv : ch s i = c at hc hq hnn hlt
    by_cases h0 : d = 0
    · subst h0
      refine go_seq (go_seq (go_to H k (l' := (idOf 204, .i 0) :: Kt 0 i) (x' := x) ?_ fun le m k => go_ifb (p := false) (tr_ok (ev_ok H.fits (H.rx k.i) k.t _) ?_) (fun h => nomatch h) fun h => go_break ?_))
      · to []
      · rt []
      · rw [ite_eq_left rfl, hu] at hq
        exact hN _ _ 0 (Nat.zero_le _) ⟨k.t.keep (by rw [hq]; rt []), k.i⟩
    have hd0 : ¬ (d : Int) = 0 := by omega
    rw [ite_eq_right h0] at hq
    refine go_seq (go_seq (go_to H k (l' := (idOf 204, bi (decide (0 ≤ c))) :: (idOf 65, .i c) :: Kt d i) (x' := x) ?_ fun le m k => go_ifb (p := decide (0 ≤ c)) (tr_ok (ev_ok H.fits (H.rx k.i) k.t _) ?_) (fun h => go_skip ?_) fun h => go_break ?_))
    · to [hcv, hd0]
    · rt []
    · have h2 := hlt (by simpa using h)
      have h3 : i + 1 ≤ s.length := h2
      rw [dite_eq_left h2] at hq
      have he := ch_in (s := s) (i := i + 1)
      have hl2 : 0 ≤ ch s (i + 1) → i + 1 < s.length := ch_lt
      generalize hev : ch s (i + 1) = e at he hq hl2
      refine go_seq (go_to H k (l' := (idOf 73, .i e) :: (idOf 65, .i c) :: Kt d i) (x' := x) ?_ fun le m k => ?_)
      · to [hev]
      refine go_seq (go_to H k (l' := (idOf 209, bi (decide (c = 47) && decide (e = 42))) :: (idOf 73, .i e) :: (idOf 65, .i c) :: Kt d i) (x' := x) ?_ fun le m k => go_ifb (p := decide (c = 47) && decide (e = 42)) (tr_ok (ev_ok H.fits (H.rx k.i) k.t _) ?_) (fun h => ?_) fun h => ?_)
      · to []
      · rt []
      · have h' : c = 47 ∧ e = 42 := by simpa using h
        rw [ite_eq_left h', hu] at hq
        have := hl2 (by omega)
        refine go_to H k (l' := Kt (d + 1) (i + 2)) (x' := x) ?_ fun le m k => ⟨d + 1, i + 2, by omega, by omega, by omega, hq.symm, k⟩
        to [Int.natCast_add, Int.natCast_one]
      rw [ite_eq_right (by simpa using h)] at hq
      refine go_seq (go_to H k (l' := (idOf 208, bi (decide (c = 42) && decide (e = 47))) :: Kt d i) (x' := x) ?_ fun le m k => go_ifb (p := decide (c = 42) && decide (e = 47)) (tr_ok (ev_ok H.fits (H.rx k.i) k.t _) ?_) (fun h => ?_) fun h => ?_)
      · to []
      · rt []
      · have h' : c = 42 ∧ e = 47 := by simpa using h
        rw [ite_eq_left h', hu] at hq
        have := hl2 (by omega)
        have hs : ((d - 1 : Nat) : Int) = (d : Int) - 1 := by omega
        refine go_to H k (l' := Kt (d - 1) (i + 2)) (x' := x) ?_ fun le m k => ⟨d - 1, i + 2, by omega, by omega, by omega, hq.symm, k⟩
        to [hs]
      · rw [ite_eq_right (by simpa using h), hu] at hq
        refine go_to H k (l' := Kt d (i + 1)) (x' := x) ?_ fun le m k => ⟨d, i + 1, by omega, by omega, by omega, hq.symm, k⟩
        to []
    · have h2 : ¬ i < s.length := fun h2 => by have := hnn h2; simp at h; omega
      rw [dite_eq_right h2, hu] at hq
      exact hN _ _ d (by omega) ⟨k.t.keep (by rw [hq]; rt []), k.i⟩
  · rintro n le m ⟨d, i, h0, h⟩
    exact go_skip ⟨_, h0, d, i, rfl, h⟩

set_option maxRecDepth 100000 in
theorem block_tok (a : At xi ge A tb rb kb sb s m₀ p c d le m) (T : t = if c = 47 ∧ d = 42 then (.comment, block s 1 (p + 2)) else if (c = 78 ∨ c = 110) ∧ d = 39 then (.string, quoted s 39 (p + 2)) else if c = 39 then (.string, quoted s 39 (p + 1)) else if c = 34 then (.ident, quoted s 34 (p + 1)) else if c = 91 then (.ident, quoted s 93 (p + 1)) else if isDigit c ∨ (c = 46 ∧ isDigit d) then (.number, if c = 48 ∧ (d = 120 ∨ d = 88) then past isHex s (p + 2) else number s p) else if c = 64 ∨ c = 35 then (.var, past isId s (p + 1)) else if isId c then (.word, past isId s (p + 1)) else if c = 44 ∨ c = 40 ∨ c = 41 ∨ c = 59 ∨ c = 46 then (.punct, p + 1) else (.op, if two c d then p + 2 else p + 1)) : Tail xi ge A tb rb kb sb s m₀ t le m 6 := by
  obtain ⟨H, k, small, hp1, hcv, hdv, h0, hc, hd⟩ := a
  have hL : ∀ {j}, 0 ≤ ch s j → j < s.length := ch_lt
  stm 6 7
  refine go_seq (go_cnd H k (l' := (idOf 210, bi (decide (c = 47) && decide (d = 42))) :: Bt c d p) (x' := Xt) (p := decide (c = 47) && decide (d = 42)) ?_ ?_ (fun h le m' k => ?_) fun h le m' k => go_skip ?_)
  · to []
  · rt []
  · rw [ite_eq_left (by simpa using h)] at T; rw [T]
    have h2 : p + 1 + 1 ≤ s.length := hL (j := p + 1) (by simp at h; omega)
    refine go_seq (go_to H k (l' := (idOf 74, .i 1) :: Bt c d p) (x' := Xt) ?_ fun le m' k => ?_)
    · to []
    refine go_seq (go_seq (go_to H k (l' := Kt 1 (p + 2)) (x' := Xt) ?_ fun le m' k => block_loop H small h2 (by omega) k fun le m d' hd' k => ?_))
    · to []
    refine go_seq (go_to H k (l' := Pt (block s 1 (p + 2))) (x' := put (lk []) (0, idOf 7) (.i d')) ?_ fun le m k => ?_)
    · to []; exact put2
    refine go_seq (go_to H k (l' := Pt (block s 1 (p + 2))) (x' := put (put (lk []) (0, idOf 7) (.i d')) (1, k0) (.i 8)) ?_ fun le m k => fin_ok H rfl (by rt [code]) k (by rt []))
    to []
  · rw [ite_eq_right (by simpa using h)] at T
    exact nstr_tok ⟨H, ⟨k.t.keep (by rt []), k.i⟩, small, hp1, hcv, hdv, h0, hc, hd⟩ T

set_option maxRecDepth 100000 in
theorem line_tok (a : At xi ge A tb rb kb sb s m₀ p c d le m) (T : t = if c = 45 ∧ d = 45 then (.comment, past inLine s (p + 1)) else if c = 47 ∧ d = 42 then (.comment, block s 1 (p + 2)) else if (c = 78 ∨ c = 110) ∧ d = 39 then (.string, quoted s 39 (p + 2)) else if c = 39 then (.string, quoted s 39 (p + 1)) else if c = 34 then (.ident, quoted s 34 (p + 1)) else if c = 91 then (.ident, quoted s 93 (p + 1)) else if isDigit c ∨ (c = 46 ∧ isDigit d) then (.number, if c = 48 ∧ (d = 120 ∨ d = 88) then past isHex s (p + 2) else number s p) else if c = 64 ∨ c = 35 then (.var, past isId s (p + 1)) else if isId c then (.word, past isId s (p + 1)) else if c = 44 ∨ c = 40 ∨ c = 41 ∨ c = 59 ∨ c = 46 then (.punct, p + 1) else (.op, if two c d then p + 2 else p + 1)) : Tail xi ge A tb rb kb sb s m₀ t le m 5 := by
  obtain ⟨H, k, small, hp1, hcv, hdv, h0, hc, hd⟩ := a
  stm 5 6
  refine go_seq (go_cnd H k (l' := (idOf 203, bi (decide (c = 45) && decide (d = 45))) :: Bt c d p) (x' := Xt) (p := decide (c = 45) && decide (d = 45)) ?_ ?_ (fun h le m' k => ?_) fun h le m' k => go_skip ?_)
  · to []
  · rt []
  · rw [ite_eq_left (by simpa using h)] at T; rw [T]
    refine go_seq (past_ok H (P := fun c => decide (0 ≤ c) && inLine c) (tt := 202) rfl (by rt []) hp1 k (fun j h1 h2 => ?_) (by simp only [Pt, List.forall_mem_cons]; decide) fun le m k => ?_)
    · have : j - 1 + 1 = j := by omega
      to [this]
      all_goals exact congrArg bi (by rw [Bool.eq_iff_iff]; simp [inLine, and_assoc])
    · rw [show past _ s (p + 1) = past inLine s (p + 1) from upto_congr fun j hj => by simp [ch_nn hj]] at k
      refine out_ok H rfl (t := (.comment, past inLine s (p + 1))) (n := 8) (by have := upto_le (P := inLine) (s := s) hp1; show upto _ _ _ _ < _; omega) rfl k ?_
      to []
  · rw [ite_eq_right (by simpa using h)] at T
    exact block_tok ⟨H, ⟨k.t.keep (by rt []), k.i⟩, small, hp1, hcv, hdv, h0, hc, hd⟩ T

set_option maxRecDepth 100000 in
theorem space_tok (a : At xi ge A tb rb kb sb s m₀ p c d le m) (T : t = if isSpace c then (.space, past isSpace s (p + 1)) else if c = 45 ∧ d = 45 then (.comment, past inLine s (p + 1)) else if c = 47 ∧ d = 42 then (.comment, block s 1 (p + 2)) else if (c = 78 ∨ c = 110) ∧ d = 39 then (.string, quoted s 39 (p + 2)) else if c = 39 then (.string, quoted s 39 (p + 1)) else if c = 34 then (.ident, quoted s 34 (p + 1)) else if c = 91 then (.ident, quoted s 93 (p + 1)) else if isDigit c ∨ (c = 46 ∧ isDigit d) then (.number, if c = 48 ∧ (d = 120 ∨ d = 88) then past isHex s (p + 2) else number s p) else if c = 64 ∨ c = 35 then (.var, past isId s (p + 1)) else if isId c then (.word, past isId s (p + 1)) else if c = 44 ∨ c = 40 ∨ c = 41 ∨ c = 59 ∨ c = 46 then (.punct, p + 1) else (.op, if two c d then p + 2 else p + 1)) : Tail xi ge A tb rb kb sb s m₀ t le m 4 := by
  obtain ⟨H, k, small, hp1, hcv, hdv, h0, hc, hd⟩ := a
  stm 4 5
  refine go_seq (go_cnd H k (l' := (idOf 197, bi (isSpace c)) :: Bt c d p) (x' := Xt) (p := isSpace c) ?_ ?_ (fun h le m' k => ?_) fun h le m' k => go_skip ?_)
  · to []
  · rt []
  · rw [ite_eq_left (by simpa using h)] at T; rw [T]
    refine go_seq (past_ok H (P := isSpace) (tt := 196) rfl (by rt []) hp1 k (fun j h1 h2 => ?_) (by simp only [Pt, List.forall_mem_cons]; decide) fun le m k => out_ok H rfl (t := (.space, past isSpace s (p + 1))) (n := 0) (by have := upto_le (P := isSpace) (s := s) hp1; show upto _ _ _ _ < _; omega) rfl k (by to []))
    have : j - 1 + 1 = j := by omega
    to [this]
  · rw [ite_eq_right (by simpa using h)] at T
    exact line_tok ⟨H, ⟨k.t.keep (by rt []), k.i⟩, small, hp1, hcv, hdv, h0, hc, hd⟩ T

set_option maxRecDepth 100000 in
theorem token_ok (H : ∀ m₀, Sq.Mine A tb m₀ kb → Room m₀ kb 0 4 → kb ≠ rb → sb ≠ kb → RunT xi ge A tb rb kb sb s m₀) (p : Nat) : Satisfies xi ge (.Internal sp.fn.tsql_token) (tokenSpec A tb rb kb sb s p) := by
  refine func (le := PTree.set (idOf 72) (.Vptr kb (ofs 0)) (PTree.set (idOf 69) (.Vlong (lr p)) (PTree.set (idOf 62) (.Vptr rb (ofs 0)) (create_undef_temps sp.fn.tsql_token.fn_temps)))) rfl (by decide) (by decide) rfl ?_
  rintro m ⟨⟨a, n, w⟩, hp, hr, hm, hkr, lt, hsr, hsk⟩
  have hsm := w.small
  have k : K (Et rb kb sb) (Jt A tb rb kb sb s m) [(idOf 62, .r 0), (idOf 69, .l p), (idOf 72, .r 1)] (lk []) (PTree.set (idOf 72) (.Vptr kb (ofs 0)) (PTree.set (idOf 69) (.Vlong (lr p)) (PTree.set (idOf 62) (.Vptr rb (ofs 0)) (create_undef_temps sp.fn.tsql_token.fn_temps)))) m := by
    refine ⟨fun i => ?_, ⟨⟨fun _ _ _ _ => trivial, lt.held⟩, .refl w.conn, ⟨a, n, w⟩, fun k' j o ho => ?_, fun h => ⟨lt.mine, hsr⟩⟩⟩
    · show Is _ (if i = idOf 62 then _ else if i = idOf 69 then _ else if i = idOf 72 then _ else _) _
      split
      · subst_vars; rw [temps_gso _ _ (by decide), temps_gso _ _ (by decide), temps_gss]; exact .inr ⟨rfl, show (0 : Nat) < 2 ^ 32 by decide⟩
      · split
        · subst_vars; rw [temps_gso _ _ (by decide), temps_gss]; exact is_l rfl (by omega)
        · split
          · subst_vars; rw [temps_gss]; exact .inr ⟨rfl, show (0 : Nat) < 2 ^ 32 by decide⟩
          · exact .u
    · dsimp only at ho ⊢
      by_cases h : k' = 0
      · subst h; simp only [ite_true] at ho ⊢
        split at ho
        · cases ho; exact ⟨w.mine, fun _ => Nat.le_refl _⟩
        · cases ho
      · rw [ite_eq_right h]; exact ⟨hm, fun h => absurd h hkr⟩
  generalize PTree.set (idOf 72) _ _ = le at k
  have H := H m hm hr hkr hsk
  rw [sp.fn.tsql_token.fn_body_eq]
  have hc := ch_in (s := s) (i := p)
  have hd := ch_in (s := s) (i := p + 1)
  have T := token.eq_def s p
  have hL : 0 ≤ ch s p → p < s.length := ch_lt
  generalize hcv : ch s p = c at hc T hL
  generalize hdv : ch s (p + 1) = d at hd T
  dsimp only at T
  show Tail xi ge A tb rb kb sb s m (token s p) le m 0
  stm 0 1
  refine go_seq (go_to H k (l' := [(idOf 62, .r 0), (idOf 69, .l p), (idOf 72, .r 1), (idOf 65, .i c)]) (x' := lk []) ?_ fun le m' k => ?_)
  · to [hcv]
  stm 1 2
  refine go_seq (go_to H k (l' := Bt c d p) (x' := lk []) ?_ fun le m' k => ?_)
  · to [hdv]
  stm 2 3
  refine go_seq (go_to H k (l' := Bt c d p) (x' := Xt) ?_ fun le m' k => ?_)
  · to []
  stm 3 4
  refine go_seq (go_cnd H k (l' := Bt c d p) (x' := Xt) (p := decide (c < 0)) ?_ ?_ (fun h le m' k => ?_) fun h le m' k => go_skip ?_)
  · to []
  · rt []
  · rw [ite_eq_left (by simpa using h)] at T; rw [T]
    refine out_ok H rfl (n := 0) (by show p < 2 ^ 32; omega) rfl k ?_
    to []
  have h : ¬ c < 0 := by simpa using h
  rw [ite_eq_right h] at T
  exact space_tok ⟨H, k, hsm, hL (by omega), hcv, hdv, by omega, hc, hd⟩ T

end Homeros.Reader.Sp
