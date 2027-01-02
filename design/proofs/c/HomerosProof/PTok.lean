import HomerosProof.PNum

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
variable {A : Sq.Out xi} {tb rb kb sb : block} {s : List UInt8} {e : env} {le : temp_env} {m m' m₀ : mem}

/-! # `tsql_token` -/

/-- The operators' string literal, `"<>!+-*/%&|^"`. -/
def ops : List UInt8 := [60, 62, 33, 43, 45, 42, 47, 37, 38, 124, 94]
abbrev Et (rb kb sb : block) : Env where
  at_ k := if k = 0 then (rb, 0) else (kb, 0)
  sk _ := k0
  fo k j := if k = 0 then if j = idOf 7 then some 4120 else none else if k = 1 then if j = k0 then some 0 else none else none
  var _ := none
  sid := idOf 75
  sb := sb
  sl := ops ++ [0]

def code : Kind → Int
  | .space => 0 | .word => 1 | .ident => 2 | .var => 3 | .string => 4 | .number => 5 | .op => 6 | .punct => 7 | .comment => 8

abbrev Wt (rb kb : block) (b : block) (i : Z) : Prop := Span rb 8 4120 b i ∨ Span kb 0 4 b i

/-- A string literal of ours. -/
structure Lit (A : Sq.Out xi) (tb b : block) (l : List UInt8) (m : mem) : Prop where
  held : Held m b 0 l
  mine : Sq.Mine A tb m b

def tokenSpec (A : Sq.Out xi) (tb rb kb sb : block) (s : List UInt8) (p : Nat) : FunSpec where
  pre args m := args = [.Vptr rb (ofs 0), .Vlong (lr p), .Vptr kb (ofs 0)] ∧ (∃ a n, Win A tb rb s m a n) ∧ p ≤ s.length ∧ Room m kb 0 4 ∧ Sq.Mine A tb m kb ∧ kb ≠ rb ∧ Lit A tb sb (ops ++ [0]) m ∧ sb ≠ rb ∧ sb ≠ kb
  post _ m t v m' := A.acts t = [] ∧ v = .Vlong (lr (token s p).2) ∧ Mem.load .Mint32 m' kb (zOfInt (0 : Nat)) = some (.Vint (ir (code (token s p).1))) ∧
    Sq.Step A tb (fun _ => False) (Wt rb kb) m m' ∧ ∃ a n, Win A tb rb s m' a n

theorem fitsT (L : LayR ge) (hs : Genv.find_symbol ge.genv_genv (idOf 75) = some sb) : Fits ge empty_env (Et rb kb sb) where
  at_ k := by show (if k = 0 then (rb, 0) else (kb, 0)).2 < 2 ^ 32; split <;> exact (by decide : (0 : Nat) < 2 ^ 32)
  fo0 k o h := by dsimp only at h; split at h; · simp [show ¬ k0 = idOf 7 by decide] at h
                  · split at h <;> simp at h; exact h.symm
  fld k j o hj h := by
    simp only [hj] at h; split at h
    · split at h
      · subst_vars; cases h; exact ⟨L.o, by decide⟩
      · cases h
    · simp at h
  var _ _ _ h := nomatch h
  sid _ t n := by simp only [Exec.lvalOfVar, show PTree.get (idOf 75) (empty_env : env) = none from PTree.gempty _ _, hs]; rfl
  sl := show 12 < 1000 by decide

/-- The window stays while nothing of it is written. -/
theorem Win.keep {a n : Nat} (w : Win A tb rb s m a n) {F : block → Prop} {W : block → Z → Prop} (h : Sq.Step A tb F W m m') (hW : ∀ i, intOfZ i < 4120 → ¬ W rb i) (hF : ¬ F rb := by exact id) : Win A tb rb s m' a n where
  ht := w.mine.load (n := 8) h w.ht rfl hF fun q hq => hW q (by unfold Within at hq; omega)
  ha := w.mine.load (n := 8) h w.ha rfl hF fun q hq => hW q (by unfold Within at hq; omega)
  hn := w.mine.load (n := 8) h w.hn rfl hF fun q hq => hW q (by unfold Within at hq; omega)
  held := w.mine.held h w.held hF fun q hq => hW q (by
    have hl : ((s.drop a).take n).length ≤ n := by rw [List.length_take]; omega
    have := w.cap; unfold Within at hq; omega)
  cap := w.cap
  le := w.le
  lt := w.lt
  room := w.mine.room h w.room hF
  mine := w.mine.step h
  conn := h.conn
  small := w.small

/-- One of the two places that tsql_token writes. -/
theorem J.put (h : J A tb rb s (Et rb kb sb) (Wt rb kb) m₀ x m) (hk : kb ≠ rb) (hs : sb ≠ kb) (hm : Sq.Mine A tb m₀ kb) (hr : Room m₀ kb 0 4) {k : Key} {o : Nat} {n : Int} (hw : k = (0, idOf 7) ∨ k = (1, k0)) (ho : (Et rb kb sb).fo k.1 k.2 = some o)
    (hn : InInt n) :
    ∃ m', Mem.store .Mint32 m ((Et rb kb sb).at_ k.1).1 (zOfInt (((Et rb kb sb).at_ k.1).2 + o : Nat)) (.Vint (ir n)) = some m' ∧ J A tb rb s (Et rb kb sb) (Wt rb kb) m₀ (Sp.put x k (.i n)) m' := by
  obtain ⟨a, c, w⟩ := h.win
  have h7 : (k0 : ident) ≠ idOf 7 := by decide
  have hkm : Sq.Mine A tb m kb := hm.step h.step
  have hkr : Room m kb 0 4 := hm.room h.step hr id
  -- the place
  have key : ∀ {b : block} {d : Nat}, ((Et rb kb sb).at_ k.1).1 = b → ((Et rb kb sb).at_ k.1).2 + o = d → Room m b d 4 → d % 4 = 0 → Sq.Mine A tb m b → (∀ i, Span b d 4 b i → Wt rb kb b i) → (b = rb → 4120 ≤ d) → b ≠ sb →
      (∀ k' o', k' ≠ k → (Et rb kb sb).fo k'.1 k'.2 = some o' → ((Et rb kb sb).at_ k'.1).1 ≠ b ∧ k'.1 ≠ k.1) →
      ∃ m', Mem.store .Mint32 m ((Et rb kb sb).at_ k.1).1 (zOfInt (((Et rb kb sb).at_ k.1).2 + o : Nat)) (.Vint (ir n)) = some m' ∧ J A tb rb s (Et rb kb sb) (Wt rb kb) m₀ (Sp.put x k (.i n)) m' := by
    intro b d hb hd hr ha hm hW hrb hsb hne
    rw [hb, hd]
    obtain ⟨m', hst, hwr, hl, -⟩ := store_ok .Mint32 (.Vint (ir n)) (n := 4) rfl hr ha
    have st := Sq.Step.wrote h.step.conn hwr hm.ne hm.own
    refine ⟨m', hst, ?_⟩
    refine ⟨⟨fun k' j o' ho' => ?_, ?_⟩, h.step.trans st (fun _ _ => id) fun b' i _ hs => ?_, ⟨a, c, w.keep st fun i hi hs => ?_⟩, fun k' j o' ho' => ⟨(h.pl k' j o' ho').1.step st, (h.pl k' j o' ho').2⟩, fun hl => ⟨(h.st hl).1.step st, (h.st hl).2⟩⟩
    · show match (if (k', j) = k then V.i n else x (k', j)) with | .u => _ | .i n => _ | .l n => _ | _ => _
      by_cases he : (k', j) = k
      · subst he
        rw [ite_eq_left rfl]; rw [ho] at ho'; cases ho'
        refine ⟨?_, hn⟩; rw [hb, hd, hl]; rfl
      · rw [ite_eq_right he]
        have h1 := h.rx.one k' j o' ho'
        obtain ⟨hm', -⟩ := h.pl k' j o' ho'
        have far : ∀ {n : Nat} i, Within (((Et rb kb sb).at_ k').2 + o') n i → ¬ Span b d 4 ((Et rb kb sb).at_ k').1 i := fun i hi hs => (hne (k', j) o' he ho').1 hs.1
        revert h1; cases x (k', j) with
        | i n => exact fun h1 => ⟨hm'.load st h1.1 rfl id far, h1.2⟩
        | l n => exact fun h1 => ⟨hm'.load st h1.1 rfl id far, h1.2⟩
        | _ => exact id
    · exact (h.st (show 0 < 12 by decide)).1.held st h.rx.str id fun i _ hs => hsb hs.1.symm
    · obtain ⟨rfl, hs⟩ := hs; exact hW i ⟨rfl, hs⟩
    · have := hrb hs.1.symm; have := hs.2; unfold Within at this; omega
  have only : ∀ k' : Key, ∀ o', (Et rb kb sb).fo k'.1 k'.2 = some o' → k' = (0, idOf 7) ∨ k' = (1, k0) := by
    rintro ⟨k', j⟩ o' h'
    dsimp only at h'
    split at h'
    · split at h'
      · subst_vars; exact .inl rfl
      · cases h'
    · split at h'
      · split at h'
        · subst_vars; exact .inr rfl
        · cases h'
      · cases h'
  rcases hw with rfl | rfl
  · have : o = 4120 := by simp only [ite_true] at ho; cases ho; rfl
    subst this
    refine key (b := rb) (d := 4120) rfl rfl (fun i hi => w.room i (by unfold Within at *; omega)) (by decide) w.mine (fun i hi => .inl ⟨rfl, by have := hi.2; unfold Within at *; omega⟩) (fun _ => Nat.le_refl _) (fun hb => (h.st (show 0 < 12 by decide)).2 hb.symm) fun k' o' hne ho' => ?_
    rcases only k' o' ho' with rfl | rfl
    · exact absurd rfl hne
    · exact ⟨hk, by decide⟩
  · have : o = 0 := by dsimp only at ho; cases ho; rfl
    subst this
    refine key (b := kb) (d := 0) rfl rfl hkr (by decide) hkm (fun i hi => .inr hi) (fun h => absurd h hk) (Ne.symm hs) fun k' o' hne ho' => ?_
    rcases only k' o' ho' with rfl | rfl
    · exact ⟨Ne.symm hk, by decide⟩
    · exact absurd rfl hne

abbrev tokL : List ident := [idOf 64, idOf 66, idOf 67, idOf 68, idOf 71, idOf 57]
abbrev Jt (A : Sq.Out xi) (tb rb kb sb : block) (s : List UInt8) := J A tb rb s (Et rb kb sb) (Wt rb kb)

/-- What must be so when a token is returned. -/
abbrev Rtk (A : Sq.Out xi) (tb rb kb : block) (s : List UInt8) (m₀ : mem) (t : Kind × Nat) (v : val) (m' : mem) : Prop :=
  v = .Vlong (lr t.2) ∧ Mem.load .Mint32 m' kb (zOfInt (0 : Nat)) = some (.Vint (ir (code t.1))) ∧ Sq.Step A tb (fun _ => False) (Wt rb kb) m₀ m' ∧ ∃ a n, Win A tb rb s m' a n

abbrev RunT (xi : ExternalCalls) (ge : genv) (A : Sq.Out xi) (tb rb kb sb : block) (s : List UInt8) (m₀ : mem) : Prop := Runs A ge empty_env (lexF s (ops ++ [0]) tokL) (Et rb kb sb) (Jt A tb rb kb sb s m₀)

theorem fin_ok (H : RunT xi ge A tb rb kb sb s m₀) {f : function} (hf : f.fn_return = tulong) {t : Kind × Nat} {x : Xs} (hx : x (1, k0) = .i (code t.1)) {N B : temp_env → mem → Prop} {r : expr} {l : List (ident × V)} (k : K (Et rb kb sb) (Jt A tb rb kb sb s m₀) l x le m)
    (hr : cst (typeof r) tulong (ev (Et rb kb sb) (lk l) x r) = .l t.2) :
    Go A ge f (.Sreturn (some r)) N B (Rtk A tb rb kb s m₀ t) empty_env le m := by
  refine go_rv H k (v := .l t.2) (by rw [hf]; exact hr) trivial ⟨rfl, ?_, k.i.step, k.i.win⟩
  have := k.i.rx.one 1 k0 0 rfl
  rw [hx] at this; exact this.1

/-- `*k = n; return p;` -/
theorem out_ok (H : RunT xi ge A tb rb kb sb s m₀) {f : function} (hf : f.fn_return = tulong) {t : Kind × Nat} {n : Nat} (_ : t.2 < 2 ^ 32) (hn : code t.1 = n) {x : Xs} {N B : temp_env → mem → Prop} {l : List (ident × V)} (k : K (Et rb kb sb) (Jt A tb rb kb sb s m₀) l x le m) {ass : statement}
    (ha : To (lexF s (ops ++ [0]) tokL) (Et rb kb sb) ass l x [(idOf 69, .l t.2)] (put x (1, k0) (.i n))) :
    Go A ge f (.Ssequence ass (.Sreturn (some (tmp 69 tulong)))) N B (Rtk A tb rb kb s m₀ t) empty_env le m :=
  go_seq (go_to H k ha fun le m k => fin_ok H hf (by rw [put_eq, ite_eq_left rfl, hn]) k (by rl []))

abbrev Bt (c d : Int) (p : Nat) : List (ident × V) := [(idOf 62, .r 0), (idOf 72, .r 1), (idOf 69, .l p), (idOf 65, .i c), (idOf 73, .i d)]

theorem nn {j : Nat} : decide (0 ≤ ch s j) = decide (j < s.length) := decide_eq_decide.2 ⟨ch_lt, ch_nn⟩

macro "rt" "[" hs:Lean.Parser.Tactic.simpLemma,* "]" : tactic => `(tactic| rl [Et, $hs,*])

/-- One straight step. -/
macro "to" "[" hs:Lean.Parser.Tactic.simpLemma,* "]" : tactic => `(tactic| (constructor <;> (try rt [$hs,*]) <;> (try rfl)))

abbrev Xt : Xs := put (lk []) (0, idOf 7) (.i 0)
abbrev Pt (p : Nat) : List (ident × V) := [(idOf 62, .r 0), (idOf 72, .r 1), (idOf 69, .l p)]

/-- `while (P(tsql_byte(r, ++p))) ;` -/
theorem past_ok (H : RunT xi ge A tb rb kb sb s m₀) {P : Int → Bool} (hP : P (-1) = false) {tt p : Nat} {c : statement} {f : function} {N B : temp_env → mem → Prop} {R : val → mem → Prop} {l : List (ident × V)} (hl : ∀ q ∈ Pt p, lk l q.1 = q.2) (hp : p + 1 ≤ s.length)
    (k : K (Et rb kb sb) (Jt A tb rb kb sb s m₀) l Xt le m)
    (hc : ∀ j, 1 ≤ j → j ≤ s.length → To (lexF s (ops ++ [0]) tokL) (Et rb kb sb) c (Pt (j - 1)) Xt ((idOf tt, bi (P (ch s j))) :: Pt j) Xt)
    (hn : ∀ q ∈ Pt 0, q.1 ≠ idOf tt) (h : ∀ le m, K (Et rb kb sb) (Jt A tb rb kb sb s m₀) (Pt (past P s (p + 1))) Xt le m → N le m) :
    Go A ge f (.Sloop (.Ssequence (.Ssequence c (.Sifthenelse (tmp tt tint) .Sskip .Sbreak)) .Sskip) .Sskip) N B R empty_env le m := by
  have hk : ∀ j, ∀ q ∈ Pt j, lk ((idOf tt, bi (P (ch s j))) :: Pt j) q.1 = q.2 := by
    intro j q hq
    have : q.1 ≠ idOf tt := by
      simp only [Pt, List.mem_cons, List.not_mem_nil, or_false] at hq
      rcases hq with rfl | rfl | rfl
      · exact hn _ (.head _)
      · exact hn _ (.tail _ (.head _))
      · exact hn (idOf 69, .l 0) (.tail _ (.tail _ (.head _)))
    rw [lk_cons, put_eq, ite_eq_right this]
    revert q; rt []
  refine go_scan H (s := s) (z := s.length) (i := p + 1) hp (P := P) (L := fun j => Pt (j - 1)) (M := fun j => (idOf tt, bi (P (ch s j))) :: Pt j) ⟨k.t.keep hl, k.i⟩ (fun j h1 h2 => ⟨hc j (by omega) h2, ?_⟩) (fun j h1 h2 => ?_) fun le m1 k => h _ _ ⟨k.t.keep (hk _), k.i⟩
  · rw [ev, lk_cons, put_eq, ite_eq_left rfl, typeof, t_bi, ← endP hP]
  · exact ⟨trivial, by rw [Nat.add_sub_cancel]; exact hk j, rfl⟩

theorem upto_congr {P Q : Int → Bool} {s : List UInt8} {z i : Nat} (h : ∀ j, j < z → P (ch s j) = Q (ch s j)) : upto P s z i = upto Q s z i := by
  fun_induction upto P s z i with
  | case1 i h1 hp ih => rw [ih, upto.eq_def Q s z i, ite_eq_left h1, ite_eq_left (h i h1 ▸ hp)]
  | case2 i h1 hp => rw [upto, ite_eq_left h1, ite_eq_right (h i h1 ▸ hp)]
  | case3 i h1 => rw [upto, ite_eq_right h1]

end Homeros.Reader.Sp
