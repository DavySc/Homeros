import HomerosProof.PSplit3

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


/-- `i = a;` -/
theorem aq_set (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l x le m) {i : ident} {a : expr} {v : V} (hv : ev (Es rb kb gb ob) (lk l) x a = v) (hk : v.known) (hl : ∀ p ∈ l', lk ((i, v) :: l) p.1 = p.2)
    (hN : ∀ le m, Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l' x le m → N le m) : Go A ge f (.Sset i a) N B R e le m := by
  obtain ⟨m₀, d, cap, h, k⟩ := h
  exact k_set (S.runs m₀) k hv hk hl fun le k => hN le m ⟨m₀, d, cap, h, k⟩

/-- `i = tsql_byte(&r, a);` -/
theorem aq_byte (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l x le m) {i : ident} {a : expr} {n : Nat} (ha : typeof a = tulong) (hv : ev (Es rb kb gb ob) (lk l) x a = .l n) (hl : ∀ p ∈ l', lk ((i, .i (ch s n)) :: l) p.1 = p.2)
    (hN : ∀ le m, Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l' x le m → N le m) : Go A ge f (.Scall (some i) (.Evar (idOf 64) (tfun [tptr tRd, tulong] tint)) [aR, a]) N B R e le m := by
  obtain ⟨m₀, d, cap, h, k⟩ := h
  have hA : args (Es rb kb gb ob) (lk l) x [aR, a] [tptr tRd, tulong] = [.r 0, .l n] := by
    show [_, cst (typeof a) tulong (ev _ _ _ a)] = _; rw [ha, hv]; rfl
  have hr : run (lexF s [] [idOf 64, idOf 82]) (Es rb kb gb ob) (.Scall (some i) (.Evar (idOf 64) (tfun [tptr tRd, tulong] tint)) [aR, a]) (lk l, x) = (_ ∧ _ ∧ (∀ v ∈ args (Es rb kb gb ob) (lk l) x [aR, a] [tptr tRd, tulong], v.known) ∧ (cByte s (args (Es rb kb gb ob) (lk l) x [aR, a] [tptr tRd, tulong]) x).1,
      put (lk l) i (cByte s (args (Es rb kb gb ob) (lk l) x [aR, a] [tptr tRd, tulong]) x).2.1, (cByte s (args (Es rb kb gb ob) (lk l) x [aR, a] [tptr tRd, tulong]) x).2.2) := rfl
  rw [hA] at hr
  refine run_ok (S.runs m₀) (s := (lk l, x)) ?_ k.t k.i fun le m h1 h2 => ?_
  · rw [hr]; exact ⟨rfl, rfl, by intro v hv; simp at hv; rcases hv with rfl | rfl <;> trivial, trivial⟩
  · rw [hr] at h1 h2; exact hN le m ⟨m₀, d, cap, h, Rt.keep h1 hl, h2⟩

theorem ktrue : (V.i 0).known := trivial
theorem bi_known {b : Bool} : (bi b).known := trivial

/-- The temporaries while GO is looked for. -/
abbrev Lg' (z p q start line : Nat) (lead : Bool) (G O : Int) : List (ident × V) :=
  [(idOf 13, .q 0), (idOf 96, .i G), (idOf 83, .i O), (idOf 70, .l q), (idOf 69, .l p), (idOf 92, .l start), (idOf 93, .l line), (idOf 94, bi lead), (idOf 12, .l z), (idOf 91, .r 9)]

section
variable {G O : Int}
theorem sel1 (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs (Lg' z p q start line lead G O) (Xg c 0) le m)
    (hN : ∀ le m, Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs ((idOf 199, bi (lead && decide (c = 1))) :: Lg' z p q start line lead G O) (Xg c 0) le m → N le m) :
    Go A ge f (fst' (fst' (fst' (fst' (fst' (C 6)))))) N B R e le m := by
  simp only [C, P, un1, sp.body.sql_split, fst', snd']
  cases lead
  · exact go_s (go_ifb (p := false) (aq_tr S h (by rs [])) nofun fun _ => aq_set S h (v := .i 0) (by rs []) trivial (by lks) hN)
  · exact go_s (go_ifb (p := true) (aq_tr S h (by rs [])) (fun _ => go_s (aq_set S h (v := bi (decide (c = 1))) (by rs []) trivial (by lks) hN)) nofun)

theorem sel2 (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) {b : Bool} (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs ((idOf 199, bi b) :: Lg' z p q start line lead G O) (Xg c 0) le m)
    (hN : ∀ le m, Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs ((idOf 200, bi (b && (decide (G = 103) || decide (G = 71)))) :: Lg' z p q start line lead G O) (Xg c 0) le m → N le m) :
    Go A ge f (snd' (fst' (fst' (fst' (fst' (C 6)))))) N B R e le m := by
  simp only [C, P, un1, sp.body.sql_split, fst', snd']
  cases b
  · exact go_ifb (p := false) (aq_tr S h (by rs [])) nofun fun _ => aq_set S h (v := .i 0) (by rs []) trivial (by lks) hN
  · refine go_ifb (p := true) (aq_tr S h (by rs [])) (fun _ => go_s (go_ifb (p := decide (G = 103)) (aq_tr S h (by rs [])) (fun hh => go_s ?_) fun hh => ?_)) nofun
    · rw [hh] at hN; exact aq_set S h (v := .i 1) (by rs []; rfl) trivial (by lks) hN
    · rw [hh] at hN
      refine go_seq (go_s (aq_set S h (v := bi (decide (G = 71))) (l' := (idOf 200, bi (decide (G = 71))) :: Lg' z p q start line lead G O) (by rs []) trivial (by lks) fun le m h => aq_set S h (v := bi (decide (G = 71))) (by rs []) trivial (by lks) hN))
theorem sel3 (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) {b : Bool} (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs ((idOf 200, bi b) :: Lg' z p q start line lead G O) (Xg c 0) le m)
    (hN : ∀ le m, Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs ((idOf 201, bi (b && (decide (O = 111) || decide (O = 79)))) :: Lg' z p q start line lead G O) (Xg c 0) le m → N le m) :
    Go A ge f (snd' (fst' (fst' (fst' (C 6))))) N B R e le m := by
  simp only [C, P, un1, sp.body.sql_split, fst', snd']
  cases b
  · exact go_ifb (p := false) (aq_tr S h (by rs [])) nofun fun _ => aq_set S h (v := .i 0) (by rs []) trivial (by lks) hN
  · refine go_ifb (p := true) (aq_tr S h (by rs [])) (fun _ => go_s (go_ifb (p := decide (O = 111)) (aq_tr S h (by rs [])) (fun hh => go_s ?_) fun hh => ?_)) nofun
    · rw [hh] at hN; exact aq_set S h (v := .i 1) (by rs []; rfl) trivial (by lks) hN
    · rw [hh] at hN
      refine go_seq (go_s (aq_set S h (v := bi (decide (O = 79))) (l' := (idOf 201, bi (decide (O = 79))) :: Lg' z p q start line lead G O) (by rs []) trivial (by lks) fun le m h => aq_set S h (v := bi (decide (O = 79))) (by rs []) trivial (by lks) hN))

set_option maxHeartbeats 1000000 in
theorem sel4 (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (hz : z ≤ s.length) (hsm : s.length < 2 ^ 31) (hq : p < q) (hqz : q ≤ z) {b : Bool} (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs ((idOf 201, bi b) :: Lg' z p q start line lead G O) (Xg c 0) le m)
    (hN : ∀ le m, Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs ((idOf 202, bi (b && (decide (q - p = 2) || decide (ch s (p + 2) = 36)))) :: Lg' z p q start line lead G O) (Xg c 0) le m → N le m) :
    Go A ge f (snd' (fst' (fst' (C 6)))) N B R e le m := by
  simp only [C, P, un1, sp.body.sql_split, fst', snd']
  cases b
  · exact go_ifb (p := false) (aq_tr S h (by rs [])) nofun fun _ => aq_set S h (v := .i 0) (by rs []) trivial (by lks) hN
  · refine go_ifb (p := true) (aq_tr S h (by rs [])) (fun _ => go_s (go_ifb (p := decide (q - p = 2)) (aq_tr S h (by rs [])) (fun hh => go_s ?_) fun hh => ?_)) nofun
    · rw [hh] at hN; exact aq_set S h (v := .i 1) (by rs []; rfl) trivial (by lks) hN
    · rw [hh] at hN
      exact go_seq (go_seq (go_s (aq_byte S h (n := p + 2) (l' := (idOf 203, .i (ch s (p + 2))) :: Lg' z p q start line lead G O) rfl (by rs []) (by lks) fun le m h =>
        aq_set S h (v := bi (decide (ch s (p + 2) = 36))) (l' := (idOf 202, bi (decide (ch s (p + 2) = 36))) :: Lg' z p q start line lead G O) (by rs []) trivial (by lks) fun le m h => aq_set S h (v := bi (decide (ch s (p + 2) = 36))) (by rs []) trivial (by lks) hN)))
end

set_option maxHeartbeats 2000000 in
/-- Is it GO? -/
theorem test_ok (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (hz : z ≤ s.length) (hsm : s.length < 2 ^ 31) {k : Kind} (K : Tk s z p q k)
    (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs (L6 s z p q start line lead) (Xg (code k) 0) le m)
    (hN : ∀ le m, Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs ((idOf 202, bi (decide (lead = true ∧ k = .word ∧ isGo s p q))) :: L6 s z p q start line lead) (Xg (code k) 0) le m → N le m) :
    Go A ge f (fst' (fst' (C 6))) N B R e le m := by
  have hq := K.hq
  have hqz := K.hqz
  rw [← go_bool] at hN
  show Go _ _ _ (.Ssequence (.Ssequence (.Ssequence (fst' (fst' (fst' (fst' (fst' (C 6)))))) (snd' (fst' (fst' (fst' (fst' (C 6))))))) (snd' (fst' (fst' (fst' (C 6)))))) (snd' (fst' (fst' (C 6))))) _ _ _ _ _ _
  exact go_seq (go_seq (go_seq (sel1 S h fun le m h => sel2 S h fun le m h => sel3 S h fun le m h => sel4 S hz hsm hq hqz h hN)))

theorem c6 (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (F : Fin A tb rb kb gb ob s1 s2 s R0 m₁ d₀ ge e R) (hz : z ≤ s.length) (hsm : s.length < 2 ^ 31) (T : Pos s z R0 p start line lead bs) {k : Kind} (K : Tk s z p q k)
    (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs (L6 s z p q start line lead) (Xg (code k) 0) le m) :
    Go A ge sp.fn.sql_split (C 6) (Jn A tb rb kb gb ob s1 s2 s z R0 m₁ d₀ p) B R e le m := by
  have hqz := K.hqz
  have next := fun le m h => c7 (B := B) (le := le) (m := m) S F hz hsm T K h
  show Go _ _ _ (.Ssequence (.Ssequence (fst' (fst' (C 6))) (snd' (fst' (C 6)))) (C 7)) _ _ _ _ _ _
  refine go_seq (go_seq (test_ok S hz hsm K h fun le m h => ?_))
  show Go _ _ _ (.Sifthenelse (tmp 202 tint) (.Ssequence (skip1 (.Scall (some (idOf 198)) (.Evar (idOf 90) (tfun [tptr tRd, tulong, tulong, tptr tulong] tsl)) [aR, .Ebinop .Oadd (tmp 69 tulong) (ci 2 tint) tulong, tmp 12 tulong, .Eaddrof (.Evar (idOf 95) tulong) (tptr tulong)]))
    (.Sset (idOf 13) (tmp 198 tsl))) .Sskip) _ _ _ _ _ _
  by_cases hg : lead = true ∧ k = .word ∧ isGo s p q
  · have hr : rest s z p q k lead = goLine s (p + 2) z := ite_eq_left hg
    have := hg.2.2.1
    rw [hr] at next
    refine go_ifb (p := true) (aq_tr S h (by rs [decide_eq_true hg])) (fun _ => go_seq (go_s (line_call S hsm (by omega) hz h rfl rfl fun le m h => ?_))) nofun
    exact aq_set S h (v := .q (res (goLine s (p + 2) z)).1) rfl trivial (by lks) next
  · have hr : rest s z p q k lead = .sql := ite_eq_right hg
    rw [hr] at next
    exact go_ifb (p := false) (aq_tr S h (by rs [decide_eq_false hg])) nofun fun _ => go_skip (next _ _ (h.keep (by lks)))

theorem take1 (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (h4 : p ≤ q) (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs ((idOf 13, .q 0) :: (idOf 70, .l q) :: Lq z p start line lead) (Xg c g) le m)
    (hN : ∀ le m, Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs ((idOf 194, .i (gch s p q)) :: (idOf 13, .q 0) :: (idOf 70, .l q) :: Lq z p start line lead) (Xg c g) le m → N le m) :
    Go A ge f (fst' (fst' (C 4))) N B R e le m := by
  simp only [C, P, un1, sp.body.sql_split, fst', snd']
  by_cases h2 : p + 2 ≤ q
  · have h3 : 2 ≤ q - p := by omega
    rw [show gch s p q = ch s p from ite_eq_left h2] at hN
    exact go_s (go_ifb (p := true) (aq_tr S h (by rs [h3])) (fun _ => go_seq (go_s (aq_byte S h (n := p) (l' := (idOf 195, .i (ch s p)) :: (idOf 13, .q 0) :: (idOf 70, .l q) :: Lq z p start line lead) rfl rfl (by lks) fun le m h =>
      aq_set S h (v := .i (ch s p)) (by rs []) trivial (by lks) hN))) nofun)
  · have h3 : ¬ 2 ≤ q - p := by omega
    rw [show gch s p q = 0 from ite_eq_right h2] at hN
    refine go_s (go_ifb (p := false) (aq_tr S h ?_) nofun fun _ => go_s (aq_set S h (v := .i 0) (by rs []) trivial (by lks) hN))
    rs [h3]

theorem take2 (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (hp : p < 2 ^ 40) (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs ((idOf 96, .i (gch s p q)) :: (idOf 13, .q 0) :: (idOf 70, .l q) :: Lq z p start line lead) (Xg c g) le m)
    (hN : ∀ le m, Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs ((idOf 196, .i (och s p q)) :: (idOf 96, .i (gch s p q)) :: (idOf 13, .q 0) :: (idOf 70, .l q) :: Lq z p start line lead) (Xg c g) le m → N le m) :
    Go A ge f (fst' (fst' (C 5))) N B R e le m := by
  simp only [C, P, un1, sp.body.sql_split, fst', snd']
  unfold och at hN
  generalize gch s p q = G at *
  by_cases h2 : G = 0
  · rw [ite_eq_right (by simpa using h2)] at hN
    exact go_s (go_ifb (p := false) (aq_tr S h (by rs [h2])) nofun fun _ => go_s (aq_set S h (v := .i 0) (by rs []) trivial (by lks) hN))
  · rw [ite_eq_left h2] at hN
    exact go_s (go_ifb (p := true) (aq_tr S h (by rs [h2])) (fun _ => go_seq (go_s (aq_byte S h (n := p + 1) (l' := (idOf 197, .i (ch s (p + 1))) :: (idOf 96, .i G) :: (idOf 13, .q 0) :: (idOf 70, .l q) :: Lq z p start line lead) rfl (by rs []) (by lks) fun le m h =>
      aq_set S h (v := .i (ch s (p + 1))) (by rs []) trivial (by lks) hN))) nofun)

set_option maxHeartbeats 1000000 in
/-- `go = 0, count = 0`, and the first two bytes of the token. -/
theorem c2 (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (F : Fin A tb rb kb gb ob s1 s2 s R0 m₁ d₀ ge e R) (hz : z ≤ s.length) (hsm : s.length < 2 ^ 31) (T : Pos s z R0 p start line lead bs) {k : Kind} (K : Tk s z p q k)
    (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs ((idOf 70, .l q) :: Lq z p start line lead) (lk [((2, k0), .i (code k))]) le m) :
    Go A ge sp.fn.sql_split (C 2) (Jn A tb rb kb gb ob s1 s2 s z R0 m₁ d₀ p) B R e le m := by
  have hqz := K.hqz
  have hq := K.hq
  have hg := gch_in (s := s) (p := p) (q := q)
  show Go _ _ _ (.Ssequence (skip1 (.Sassign (.Evar (idOf 95) tulong) (ci 0 tint))) (C 3)) _ _ _ _ _ _
  refine go_seq (go_s (go_zero S h fun le m h => ?_))
  ctm 3 4
  refine go_seq (go_s (aq_set S h (v := .q 0) (l' := (idOf 13, .q 0) :: (idOf 70, .l q) :: Lq z p start line lead) (by rs []) trivial (by lks) fun le m h => ?_))
  ctm 4 5
  refine go_seq (go_seq (take1 S (by omega) h fun le m h =>
    aq_set S h (v := .i (gch s p q)) (l' := (idOf 96, .i (gch s p q)) :: (idOf 13, .q 0) :: (idOf 70, .l q) :: Lq z p start line lead) (by rs []) trivial (by lks) fun le m h => ?_))
  ctm 5 6
  refine go_seq (go_seq (take2 S (by omega) h fun le m h =>
    aq_set S h (v := .i (och s p q)) (l' := L6 s z p q start line lead) (by rs []) trivial (by lks) fun le m h => c6 S F hz hsm T K h))

/-- The body after its test. -/
theorem c0 (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (F : Fin A tb rb kb gb ob s1 s2 s R0 m₁ d₀ ge e R) (hz : z ≤ s.length) (hsm : s.length < 2 ^ 31) (T : Pos s z R0 p start line lead bs) (hpz : p < z)
    (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs (Lq z p start line lead) (lk []) le m) :
    Go A ge sp.fn.sql_split (C 0) (Jn A tb rb kb gb ob s1 s2 s z R0 m₁ d₀ p) B R e le m := by
  have hgt := token_gt (s := s) (p := p) (by omega)
  have hle := token_le (s := s) (p := p) (by omega)
  have K : Tk s z p (min (token s p).2 z) (token s p).1 := ⟨rfl, rfl, by omega, by omega⟩
  have next := fun le m h => c2 (B := B) (le := le) (m := m) S F hz hsm T K h
  show Go _ _ _ (.Ssequence (.Ssequence (skip1 (.Scall (some (idOf 193)) (.Evar (idOf 76) (tfun [tptr tRd, tulong, tptr tint] tulong)) [aR, tmp 69 tulong, .Eaddrof (.Evar (idOf 72) tint) (tptr tint)])) (.Sset (idOf 70) (tmp 193 tulong))) (C 1)) _ _ _ _ _ _
  refine go_seq (go_seq (go_s (tok_call S hsm (by omega) h rfl fun le m h => ?_)))
  generalize (token s p).1 = k at h K next
  generalize (token s p).2 = t at h K next hgt hle
  refine aq_set S h (v := .l t) (l' := (idOf 70, .l t) :: Lq z p start line lead) rfl trivial (by lks) fun le m h => ?_
  show Go _ _ _ (.Ssequence (skip1 (.Sifthenelse (.Ebinop .Ogt (tmp 70 tulong) (tmp 12 tulong) tint) (skip1 (.Sset (idOf 70) (tmp 12 tulong))) .Sskip)) (C 2)) _ _ _ _ _ _
  refine go_seq (go_s (go_ifb (p := decide (z < t)) (aq_tr S h (by rs [])) (fun hh => go_s ?_) fun hh => go_skip ?_))
  · have hh := of_decide_eq_true hh
    rw [Nat.min_eq_right (by omega)] at next
    exact aq_set S h (v := .l z) rfl trivial (by lks) next
  · have hh := of_decide_eq_false hh
    rw [Nat.min_eq_left (by omega)] at next
    exact next _ _ h

end Homeros.Reader.Sp
