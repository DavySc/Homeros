import HomerosProof.PSplit

/-! # `sql_split`: the loop -/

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

theorem aq_tr (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l x le m) {a : expr} {p : Bool} (hp : tr (typeof a) (ev (Es rb kb gb ob) (lk l) x a) = some p) : bool_val' ge e le m a p := by
  obtain ⟨_, _, _, t, hx⟩ := h.ms S.N; exact tr_ok (ev_ok (S.runs m).fits hx t _) hp

set_option maxHeartbeats 1000000 in
/-- After another token. -/
theorem sql_ok (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) {k : Kind} (hq : p < q) (com : Bool)
    (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs ((idOf 97, bi com) :: (idOf 70, .l q) :: Lq z p start line lead) (Xg (code k) 0) le m)
    (T : Pos s z R0 q start line (if (decide (code k ≠ 0) && !com) = true then false else lead) bs) :
    Go A ge sp.fn.sql_split Z (Jn A tb rb kb gb ob s1 s2 s z R0 m₁ d₀ p) B R e le m := by
  simp only [Z, el, C, P, un1, sp.body.sql_split, fst', snd']
  refine aq_cnd S h (l' := (idOf 212, bi (decide (code k ≠ 0) && !com)) :: (idOf 97, bi com) :: (idOf 70, .l q) :: Lq z p start line lead) (x' := Xg (code k) 0) (p := decide (code k ≠ 0) && !com) ?_ ?_ (fun hc le m h => go_s ?_) fun hc le m h => go_skip ?_
  · ts []
  · rs []
  · rw [ite_eq_left hc] at T
    refine aq_to S h (l' := [(idOf 70, .l q), (idOf 92, .l start), (idOf 93, .l line), (idOf 94, .i 0), (idOf 12, .l z), (idOf 91, .r 9)]) (x' := Xg (code k) 0) ?_ fun le m h => ⟨q, start, line, false, bs, hq, T, h.x0 S.N⟩
    ts []
  · rw [ite_eq_right (by simpa using hc)] at T
    exact ⟨q, start, line, lead, bs, hq, T, (h.keep (by rs [])).x0 S.N⟩

theorem upto_true (s : List UInt8) (z i : Nat) (h : i ≤ z) : upto (fun _ => true) s z i = z := by
  fun_induction upto (fun _ => true) s z i with
  | case1 i hi _ ih => exact ih (by omega)
  | case2 i hi hn => exact absurd rfl hn
  | case3 i hi => omega

/-- `i = a;`, for long lists. -/
theorem k_set {F : Fns} {E : Env} {I : Xs → mem → Prop} (H : Runs A ge e F E I) (k : K E I l x le m) {i : ident} {a : expr} {v : V} (hv : ev E (lk l) x a = v) (hk : v.known) (hl : ∀ p ∈ l', lk ((i, v) :: l) p.1 = p.2)
    (hN : ∀ le, K E I l' x le m → N le m) : Go A ge f (.Sset i a) N B R e le m := by
  have h := ev_ok H.fits (H.rx k.i) k.t a
  rw [hv] at h
  obtain ⟨h1, h2⟩ := h.known hk
  exact go_set h1 (hN _ ⟨Rt.keep (k.t.put (.inr ⟨rfl, h2⟩)) hl, k.i⟩)

macro "lks" : tactic => `(tactic| ((repeat refine List.forall_mem_cons.2 ⟨rfl, ?_⟩); exact nofun))

abbrev Ll (z p q start ln : Nat) (ld com : Bool) (cnt : Int) (i : Nat) : List (ident × V) :=
  [(idOf 63, .l i), (idOf 13, .q cnt), (idOf 97, bi com), (idOf 70, .l q), (idOf 69, .l p), (idOf 92, .l start), (idOf 93, .l ln), (idOf 94, bi ld), (idOf 12, .l z), (idOf 91, .r 9)]

set_option maxHeartbeats 1000000 in
/-- One byte of the token. -/
theorem nl_ok (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) {j ln : Nat} {ld : Bool} {cnt : Int} (hln : ln < 2 ^ 40) (k : K (Es rb kb gb ob) (Js A tb rb kb gb ob s m₀) (Ll z p q start ln ld com cnt j) (Xg c g) le m)
    (hN : ∀ le m, K (Es rb kb gb ob) (Js A tb rb kb gb ob s m₀) (Ll z p q start (ln + if ch s j = 10 then 1 else 0) (ld || decide (ch s j = 10)) com cnt j) (Xg c g) le m → N le m) :
    Go A ge f (match fst' (C 9) with | .Ssequence _ (.Sloop (.Ssequence _ b) _) => b | t => t) N B R e le m := by
  simp only [C, P, un1, sp.body.sql_split, fst', snd']
  refine go_cnd (S.runs m₀) k (l' := (idOf 206, .i (ch s j)) :: Ll z p q start ln ld com cnt j) (x' := Xg c g) (p := decide (ch s j = 10)) ?_ ?_ (fun hc le m k => ?_) fun hc le m k => go_skip (hN _ _ ?_)
  · ts []
  · rs []
  · have hc := of_decide_eq_true hc
    rw [ite_eq_left hc, decide_eq_true hc, Bool.or_true] at hN
    refine go_seq (go_s (k_set (S.runs m₀) k (v := .l (ln + 1)) (l' := Ll z p q start (ln + 1) ld com cnt j) ?_ trivial (by lks) fun le k =>
      k_set (S.runs m₀) k (v := .i 1) (l' := Ll z p q start (ln + 1) true com cnt j) ?_ trivial (by lks) fun le k => hN le m k))
    · rs []
    · rs []
  · have hc := of_decide_eq_false hc
    rw [ite_eq_right hc, decide_eq_false hc, Bool.or_false]; exact ⟨k.t.keep (by lks), k.i⟩

theorem or_lines {ld : Bool} {a : Nat} {P : Prop} [Decidable P] : (ld || decide (0 < a + if P then 1 else 0)) = ((ld || decide (0 < a)) || decide P) := by
  by_cases h : P <;> simp [h]

set_option maxHeartbeats 1000000 in
/-- The newlines of the token are counted. -/
theorem count_ok (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (hz : z ≤ s.length) (hsm : s.length < 2 ^ 31) (hq : p ≤ q) (hqz : q ≤ z) (hl : line ≤ p + 1) {cnt : Int}
    (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs ((idOf 13, .q cnt) :: (idOf 97, bi com) :: (idOf 70, .l q) :: Lq z p start line lead) (Xg c g) le m)
    (hN : ∀ le m, Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs (Ll z p q start (line + lines s p q) (lead || decide (0 < lines s p q)) com cnt q) (Xg c g) le m → N le m) :
    Go A ge f (fst' (C 9)) N B R e le m := by
  simp only [C, P, un1, sp.body.sql_split, fst', snd']
  refine go_seq (aq_to S h (l' := Ll z p q start line lead com cnt p) (x' := Xg c g) ?_ fun le m h => ?_)
  · ts []
  have h0 : lines s p p = 0 := by rw [lines.eq_def]; simp
  have h1 : line = line + lines s p p := by rw [h0]; rfl
  have h2 : lead = (lead || decide (0 < lines s p p)) := by rw [h0]; simp
  rw [h1, h2] at h
  clear h0 h1 h2
  obtain ⟨m₀, d, cap, h, k⟩ := h
  refine go_scan' (S.runs m₀) (P := fun _ => true) (s := s) (z := q) (i := p) hq (L := fun j => Ll z p q start (line + lines s p j) (lead || decide (0 < lines s p j)) com cnt j) (M := fun j => Ll z p q start (line + lines s p j) (lead || decide (0 < lines s p j)) com cnt j)
    (O := fun j => Ll z p q start (line + lines s p (j + 1)) (lead || decide (0 < lines s p (j + 1))) com cnt j) k (fun j h1 h2 => ⟨?_, ?_⟩)
    (fun j h1 h2 le m N B R k hN => ?_) (fun j h1 h2 le m N B R k hN => ?_) fun le m k => ?_
  · ts []
  · rs [Bool.and_true]
  · have hln := lines_le s p j h1
    refine nl_ok S (by omega) k fun le m k => hN le m ?_
    have hs := lines_snoc (s := s) h1
    show K _ _ (Ll z p q start (line + lines s p (j + 1)) (lead || decide (0 < lines s p (j + 1))) com cnt j) _ _ _
    rw [hs, or_lines, ← Nat.add_assoc]; exact k
  · refine go_to (S.runs m₀) k ?_ hN
    ts []
  · rw [upto_true s q p hq] at k
    exact hN _ _ ⟨m₀, d, cap, h, k⟩

set_option maxHeartbeats 1000000 in
/-- From the count of the newlines on. -/
theorem c9 (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (F : Fin A tb rb kb gb ob s1 s2 s R0 m₁ d₀ ge e R) (hz : z ≤ s.length) (hsm : s.length < 2 ^ 31) (T : Pos s z R0 p start line lead bs) {k : Kind} (hq : p < q) (hqz : q ≤ z)
    (hk : k = (token s p).1) (hqe : q = min (token s p).2 z) {r : Split.Go} (hr : r = if lead ∧ k = .word ∧ isGo s p q then goLine s (p + 2) z else .sql) (hnr : r ≠ .refused)
    (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs ((idOf 13, .q (res r).1) :: (idOf 97, bi (decide (code k = 8) && decide (ch s p = 47))) :: (idOf 70, .l q) :: Lq z p start line lead) (Xg (code k) (res r).2) le m) :
    Go A ge sp.fn.sql_split (C 9) (Jn A tb rb kb gb ob s1 s2 s z R0 m₁ d₀ p) B R e le m := by
  have hlp := T.lp
  have hps := T.ps
  have hnb := T.nb
  have eq := T.eq
  rw [split.eq_def, ite_eq_left (by omega)] at eq
  simp only [← hk, ← hqe, ← hr] at eq
  show Go _ _ _ (.Ssequence (fst' (C 9)) (skip1 (.Sifthenelse (.Evar (idOf 95) tulong) (D 0) Z))) _ _ _ _ _ _
  have hpz := T.pz
  refine go_seq (count_ok S hz hsm (by omega) hqz hlp h fun le m h => go_s ?_)
  cases r with
  | refused => exact absurd rfl hnr
  | sql =>
    have hn := lines_le s p q (by omega)
    rw [dite_eq_left hq] at eq
    refine go_ifb (p := false) (aq_tr S h (by rs [res])) nofun fun _ => sql_ok (line := line + lines s p q) (start := start) (lead := lead || decide (0 < lines s p q)) S hq (decide (code k = 8) && decide (ch s p = 47)) (h.keep (by rs [])) ⟨by omega, hqz, by have := T.l1; omega, by omega, by omega, ?_⟩
    rw [eq]
    have : (decide ((k = .space ∨ k = .comment ∧ ch s p = 47) ∧ (lead = true ∨ 0 < lines s p q))) = if (decide (code k ≠ 0) && !(decide (code k = 8) && decide (ch s p = 47))) = true then false else lead || decide (0 < lines s p q) := by
      cases k <;> simp [code] <;> (try cases lead) <;> (try (by_cases h47 : ch s p = 47 <;> simp [h47])) <;> simp
    rw [this]
  | cut n g =>
    have hw : lead = true ∧ k = .word ∧ isGo s p q ∧ goLine s (p + 2) z = .cut n g := by
      by_cases hc : lead = true ∧ k = .word ∧ isGo s p q
      · rw [ite_eq_left hc] at hr; exact ⟨hc.1, hc.2.1, hc.2.2, hr.symm⟩
      · rw [ite_eq_right hc] at hr; cases hr
    obtain ⟨-, hw, hg, hcut⟩ := hw
    have hp2 := hg.1
    have hb := goLine_cut (by omega) hcut
    have h0 : lines s p q = 0 := by rw [hqe]; exact word_lines (hk ▸ hw)
    dsimp only at eq
    rw [dite_eq_left (show p < g ∧ g ≤ z from ⟨by omega, hb.2⟩)] at eq
    rw [h0, Nat.add_zero, show (lead || decide (0 < 0)) = lead by simp] at h
    have hg0 : g ≠ 0 := by omega
    refine go_ifb (p := true) (aq_tr S h (by rs [res, hg0])) (fun _ => cut_ok (line := line) (lead := lead) S F hz hsm (by omega) hps hlp hnb (by omega) hb.2 (cut_num hcut) (h.keep (by rs [res])) ?_) nofun
    rw [eq, List.append_assoc]

end Homeros.Reader.Sp
