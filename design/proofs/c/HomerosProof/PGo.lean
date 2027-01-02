import HomerosProof.PTok

/-! # `go_line` -/

namespace Homeros.Reader.Sp

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open Homeros.Split
open Homeros.Reader.Sv (nullP ld8)

variable {xi : ExternalCalls} {ge : genv} {A : Sq.Out xi} {tb rb eb sb db vb : block} {s : List UInt8} {e : env} {le : temp_env} {m m' m₀ m₁ : mem}

/-- sqlcmd's own characters, `"$![\"'(:/"`. -/
def bads : List UInt8 := [36, 33, 91, 34, 39, 40, 58, 47]
/-- Thing 1 is `*e`. -/
abbrev Eg (rb eb sb : block) : Env where
  at_ k := if k = 0 then (rb, 0) else (eb, 0)
  sk _ := k0
  fo _ _ := none
  var _ := none
  sid := idOf 89
  sb := sb
  sl := bads ++ [0]

abbrev goL : List ident := [idOf 64, idOf 82]
abbrev Jg (A : Sq.Out xi) (tb rb eb sb : block) (s : List UInt8) := J A tb rb s (Eg rb eb sb) (Span rb 8 4112)
abbrev RunG (xi : ExternalCalls) (ge : genv) (A : Sq.Out xi) (tb rb eb sb : block) (s : List UInt8) (e : env) : Prop := ∀ m₀, Runs A ge e (lexF s (bads ++ [0]) goL) (Eg rb eb sb) (Jg A tb rb eb sb s m₀)

theorem fitsG (he : PTree.get (idOf 89) e = none) (hs : Genv.find_symbol ge.genv_genv (idOf 89) = some sb) : Fits ge e (Eg rb eb sb) where
  at_ k := by show (if k = 0 then (rb, 0) else (eb, 0)).2 < 2 ^ 32; split <;> exact (by decide : (0 : Nat) < 2 ^ 32)
  fo0 _ _ h := nomatch h
  fld _ _ _ _ h := nomatch h
  var _ _ _ h := nomatch h
  sid _ t n := by simp only [Exec.lvalOfVar, he, hs]; rfl
  sl := show 9 < 1000 by decide

theorem runsG (hF : Fits ge e (Eg rb eb sb)) (h1 : PTree.get (idOf 64) e = none) (h2 : PTree.get (idOf 82) e = none) (hB : Has xi ge A tb rb s sb (bads ++ [0]) (idOf 64)) (hK : Has xi ge A tb rb s sb (bads ++ [0]) (idOf 82)) :
    RunG xi ge A tb rb eb sb s e := fun _ =>
  lexRuns (E := Eg rb eb sb) hF rfl (fun _ _ => id) (by simp only [List.forall_mem_cons]; exact ⟨h1, h2, nofun⟩) (by simp only [List.forall_mem_cons]; exact ⟨hB, hK, nofun⟩) fun _ h => nomatch h

/-- The function from its `n`th statement on. -/
def G : Nat → statement | 0 => sp.body.go_line | n + 1 => snd' (G n)
macro "gtm" n:num m:num : tactic => `(tactic| (show Go _ _ _ (G $n) _ _ _ _ _ _; rw [show G $n = .Ssequence (fst' (G $n)) (G $m) from rfl]; simp only [G, sp.body.go_line, fst', snd']))
macro "rg" "[" hs:Lean.Parser.Tactic.simpLemma,* "]" : tactic => `(tactic| rl [Eg, $hs,*])
macro "tg" "[" hs:Lean.Parser.Tactic.simpLemma,* "]" : tactic => `(tactic| (constructor <;> (try rg [$hs,*]) <;> (try rfl)))

/-- Since the body began only the variables and the window were written. -/
structure Dg (A : Sq.Out xi) (tb rb db vb : block) (s : List UInt8) (m₁ m : mem) : Prop where
  step : Sq.Step A tb (fun _ => False) (fun b i => Span rb 8 4112 b i ∨ b = db ∨ b = vb) m₁ m
  win : ∃ a n, Win A tb rb s m a n

/-- What a return asks for. -/
abbrev Tg (xi : ExternalCalls) (ge : genv) (A : Sq.Out xi) (RR : val → mem → Prop) (e : env) (n : Nat) (le : temp_env) (m : mem) : Prop :=
  Go A ge sp.fn.go_line (G n) (fun _ _ => False) (fun _ _ => False) RR e le m

/-- The answer: `-1`, or the count with `*e` set. -/
structure Rg (ge : genv) (A : Sq.Out xi) (tb rb eb db vb : block) (s : List UInt8) (e : env) (m₁ : mem) (r : Homeros.Split.Go) (R : val → mem → Prop) : Prop where
  sql : r = .sql → ∀ m, Dg A tb rb db vb s m₁ m → ∃ m', Mem.free_list m (blocks_of_env ge e) = some m' ∧ R (.Vlong (lr (0 : Nat))) m'
  refused : r = .refused → ∀ m, Dg A tb rb db vb s m₁ m → ∃ m', Mem.free_list m (blocks_of_env ge e) = some m' ∧ R (.Vlong (lr (-1))) m'
  cut : ∀ n g, r = .cut n g → ∀ m m', Dg A tb rb db vb s m₁ m → Wrote eb 0 8 m m' → Mem.load .Mint64 m' eb (zOfInt (0 : Nat)) = some (.Vlong (lr g)) → ∃ m'', Mem.free_list m' (blocks_of_env ge e) = some m'' ∧ R (.Vlong (lr n)) m''
  room : ∀ m, Dg A tb rb db vb s m₁ m → Room m eb 0 8

theorem Dg.go {E : Env} {x : Xs} (h : Dg A tb rb db vb s m₁ m₀) (j : J A tb rb s E (Span rb 8 4112) m₀ x m) : Dg A tb rb db vb s m₁ m :=
  ⟨h.step.trans j.step (fun _ _ => id) fun _ _ _ => .inl, j.win⟩

/-- `return a;`, with variables in memory. -/
theorem go_rve {C : Fns} {E : Env} {I : Xs → mem → Prop} {f : function} {N B : temp_env → mem → Prop} {R : val → mem → Prop} {l : List (ident × V)} {x : Xs} (H : Runs A ge e C E I) (k : K E I l x le m) {a : expr} {v : V} (hv : cst (typeof a) f.fn_return (ev E (lk l) x a) = v) (hk : v.known)
    (h : ∃ m', Mem.free_list m (blocks_of_env ge e) = some m' ∧ R (val' E v) m') : Go A ge f (.Sreturn (some a)) N B R e le m := by
  obtain ⟨m', hf, h⟩ := h
  have ha := ev_ok H.fits (H.rx k.i) k.t a
  have hk' : (ev E (lk l) x a).known := by
    revert hk; rw [← hv]; generalize ev E (lk l) x a = w; cases w <;> first | exact fun _ => trivial | (unfold cst; split <;> first | contradiction | exact id)
  have hc := cst_ok (t := typeof a) (t' := f.fn_return) H.fits.sl (H.rx k.i).str (ha.known hk').2
  rw [hv] at hc
  exact go_ret (ha.known hk').1 (hc.known hk).1 hf h

theorem lv_tmp {i : ident} {t t' : type} {b : block} {o : ptrofs} (h : PTree.get i le = some (.Vptr b o)) : Exec.evalLvalue ge e le m (.Ederef (.Etempvar i t) t') = some (b, o, .Full) := by
  simp only [Exec.evalLvalue, Exec.evalExpr, h]

abbrev Lg (p z : Nat) : List (ident × V) := [(idOf 62, .r 0), (idOf 69, .l p), (idOf 12, .l z), (idOf 70, .r 1)]

variable {p z cnt : Nat} {r : Homeros.Split.Go} {RR : val → mem → Prop}

set_option maxRecDepth 100000 in
theorem g12 (H : RunG xi ge A tb rb eb sb s e) (F : Rg ge A tb rb eb db vb s e m₁ r RR) (hz : z ≤ s.length) (hs : s.length < 2 ^ 31) (hp : p ≤ z) (_ : cnt < 2 ^ 63) (d : Dg A tb rb db vb s m₁ m₀)
    (k : K (Eg rb eb sb) (Jg A tb rb eb sb s m₀) ((idOf 13, .q cnt) :: Lg p z) (lk []) le m) (T : r = .cut cnt (if p < z then p + 1 else z)) : Tg xi ge A RR e 12 le m := by
  gtm 12 13
  refine go_seq (go_seq (go_to (H m₀) k (l' := (idOf 224, .l (if p < z then p + 1 else z)) :: (idOf 13, .q cnt) :: Lg p z) (x' := lk []) ?_ fun le m k => ?_))
  · tg []
    all_goals simp
  have he : PTree.get (idOf 70) le = some (.Vptr eb (ofs 0)) := tmpv k.t (i := idOf 70) (v := .r 1) (by rg [])
  have hv : PTree.get (idOf 224) le = some (.Vlong (lr (if p < z then p + 1 else z : Nat))) := tmpv k.t (i := idOf 224) (v := .l _) (by rg [])
  have d' := d.go k.i
  obtain ⟨m', hst, hw, hl, -⟩ := store_ok .Mint64 (.Vlong (lr (if p < z then p + 1 else z : Nat))) (n := 8) (o := 0) rfl (F.room _ d') (by decide)
  refine go_asg (loc := eb) (o := ofs 0) (bf := .Full) (lv_tmp he) (eval_tmp hv) rfl (m' := m') ?_ ?_
  · show Mem.store _ _ _ (Ptrofs.unsigned _) _ = _
    rw [unsigned_ofs (by decide)]; exact hst
  have hc : PTree.get (idOf 13) le = some (.Vlong (lr cnt)) := tmpv k.t (i := idOf 13) (v := .q cnt) (by rg [])
  obtain ⟨m'', hf, hR⟩ := F.cut _ _ T _ _ d' hw hl
  exact go_s (go_ret (eval_tmp hc) rfl hf hR)

set_option maxRecDepth 100000 in
theorem g11 (H : RunG xi ge A tb rb eb sb s e) (F : Rg ge A tb rb eb db vb s e m₁ r RR) (hz : z ≤ s.length) (hs : s.length < 2 ^ 31) (hp : p ≤ z) (hn : cnt < 2 ^ 63) (d : Dg A tb rb db vb s m₁ m₀)
    (k : K (Eg rb eb sb) (Jg A tb rb eb sb s m₀) ((idOf 13, .q cnt) :: Lg p z) (lk []) le m) (T : r = if p < z ∧ ch s p ≠ 10 then .refused else .cut cnt (if p < z then p + 1 else z)) : Tg xi ge A RR e 11 le m := by
  gtm 11 12
  refine go_seq (go_cnd (H m₀) k (l' := (idOf 222, bi (decide (p < z) && decide (ch s p ≠ 10))) :: (idOf 13, .q cnt) :: Lg p z) (x' := lk []) (p := decide (p < z) && decide (ch s p ≠ 10)) ?_ ?_ (fun h le m' k => ?_) fun h le m' k => go_skip ?_)
  · tg []
  · rg []
  · rw [ite_eq_left (by simpa using h)] at T
    exact go_s (go_rve (H m₀) k (v := .q (-1)) (by rg [show sp.fn.go_line.fn_return = tsl from rfl]) trivial (F.refused T _ (d.go k.i)))
  · rw [ite_eq_right (by simpa using h)] at T
    exact g12 H F hz hs hp hn d ⟨k.t.keep (by rg []), k.i⟩ T

set_option maxRecDepth 100000 in
theorem g10 (H : RunG xi ge A tb rb eb sb s e) (F : Rg ge A tb rb eb db vb s e m₁ r RR) (hz : z ≤ s.length) (hs : s.length < 2 ^ 31) (hp : p ≤ z) (hn : cnt < 2 ^ 63) (d : Dg A tb rb db vb s m₁ m₀)
    (k : K (Eg rb eb sb) (Jg A tb rb eb sb s m₀) ((idOf 13, .q cnt) :: Lg p z) (lk []) le m)
    (T : r = let p4 := if p + 1 < z ∧ ch s p = 45 ∧ ch s (p + 1) = 45 then upto (fun c => c ≠ 10) s z p else p
      if p4 < z ∧ ch s p4 ≠ 10 then .refused else .cut cnt (if p4 < z then p4 + 1 else z)) : Tg xi ge A RR e 10 le m := by
  gtm 10 11
  refine go_seq (go_cnd (H m₀) k (l' := (idOf 220, bi (decide (p + 1 < z) && decide (ch s p = 45) && decide (ch s (p + 1) = 45))) :: (idOf 13, .q cnt) :: Lg p z) (x' := lk []) (p := decide (p + 1 < z) && decide (ch s p = 45) && decide (ch s (p + 1) = 45)) ?_ ?_ (fun h le m' k => ?_) fun h le m' k => go_skip ?_)
  · tg []
  · rg []
  · have hh : p + 1 < z ∧ ch s p = 45 ∧ ch s (p + 1) = 45 := by simpa [and_assoc] using h
    dsimp only at T; rw [ite_eq_left hh] at T
    refine go_scanw (H m₀) (s := s) (z := z) hp (P := fun c => c ≠ 10) (L := fun j => (idOf 13, .q cnt) :: Lg j z) (M := fun j => (idOf 216, bi (decide (j < z) && decide (ch s j ≠ 10))) :: (idOf 13, .q cnt) :: Lg j z) ⟨k.t.keep (by rg []), k.i⟩ (fun j h1 h2 => ⟨?_, ?_⟩) (fun j h1 h2 => ?_) fun le m k => ?_
    · tg []
    · rg []
    · tg []
    · exact g11 H F hz hs (upto_le hp) hn d ⟨k.t.keep (by rg []), k.i⟩ T
  · have hh : ¬ (p + 1 < z ∧ ch s p = 45 ∧ ch s (p + 1) = 45) := by simpa [and_assoc] using h
    dsimp only at T; rw [ite_eq_right hh] at T
    exact g11 H F hz hs hp hn d ⟨k.t.keep (by rg []), k.i⟩ T

set_option maxRecDepth 100000 in
theorem g9 (H : RunG xi ge A tb rb eb sb s e) (F : Rg ge A tb rb eb db vb s e m₁ r RR) (hz : z ≤ s.length) (hs : s.length < 2 ^ 31) (hp : p ≤ z) (hn : cnt < 2 ^ 63) (d : Dg A tb rb db vb s m₁ m₀)
    (k : K (Eg rb eb sb) (Jg A tb rb eb sb s m₀) ((idOf 13, .q cnt) :: Lg p z) (lk []) le m)
    (T : r = let p3 := upto isBlank s z p; let p4 := if p3 + 1 < z ∧ ch s p3 = 45 ∧ ch s (p3 + 1) = 45 then upto (fun c => c ≠ 10) s z p3 else p3
      if p4 < z ∧ ch s p4 ≠ 10 then .refused else .cut cnt (if p4 < z then p4 + 1 else z)) : Tg xi ge A RR e 9 le m := by
  gtm 9 10
  refine go_seq (go_scanw (H m₀) (s := s) (z := z) hp (P := isBlank) (L := fun j => (idOf 13, .q cnt) :: Lg j z) (M := fun j => (idOf 213, bi (decide (j < z) && isBlank (ch s j))) :: (idOf 13, .q cnt) :: Lg j z) k (fun j h1 h2 => ⟨?_, ?_⟩) (fun j h1 h2 => ?_) fun le m k => ?_)
  · tg []
  · rg []
  · tg []
  · exact g10 H F hz hs (upto_le hp) hn d ⟨k.t.keep (by rg []), k.i⟩ T

/-! ## The digits -/

theorem num_lt (l : List UInt8) (h : ∀ c ∈ l, isDigit c.toNat) : Split.num l < 2 ^ 63 := by
  have : ∀ (l : List UInt8) n, (∀ c ∈ l, isDigit c.toNat) → n < 2 ^ 63 → l.foldl (fun n c => if n > (2 ^ 63 - 10) / 10 then 2 ^ 63 - 1 else n * 10 + (c.toNat - 48)) n < 2 ^ 63 := by
    intro l
    induction l with
    | nil => exact fun _ _ h => h
    | cons c l ih =>
      intro n hc h
      have hc' := hc c (.head _)
      simp only [isDigit, Bool.and_eq_true, decide_eq_true_eq] at hc'
      exact ih _ (fun c h => hc c (.tail _ h)) (by dsimp only; split <;> omega)
  unfold Split.num; exact this l 0 h (by decide)

/-- match_num (outside): the number that the digits from `*p` to the end write, and `*p` set. -/
def numSpec (A : Sq.Out xi) (tb vb db : block) (l : List UInt8) : FunSpec where
  pre args m := args = [.Vptr vb (ofs 0), .Vptr db (ofs l.length)] ∧ A.conn m tb ∧ Sq.Mine A tb m vb ∧ Sq.Mine A tb m db ∧ vb ≠ db ∧ Room m vb 0 8 ∧ ld8 m vb (.Vptr db (ofs 0)) ∧ Held m db 0 l ∧ l ≠ [] ∧ ∀ c ∈ l, isDigit c.toNat
  post _ m t v m' := A.acts t = [] ∧ v = .Vlong (lr (Split.num l)) ∧ Sq.Step A tb (fun _ => False) (Span vb 0 8) m m'

theorem J.anew {x : Xs} (j : Jg A tb rb eb sb s m₀ x m) {W : block → Z → Prop} (st : Sq.Step A tb (fun _ => False) W m m') (h1 : ∀ i, ¬ W rb i) (h2 : ∀ i, ¬ W sb i) : Jg A tb rb eb sb s m' x m' := by
  obtain ⟨a, n, w⟩ := j.win
  have hs := j.st (show 0 < 9 by decide)
  exact ⟨⟨fun _ _ _ h => (nomatch h), hs.1.held st j.rx.str id fun i _ => h2 i⟩, .refl st.conn, ⟨a, n, w.keep st fun i _ => h1 i⟩, fun _ _ _ h => (nomatch h), fun _ => ⟨hs.1.step st, hs.2⟩⟩

/-- The two variables, and where they are. -/
structure Lv (A : Sq.Out xi) (tb rb sb db vb : block) (e : env) (m₁ : mem) : Prop where
  gd : PTree.get (idOf 88) e = some (db, .Tarray tschar (zOfInt 24) at0)
  gv : PTree.get (idOf 9) e = some (vb, tptr tschar)
  n81 : PTree.get (idOf 81) e = none
  md : Sq.Mine A tb m₁ db
  mv : Sq.Mine A tb m₁ vb
  rd : Room m₁ db 0 24
  rv : Room m₁ vb 0 8
  dr : db ≠ rb
  vr : vb ≠ rb
  ds : db ≠ sb
  vs : vb ≠ sb
  dv : vb ≠ db

theorem Dg.add (d : Dg A tb rb db vb s m₁ m) {W : block → Z → Prop} (st : Sq.Step A tb (fun _ => False) W m m') (h1 : ∀ i, ¬ W rb i) (h2 : ∀ b i, W b i → b = db ∨ b = vb) : Dg A tb rb db vb s m₁ m' := by
  obtain ⟨a, n, w⟩ := d.win
  exact ⟨d.step.trans st (fun _ _ => id) fun b i _ h => .inr (h2 b i h), a, n, w.keep st fun i _ => h1 i⟩

/-- The digits, as far as they are kept. -/
abbrev dig (s : List UInt8) (p1 p : Nat) : List UInt8 := (s.drop p1).take (min 24 (p - p1))

theorem dig_len {p1 p : Nat} (h : p1 ≤ p) (h' : p ≤ s.length) : (dig s p1 p).length = min 24 (p - p1) := by rw [List.length_take, List.length_drop]; omega

set_option maxRecDepth 100000 in
theorem g8 (H : RunG xi ge A tb rb eb sb s e) (F : Rg ge A tb rb eb db vb s e m₁ r RR) (L : Lv A tb rb sb db vb e m₁) (hM : ∀ l, Calls xi ge (idOf 81) [tptr (tptr tschar), tptr tschar] tsl (numSpec A tb vb db l))
    (hz : z ≤ s.length) (hs : s.length < 2 ^ 31) (hp : p ≤ z) (d : Dg A tb rb db vb s m₁ m₀) {l : List UInt8} (hh : Held m₀ db 0 l) (hl : l.length ≤ 24) (hd : ∀ c ∈ l, isDigit c.toNat) (hv : ld8 m₀ vb (.Vptr db (ofs 0)))
    (k : K (Eg rb eb sb) (Jg A tb rb eb sb s m₀) ((idOf 5, .l l.length) :: Lg p z) (lk []) le m)
    (T : r = let p3 := upto isBlank s z p; let p4 := if p3 + 1 < z ∧ ch s p3 = 45 ∧ ch s (p3 + 1) = 45 then upto (fun c => c ≠ 10) s z p3 else p3
      if p4 < z ∧ ch s p4 ≠ 10 then .refused else .cut (if l = [] then 1 else Split.num l) (if p4 < z then p4 + 1 else z)) : Tg xi ge A RR e 8 le m := by
  gtm 8 9
  have d' := d.go k.i
  refine go_seq (go_seq (go_s (go_ifb (p := decide (l.length ≠ 0)) (tr_ok (ev_ok (H m₀).fits ((H m₀).rx k.i) k.t _) ?_) (fun h => ?_) fun h => ?_)))
  · rg []
  · have h : l ≠ [] := by rintro rfl; simp at h
    rw [ite_eq_right h] at T
    have md := L.md.step d.step
    have mv := L.mv.step d.step
    have nv : ∀ {n} i, Within 0 n i → ¬ Span rb 8 4112 vb i := fun i _ hs => L.vr hs.1
    have nd : ∀ {n} i, Within 0 n i → ¬ Span rb 8 4112 db i := fun i _ hs => L.dr hs.1
    refine go_seq (go_s (go_call (vargs := [.Vptr vb (ofs 0), .Vptr db (ofs l.length)]) (hM l) L.n81 (argsC (v := .Vptr vb (ofs 0)) (eval_addr L.gv) rfl (args1 (v := .Vptr db (ofs l.length)) ?_ rfl))
      ⟨rfl, k.i.step.conn, mv.step k.i.step, md.step k.i.step, L.dv, L.mv.room d'.step L.rv id, mv.load (n := 8) k.i.step hv rfl id nv, md.held k.i.step hh id nd, h, hd⟩ fun t v m' q => ?_))
    · refine eval_bin (eval_array L.gd) (w := .Vlong (lr l.length)) (eval_tmp (tmpv k.t (i := idOf 5) (v := .l l.length) (by rg []))) ?_
      refine (rfl : _ = some (Common.Values.val.Vptr db (Ptrofs.add (ofs 0) (Ptrofs.mul (Ptrofs.repr (zOfInt 1)) (Ptrofs.of_int64 (lr l.length)))))).trans ?_
      have := plus_ofs (o := 0) (i := l.length)
      rw [show Ptrofs.add (ofs 0) _ = _ from this, Nat.zero_add]
    · obtain ⟨hq, rfl, st⟩ := q
      have hr : ∀ i, ¬ Span vb 0 8 rb i := fun i hs => L.vr hs.1.symm
      have hs' : ∀ i, ¬ Span vb 0 8 sb i := fun i hs => L.vs hs.1.symm
      refine ⟨hq, ?_⟩
      have k' : K (Eg rb eb sb) (Jg A tb rb eb sb s m') ((idOf 212, .q (Split.num l)) :: (idOf 5, .l l.length) :: Lg p z) (lk []) (set_opttemp (some (idOf 212)) (.Vlong (lr (Split.num l))) le) m' :=
        ⟨k.t.put (.inr ⟨rfl, by have := num_lt l hd; show -2 ^ 63 ≤ ((Split.num l : Nat) : Int) ∧ ((Split.num l : Nat) : Int) < 2 ^ 63; omega⟩), k.i.anew st hr hs'⟩
      refine go_to (H m') k' (l' := (idOf 211, .q (Split.num l)) :: Lg p z) (x' := lk []) ?_ fun le m k => go_to (H m') k (l' := (idOf 13, .q (Split.num l)) :: Lg p z) (x' := lk []) ?_ fun le m k => ?_
      · tg []
      · tg []
      · exact g9 H F hz hs hp (num_lt l hd) (d'.add st hr fun b i h => .inr h.1) k T
  · have h : l = [] := by simpa using h
    rw [ite_eq_left h] at T
    refine go_to (H m₀) k (l' := (idOf 211, .q (1 : Nat)) :: Lg p z) (x' := lk []) ?_ fun le m k => go_to (H m₀) k (l' := (idOf 13, .q (1 : Nat)) :: Lg p z) (x' := lk []) ?_ fun le m k => ?_
    · tg []
    · tg []
    · exact g9 H F hz hs hp (by decide) d k T

set_option maxRecDepth 100000 in
theorem g7 (H : RunG xi ge A tb rb eb sb s e) (F : Rg ge A tb rb eb db vb s e m₁ r RR) (L : Lv A tb rb sb db vb e m₁) (hM : ∀ l, Calls xi ge (idOf 81) [tptr (tptr tschar), tptr tschar] tsl (numSpec A tb vb db l))
    (hz : z ≤ s.length) (hs : s.length < 2 ^ 31) (hp : p ≤ z) (d : Dg A tb rb db vb s m₁ m₀) {l : List UInt8} (hh : Held m₀ db 0 l) (hl : l.length ≤ 24) (hd : ∀ c ∈ l, isDigit c.toNat)
    (k : K (Eg rb eb sb) (Jg A tb rb eb sb s m₀) ((idOf 5, .l l.length) :: Lg p z) (lk []) le m)
    (T : r = let p3 := upto isBlank s z p; let p4 := if p3 + 1 < z ∧ ch s p3 = 45 ∧ ch s (p3 + 1) = 45 then upto (fun c => c ≠ 10) s z p3 else p3
      if p4 < z ∧ ch s p4 ≠ 10 then .refused else .cut (if l = [] then 1 else Split.num l) (if p4 < z then p4 + 1 else z)) : Tg xi ge A RR e 7 le m := by
  gtm 7 8
  have d' := d.go k.i
  refine go_seq (go_s (wp_vset (c := Mptr) (n := 8) (v := .Vptr db (ofs 0)) L.gv rfl rfl (L.mv.room d'.step L.rv id) (eval_array L.gd) rfl fun m' hw hst => ⟨A.nil, rfl, ?_⟩))
  have mv := L.mv.step d'.step
  have md := L.md.step d.step
  have st := Sq.Step.wrote k.i.step.conn hw mv.ne mv.own
  have hr : ∀ i, ¬ Span vb 0 8 rb i := fun i hs => L.vr hs.1.symm
  exact g8 H F L hM hz hs hp (d'.add st hr fun b i h => .inr h.1) ((md.step k.i.step).held st (md.held k.i.step hh id fun i _ hs => L.dr hs.1) id fun i _ hs => L.dv hs.1.symm) hl hd
    (Mem.load_store_same _ _ _ _ _ _ hst) ⟨k.t, k.i.anew st hr fun i hs => L.vs hs.1.symm⟩ T

theorem take_next (l : List UInt8) {k n : Nat} (h : k < n) (hk : k < l.length) : l.take (min n (k + 1)) = l.take k ++ [l[k]] := by
  rw [show min n (k + 1) = k + 1 by omega, List.take_succ_eq_append_getElem hk]

theorem cast_char (c : UInt8) (hc : c.toNat < 128) {m : mem} {t : type} (ht : t = tint ∨ t = tschar) : sem_cast (.Vint (ir c.toNat)) t tschar m = some (.Vint (ir c.toNat)) := by
  have key : ∀ n : Fin 128, bv32 (Lib.Integers.Int.sign_ext (zOfInt 8) (ir (n.val : Nat))) = bv32 (ir (n.val : Nat)) := by decide +kernel
  have := bv32_inj.1 (key ⟨c.toNat, hc⟩)
  rcases ht with rfl | rfl <;> exact congrArg (fun x => some (Common.Values.val.Vint x)) this

set_option maxRecDepth 100000 in
set_option maxHeartbeats 1000000 in
theorem g6 (H : RunG xi ge A tb rb eb sb s e) (F : Rg ge A tb rb eb db vb s e m₁ r RR) (L : Lv A tb rb sb db vb e m₁) (hM : ∀ l, Calls xi ge (idOf 81) [tptr (tptr tschar), tptr tschar] tsl (numSpec A tb vb db l))
    (hz : z ≤ s.length) (hs : s.length < 2 ^ 31) (hp : p ≤ z) (d : Dg A tb rb db vb s m₁ m₀)
    (k : K (Eg rb eb sb) (Jg A tb rb eb sb s m₀) ((idOf 5, .l 0) :: Lg p z) (lk []) le m)
    (T : r = let p2 := upto isDigit s z p; let p3 := upto isBlank s z p2; let p4 := if p3 + 1 < z ∧ ch s p3 = 45 ∧ ch s (p3 + 1) = 45 then upto (fun c => c ≠ 10) s z p3 else p3
      if p4 < z ∧ ch s p4 ≠ 10 then .refused else .cut (if p = p2 then 1 else Split.num (dig s p p2)) (if p4 < z then p4 + 1 else z)) : Tg xi ge A RR e 6 le m := by
  gtm 6 7
  refine go_seq (go_loop (I := fun n le m => ∃ j m₀, n = z - j ∧ p ≤ j ∧ j ≤ z ∧ upto isDigit s z j = upto isDigit s z p ∧ Dg A tb rb db vb s m₁ m₀ ∧ Held m₀ db 0 (dig s p j) ∧ (∀ c ∈ dig s p j, isDigit c.toNat) ∧ K (Eg rb eb sb) (Jg A tb rb eb sb s m₀) ((idOf 5, .l (min 24 (j - p))) :: Lg j z) (lk []) le m)
    (J := fun n le m => ∃ j m₀, n = z - j ∧ p ≤ j ∧ j < z ∧ upto isDigit s z (j + 1) = upto isDigit s z p ∧ Dg A tb rb db vb s m₁ m₀ ∧ Held m₀ db 0 (dig s p (j + 1)) ∧ (∀ c ∈ dig s p (j + 1), isDigit c.toNat) ∧ K (Eg rb eb sb) (Jg A tb rb eb sb s m₀) ((idOf 5, .l (min 24 (j + 1 - p))) :: Lg j z) (lk []) le m) ?_ ?_
    ⟨p, m₀, rfl, Nat.le_refl _, hp, rfl, d, by rw [show dig s p p = [] by simp [dig]]; exact Held.nil _ _ _, by simp [dig], by rw [Nat.sub_self]; exact k⟩)
  · rintro n le m ⟨j, m₀, rfl, h1, h2, hu, d, hh, hd, k⟩
    have hlen := dig_len (s := s) h1 (Nat.le_trans h2 hz)
    have hq := upto.eq_def isDigit s z j
    have d' := d.go k.i
    have md := L.md.step d.step
    have md' := md.step k.i.step
    have hh' := md.held k.i.step hh id fun i _ hs => L.dr hs.1
    have hsv : 0 < (Eg rb eb sb).sl.length := show 0 < 9 by decide
    have stop : ∀ le m, upto isDigit s z j = j → K (Eg rb eb sb) (Jg A tb rb eb sb s m₀) ((idOf 5, .l (min 24 (j - p))) :: Lg j z) (lk []) le m → Tg xi ge A RR e 7 le m := by
      intro le m h k
      rw [← hu, h] at T
      refine g7 H F L hM hz hs h2 d hh (by omega) hd (by rw [hlen]; exact k) ?_
      rw [T]; dsimp only
      have : (dig s p j = []) = (p = j) := by rw [← List.length_eq_zero_iff, hlen]; exact propext (by omega)
      simp only [this]
    by_cases hj : j < z
    · have hjs : j < s.length := by omega
      refine go_seq (go_seq (go_to (H m₀) k (l' := (idOf 209, bi (isDigit (ch s j))) :: (idOf 65, .i (ch s j)) :: (idOf 5, .l (min 24 (j - p))) :: Lg j z) (x' := lk []) ?_ fun le m k => go_ifb (p := isDigit (ch s j)) (tr_ok (ev_ok (H m₀).fits ((H m₀).rx k.i) k.t _) ?_) (fun h => go_skip ?_) fun h => go_break ?_))
      · tg [hj]
      · rg []
      · rw [ite_eq_left hj, ite_eq_left h, hu] at hq
        have hc : ch s j = (s[j].toNat : Int) := by unfold ch; rw [dite_eq_left hjs]
        rw [hc] at h k
        have h' : s[j].toNat ≤ 57 := by simp only [isDigit, Bool.and_eq_true, decide_eq_true_eq] at h; omega
        have d' := d.go k.i
        have md' := md.step k.i.step
        have hh' := md.held k.i.step hh id fun i _ hs => L.dr hs.1
        have next : j - p < 24 → dig s p (j + 1) = dig s p j ++ [s[j]] := fun h24 => by
          have := take_next (s.drop p) (k := j - p) (n := 24) h24 (by rw [List.length_drop]; omega)
          simp only [dig]
          rw [show j + 1 - p = j - p + 1 by omega, this, show min 24 (j - p) = j - p by omega]
          congr 2; rw [List.getElem_drop]; congr 1; omega
        refine go_s (go_if (b := decide (min 24 (j - p) < 24)) (eval_bin (v := .Vlong (lr (min 24 (j - p) : Nat))) (w := .Vlong (lr (24 : Nat))) (eval_tmp (tmpv k.t (i := idOf 5) (v := .l (min 24 (j - p))) (by rg []))) rfl ?_) rfl (fun h24 => ?_) fun h24 => go_skip ?_)
        · exact congrArg (fun b => some (Val.of_bool b)) (lr_ltu (by omega) (by omega))
        · have h24 : j - p < 24 := by simp at h24; omega
          refine go_seq (go_to (H m₀) k (l' := (idOf 210, .l (j - p)) :: (idOf 65, .i s[j].toNat) :: (idOf 5, .l (min 24 (j + 1 - p))) :: Lg j z) (x' := lk []) ?_ fun le m k => ?_)
          · have e0 : min 24 (j - p) = j - p := by omega
            have e1 : min 24 (j + 1 - p) = j - p + 1 := by omega
            rw [e0, e1]; tg []
          have d' := d.go k.i
          have md' := md.step k.i.step
          have hh' := md.held k.i.step hh id fun i _ hs => L.dr hs.1
          have hl : (dig s p j).length = j - p := by rw [hlen]; omega
          obtain ⟨m', hst, hw, hd1⟩ := store8 (o := j - p) s[j] (fun i hi => L.md.room d'.step L.rd id i (by unfold Within at *; omega)) 
          rw [show sval s[j] = (s[j].toNat : Int) from ite_eq_left (by omega)] at hst
          have st := Sq.Step.wrote k.i.step.conn hw md'.ne md'.own
          have hr : ∀ i, ¬ Span db (j - p) 1 rb i := fun i hs => L.dr hs.1.symm
          refine go_asg (loc := db) (o := ofs (j - p)) (bf := .Full) (v2 := .Vint (ir s[j].toNat)) (v := .Vint (ir s[j].toNat)) (m' := m') ?_ ?_ ?_ ?_
            ⟨j, m', rfl, h1, hj, hq.symm, d'.add st hr fun b i h => .inl h.1, ?_, ?_, ⟨k.t.keep (by rg []), k.i.anew st hr fun i hs => L.ds hs.1.symm⟩⟩
          · have h1 : Exec.evalExpr ge e le m (.Ebinop .Oadd (.Evar (idOf 88) (.Tarray tschar (zOfInt 24) at0)) (tmp 210 tulong) (tptr tschar)) = some (.Vptr db (ofs (j - p))) := by
              refine eval_bin (eval_array L.gd) (w := .Vlong (lr (j - p : Nat))) (eval_tmp (tmpv k.t (i := idOf 210) (v := .l (j - p)) (by rg []))) ?_
              refine (rfl : _ = some (Common.Values.val.Vptr db (Ptrofs.add (ofs 0) (Ptrofs.mul (Ptrofs.repr (zOfInt 1)) (Ptrofs.of_int64 (lr (j - p : Nat))))))).trans ?_
              have := plus_ofs (o := 0) (i := j - p)
              rw [show Ptrofs.add (ofs 0) _ = _ from this, Nat.zero_add]
            simp only [Exec.evalLvalue]; exact (by rw [h1] : (match Exec.evalExpr ge e le m (.Ebinop .Oadd (.Evar (idOf 88) (.Tarray tschar (zOfInt 24) at0)) (tmp 210 tulong) (tptr tschar)) with | some (.Vptr l o) => some (l, o, Cfrontend.Ctypes.bitfield.Full) | _ => none) = some (db, ofs (j - p), Cfrontend.Ctypes.bitfield.Full))
          · refine eval_cast (v := .Vint (ir s[j].toNat)) (eval_tmp (tmpv k.t (i := idOf 65) (v := .i s[j].toNat) (by rg []))) ?_
            exact cast_char s[j] (by omega) (by first | exact .inl rfl | exact .inr rfl)
          · exact cast_char s[j] (by omega) (by first | exact .inl rfl | exact .inr rfl)
          · show Mem.store _ _ _ (Ptrofs.unsigned _) _ = _
            rw [unsigned_ofs (by omega)]; exact hst
          · rw [next h24]
            exact (md'.held st hh' id fun i hi hs => by have := hs.2; unfold Within at *; omega).append (by rw [hl, Nat.zero_add]; exact hd1)
          · rw [next h24]; intro c hc; rcases List.mem_append.1 hc with hc | hc
            · exact hd c hc
            · cases List.mem_singleton.1 hc; exact h
        · have h24 : 24 ≤ j - p := by simp at h24; omega
          have e1 : min 24 (j + 1 - p) = min 24 (j - p) := by omega
          have : dig s p (j + 1) = dig s p j := by simp only [dig, e1]
          refine ⟨j, m₀, rfl, h1, hj, hq.symm, d, this ▸ hh, this ▸ hd, k.t.keep (by rw [e1]; rg []), k.i⟩
      · exact stop _ _ (by rw [hq, ite_eq_left hj, ite_eq_right (by simp [h])]) ⟨k.t.keep (by rg []), k.i⟩
    · refine go_seq (go_seq (go_to (H m₀) k (l' := (idOf 209, bi false) :: (idOf 5, .l (min 24 (j - p))) :: Lg j z) (x' := lk []) ?_ fun le m k => go_ifb (p := false) (tr_ok (ev_ok (H m₀).fits ((H m₀).rx k.i) k.t _) ?_) (fun h => nomatch h) fun h => go_break ?_))
      · tg [hj]
      · rg []
      · exact stop _ _ (by rw [hq, ite_eq_right hj]) ⟨k.t.keep (by rg []), k.i⟩
  · rintro n le m ⟨j, m₀, rfl, h1, h2, hu, d, hh, hd, k⟩
    refine go_to (H m₀) k (l' := (idOf 5, .l (min 24 (j + 1 - p))) :: Lg (j + 1) z) (x' := lk []) ?_ fun le m k => ⟨z - (j + 1), by omega, j + 1, m₀, rfl, by omega, h2, hu, d, hh, hd, k⟩
    tg []

end Homeros.Reader.Sp
