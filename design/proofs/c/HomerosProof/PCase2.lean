import HomerosProof.PCase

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

/-- The quoted string's loop: `p` at the opener, or at a doubled closer. -/
abbrev Qt (e : Int) (p : Nat) : List (ident × V) := [(idOf 62, .r 0), (idOf 72, .r 1), (idOf 69, .l p), (idOf 70, .i e)]

abbrev quoteLoop : statement := fst' (snd' (snd' (th (fst' (S 8)))))

set_option maxRecDepth 100000 in
set_option maxHeartbeats 2000000 in
theorem quote_loop (H : RunT xi ge A tb rb kb sb s m₀) {f : function} {N B : temp_env → mem → Prop} {R : val → mem → Prop} {e : Int} {x : Xs} (he : 0 < e) (he' : InInt e) (small : s.length < 2 ^ 31) (hp1 : p + 1 ≤ s.length)
    (k : K (Et rb kb sb) (Jt A tb rb kb sb s m₀) (Qt e p) x le m) (hN : ∀ le m c, InInt c → K (Et rb kb sb) (Jt A tb rb kb sb s m₀) ((idOf 65, .i c) :: Pt (quoted s e (p + 1))) x le m → N le m) :
    Go A ge f quoteLoop N B R empty_env le m := by
  simp only [S, sp.body.tsql_token, fst', snd', th, quoteLoop]
  refine go_loop (I := fun n le m => ∃ j, n = s.length - j ∧ j + 1 ≤ s.length ∧ quoted s e (j + 1) = quoted s e (p + 1) ∧ K (Et rb kb sb) (Jt A tb rb kb sb s m₀) (Qt e j) x le m)
    (J := fun n le m => ∃ j, s.length - j < n ∧ j + 1 ≤ s.length ∧ quoted s e (j + 1) = quoted s e (p + 1) ∧ K (Et rb kb sb) (Jt A tb rb kb sb s m₀) (Qt e j) x le m) ?_ ?_ ⟨p, rfl, hp1, rfl, k⟩
  · rintro n le m ⟨j, rfl, h1, hu, k⟩
    have hq := quoted.eq_def s e (j + 1)
    have hc := ch_in (s := s) (i := j + 1)
    have hL : ∀ {j}, 0 ≤ ch s j → j < s.length := ch_lt
    have hnn : j + 1 < s.length → 0 ≤ ch s (j + 1) := ch_nn
    generalize hcv : ch s (j + 1) = c at hc hq hnn
    refine go_seq (go_seq (go_to H k (l' := (idOf 217, .i c) :: (idOf 65, .i c) :: Qt e (j + 1)) (x' := x) ?_ fun le m k => go_ifb (p := decide (0 ≤ c)) (tr_ok (ev_ok H.fits (H.rx k.i) k.t _) ?_) (fun h => go_skip ?_) fun h => go_break ?_))
    · to [hcv]
    · rt []
    · have h2 : j + 1 < s.length := hL (by rw [hcv]; simpa using h)
      have h3 : j + 1 + 1 ≤ s.length := h2
      rw [dite_eq_left h2] at hq
      by_cases hce : c = e
      · subst hce
        rw [ite_eq_left rfl] at hq
        by_cases hd : ch s (j + 1 + 1) = c
        · rw [ite_eq_left hd, hu] at hq
          have h4 : j + 2 < s.length := hL (by rw [hd]; omega)
          refine go_seq (go_to H k (l' := (idOf 218, .i 0) :: Qt c (j + 2)) (x' := x) ?_ fun le m k => go_ifb (p := false) (tr_ok (ev_ok H.fits (H.rx k.i) k.t _) ?_) (fun h => ?_) fun h => go_skip ?_)
          · to [hd]
          · rt []
          · cases h
          · exact ⟨j + 2, by omega, h4, hq.symm, k.t.keep (by rt []), k.i⟩
        · rw [ite_eq_right hd, hu] at hq
          refine go_seq (go_to H k (l' := (idOf 218, .i 1) :: (idOf 65, .i c) :: Qt c (j + 2)) (x' := x) ?_ fun le m k => go_ifb (p := true) (tr_ok (ev_ok H.fits (H.rx k.i) k.t _) ?_) (fun h => go_break ?_) fun h => ?_)
          · to [hd]
          · rt []; rfl
          · exact hN _ _ c hc ⟨k.t.keep (by rw [hq]; rt []), k.i⟩
          · cases h
      · rw [ite_eq_right hce, hu] at hq
        refine go_seq (go_to H k (l' := (idOf 218, .i 0) :: Qt e (j + 1)) (x' := x) ?_ fun le m k => go_ifb (p := false) (tr_ok (ev_ok H.fits (H.rx k.i) k.t _) ?_) (fun h => ?_) fun h => go_skip ?_)
        · to [hce]
        · rt []
        · cases h
        · exact ⟨j + 1, by omega, h3, hq.symm, k.t.keep (by rt []), k.i⟩
    · have h2 : ¬ j + 1 < s.length := fun h2 => by have := hnn h2; simp at h; omega
      rw [dite_eq_right h2, hu] at hq
      exact hN _ _ c hc ⟨k.t.keep (by rw [hq]; rt []), k.i⟩
  · rintro n le m ⟨j, h0, h1, hu, k⟩
    exact go_skip ⟨_, h0, j, rfl, h1, hu, k⟩

/-- From an opener at `p` on, which may stand after N. -/
abbrev kq (c : Int) : Kind := if c = 39 then .string else .ident
abbrev eq' (c : Int) : Int := if c = 91 then 93 else c

set_option maxRecDepth 100000 in
set_option maxHeartbeats 2000000 in
theorem quote_ok {c d : Int} (H : RunT xi ge A tb rb kb sb s m₀) (k : K (Et rb kb sb) (Jt A tb rb kb sb s m₀) (Bt c d p) Xt le m) (small : s.length < 2 ^ 31) (hp1 : p + 1 ≤ s.length) (h : c = 39 ∨ c = 34 ∨ c = 91) :
    Tail xi ge A tb rb kb sb s m₀ (kq c, quoted s (eq' c) (p + 1)) le m 8 := by
  stm 8 9
  refine go_seq (go_cnd H k (l' := (idOf 222, bi true) :: Bt c d p) (x' := Xt) (p := true) ?_ ?_ (fun _ le m' k => ?_) fun h => nomatch h)
  · to []
    all_goals exact congrArg bi (by rw [Bool.eq_iff_iff]; simp; omega)
  · rt []
  have he : 0 < eq' c ∧ InInt (eq' c) := by unfold eq'; split <;> refine ⟨by omega, ?_, ?_⟩ <;> omega
  refine go_seq (go_seq (go_to H k (l' := (idOf 213, .i (eq' c)) :: Bt c d p) (x' := Xt) ?_ fun le m' k => go_to H k (l' := (idOf 65, .i c) :: Qt (eq' c) p) (x' := Xt) ?_ fun le m' k => ?_))
  · to []
    all_goals (split <;> simp_all [eq'])
  · to []
  refine go_seq (go_seq (go_to H k (l' := (idOf 214, .i (code (kq c))) :: Qt (eq' c) p) (x' := Xt) ?_ fun le m' k => go_to H k (l' := Qt (eq' c) p) (x' := put Xt (1, k0) (.i (code (kq c)))) ?_ fun le m' k => ?_))
  · to []
    all_goals (split <;> simp_all [kq, code])
  · to []
  refine go_seq (quote_loop H he.1 he.2 small hp1 k fun le m c' hc' k => ?_)
  refine go_seq (go_to H k (l' := Pt (quoted s (eq' c) (p + 1))) (x' := put (put Xt (1, k0) (.i (code (kq c)))) (0, idOf 7) (bi (decide (c' < 0)))) ?_ fun le m k => go_s (fin_ok H rfl ?_ k (by rt [])))
  · to [r_b]
  · rt []

end Homeros.Reader.Sp
