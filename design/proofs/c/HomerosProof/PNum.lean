import HomerosProof.PLex

namespace Homeros.Reader.Sp

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open Homeros.Split
open Homeros.Reader.Sv (nullP ld8)
open Homeros.Reader.Sq (ev_neg)

variable {xi : ExternalCalls} {ge : genv} {A : Sq.Out xi}



variable {A : Sq.Out xi} {tb rb : block} {s : List UInt8} {e : env} {le : temp_env} {m m' : mem}

/-! ## `number` -/

/-- Nothing but the text is looked at. -/
def Er (rb : block) : Env := { at_ := fun _ => (rb, 0), sk := fun _ => k0, fo := fun _ _ => none, var := fun _ => none, sid := k0, sb := k0, sl := [] }
theorem runsR {L : List ident} {m₀ : mem} (hL : ∀ f ∈ L, Has xi ge A tb rb s k0 [] f) : Runs A ge empty_env (lexF s [] L) (Er rb) (J A tb rb s (Er rb) (Span rb 8 4112) m₀) :=
  lexRuns (E := Er rb) ⟨fun _ => by show 0 < 2 ^ 32; decide, fun _ _ h => (nomatch h), fun _ _ _ _ h => (nomatch h), fun _ _ _ h => (nomatch h), fun h => (nomatch h), by show 0 < 1000; decide⟩
    rfl (fun _ _ => id) (fun _ _ => PTree.gempty _ _) hL fun _ h => (nomatch h)

theorem endP {P : Int → Bool} (h : P (-1) = false) (j : Nat) : P (ch s j) = (decide (j < s.length) && P (ch s j)) := by
  by_cases hj : j < s.length
  · simp [hj]
  · rw [ch_ge (by omega), h]; simp
macro "rl" "[" hs:Lean.Parser.Tactic.simpLemma,* "]" : tactic => `(tactic| rn [lexF, cByte, cIs, cNumber, cChr, Option.some.injEq, Option.isSome_some, Int.reduceToNat, Nat.add_sub_cancel, List.cons.injEq, type.Tpointer.injEq, type.Tstruct.injEq, $hs,*])

set_option maxRecDepth 100000 in
theorem number_ok (hB : Has xi ge A tb rb s k0 [] (idOf 64)) (hD : Has xi ge A tb rb s k0 [] (idOf 67)) (p : Nat) : Satisfies xi ge (.Internal sp.fn.number) (numberSpec A tb rb s p) := by
  have H := fun m₀ => runsR (L := [idOf 64, idOf 67]) (m₀ := m₀) (by simp only [List.forall_mem_cons]; exact ⟨hB, hD, nofun⟩)
  refine func (le := PTree.set (idOf 69) (.Vlong (lr p)) (PTree.set (idOf 62) (.Vptr rb (ofs 0)) (create_undef_temps sp.fn.number.fn_temps))) rfl (by decide) (by decide) rfl ?_
  rintro m ⟨⟨a, n, w⟩, hp⟩
  have hsm := w.small
  have k : K (Er rb) (J A tb rb s (Er rb) (Span rb 8 4112) m) [(idOf 62, .r 0), (idOf 69, .l p)] (lk []) (PTree.set (idOf 69) (.Vlong (lr p)) (PTree.set (idOf 62) (.Vptr rb (ofs 0)) (create_undef_temps sp.fn.number.fn_temps))) m := by
    refine ⟨fun i => ?_, ⟨⟨fun _ _ _ h => (nomatch h), Held.nil _ _ _⟩, .refl w.conn, ⟨a, n, w⟩, fun _ _ _ h => (nomatch h), fun h => (nomatch h)⟩⟩
    show Is _ (if i = idOf 62 then _ else if i = idOf 69 then _ else _) _
    split
    · subst_vars; rw [temps_gso _ _ (by decide), temps_gss]; exact .inr ⟨rfl, show (0 : Nat) < 2 ^ 32 by decide⟩
    · split
      · subst_vars; rw [temps_gss]; exact is_l rfl (by omega)
      · exact .u
  generalize PTree.set (idOf 69) _ _ = le at k
  rw [sp.fn.number.fn_body_eq]
  rw [sp.body.number]
  refine go_seq (go_scanw (H m) (s := s) (z := s.length) hp (P := isDigit) (L := fun j => [(idOf 62, .r 0), (idOf 69, .l j)]) (M := fun j => [(idOf 62, .r 0), (idOf 69, .l j), (idOf 193, bi (isDigit (ch s j)))]) k (fun j h1 h2 => ⟨?_, ?_⟩) (fun j h1 h2 => ?_) fun le m1 k => ?_)
  · constructor <;> rl []
  · rl []; rw [← endP rfl]
  · constructor <;> rl []
  generalize hp1 : upto isDigit s s.length p = p1 at k
  have hp1' : p1 ≤ s.length := hp1 ▸ upto_le hp
  have hL : ∀ {j}, 0 ≤ ch s j → j < s.length := ch_lt
  -- the exponent
  have rest : ∀ p2, p2 ≤ s.length → number s p = (if ch s p2 = 101 ∨ ch s p2 = 69 then let e := if ch s (p2 + 1) = 43 ∨ ch s (p2 + 1) = 45 then p2 + 2 else p2 + 1; if isDigit (ch s e) then past isDigit s e else p2 else p2) →
      ∀ le m', K (Er rb) (J A tb rb s (Er rb) (Span rb 8 4112) m) [(idOf 62, .r 0), (idOf 69, .l p2)] (lk []) le m' →
      Go A ge sp.fn.number (snd' (snd' sp.body.number)) (fun _ _ => False) (fun _ _ => False) (fun v m' => v = .Vlong (lr (number s p)) ∧ Sa A tb rb s m m') empty_env le m' := by
    intro p2 h2 hnum le m' k
    have ret : ∀ le m', K (Er rb) (J A tb rb s (Er rb) (Span rb 8 4112) m) [(idOf 62, .r 0), (idOf 69, .l (number s p))] (lk []) le m' → Go A ge sp.fn.number (snd' (snd' (snd' sp.body.number))) (fun _ _ => False) (fun _ _ => False) (fun v m' => v = .Vlong (lr (number s p)) ∧ Sa A tb rb s m m') empty_env le m' := fun le m' k =>
      go_s (go_rv (H m) k (v := .l (number s p)) (by rl []; rfl) trivial ⟨rfl, k.i.step, k.i.win⟩)
    generalize hN : number s p = q at hnum ret
    refine go_seq (go_cnd (H m) k (l' := [(idOf 62, .r 0), (idOf 69, .l p2), (idOf 209, bi (decide (ch s p2 = 101) || decide (ch s p2 = 69)))]) (x' := lk []) (p := decide (ch s p2 = 101) || decide (ch s p2 = 69)) ?_ ?_ (fun hc le m' k => ?_) fun hc le m' k => go_skip ?_)
    · constructor <;> rl []
    · rl []
    · simp only [Bool.or_eq_true, decide_eq_true_eq] at hc
      have h1 := hL (j := p2) (by omega)
      rw [ite_eq_left hc] at hnum
      generalize he : (if ch s (p2 + 1) = 43 ∨ ch s (p2 + 1) = 45 then p2 + 2 else p2 + 1) = e at hnum
      refine go_seq (go_to (H m) k (l' := [(idOf 62, .r 0), (idOf 69, .l p2), (idOf 70, .l (p2 + 1))]) (x' := lk []) ?_ fun le m' k => go_seq (go_to (H m) k (l' := [(idOf 62, .r 0), (idOf 69, .l p2), (idOf 70, .l e)]) (x' := lk []) ?_ fun le m' k =>
        go_cnd (H m) k (l' := [(idOf 62, .r 0), (idOf 69, .l p2), (idOf 70, .l e), (idOf 206, bi (isDigit (ch s e)))]) (x' := lk []) (p := isDigit (ch s e)) ?_ ?_ (fun hc le m' k => ?_) fun hc le m' k => go_skip ?_))
      · constructor <;> rl []
      · constructor <;> rl []
        rw [← he]; simp
      · have : e < 2 ^ 32 := by rw [← he]; split <;> omega
        constructor <;> rl []
      · rl []
      · have hl := hL (j := e) (by simp [isDigit] at hc; omega)
        refine go_seq (go_to (H m) k (l' := [(idOf 62, .r 0), (idOf 69, .l e)]) (x' := lk []) ?_ fun le m' k => go_scan (H m) (s := s) (z := s.length) (i := e) (Nat.le_of_lt hl) (P := isDigit) (L := fun j => [(idOf 62, .r 0), (idOf 69, .l j)]) (M := fun j => [(idOf 62, .r 0), (idOf 69, .l j), (idOf 204, bi (isDigit (ch s j)))]) k (fun j h1 h2 => ⟨?_, ?_⟩) (fun j h1 h2 => ?_) fun le m1 k => ?_)
        · constructor <;> rl []
        · constructor <;> rl []
        · rl []; rw [← endP rfl]
        · constructor <;> rl []
        · exact ret _ _ ⟨k.t.keep (by rw [hnum]; rl [hc]), k.i⟩
      · exact ret _ _ ⟨k.t.keep (by rw [hnum]; rl [hc]), k.i⟩
    · exact ret _ _ ⟨k.t.keep (by rw [hnum, ite_eq_right (by simpa using hc)]; rl []), k.i⟩
  have hn : ∀ p2, (if ch s p1 = 46 ∧ ch s (p1 + 1) ≠ 46 then past isDigit s (p1 + 1) else p1) = p2 → number s p = (if ch s p2 = 101 ∨ ch s p2 = 69 then let e := if ch s (p2 + 1) = 43 ∨ ch s (p2 + 1) = 45 then p2 + 2 else p2 + 1; if isDigit (ch s e) then past isDigit s e else p2 else p2) := by
    rintro _ rfl; subst hp1; rfl
  -- the dot and its digits
  refine go_seq (go_cnd (H m) k (l' := [(idOf 62, .r 0), (idOf 69, .l p1), (idOf 198, bi (decide (ch s p1 = 46) && decide (ch s (p1 + 1) ≠ 46)))]) (x' := lk []) (p := decide (ch s p1 = 46) && decide (ch s (p1 + 1) ≠ 46)) ?_ ?_ (fun hc le m' k => ?_) fun hc le m' k => go_skip ?_)
  · constructor <;> rl []
  · rl []
  · simp only [Bool.and_eq_true, decide_eq_true_eq] at hc
    have h1 := hL (by rw [hc.1]; decide)
    refine go_scan (H m) (s := s) (z := s.length) (i := p1 + 1) h1 (P := isDigit) (L := fun j => [(idOf 62, .r 0), (idOf 69, .l (j - 1))]) (M := fun j => [(idOf 62, .r 0), (idOf 69, .l j), (idOf 196, bi (isDigit (ch s j)))]) ⟨k.t.keep ?_, k.i⟩ (fun j h1 h2 => ⟨?_, ?_⟩) (fun j h1 h2 => ?_) fun le m1 k => ?_
    · rl []
    · have : j - 1 + 1 = j := by omega
      constructor <;> rl [this]
    · rl []; rw [← endP rfl]
    · constructor <;> rl []
    · exact rest _ (upto_le h1) (hn _ (ite_eq_left hc)) _ _ ⟨k.t.keep (by rl []), k.i⟩
  · exact rest _ hp1' (hn _ (ite_eq_right (by simpa using hc))) _ _ ⟨k.t.keep (by rl []), k.i⟩

end Homeros.Reader.Sp
