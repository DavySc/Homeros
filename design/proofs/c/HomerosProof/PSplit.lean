import HomerosProof.PAdd
import HomerosProof.PCase3

/-! # `sql_split` -/

namespace Homeros.Split

theorem lines_none {s : List UInt8} {i e : Nat} (h : ∀ j, i ≤ j → j < e → ch s j ≠ 10) : lines s i e = 0 := by
  fun_induction lines s i e with
  | case1 i hi ih => simp [h i (Nat.le_refl _) hi, ih fun j h1 h2 => h j (by omega) h2]
  | case2 => rfl

theorem lines_le (s : List UInt8) (i e : Nat) (h : i ≤ e) : lines s i e ≤ e - i := by
  fun_induction lines s i e with
  | case1 i hi ih => have := ih hi; split <;> omega
  | case2 => omega

theorem lines_snoc {s : List UInt8} {i j : Nat} (h : i ≤ j) : lines s i (j + 1) = lines s i j + if ch s j = 10 then 1 else 0 := by
  generalize hn : j - i = n
  induction n generalizing i with
  | zero => obtain rfl : i = j := by omega
            rw [lines.eq_def s i (i + 1), lines.eq_def s (i + 1), lines.eq_def s i i]; simp
  | succ n ih =>
    have h1 := ih (i := i + 1) (by omega) (by omega)
    have h2 : i < j := by omega
    have h3 : i < j + 1 := by omega
    rw [lines.eq_def s i (j + 1), lines.eq_def s i j]; simp only [h2, h3, ite_true, h1]; omega

theorem word_lines {s : List UInt8} {p z : Nat} (h : (token s p).1 = .word) : lines s p (min (token s p).2 z) = 0 := by
  refine lines_none fun j h1 h2 => ?_
  have h2 : j < (token s p).2 := by omega
  revert h h2
  simp only [token]
  repeat' split
  all_goals first | (intro h; cases h; done) | skip
  rename_i hi
  intro _ h2 h10
  have h3 : isId (ch s j) = true := by
    rcases Nat.eq_or_lt_of_le h1 with rfl | h1
    · exact hi
    · exact upto_all (P := isId) j h1 h2
  rw [h10] at h3; exact absurd h3 (by decide)

end Homeros.Split

namespace Homeros.Reader.Sp

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open Homeros.Split
open Homeros.Reader.Sv (nullP ld8)
open Homeros.Reader.Sq (ev_neg ev_ci Dat vp cp notP)

theorem cut_num {s : List UInt8} {p z n e : Nat} (h : goLine s p z = .cut n e) : n < 2 ^ 63 := by
  simp only [goLine] at h
  generalize upto isBlank s z p = p1 at h
  have hd : ∀ c ∈ (s.drop p1).take (min 24 (upto isDigit s z p1 - p1)), isDigit c.toNat := fun c hc => by
    obtain ⟨i, hi, e⟩ := List.mem_iff_getElem.1 hc
    rw [List.length_take, List.length_drop] at hi
    have h := upto_all (P := isDigit) (s := s) (z := z) (i := p1) (p1 + i) (by omega) (by omega)
    have hi' : p1 + i < s.length := by omega
    rw [show ch s (p1 + i) = (s[p1 + i].toNat : Int) from by unfold ch; rw [dite_eq_left hi']] at h
    rw [List.getElem_take, List.getElem_drop] at e
    rw [← e]; exact h
  have hn := num_lt _ hd
  revert h
  repeat' split
  all_goals first | (intro h; cases h; done) | (intro h; cases h; first | omega | exact hn)

variable {xi : ExternalCalls} {ge : genv} {A : Sq.Out xi} {tb rb kb gb ob s1 s2 : block} {s : List UInt8} {e : env} {le : temp_env} {m m' m₀ m₁ : mem} {d d₀ : Dat} {cap : Nat} {bs : List Batch}

/-- What may be written all the while. -/
abbrev Ws (rb kb gb ob : block) (b : block) (i : Z) : Prop := Span ob 0 24 b i ∨ b = rb ∨ b = kb ∨ b = gb

/-- Which blocks are which. -/
structure Ap (rb kb gb ob s1 s2 : block) : Prop where
  kr : kb ≠ rb
  gr : gb ≠ rb
  kg : kb ≠ gb
  ro : ob ≠ rb
  ko : ob ≠ kb
  go : ob ≠ gb
  s1r : s1 ≠ rb
  s1k : s1 ≠ kb
  s1g : s1 ≠ gb
  s1o : s1 ≠ ob
  s2r : s2 ≠ rb
  s2k : s2 ≠ kb
  s2g : s2 ≠ gb
  s2o : s2 ≠ ob

/-- Memory while `sql_split` runs; `m₁` is when its body began, with the batches in `d₀`. -/
structure Ms (A : Sq.Out xi) (tb rb kb gb ob s1 s2 : block) (s : List UInt8) (m₁ : mem) (d₀ : Dat) (d : Dat) (cap : Nat) (bs : List Batch) (m : mem) : Prop where
  win : ∃ a n, Win A tb rb s m a n
  bat : Bat A tb m ob d cap bs
  mv : Sq.Moved m₁ d₀ d
  step : Sq.Step A tb d₀.gone (Ws rb kb gb ob) m₁ m
  kM : Sq.Mine A tb m kb
  gM : Sq.Mine A tb m gb
  kR : Room m kb 0 4
  gR : Room m gb 0 8
  l1 : Lit A tb s1 (ops ++ [0]) m
  l2 : Lit A tb s2 (bads ++ [0]) m
  nr : ¬ d.gone rb
  nk : ¬ d.gone kb
  ng : ¬ d.gone gb
  n1 : ¬ d.gone s1
  n2 : ¬ d.gone s2

theorem Ms.to (N : Ap rb kb gb ob s1 s2) (h : Ms A tb rb kb gb ob s1 s2 s m₁ d₀ d cap bs m) {F : block → Prop} {W : block → Z → Prop} (t : Sq.Step A tb F W m m') (hF : ∀ b, F b → d.gone b) (hW : ∀ b i, W b i → Ws rb kb gb ob b i)
    {d' : Dat} {cap' : Nat} {bs' : List Batch} (mv : Sq.Moved m d d') (hb : Bat A tb m' ob d' cap' bs') (hw : ∃ a n, Win A tb rb s m' a n) : Ms A tb rb kb gb ob s1 s2 s m₁ d₀ d' cap' bs' m' where
  win := hw
  bat := hb
  mv := h.mv.trans mv fun _ => h.step.valid
  step := h.step.trans t (fun b hv g => h.mv.gone hv (hF b g)) fun b i _ => hW b i
  kM := h.kM.step t
  gM := h.gM.step t
  kR := h.kM.room t h.kR fun g => h.nk (hF _ g)
  gR := h.gM.room t h.gR fun g => h.ng (hF _ g)
  l1 := ⟨h.l1.mine.held t h.l1.held (fun g => h.n1 (hF _ g)) fun i _ w => (hW _ _ w).elim (fun w => N.s1o w.1) fun w => w.elim N.s1r fun w => w.elim N.s1k N.s1g, h.l1.mine.step t⟩
  l2 := ⟨h.l2.mine.held t h.l2.held (fun g => h.n2 (hF _ g)) fun i _ w => (hW _ _ w).elim (fun w => N.s2o w.1) fun w => w.elim N.s2r fun w => w.elim N.s2k N.s2g, h.l2.mine.step t⟩
  nr g := by obtain ⟨_, _, w⟩ := h.win; exact h.nr (mv.gone w.mine.valid g)
  nk g := h.nk (mv.gone h.kM.valid g)
  ng g := h.ng (mv.gone h.gM.valid g)
  n1 g := h.n1 (mv.gone h.l1.mine.valid g)
  n2 g := h.n2 (mv.gone h.l2.mine.valid g)

theorem Ms.in (N : Ap rb kb gb ob s1 s2) (h : Ms A tb rb kb gb ob s1 s2 s m₁ d₀ d cap bs m) {W : block → Z → Prop} (t : Sq.Step A tb (fun _ => False) W m m') (hW : ∀ b i, W b i → b = rb ∨ b = kb ∨ b = gb) (hw : ∃ a n, Win A tb rb s m' a n) :
    Ms A tb rb kb gb ob s1 s2 s m₁ d₀ d cap bs m' :=
  h.to N t (fun _ => False.elim) (fun b i w => .inr (hW b i w)) (.refl d) (h.bat.step t id (fun _ _ => id) (fun _ _ w => (hW _ _ w).elim N.ro fun w => w.elim N.ko N.go)
    fun _ _ g w => (hW _ _ w).elim (fun e => h.nr (e ▸ g)) fun w => w.elim (fun e => h.nk (e ▸ g)) fun e => h.ng (e ▸ g)) hw

/-! ## The function as the engine sees it -/

abbrev Es (rb kb gb ob : block) : Env where
  at_ k := if k = 0 then (rb, 0) else if k = 2 then (kb, 0) else if k = 3 then (gb, 0) else (ob, 0)
  sk _ := k0
  fo k j := if (k = 2 ∨ k = 3) ∧ j = k0 then some 0 else none
  var i := if i = idOf 62 then some (0, 2) else if i = idOf 72 then some (2, 0) else if i = idOf 95 then some (3, 1) else none
  sid := k0
  sb := k0
  sl := []

abbrev Js (A : Sq.Out xi) (tb rb kb gb ob : block) (s : List UInt8) := J A tb rb s (Es rb kb gb ob) (Span rb 8 4112)
/-- `k` and `go`. -/
abbrev Xg (c : Int) (g : Nat) : Xs := lk [((2, k0), .i c), ((3, k0), .l g)]

/-- The variables in memory are this function's. -/
structure Ev (rb kb gb : block) (e : env) : Prop where
  r : PTree.get (idOf 62) e = some (rb, tRd)
  k : PTree.get (idOf 72) e = some (kb, tint)
  g : PTree.get (idOf 95) e = some (gb, tulong)
  n : ∀ i, i ∈ [idOf 64, idOf 82, idOf 76, idOf 90, idOf 85] → PTree.get i e = none

theorem Ms.js (h : Ms A tb rb kb gb ob s1 s2 s m₁ d₀ d cap bs m) (N : Ap rb kb gb ob s1 s2) {x : Xs} (hx : Rx (Es rb kb gb ob) x m) : Js A tb rb kb gb ob s m x m := by
  obtain ⟨a, n, w⟩ := h.win
  refine ⟨hx, .refl w.conn, ⟨a, n, w⟩, fun k j o ho => ?_, fun h => (nomatch h)⟩
  simp only at ho ⊢
  split at ho <;> cases ho
  rename_i hk
  rcases hk.1 with rfl | rfl
  · exact ⟨h.kM, fun h => (N.kr h).elim⟩
  · exact ⟨h.gM, fun h => (N.gr h).elim⟩

theorem rxg {c : Int} {g : Nat} (h1 : Mem.load .Mint32 m kb (zOfInt (0 : Nat)) = some (.Vint (ir c))) (hc : InInt c) (h2 : Mem.load .Mint64 m gb (zOfInt (0 : Nat)) = some (.Vlong (lr g))) (hg : g < 2 ^ 64) : Rx (Es rb kb gb ob) (Xg c g) m := by
  refine ⟨fun k j o ho => ?_, Held.nil _ _ _⟩
  simp only at ho
  split at ho <;> cases ho
  rename_i hk
  obtain ⟨hk | hk, rfl⟩ := hk <;> subst hk
  · exact ⟨h1, hc⟩
  · exact ⟨h2, hg⟩

theorem runsS (V : Ev rb kb gb e) (hB : Has xi ge A tb rb s k0 [] (idOf 64)) (hK : Has xi ge A tb rb s k0 [] (idOf 82)) (m₀ : mem) :
    Runs A ge e (lexF s [] [idOf 64, idOf 82]) (Es rb kb gb ob) (Js A tb rb kb gb ob s m₀) :=
  lexRuns (E := Es rb kb gb ob)
    { at_ := fun k => by show (if k = 0 then (rb, 0) else if k = 2 then (kb, 0) else if k = 3 then (gb, 0) else (ob, 0)).2 < 2 ^ 32; (repeat' split) <;> exact (by decide : (0 : Nat) < 2 ^ 32)
      fo0 := fun k o h => by dsimp only at h; split at h <;> cases h; rfl
      fld := fun k j o hj h => by dsimp only at h; split at h <;> cases h; rename_i h; exact (hj h.2).elim
      var := fun i k n h => by
        dsimp only at h; repeat' split at h
        all_goals cases h
        · subst_vars; exact ⟨rfl, V.r⟩
        · subst_vars; exact ⟨rfl, V.k⟩
        · subst_vars; exact ⟨rfl, V.g⟩
      sid := fun h => nomatch h
      sl := by show 0 < 1000; decide }
    rfl (fun _ _ => id) (by simp only [List.forall_mem_cons]; exact ⟨V.n _ (by decide), V.n _ (by decide), nofun⟩) (by simp only [List.forall_mem_cons]; exact ⟨hB, hK, nofun⟩)
    fun hk h => by rcases hk with rfl | rfl <;> simp at h

/-! ## Engine and hand in turn -/

/-- The batches so far are `bs`, and this is known of the temporaries and of `k` and `go`. -/
def Aq (A : Sq.Out xi) (tb rb kb gb ob s1 s2 : block) (s : List UInt8) (m₁ : mem) (d₀ : Dat) (bs : List Batch) (l : List (ident × V)) (x : Xs) (le : temp_env) (m : mem) : Prop :=
  ∃ m₀ d cap, Ms A tb rb kb gb ob s1 s2 s m₁ d₀ d cap bs m₀ ∧ K (Es rb kb gb ob) (Js A tb rb kb gb ob s m₀) l x le m

/-- What the function rests on. -/
structure Sur (xi : ExternalCalls) (ge : genv) (A : Sq.Out xi) (tb rb kb gb ob s1 s2 : block) (s : List UInt8) (e : env) : Prop where
  N : Ap rb kb gb ob s1 s2
  V : Ev rb kb gb e
  runs : ∀ m₀, Runs A ge e (lexF s [] [idOf 64, idOf 82]) (Es rb kb gb ob) (Js A tb rb kb gb ob s m₀)
  tok : ∀ p, Calls xi ge (idOf 76) [tptr tRd, tulong, tptr tint] tulong (tokenSpec A tb rb kb s1 s p)
  line : ∀ p z, Calls xi ge (idOf 90) [tptr tRd, tulong, tulong, tptr tulong] tsl (lineSpec A tb rb gb s2 s p z)
  add : ∀ d cap bs a z n, Calls xi ge (idOf 85) [tptr tBs, tptr tRd, tulong, tulong, tsl] tint (addSpec A tb rb ob s d cap bs a z n)

variable {l l' : List (ident × V)} {x x' : Xs} {t t1 t2 c : statement} {b : expr} {f : function} {N B : temp_env → mem → Prop} {R : val → mem → Prop}

theorem Aq.ms (S : Ap rb kb gb ob s1 s2) (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l x le m) : ∃ d cap, Ms A tb rb kb gb ob s1 s2 s m₁ d₀ d cap bs m ∧ Rt (Es rb kb gb ob) (lk l) le ∧ Rx (Es rb kb gb ob) x m := by
  obtain ⟨m₀, d, cap, h, k⟩ := h
  exact ⟨d, cap, h.in S k.i.step (fun _ _ w => .inl w.1) k.i.win, k.t, k.i.rx⟩

theorem Ms.aq (h : Ms A tb rb kb gb ob s1 s2 s m₁ d₀ d cap bs m) (S : Ap rb kb gb ob s1 s2) (t : Rt (Es rb kb gb ob) (lk l) le) (hx : Rx (Es rb kb gb ob) x m) : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l x le m :=
  ⟨m, d, cap, h, t, h.js S hx⟩

theorem aq_to (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l x le m) (r : To (lexF s [] [idOf 64, idOf 82]) (Es rb kb gb ob) t l x l' x') (hN : ∀ le m, Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l' x' le m → N le m) :
    Go A ge f t N B R e le m := by
  obtain ⟨m₀, d, cap, h, k⟩ := h
  exact go_to (S.runs m₀) k r fun le m k => hN le m ⟨m₀, d, cap, h, k⟩

theorem aq_cnd (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l x le m) (r : To (lexF s [] [idOf 64, idOf 82]) (Es rb kb gb ob) c l x l' x') {p : Bool} (hp : tr (typeof b) (ev (Es rb kb gb ob) (lk l') x' b) = some p)
    (h1 : p = true → ∀ le m, Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l' x' le m → Go A ge f t1 N B R e le m) (h2 : p = false → ∀ le m, Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l' x' le m → Go A ge f t2 N B R e le m) :
    Go A ge f (.Ssequence c (.Sifthenelse b t1 t2)) N B R e le m := by
  obtain ⟨m₀, d, cap, h, k⟩ := h
  exact go_cnd (S.runs m₀) k r hp (fun q le m k => h1 q le m ⟨m₀, d, cap, h, k⟩) fun q le m k => h2 q le m ⟨m₀, d, cap, h, k⟩

theorem Aq.keep (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l x le m) (hl : ∀ p ∈ l', lk l p.1 = p.2) : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l' x le m := by
  obtain ⟨m₀, d, cap, h, k⟩ := h
  exact ⟨m₀, d, cap, h, k.t.keep hl, k.i⟩

/-- Nothing known of `k` and `go`. -/
theorem rx0 : Rx (Es rb kb gb ob) (lk []) m := ⟨fun _ _ _ _ => trivial, Held.nil _ _ _⟩
theorem rxk {c : Int} (h1 : Mem.load .Mint32 m kb (zOfInt (0 : Nat)) = some (.Vint (ir c))) (hc : InInt c) : Rx (Es rb kb gb ob) (lk [((2, k0), .i c)]) m := by
  refine ⟨fun k j o ho => ?_, Held.nil _ _ _⟩
  simp only at ho
  split at ho <;> cases ho
  rename_i hk
  obtain ⟨hk | hk, rfl⟩ := hk <;> subst hk
  · exact ⟨h1, hc⟩
  · exact trivial

theorem code_in (k : Kind) : InInt (code k) := by cases k <;> exact ⟨by decide, by decide⟩

abbrev aR : expr := .Eaddrof (.Evar (idOf 62) tRd) (tptr tRd)
theorem eval_aR (V : Ev rb kb gb e) : Exec.evalExpr ge e le m aR = some (.Vptr rb (ofs 0)) := by simp only [Exec.evalExpr, Exec.evalLvalue, lval_var V.r]
theorem eval_aK (V : Ev rb kb gb e) : Exec.evalExpr ge e le m (.Eaddrof (.Evar (idOf 72) tint) (tptr tint)) = some (.Vptr kb (ofs 0)) := by simp only [Exec.evalExpr, Exec.evalLvalue, lval_var V.k]
theorem eval_aG (V : Ev rb kb gb e) : Exec.evalExpr ge e le m (.Eaddrof (.Evar (idOf 95) tulong) (tptr tulong)) = some (.Vptr gb (ofs 0)) := by simp only [Exec.evalExpr, Exec.evalLvalue, lval_var V.g]

/-- `tsql_token(&r, p, &k)` -/
theorem tok_call (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (hsm : s.length < 2 ^ 31) {p : Nat} (hp : p ≤ s.length) (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l x le m) (hl : lk l (idOf 69) = .l p)
    (hN : ∀ le m, Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs ((idOf 193, .l (token s p).2) :: l) (lk [((2, k0), .i (code (token s p).1))]) le m → N le m) :
    Go A ge f (.Scall (some (idOf 193)) (.Evar (idOf 76) (tfun [tptr tRd, tulong, tptr tint] tulong)) [aR, tmp 69 tulong, .Eaddrof (.Evar (idOf 72) tint) (tptr tint)]) N B R e le m := by
  obtain ⟨d, cap, h, t, -⟩ := h.ms S.N
  have tp : Is _ (.l p) _ := hl ▸ t (idOf 69)
  refine go_call (S.tok p) (S.V.n _ (by decide)) (argsC (eval_aR S.V) rfl (argsC (eval_tmp tp.q_l) rfl (args1 (eval_aK S.V) rfl))) ⟨rfl, h.win, hp, h.kR, h.kM, S.N.kr, h.l1, S.N.s1r, S.N.s1k⟩ ?_
  rintro tr v m' ⟨a1, rfl, hk, st, hw⟩
  have := token_le hp
  exact ⟨a1, hN _ _ ((h.in S.N st (fun _ _ w => w.elim (fun w => .inl w.1) fun w => .inr (.inl w.1)) hw).aq S.N (t.put (.inr ⟨rfl, show _ < 2 ^ 64 by omega⟩)) (rxk hk (code_in _)))⟩

/-- `go = 0` -/
theorem go_zero (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) {c : Int} (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l (lk [((2, k0), .i c)]) le m)
    (hN : ∀ le m, Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l (Xg c 0) le m → N le m) : Go A ge f (.Sassign (.Evar (idOf 95) tulong) (ci 0 tint)) N B R e le m := by
  obtain ⟨d, cap, h, t, hx⟩ := h.ms S.N
  obtain ⟨m', hs, hW, hL, -⟩ := store_ok .Mint64 (.Vlong (lr (0 : Nat))) (n := 8) (o := 0) rfl h.gR (by decide)
  have st := Sq.Step.wrote h.win.choose_spec.choose_spec.conn hW h.gM.ne h.gM.own
  refine go_asg (loc := gb) (o := ofs 0) (bf := .Full) (v2 := .Vint (ir 0)) (v := .Vlong (lr (0 : Nat))) (by simp only [Exec.evalLvalue, lval_var S.V.g]) rfl rfl (m' := m') hs ?_
  have hk := (hx.one 2 k0 0 rfl)
  obtain ⟨a, n, w⟩ := h.win
  exact hN _ _ ((h.in S.N st (fun _ _ w => .inr (.inr w.1)) ⟨a, n, w.keep st fun _ _ w => S.N.gr w.1.symm⟩).aq S.N t (rxg (hW.load hk.1 (n := 4) rfl fun _ _ w => S.N.kg w.1) hk.2 hL (by decide)))

/-- `count` and `go` after the rest of a GO line. -/
def res : Split.Go → Int × Nat
  | .sql => (0, 0)
  | .refused => (-1, 0)
  | .cut n g => (n, g)

theorem rx_kg {m m' : mem} {x : Xs} (hx : Rx (Es rb kb gb ob) x m) {F : block → Prop} {W : block → Z → Prop} (st : Sq.Step A tb F W m m') (hk : Sq.Mine A tb m kb) (hg : Sq.Mine A tb m gb) (fk : ¬ F kb) (fg : ¬ F gb) (wk : ∀ i, ¬ W kb i) (wg : ∀ i, ¬ W gb i) : Rx (Es rb kb gb ob) x m' := by
  refine ⟨fun k j o ho => ?_, Held.nil _ _ _⟩
  have h1 := hx.one k j o ho
  simp only at ho
  split at ho <;> cases ho
  rename_i hkk
  obtain ⟨hkk | hkk, rfl⟩ := hkk <;> subst hkk
  · revert h1; cases x (2, k0) with
    | i n => exact fun h => ⟨hk.load st h.1 (n := 4) rfl fk fun i _ => wk i, h.2⟩
    | l n => exact fun h => ⟨hk.load st h.1 (n := 8) rfl fk fun i _ => wk i, h.2⟩
    | _ => exact id
  · revert h1; cases x (3, k0) with
    | i n => exact fun h => ⟨hg.load st h.1 (n := 4) rfl fg fun i _ => wg i, h.2⟩
    | l n => exact fun h => ⟨hg.load st h.1 (n := 8) rfl fg fun i _ => wg i, h.2⟩
    | _ => exact id

set_option maxRecDepth 100000 in
/-- `go_line(&r, p + 2, z, &go)` -/
theorem line_call (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (hsm : s.length < 2 ^ 31) {p z : Nat} {c : Int} (hp : p + 2 ≤ z) (hz : z ≤ s.length) (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l (Xg c 0) le m) (hl : lk l (idOf 69) = .l p) (hl2 : lk l (idOf 12) = .l z)
    (hN : ∀ le m, Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs ((idOf 198, .q (res (goLine s (p + 2) z)).1) :: l) (Xg c (res (goLine s (p + 2) z)).2) le m → N le m) :
    Go A ge f (.Scall (some (idOf 198)) (.Evar (idOf 90) (tfun [tptr tRd, tulong, tulong, tptr tulong] tsl)) [aR, .Ebinop .Oadd (tmp 69 tulong) (ci 2 tint) tulong, tmp 12 tulong, .Eaddrof (.Evar (idOf 95) tulong) (tptr tulong)]) N B R e le m := by
  obtain ⟨d, cap, h, t, hx⟩ := h.ms S.N
  have tp : Is _ (.l p) _ := hl ▸ t (idOf 69)
  have tz : Is _ (.l z) _ := hl2 ▸ t (idOf 12)
  have e2 : Exec.evalExpr ge e le m (.Ebinop .Oadd (tmp 69 tulong) (ci 2 tint) tulong) = some (.Vlong (lr (p + 2 : Nat))) :=
    eval_bin (w := .Vint (ir 2)) (eval_tmp tp.q_l) rfl ((Exec.add_li ..).trans (by rw [signed_ir (show InInt 2 by omega), lr_add]; rfl))
  refine go_call (S.line (p + 2) z) (S.V.n _ (by decide)) (argsC (eval_aR S.V) rfl (argsC e2 rfl (argsC (eval_tmp tz.q_l) rfl (args1 (eval_aG S.V) rfl)))) ⟨rfl, h.win, hp, hz, h.gR, h.gM, S.N.gr, h.l2, S.N.s2r, S.N.s2g⟩ ?_
  rintro tr v m' ⟨a1, hw, hr⟩
  have q : ∀ {n : Int}, -2 ^ 63 ≤ n ∧ n < 2 ^ 63 → Is (Es rb kb gb ob) (.q n) (some (.Vlong (lr n))) := fun h => .inr ⟨rfl, h⟩
  have wr : ∀ b i, Span rb 8 4112 b i → b = rb ∨ b = kb ∨ b = gb := fun _ _ w => .inl w.1
  refine ⟨a1, ?_⟩
  cases hg : goLine s (p + 2) z with
  | sql =>
    rw [hg] at hr hN; obtain ⟨rfl, st⟩ := hr
    exact hN _ _ ((h.in S.N st wr hw).aq S.N (t.put (q ⟨by decide, by decide⟩)) (rx_kg hx st h.kM h.gM id id (fun _ w => S.N.kr w.1) fun _ w => S.N.gr w.1))
  | refused =>
    rw [hg] at hr hN; obtain ⟨rfl, st⟩ := hr
    exact hN _ _ ((h.in S.N st wr hw).aq S.N (t.put (q ⟨by decide, by decide⟩)) (rx_kg hx st h.kM h.gM id id (fun _ w => S.N.kr w.1) fun _ w => S.N.gr w.1))
  | cut n g =>
    rw [hg] at hr hN; obtain ⟨rfl, hl, st⟩ := hr
    have hn := cut_num hg
    have hb := goLine_cut hp hg
    have hk := hx.one 2 k0 0 rfl
    exact hN _ _ ((h.in S.N st (fun _ _ w => w.elim (fun w => .inl w.1) fun w => .inr (.inr w.1)) hw).aq S.N (t.put (q (show -2 ^ 63 ≤ ((n : Nat) : Int) ∧ ((n : Nat) : Int) < 2 ^ 63 by omega)))
      (rxg (h.kM.load st hk.1 (n := 4) rfl id fun _ _ w => w.elim (fun w => S.N.kr w.1) fun w => S.N.kg w.1) hk.2 hl (show g < 2 ^ 64 by omega)))

/-- `add(out, &r, a, z, n)` -/
theorem add_call (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) {a z n : Nat} (haz : a ≤ z) (hz : z ≤ s.length) (hn : n < 2 ^ 63) (hb : bs.length < 2 ^ 32) (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l x le m) (hl : lk l (idOf 91) = .r 9)
    {en : expr} {i : ident} (ha : lk l (idOf 92) = .l a) {iz : Nat} (hz' : lk l (idOf iz) = .l z)
    (he : ∃ v, Exec.evalExpr ge e le m en = some v ∧ sem_cast v (typeof en) tsl m = some (.Vlong (lr n)))
    (hN : ∀ le m, Aq A tb rb kb gb ob s1 s2 s m₁ d₀ (bs ++ part s a z n) ((i, .i 0) :: l) x le m → N le m)
    (hE : ∀ le m, Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs ((i, .i (-1)) :: l) x le m → N le m) :
    Go A ge f (.Scall (some i) (.Evar (idOf 85) (tfun [tptr tBs, tptr tRd, tulong, tulong, tsl] tint)) [tmp 91 (tptr tBs), aR, tmp 92 tulong, tmp iz tulong, en]) N B R e le m := by
  obtain ⟨d, cap, h, t, hx⟩ := h.ms S.N
  have to : Is _ (.r 9) _ := hl ▸ t (idOf 91)
  have ta : Is _ (.l a) _ := ha ▸ t (idOf 92)
  have tz : Is _ (.l z) _ := hz' ▸ t (idOf iz)
  obtain ⟨v, hv, hc⟩ := he
  refine go_call (S.add d cap bs a z n) (S.V.n _ (by decide)) (argsC (eval_tmp to.q_r) rfl (argsC (eval_aR S.V) rfl (argsC (eval_tmp ta.q_l) rfl (argsC (eval_tmp tz.q_l) rfl (args1 hv hc))))) ⟨rfl, h.win, haz, hz, hn, h.bat, S.N.ro, h.nr, hb⟩ ?_
  rintro tr v m' ⟨a1, hw, d', cap', mv, st, hr⟩
  have hW : ∀ b i, Span rb 8 4112 b i ∨ Span ob 0 24 b i → Ws rb kb gb ob b i := fun _ _ w => w.elim (fun w => .inr (.inl w.1)) .inl
  have rx := rx_kg hx st h.kM h.gM h.nk h.ng (fun _ w => w.elim (fun w => S.N.kr w.1) fun w => S.N.ko w.1.symm) fun _ w => w.elim (fun w => S.N.gr w.1) fun w => S.N.go w.1.symm
  refine ⟨a1, ?_⟩
  rcases hr with ⟨rfl, hb⟩ | ⟨rfl, hb⟩
  · exact hN _ _ ((h.to S.N st (fun _ => id) hW mv hb hw).aq S.N (t.put (.inr ⟨rfl, by decide, by decide⟩)) rx)
  · exact hE _ _ ((h.to S.N st (fun _ => id) hW mv hb hw).aq S.N (t.put (.inr ⟨rfl, by decide, by decide⟩)) rx)

/-! ## The statements, and the numbers between them -/

def un1 : statement → statement | .Sloop a _ => a | t => t
def P : Nat → statement | 0 => sp.body.sql_split | n + 1 => snd' (P n)
def C : Nat → statement | 0 => snd' (un1 (snd' (fst' (P 5)))) | n + 1 => snd' (C n)
macro "ptm" n:num m:num : tactic => `(tactic| (show Go _ _ _ (P $n) _ _ _ _ _ _; rw [show P $n = .Ssequence (fst' (P $n)) (P $m) from rfl]; simp only [P, sp.body.sql_split, fst', snd']))
macro "ctm" n:num m:num : tactic => `(tactic| (show Go _ _ _ (C $n) _ _ _ _ _ _; rw [show C $n = .Ssequence (fst' (C $n)) (C $m) from rfl]; simp only [C, P, un1, sp.body.sql_split, fst', snd']))
theorem n32 : ((3 : Nat) = 2) = False := by decide
macro "rs" "[" hs:Lean.Parser.Tactic.simpLemma,* "]" : tactic => `(tactic| rl [Es, n32, $hs,*])
macro "ts" "[" hs:Lean.Parser.Tactic.simpLemma,* "]" : tactic => `(tactic| (constructor <;> (try rs [$hs,*]) <;> (try rfl)))

variable {z p q start line n g : Nat} {lead com : Bool} {c : Int} {R0 : List Batch × Nat}

def thn : statement → statement | .Sifthenelse _ a _ => a | t => t
def el : statement → statement | .Sifthenelse _ _ b => b | t => t
/-- After a GO line; and after another token. -/
def D : Nat → statement | 0 => thn (snd' (snd' (C 9))) | n + 1 => snd' (D n)
def Z : statement := el (snd' (snd' (C 9)))
macro "dtm" n:num m:num : tactic => `(tactic| (show Go _ _ _ (D $n) _ _ _ _ _ _; rw [show D $n = .Ssequence (fst' (D $n)) (D $m) from rfl]; simp only [D, thn, C, P, un1, sp.body.sql_split, fst', snd']))

/-- The temporaries of the loop. -/
abbrev Lq (z p start line : Nat) (lead : Bool) : List (ident × V) := [(idOf 69, .l p), (idOf 92, .l start), (idOf 93, .l line), (idOf 94, bi lead), (idOf 12, .l z), (idOf 91, .r 9)]

/-- At byte `p`: what is done and what is still to do make the whole. -/
structure Pos (s : List UInt8) (z : Nat) (R0 : List Batch × Nat) (p start line : Nat) (lead : Bool) (bs : List Batch) : Prop where
  ps : start ≤ p
  pz : p ≤ z
  l1 : 1 ≤ line
  lp : line ≤ p + 1
  nb : bs.length ≤ p
  eq : R0 = (bs ++ (split s z p start line lead).1, (split s z p start line lead).2)

/-- The end of the body, with the next byte in `e`. -/
def Jn (A : Sq.Out xi) (tb rb kb gb ob s1 s2 : block) (s : List UInt8) (z : Nat) (R0 : List Batch × Nat) (m₁ : mem) (d₀ : Dat) (p : Nat) (le : temp_env) (m : mem) : Prop :=
  ∃ q start line lead bs, p < q ∧ Pos s z R0 q start line lead bs ∧ Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs [(idOf 70, .l q), (idOf 92, .l start), (idOf 93, .l line), (idOf 94, bi lead), (idOf 12, .l z), (idOf 91, .r 9)] (lk []) le m

/-- The three ends of the function. -/
def Fin (A : Sq.Out xi) (tb rb kb gb ob s1 s2 : block) (s : List UInt8) (R0 : List Batch × Nat) (m₁ : mem) (d₀ : Dat) (ge : genv) (e : env) (R : val → mem → Prop) : Prop :=
  ∀ v m' bs d cap, Ms A tb rb kb gb ob s1 s2 s m₁ d₀ d cap bs m' → (v = .Vlong (lr (-1)) ∨ R0.2 ≠ 0 ∧ v = .Vlong (lr R0.2) ∨ R0.2 = 0 ∧ v = .Vlong (lr (0 : Nat)) ∧ bs = R0.1) → Out ge e R v m'

theorem ret_neg (S : Ap rb kb gb ob s1 s2) (F : Fin A tb rb kb gb ob s1 s2 s R0 m₁ d₀ ge e R) (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l x le m) : Go A ge sp.fn.sql_split (skip1 (.Sreturn (some (.Eunop .Oneg (ci 1 tint) tint)))) N B R e le m := by
  obtain ⟨d, cap, h, -, -⟩ := h.ms S
  obtain ⟨m', hf, hr⟩ := F _ _ _ _ _ h (.inl rfl)
  exact go_s (go_ret (v := .Vint (ir (-1))) ev_neg rfl hf hr)

theorem Aq.x0 (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l x le m) (S : Ap rb kb gb ob s1 s2) : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs l (lk []) le m := by
  obtain ⟨d, cap, h, t, -⟩ := h.ms S
  exact h.aq S t rx0

abbrev Lt (z start line n i : Nat) : List (ident × V) := [(idOf 98, .l i), (idOf 13, .q n), (idOf 92, .l start), (idOf 93, .l line), (idOf 12, .l z), (idOf 91, .r 9)]

set_option maxHeartbeats 2000000 in
/-- `while (end > start && blank(tsql_byte(&r, end - 1))) end--;` -/
theorem trim_ok (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (hz : z ≤ s.length) (hsm : s.length < 2 ^ 31) (hp : p ≤ z) {i : Nat} (hi : i ≤ p) 
    (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs (Lt z start line n i) (Xg c g) le m)
    (hN : ∀ le m, Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs (Lt z start line n (back s start i)) (Xg c g) le m → N le m) :
    Go A ge f (fst' (D 1)) N B R e le m := by
  simp only [D, thn, C, P, un1, sp.body.sql_split, fst', snd']
  refine go_loop (I := fun j le m => j ≤ i ∧ back s start j = back s start i ∧ Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs (Lt z start line n j) (Xg c g) le m)
    (J := fun j le m => ∃ j' < j, j' ≤ i ∧ back s start j' = back s start i ∧ Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs (Lt z start line n j') (Xg c g) le m) ?_ (fun _ _ _ h => go_skip h) ⟨Nat.le_refl _, rfl, h⟩
  rintro j le m ⟨hj, hb, h⟩
  refine go_seq (aq_cnd S h (l' := (idOf 207, bi (decide (start < j) && isBlank (ch s (j - 1)))) :: Lt z start line n j) (x' := Xg c g) (p := decide (start < j) && isBlank (ch s (j - 1))) ?_ ?_ (fun hc le m h => go_skip ?_) fun hc le m h => go_break ?_)
  · by_cases hc : start < j <;> ts [hc]
  · rs []
  · simp only [Bool.and_eq_true, decide_eq_true_eq] at hc
    obtain ⟨j, rfl⟩ : ∃ k, j = k + 1 := ⟨j - 1, by omega⟩
    refine aq_to S h (l' := Lt z start line n j) (x' := Xg c g) ?_ fun le m h => ⟨j, by omega, by omega, ?_, h⟩
    · ts []
    · rw [← hb]; conv => rhs; unfold back
      rw [ite_eq_left (by simpa using hc)]
  · refine hN _ _ ?_
    have : back s start j = j := by
      cases j with
      | zero => rfl
      | succ j => unfold back; rw [ite_eq_right (by simpa using hc)]
    rw [← hb, this]; exact h.keep (by rs [])

theorem back_le (s : List UInt8) (a i : Nat) (h : a ≤ i) : a ≤ back s a i ∧ back s a i ≤ i := by
  induction i with
  | zero => exact ⟨h, Nat.le_refl _⟩
  | succ i ih => unfold back; split
                 · have := ih (by omega); omega
                 · omega

set_option maxHeartbeats 2000000 in
/-- After a GO line: its batch is added, and the next starts behind it. -/
theorem cut_ok (S : Sur xi ge A tb rb kb gb ob s1 s2 s e) (F : Fin A tb rb kb gb ob s1 s2 s R0 m₁ d₀ ge e R) (hz : z ≤ s.length) (hsm : s.length < 2 ^ 31) (hp : p ≤ z) (hs : start ≤ p) (hl : line ≤ p + 1) (hb : bs.length ≤ p) (hg : p < g) (hgz : g ≤ z) (hn : n < 2 ^ 63)
    (h : Aq A tb rb kb gb ob s1 s2 s m₁ d₀ bs ((idOf 13, .q n) :: Lq z p start line lead) (Xg c g) le m)
    (T : R0 = ((bs ++ part s start (back s start p) n) ++ (split s z g g (line + 1) true).1, (split s z g g (line + 1) true).2)) :
    Go A ge sp.fn.sql_split (D 0) (Jn A tb rb kb gb ob s1 s2 s z R0 m₁ d₀ p) B R e le m := by
  dtm 0 1
  refine go_seq (aq_to S h (l' := Lt z start line n p) (x' := Xg c g) ?_ fun le m h => ?_)
  · ts []
  have hbk := back_le s start p hs
  show Go _ _ _ (.Ssequence (fst' (D 1)) (D 2)) _ _ _ _ _ _
  refine go_seq (trim_ok S hz hsm hp (Nat.le_refl _) h fun le m h => ?_)
  dtm 2 3
  have hen : Is (Es rb kb gb ob) (.q n) (PTree.get (idOf 13) le) := by obtain ⟨_, _, _, t, _⟩ := h.ms S.N; exact t (idOf 13)
  refine go_seq (go_seq (go_s (add_call S (by omega) (by omega) hn (by omega) h (by rs []) (a := start) (z := back s start p) (i := idOf 210) (iz := 98) (by rs []) (by rs []) ⟨_, eval_tmp (hen.elim nofun And.left), rfl⟩ (fun le m h => ?_) fun le m h => ?_)))
  · refine go_ifb (p := false) (by obtain ⟨_, _, _, t, hx⟩ := h.ms S.N; exact tr_ok (ev_ok (S.runs m).fits hx t _) (by rs [])) nofun fun _ => go_skip ?_
    refine go_seq (go_seq (go_seq (aq_to S h (l' := [(idOf 93, .l (line + 1)), (idOf 94, .i 1), (idOf 12, .l z), (idOf 91, .r 9)]) (x' := Xg c g) ?_ fun le m h =>
      aq_to S h (l' := [(idOf 211, .l g), (idOf 93, .l (line + 1)), (idOf 94, .i 1), (idOf 12, .l z), (idOf 91, .r 9)]) (x' := Xg c g) ?_ fun le m h =>
      aq_to S h (l' := [(idOf 70, .l g), (idOf 211, .l g), (idOf 93, .l (line + 1)), (idOf 94, .i 1), (idOf 12, .l z), (idOf 91, .r 9)]) (x' := Xg c g) ?_ fun le m h =>
      aq_to S h (l' := [(idOf 70, .l g), (idOf 92, .l g), (idOf 93, .l (line + 1)), (idOf 94, .i 1), (idOf 12, .l z), (idOf 91, .r 9)]) (x' := Xg c g) ?_ fun le m h => ?_)))
    · ts []
    · ts []
    · ts []
    · ts []
    exact ⟨g, g, line + 1, true, _, hg, ⟨Nat.le_refl _, hgz, by omega, by omega, by
      have : (part s start (back s start p) n).length ≤ 1 := by unfold part; split <;> simp
      rw [List.length_append]; omega, T⟩, h.x0 S.N⟩
  · refine go_ifb (p := true) (by obtain ⟨_, _, _, t, hx⟩ := h.ms S.N; exact tr_ok (ev_ok (S.runs m).fits hx t _) (by rs [])) (fun _ => ret_neg S.N F h) nofun

end Homeros.Reader.Sp
