import HomerosProof.PGo2

/-! # `add`: a batch put behind the others -/

namespace Homeros.Reader.Sp

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source
open Homeros.Split
open Homeros.Reader.Sv (nullP ld8)
open Homeros.Reader.Sq (ev_neg ev_ci Dat vp cp notP)

variable {xi : ExternalCalls} {ge : genv} {A : Sq.Out xi} {tb rb ob vb : block} {s : List UInt8} {e : env} {le : temp_env} {m m' m₀ m₁ : mem}

/-! ## The batches in memory -/

abbrev tB : type := .Tstruct (idOf 11) at0
abbrev tBs : type := .Tstruct (idOf 16) at0

structure LayB (ge : genv) : Prop where
  a : Fld ge tB (idOf 4) 0
  z : Fld ge tB (idOf 12) 8
  count : Fld ge tB (idOf 13) 16
  pre : Fld ge tB (idOf 14) 24
  npre : Fld ge tB (idOf 15) 32
  size : sizeof ge.genv_cenv tB = zOfInt 40
  align : alignof_blockcopy ge.genv_cenv tB = zOfInt 8
  b : Fld ge tBs (idOf 6) 0
  n : Fld ge tBs (idOf 5) 8
  cap : Fld ge tBs (idOf 10) 16
set_option maxRecDepth 100000 in
theorem blay : LayB spge := ⟨fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl, rfl, rfl, fun _ _ => rfl, fun _ _ => rfl, fun _ _ => rfl⟩

/-- A `SqlBatch`: nothing put before it yet. -/
def enc1 (b : Batch) : List UInt8 := Homeros.le 8 b.a ++ (Homeros.le 8 b.z ++ (Homeros.le 8 b.count ++ (Homeros.le 8 0 ++ Homeros.le 8 0)))
def enc (bs : List Batch) : List UInt8 := bs.flatMap enc1
theorem enc1_len (b : Batch) : (enc1 b).length = 40 := by simp [enc1]
theorem enc_len (bs : List Batch) : (enc bs).length = 40 * bs.length := by
  induction bs with
  | nil => rfl
  | cons b bs ih => rw [enc, List.flatMap_cons, List.length_append, enc1_len]; show 40 + (enc bs).length = _; rw [ih, List.length_cons]; omega
theorem enc_snoc (bs : List Batch) (b : Batch) : enc (bs ++ [b]) = enc bs ++ enc1 b := by simp [enc]

/-- `SqlBatches` at the start of block `b`: the batches `bs` in `d`, which has room for `N`. -/
structure Bat (A : Sq.Out xi) (tb : block) (m : mem) (b : block) (d : Dat) (N : Nat) (bs : List Batch) : Prop where
  p : ld8 m b d.ptr
  n : Mem.load .Mint64 m b (zOfInt (8 : Nat)) = some (.Vlong (lr bs.length))
  cap : Mem.load .Mint64 m b (zOfInt (16 : Nat)) = some (.Vlong (lr N))
  room : Room m b 0 24
  mine : Sq.Mine A tb m b
  size : d.cap = 40 * N
  le : bs.length ≤ N
  some : ∀ q c, d = some (q, c) → A.Is m q c ∧ Held m q 0 (enc bs) ∧ Sq.Mine A tb m q ∧ q ≠ b

theorem Bat.step {F : block → Prop} {W : block → Z → Prop} {b : block} {d : Dat} {N : Nat} {bs : List Batch} (h : Bat A tb m b d N bs) (t : Sq.Step A tb F W m m') (hb : ¬ F b) (hF : ∀ q, d.gone q → ¬ F q) (hW : ∀ i, Within 0 24 i → ¬ W b i)
    (hQ : ∀ q i, d.gone q → ¬ W q i) : Bat A tb m' b d N bs where
  p := h.mine.load t h.p (n := 8) rfl hb fun i hi => hW i ⟨by have := hi.1; omega, by have := hi.2; omega⟩
  n := h.mine.load t h.n (n := 8) rfl hb fun i hi => hW i ⟨by have := hi.1; omega, by have := hi.2; omega⟩
  cap := h.mine.load t h.cap (n := 8) rfl hb fun i hi => hW i ⟨by have := hi.1; omega, by have := hi.2; omega⟩
  room := h.mine.room t h.room hb
  mine := h.mine.step t
  size := h.size
  le := h.le
  some q c e := by
    obtain ⟨h1, h2, h3, h4⟩ := h.some q c e
    have g : d.gone q := ⟨c, e⟩
    exact ⟨A.keep h1 t.thru (fun q => q.elim h3.own (hF _ g)) fun i w => (hQ _ i g w).elim, h3.held t h2 (hF _ g) fun i _ => hQ _ i g, h3.step t, h4⟩

/-- realloc (outside): what was there stays, in a block of `n` bytes; or NULL, and nothing happened. -/
def growSpec (A : Sq.Out xi) (tb : block) (d : Dat) (s : List UInt8) (n : Nat) : FunSpec where
  pre args m := args = [d.ptr, .Vlong (lr n)] ∧ A.conn m tb ∧ (∀ q c, d = some (q, c) → A.Is m q c ∧ Held m q 0 s ∧ Sq.Mine A tb m q ∧ s.length ≤ c) ∧ (d = none → s = []) ∧ 0 < n ∧ n < 2 ^ 64 ∧ d.cap ≤ n
  post _ m t v m' := A.acts t = [] ∧ ((v = nullP ∧ Sq.Step A tb (fun _ => False) (fun _ _ => False) m m') ∨
    (Sq.Step A tb d.gone (fun _ _ => False) m m' ∧ ∃ q, v = .Vptr q (ofs 0) ∧ Sq.Moved m d (some (q, n)) ∧ A.Is m' q n ∧ Held m' q 0 s ∧ Sq.Mine A tb m' q))

def addSpec (A : Sq.Out xi) (tb rb ob : block) (s : List UInt8) (d : Dat) (N : Nat) (bs : List Batch) (a z count : Nat) : FunSpec where
  pre args m := args = [.Vptr ob (ofs 0), .Vptr rb (ofs 0), .Vlong (lr a), .Vlong (lr z), .Vlong (lr count)] ∧ (∃ a n, Win A tb rb s m a n) ∧ a ≤ z ∧ z ≤ s.length ∧ count < 2 ^ 63 ∧ Bat A tb m ob d N bs ∧ ob ≠ rb ∧ ¬ d.gone rb ∧ bs.length < 2 ^ 32
  post _ m t v m' := A.acts t = [] ∧ (∃ a n, Win A tb rb s m' a n) ∧ ∃ d' N', Sq.Moved m d d' ∧ Sq.Step A tb d.gone (fun b i => Span rb 8 4112 b i ∨ Span ob 0 24 b i) m m' ∧
    ((v = .Vint (ir 0) ∧ Bat A tb m' ob d' N' (bs ++ part s a z count)) ∨ (v = .Vint (ir (-1)) ∧ Bat A tb m' ob d' N' bs))

/-! ## The function -/

/-- Nothing but the text is looked at; thing 1 is `*o`. -/
abbrev Ea (rb ob : block) : Env := { at_ := fun k => if k = 0 then (rb, 0) else (ob, 0), sk := fun _ => k0, fo := fun _ _ => none, var := fun _ => none, sid := k0, sb := k0, sl := [] }
abbrev Ja (A : Sq.Out xi) (tb rb ob : block) (s : List UInt8) := J A tb rb s (Ea rb ob) (Span rb 8 4112)

theorem runsA (h1 : PTree.get (idOf 64) e = none) (hB : Has xi ge A tb rb s k0 [] (idOf 64)) (m₀ : mem) : Runs A ge e (lexF s [] [idOf 64]) (Ea rb ob) (Ja A tb rb ob s m₀) :=
  lexRuns (E := Ea rb ob) ⟨fun k => by show (if k = 0 then (rb, 0) else (ob, 0)).2 < 2 ^ 32; split <;> exact (by decide : (0 : Nat) < 2 ^ 32), fun _ _ h => (nomatch h), fun _ _ _ _ h => (nomatch h), fun _ _ _ h => (nomatch h), fun h => (nomatch h), by show 0 < 1000; decide⟩
    rfl (fun _ _ => id) (by simp only [List.forall_mem_cons]; exact ⟨h1, nofun⟩) (by simp only [List.forall_mem_cons]; exact ⟨hB, nofun⟩) fun _ h => (nomatch h)

def Ad : Nat → statement | 0 => sp.body.add | n + 1 => snd' (Ad n)
macro "atm" n:num m:num : tactic => `(tactic| (show Go _ _ _ (Ad $n) _ _ _ _ _ _; rw [show Ad $n = .Ssequence (fst' (Ad $n)) (Ad $m) from rfl]; simp only [Ad, sp.body.add, fst', snd']))
macro "ra" "[" hs:Lean.Parser.Tactic.simpLemma,* "]" : tactic => `(tactic| rl [Ea, $hs,*])
macro "ta" "[" hs:Lean.Parser.Tactic.simpLemma,* "]" : tactic => `(tactic| (constructor <;> (try ra [$hs,*]) <;> (try rfl)))

abbrev oS : expr := .Ederef (tmp 83 (tptr tBs)) tBs
abbrev oB : expr := .Efield oS (idOf 6) (tptr tB)
abbrev oN : expr := .Efield oS (idOf 5) tulong
abbrev oC : expr := .Efield oS (idOf 10) tulong
abbrev vF (i : Nat) (t : type) : expr := .Efield (.Evar (idOf 84) tB) (idOf i) t

theorem eval_oS (g : PTree.get (idOf 83) le = some (.Vptr ob (ofs 0))) : Exec.evalExpr ge e le m oS = some (.Vptr ob (ofs 0)) := by simp only [Exec.evalExpr, g]; rfl
theorem eval_oF (g : PTree.get (idOf 83) le = some (.Vptr ob (ofs 0))) {i d : Nat} {t : type} {c : memory_chunk} (hF : Fld ge tBs (idOf i) d) (hc : access_mode t = .By_value c) (hd : d < 2 ^ 32) :
    Exec.evalExpr ge e le m (.Efield oS (idOf i) t) = Mem.load c m ob (zOfInt d) := by
  have := eval_fld (e := e) (le := le) (m := m) (x := oS) (o := 0) (t := t) hF rfl (eval_oS g) hc (by omega)
  rwa [Nat.zero_add] at this

/-- What the function knows of its arguments while it grows the array. -/
abbrev Ta (ob : block) (a z count : Nat) : List (ident × val) := [(idOf 83, .Vptr ob (ofs 0)), (idOf 4, .Vlong (lr a)), (idOf 12, .Vlong (lr z)), (idOf 13, .Vlong (lr count))]

variable {N B : temp_env → mem → Prop} {R : val → mem → Prop} {d : Dat} {cap a z count : Nat} {bs : List Batch}

theorem lr_mul (a b : Nat) : Lib.Integers.Int64.mul (lr a) (lr b) = lr (a * b : Nat) :=
  bv64_inj.1 (by rw [bv64_mul, bv64_lr, bv64_lr, bv64_lr]; exact (BitVec.ofNat_mul ..).symm)
theorem mul2 {x : Nat} : sem_binary_operation ge.genv_cenv .Omul (.Vint (ir 2)) tint (.Vlong (lr x)) tulong m = some (.Vlong (lr (2 * x : Nat))) := by
  rw [Exec.mul_il, signed_ir (show InInt 2 by omega)]
  exact congrArg (fun v => some (Common.Values.val.Vlong v)) (lr_mul 2 x)
theorem mul40 (L : LayB ge) {x : Nat} (g : PTree.get (idOf 10) le = some (.Vlong (lr x))) : Exec.evalExpr ge e le m (.Ebinop .Omul (tmp 10 tulong) (.Esizeof tB tulong) tulong) = some (.Vlong (lr (40 * x : Nat))) := by
  refine eval_bin (w := .Vlong (lr (40 : Nat))) (eval_tmp g) ?_ ?_
  · show some _ = _; rw [L.size]; rfl
  · exact (Exec.mul_ll ..).trans (by rw [lr_mul, Nat.mul_comm])

theorem eqll {i k : Nat} (hi : i < 2 ^ 64) (hk : k < 2 ^ 64) : sem_binary_operation ge.genv_cenv .Oeq (.Vlong (lr i)) tulong (.Vlong (lr k)) tulong m = some (Val.of_bool (decide (i = k))) :=
  (rfl : _ = some (Val.of_bool (Lib.Integers.Int64.eq (lr i) (lr k)))).trans (by rw [lr_eq hi hk])

theorem add1l (k : Nat) : sem_binary_operation ge.genv_cenv .Oadd (.Vlong (lr k)) tulong (.Vint (ir 1)) tint m = some (.Vlong (lr (k + 1 : Nat))) := by
  rw [Exec.add_li, signed_ir (show InInt 1 by omega), lr_add]; rfl

/-- The function's end, for its variables in memory. -/
abbrev Out (ge : genv) (e : env) (R : val → mem → Prop) (v : val) (m : mem) : Prop := ∃ m', Mem.free_list m (blocks_of_env ge e) = some m' ∧ R v m'

/-- The array grows when it is full. -/
theorem grow_ok (L : LayB ge) (e79 : PTree.get (idOf 79) e = none) (K : ∀ d s n, Calls xi ge (idOf 79) [vp, tulong] vp (growSpec A tb d s n)) (g : Tmp le (Ta ob a z count)) (hc : A.conn m tb) (h : Bat A tb m ob d cap bs) (hb : bs.length < 2 ^ 32)
    (hN : ∀ le' m' d' cap', Tmp le' (Ta ob a z count) → Bat A tb m' ob d' cap' bs → bs.length < cap' → Sq.Moved m d d' → Sq.Step A tb d.gone (Span ob 0 24) m m' → N le' m')
    (hR : ∀ m', Bat A tb m' ob d cap bs → Sq.Step A tb d.gone (Span ob 0 24) m m' → Out ge e R (.Vint (ir (-1))) m') : Go A ge sp.fn.add (fst' (Ad 3)) N B R e le m := by
  simp only [Ad, sp.body.add, fst', snd']
  have c64 : cap < 2 ^ 58 := by
    have := h.size
    cases d with
    | none => have : 0 = 40 * cap := this; omega
    | some x => have h2 := (A.size (h.some x.1 x.2 rfl).1).2; have : x.2 = 40 * cap := this; omega
  have eN : ∀ {m : mem} {le : temp_env}, PTree.get (idOf 83) le = some (.Vptr ob (ofs 0)) → Mem.load .Mint64 m ob (zOfInt (8 : Nat)) = some (.Vlong (lr bs.length)) → Exec.evalExpr ge e le m oN = some (.Vlong (lr bs.length)) := fun g h => (eval_oF g L.n rfl (by decide)).trans h
  have eC : ∀ {le : temp_env}, PTree.get (idOf 83) le = some (.Vptr ob (ofs 0)) → Exec.evalExpr ge e le m oC = some (.Vlong (lr cap)) := fun g => (eval_oF g L.cap rfl (by decide)).trans h.cap
  refine go_s (go_if (b := decide (bs.length = cap)) (eval_bin (eN g.head h.n) (eC g.head) (eqll (by omega) (by omega))) rfl (fun hf => ?_) fun hf => ?_)
  case refine_2 =>
    have hf := of_decide_eq_false hf
    have := h.le
    exact go_skip (hN _ _ _ _ g h (by omega) (.refl d) (.refl hc))
  have hf := of_decide_eq_true hf
  -- the new size
  obtain ⟨c, hc0, hcc, hcd, hset⟩ : ∃ c, 0 < c ∧ c < 2 ^ 34 ∧ cap < c ∧ ∀ {N : temp_env → mem → Prop}, N (PTree.set (idOf 195) (.Vlong (lr c)) le) m →
      Go A ge sp.fn.add (.Sifthenelse oC (skip1 (.Sset (idOf 195) (.Ecast (.Ebinop .Omul (ci 2 tint) oC tulong) tulong))) (skip1 (.Sset (idOf 195) (.Ecast (ci 16 tint) tulong)))) N B R e le m := by
    have hb : bool_val (.Vlong (lr cap)) (typeof oC) m = some (!decide (cap = (0 : Nat))) := (Exec.bool_ulong ..).trans (by rw [← lr_eq (by omega) (by omega)]; rfl)
    by_cases h0 : cap = 0
    · refine ⟨16, by omega, by omega, by omega, fun hq => go_ifb (p := false) ⟨_, eC g.head, by rw [hb, h0]; rfl⟩ nofun fun _ => go_s (go_set (eval_cast (v := .Vint (ir 16)) (by simp only [Exec.evalExpr]) rfl) hq)⟩
    · refine ⟨2 * cap, by omega, by omega, by omega, fun hq => go_ifb (p := true) ⟨_, eC g.head, by rw [hb, decide_eq_false h0]; rfl⟩ (fun _ => go_s (go_set (eval_cast (eval_bin (v := .Vint (ir 2)) rfl (eC g.head) mul2) rfl) hq)) nofun⟩
  refine go_seq (go_seq (go_s (hset ?_)))
  refine go_set (eval_tmp (temps_gss _ _ _)) ?_
  have g2 := (g.set (idOf 195) (.Vlong (lr c)) rfl).put (idOf 10) (.Vlong (lr c)) rfl
  change Go A ge _ _ _ _ _ _ (PTree.set (idOf 10) _ (PTree.set (idOf 195) _ _)) _
  revert g2; generalize PTree.set (idOf 10) _ (PTree.set (idOf 195) _ _) = le2; intro g2
  have eB : Exec.evalExpr ge e le2 m oB = some d.ptr := (eval_oF g2.tail.head L.b rfl (by decide)).trans h.p
  have hs := h.size
  refine go_seq (go_seq (go_s (go_call (K d (enc bs) (40 * c)) e79 (argsC eB (Dat.cast (m := m)) (args1 (mul40 L g2.head) rfl)) ⟨rfl, hc, fun q c' e' => ?_, fun e' => ?_, by omega, by omega, by omega⟩ ?_)))
  · obtain ⟨h1, h2, h3, -⟩ := h.some q c' e'
    subst e'; have : c' = 40 * cap := hs
    exact ⟨h1, h2, h3, by rw [enc_len]; omega⟩
  · subst e'; have : 0 = 40 * cap := hs
    exact List.eq_nil_of_length_eq_zero (by rw [enc_len]; omega)
  rintro t1 v m1 ⟨a1, h4⟩
  refine ⟨a1, go_set (eval_tmp (temps_gss _ _ _)) ?_⟩
  have g4 := (g2.set (idOf 196) v rfl).put (idOf 6) v rfl
  change Go A ge _ _ _ _ _ _ (PTree.set (idOf 6) v (PTree.set (idOf 196) v le2)) _
  revert g4; generalize PTree.set (idOf 6) v (PTree.set (idOf 196) v le2) = le4; intro g4
  have nb : ¬ d.gone ob := fun ⟨c, e⟩ => (h.some ob c e).2.2.2 rfl
  rcases h4 with ⟨rfl, s1⟩ | ⟨s1, q, rfl, mv, is, hd, mq⟩
  · refine go_seq (go_s (go_if (b := true) (eval_un (eval_tmp g4.head) rfl) rfl (fun _ => go_s ?_) nofun))
    obtain ⟨m', hm, hr⟩ := hR m1 (h.step s1 id (fun _ _ => id) (fun _ _ => id) (fun _ _ _ => id)) (s1.mono (fun _ _ => False.elim) fun _ _ _ => False.elim)
    exact go_ret ev_neg rfl hm hr
  have vb := s1.valid h.mine.valid
  have hqb : q ≠ ob := fun e => (mv q _ rfl).elim (fun g => nb (e ▸ g)) fun n => n (e ▸ h.mine.valid)
  have r1 := h.mine.room s1 h.room nb
  have b1 := h.mine.step s1
  refine go_seq (go_s (go_if (b := false) (eval_un (eval_tmp g4.head) (notP (A.room is) (by omega))) rfl nofun fun _ => go_skip ?_))
  have eS := eval_oS (ge := ge) (e := e) (m := m1) g4.tail.tail.head
  refine go_seq (go_s (wp_sfld (n := 8) L.b rfl eS rfl rfl rfl (fun i hi => r1 i ⟨by have := hi.1; omega, by have := hi.2; omega⟩) (by omega) (eval_tmp g4.head) rfl rfl fun m2 w2 l2 => ⟨A.nil, rfl, ?_⟩))
  have eS := eval_oS (ge := ge) (e := e) (m := m2) g4.tail.tail.head
  refine wp_sfld (n := 8) L.cap rfl eS rfl rfl rfl (fun i hi => (r1.keep w2) i ⟨by have := hi.1; omega, by have := hi.2; omega⟩) (by omega) (eval_tmp g4.tail.head) rfl rfl fun m3 w3 l3 => ⟨A.nil, rfl, ?_⟩
  have s2 := Sq.Step.wrote s1.conn w2 b1.ne b1.own
  have b2 := b1.step s2
  have s3 := Sq.Step.wrote s2.conn w3 b2.ne b2.own
  have fq : ∀ {o n}, ∀ i, ¬ Span ob o n q i := fun i h => hqb h.1
  refine hN _ _ (some (q, 40 * c)) c g4.tail.tail ?_ (by omega) mv (((s1.mono (W' := Span ob 0 24) (fun _ _ => id) (fun _ _ _ => False.elim)).trans s2 (fun _ _ => False.elim) fun _ i _ h => ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩).trans s3
    (fun _ _ => False.elim) fun _ i _ h => ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩)
  exact {
    p := w3.load (c := .Mint64) (o := 0) l2 (n := 8) rfl fun i hi h => by have := hi.2; have := h.2.1; omega
    n := w3.load (w2.load (h.mine.load s1 h.n (n := 8) rfl nb fun _ _ => id) (n := 8) rfl fun i hi h => by have := hi.1; have := h.2.2; omega) (n := 8) rfl fun i hi h => by have := hi.2; have := h.2.1; omega
    cap := l3
    room := (r1.keep w2).keep w3
    mine := b2.step s3
    size := rfl
    le := by omega
    some := fun q' c' e' => by
      cases e'
      exact ⟨A.keep (A.keep is s2.thru (fun q => q.elim mq.own id) fun i h => (fq i h).elim) s3.thru (fun q => q.elim (mq.step s2).own id) fun i h => (fq i h).elim, (mq.step s2).held s3 (mq.held s2 hd id fun i _ => fq i) id fun i _ => fq i, (mq.step s2).step s3, hqb⟩ }

/-- `x.i = a;` for a number of 8 bytes. -/
theorem wp_num {f : function} {Q : Post} {tS t : type} {i : ident} {d o : Nat} {b : block} {x : expr} {n : Nat} {a : expr} {w : val} (hF : Fld ge tS i d) (hx : typeof x = tS) (gx : Exec.evalExpr ge e le m x = some (.Vptr b (ofs o)))
    (hc : access_mode t = .By_value .Mint64) (hal : (o + d) % 8 = 0) (hr : Room m b (o + d) 8) (hf : o + d < 2 ^ 64) (hn : n < 2 ^ 64)
    (ha : Exec.evalExpr ge e le m a = some w) (hw : sem_cast w (typeof a) t m = some (.Vlong (lr n)))
    (hq : ∀ m', Wrote b (o + d) 8 m m' → Held m' b (o + d) (Homeros.le 8 n) → Mem.load .Mint64 m' b (zOfInt (o + d : Nat)) = some (.Vlong (lr n)) → Q.normal E0 e le m') : Wp xi ge f (.Sassign (.Efield x i t) a) Q e le m := by
  obtain ⟨m', hs, hW, hL, -⟩ := store_ok .Mint64 (.Vlong (lr n)) (n := 8) rfl hr hal
  refine wp_assign (lval_fld hF hx gx) ha hw ?_ (hq m' hW (Held.of_store64 hn hs) hL)
  simp only [Exec.assignLoc, typeof, hc]
  show Mem.store _ _ _ (Ptrofs.unsigned _) _ = _
  rw [unsigned_ofs hf]; exact hs

theorem ofs_mul40 (k : Nat) : Ptrofs.add (ofs 0) (Ptrofs.mul (Ptrofs.repr (zOfInt 40)) (Ptrofs.of_int64 (lr k))) = ofs (40 * k) := by
  apply bvp_inj.1
  rw [bvp_add, bvp_mul, bvp_repr, bvp_repr, bvp_of_int64, bv64_repr, bvp_repr, intOfZ_zOfInt, intOfZ_zOfInt, intOfZ_zOfInt, intOfZ_zOfInt, ← BitVec.ofInt_mul, ← BitVec.ofInt_add]; congr 1; omega

theorem div8 {n : Nat} (h : n % 8 = 0) : Exec.dividesBy (zOfInt 8) (zOfInt n) := by
  apply intOfZ_injective
  rw [intOfZ_mul]
  simp only [ZArith.BinInt.Z.div, intOfZ_zOfInt]
  show (n : Int) = 8 * Int.ediv (n : Int) 8
  have : (n : Int) = 8 * ((n : Int) / 8) := by omega
  exact this

abbrev aV : expr := .Evar (idOf 84) tB

theorem assign_B (L : LayB ge) {q : block} {k : Nat} {x : List memval} (hb : vb ≠ q) (hk : 40 * k < 2 ^ 64) (hl : Mem.loadbytes m vb (zOfInt (0 : Nat)) (zOfInt (40 : Nat)) = some x)
    (hs : Mem.storebytes m q (zOfInt (40 * k : Nat)) x = some m') : Exec.assignLoc ge.genv_cenv tB m q (ofs (40 * k)) (.Vptr vb (ofs 0)) .Full = some m' := by
  have h0 : Ptrofs.unsigned (ofs 0) = zOfInt (0 : Nat) := unsigned_ofs (by omega)
  have h1 : Ptrofs.unsigned (ofs (40 * k)) = zOfInt (40 * k : Nat) := unsigned_ofs hk
  have hok : Exec.copyOk ge.genv_cenv tB q (ofs (40 * k)) vb (ofs 0) := ⟨by rw [L.align, h0]; decide, by
    rw [L.align, h1]; exact div8 (by omega), .inl hb⟩
  show (if _ then (match Mem.loadbytes _ _ _ _ with | some bytes => _ | none => none) else none) = _
  rw [ite_eq_left hok, h0, h1, L.size, show zOfInt 40 = zOfInt (40 : Nat) from rfl, hl]
  exact hs

theorem lval_der {x : expr} {t : type} {b : block} {o : ptrofs} (h : Exec.evalExpr ge e le m x = some (.Vptr b o)) : Exec.evalLvalue ge e le m (.Ederef x t) = some (b, o, .Full) := by simp only [Exec.evalLvalue, h]

/-- The batch goes behind the others. -/
theorem push_ok (L : LayB ge) (ev : PTree.get (idOf 84) e = some (vb, tB)) (hv : Sq.Mine A tb m vb) (hr : Room m vb 0 40) (hvo : vb ≠ ob) (g : Tmp le (Ta ob a z count)) (hc : A.conn m tb) (h : Bat A tb m ob d cap bs) (hvd : ¬ d.gone vb) (hb : bs.length < cap)
    (ha : a < 2 ^ 64) (hz : z < 2 ^ 64) (hn : count < 2 ^ 64)
    (hR : ∀ m', Bat A tb m' ob d cap (bs ++ [⟨a, z, count⟩]) → Sq.Step A tb d.gone (fun b i => Span ob 0 24 b i ∨ b = vb) m m' → Out ge e R (.Vint (ir 0)) m') : Go A ge sp.fn.add (Ad 4) N B R e le m := by
  simp only [Ad, sp.body.add, snd']
  obtain ⟨q, rfl⟩ : ∃ q, d = some (q, 40 * cap) := by
    have := h.size
    cases d with
    | none => have : 0 = 40 * cap := this; omega
    | some x => exact ⟨x.1, by have : x.2 = 40 * cap := this; rw [← this]⟩
  obtain ⟨is, hd, mq, hqo⟩ := h.some q _ rfl
  have hqv : vb ≠ q := fun e => hvd ⟨_, by rw [e]⟩
  have c64 := (A.size is).2
  have eV : ∀ {m}, Exec.evalExpr ge e le m aV = some (.Vptr vb (ofs 0)) := by intro m; simp only [Exec.evalExpr, lval_var ev]; rfl
  have cut : ∀ {m b o n t}, t ≥ o + n → Room m b 0 t → Room m b o n := fun h r i hi => r i ⟨by have := hi.1; omega, by have := hi.2; omega⟩
  refine go_seq (go_seq (go_seq (go_seq (go_seq (go_seq (go_seq (go_seq (go_s ?_))))))))
  refine wp_num L.a rfl eV rfl rfl (cut (by omega) hr) (by omega) ha (eval_tmp g.tail.head) rfl fun m1 w1 h1 _ => ⟨A.nil, rfl, ?_⟩
  refine wp_num L.z rfl eV rfl rfl (cut (by omega) (hr.keep w1)) (by omega) hz (eval_tmp g.tail.tail.head) rfl fun m2 w2 h2 _ => ⟨A.nil, rfl, ?_⟩
  refine wp_num L.count rfl eV rfl rfl (cut (by omega) ((hr.keep w1).keep w2)) (by omega) hn (eval_tmp g.tail.tail.tail.head) rfl fun m3 w3 h3 _ => ⟨A.nil, rfl, ?_⟩
  refine wp_num (n := 0) (w := .Vint (ir 0)) L.pre rfl eV rfl rfl (cut (by omega) (((hr.keep w1).keep w2).keep w3)) (by omega) (by omega) rfl rfl fun m4 w4 h4 _ => ⟨A.nil, rfl, ?_⟩
  refine wp_num (n := 0) (w := .Vint (ir 0)) L.npre rfl eV rfl rfl (cut (by omega) ((((hr.keep w1).keep w2).keep w3).keep w4)) (by omega) (by omega) rfl rfl fun m5 w5 h5 _ => ⟨A.nil, rfl, ?_⟩
  have sub : ∀ {o}, o + 8 ≤ 40 → ∀ b i, Span vb o 8 b i → Span vb 0 40 b i := fun h b i hi => ⟨hi.1, by have := hi.2.1; omega, by have := hi.2.2; omega⟩
  have w : Wrote vb 0 40 m m5 := (((((w1.mono (sub (by omega))).trans (w2.mono (sub (by omega)))).trans (w3.mono (sub (by omega)))).trans (w4.mono (sub (by omega)))).trans (w5.mono (sub (by omega))))
  have ne : ∀ {o o'}, (o + 8 ≤ o' ∨ o' + 8 ≤ o) → ∀ {n}, ∀ i, Within o (Homeros.le 8 n).length i → ¬ Span vb o' 8 vb i := fun h n i hi hs => by
    have := hi.1; have := hi.2; have := hs.2.1; have := hs.2.2; rw [le_length] at *; omega
  have hV : Held m5 vb 0 (enc1 ⟨a, z, count⟩) :=
    Held.append (((( h1.only w2 (ne (by omega))).only w3 (ne (by omega))).only w4 (ne (by omega))).only w5 (ne (by omega))) <|
    Held.append (by rw [le_length]; exact (((h2.only w3 (ne (by omega))).only w4 (ne (by omega))).only w5 (ne (by omega)))) <|
    Held.append (by rw [le_length, le_length]; exact ((h3.only w4 (ne (by omega))).only w5 (ne (by omega)))) <|
    Held.append (by rw [le_length, le_length, le_length]; exact (h4.only w5 (ne (by omega)))) (by rw [le_length, le_length, le_length, le_length]; exact h5)
  have s1 := Sq.Step.wrote hc w hv.ne hv.own
  have k1 := h.step s1 id (fun _ _ => id) (fun i _ h => hvo h.1.symm) fun q' i g h => by obtain ⟨c, e⟩ := g; cases e; exact hqv h.1.symm
  have e1 : Exec.evalExpr ge e le m5 oN = some (.Vlong (lr bs.length)) := (eval_oF g.head L.n rfl (by decide)).trans k1.n
  refine go_set e1 ?_
  have g2 := g.put (idOf 197) (.Vlong (lr bs.length)) rfl
  change Go A ge _ _ _ _ _ _ (PTree.set (idOf 197) _ le) _
  revert g2; generalize PTree.set (idOf 197) _ le = le2; intro g2
  have eS := eval_oS (ge := ge) (e := e) (m := m5) g2.tail.head
  refine wp_num (n := bs.length + 1) L.n rfl eS rfl rfl (cut (by omega) k1.room) (by omega) (by omega) (eval_bin (w := .Vint (ir 1)) (eval_tmp g2.head) rfl (add1l _)) rfl fun m6 w6 _ l6 => ⟨A.nil, rfl, ?_⟩
  have s2 := Sq.Step.wrote s1.conn w6 k1.mine.ne k1.mine.own
  have v2 := (hv.step s1).step s2
  have q2 := (mq.step s1).step s2
  have hd2 : Held m6 q 0 (enc bs) := ((k1.some q _ rfl).2.1).only w6 fun i _ h => hqo h.1
  have rq := (A.room (k1.some q _ rfl).1).keep w6
  obtain ⟨x, m7, hx, hs, hx', w7⟩ := copy_ok (n := 40) (o' := 40 * bs.length) ((hr.keep w).keep w6) (cut (by omega) rq)
  have hx7 : Held m7 q (40 * bs.length) (enc1 ⟨a, z, count⟩) := by
    have hV' : Held m6 vb 0 (enc1 ⟨a, z, count⟩) := hV.only w6 fun i _ h => hvo h.1
    unfold Held at hV' ⊢; rw [enc1_len] at hV' ⊢; rw [hx', ← hV', hx]
  have s3 := Sq.Step.wrote s2.conn w7 q2.ne q2.own
  have eQ : Exec.evalExpr ge e le2 m6 (.Ebinop .Oadd oB (tmp 197 tulong) (tptr tB)) = some (.Vptr q (ofs (40 * bs.length))) := by
    refine eval_bin (v := .Vptr q (ofs 0)) ((eval_oF g2.tail.head L.b rfl (by decide)).trans ?_) (eval_tmp g2.head) ?_
    · exact w6.load (c := .Mint64) (o := 0) k1.p (n := 8) rfl fun i hi h => by have := hi.2; have := h.2.1; omega
    · refine (Exec.add_pul ..).trans ?_; rw [L.size, ofs_mul40]
  refine go_asg (lval_der eQ) eV rfl (assign_B L hqv (by omega) hx hs) (go_s ?_)
  have s : Sq.Step A tb (Dat.gone (some (q, 40 * cap))) (fun b i => Span ob 0 24 b i ∨ b = vb) m m7 :=
    (((s1.mono (F' := Dat.gone (some (q, 40 * cap))) (W' := fun b i => Span ob 0 24 b i ∨ b = vb) (fun _ _ => False.elim) fun _ _ _ h => .inr h.1).trans s2 (fun _ _ => False.elim) fun _ i _ h => .inl ⟨h.1, by have := h.2.1; omega, by have := h.2.2; omega⟩)).trans' s3
      (fun _ _ => False.elim) fun _ _ _ h => .inr ⟨40 * cap, by rw [h.1]⟩
  obtain ⟨m', hf, hr⟩ := hR m7 {
    p := w7.load (c := .Mint64) (o := 0) (w6.load (c := .Mint64) (o := 0) k1.p (n := 8) rfl fun i hi h => by have := hi.2; have := h.2.1; omega) (n := 8) rfl fun _ _ h => hqo h.1.symm
    n := by rw [List.length_append]; exact w7.load l6 (n := 8) rfl fun _ _ h => hqo h.1.symm
    cap := w7.load (w6.load k1.cap (n := 8) rfl fun i hi h => by have := hi.1; have := h.2.2; omega) (n := 8) rfl fun _ _ h => hqo h.1.symm
    room := (k1.room.keep w6).keep w7
    mine := (k1.mine.step s2).step s3
    size := rfl
    le := by rw [List.length_append]; exact hb
    some := fun q' c' e' => by
      cases e'
      refine ⟨A.keep (A.keep (k1.some q _ rfl).1 s2.thru (fun q => q.elim (mq.step s1).own id) fun i h => (hqo h.1).elim) s3.thru (fun q => q.elim q2.own id) fun i h => ?_, ?_, q2.step s3, hqo⟩
      · exact ⟨by have := h.2.1; omega, by have := h.2.2; omega⟩
      · rw [enc_snoc]; exact Held.append (hd2.only w7 fun i hi h => by have := hi.2; have := h.2.1; rw [enc_len] at *; omega) (by rw [enc_len]; simpa using hx7) } s
  exact go_ret (v := .Vint (ir 0)) rfl rfl hf hr

abbrev La (a z count i : Nat) : List (ident × V) := [(idOf 62, .r 0), (idOf 83, .r 1), (idOf 4, .l a), (idOf 12, .l z), (idOf 13, .l count), (idOf 63, .l i)]

theorem Is.q_l {E : Env} {n : Nat} {w : Option val} (h : Is E (.l n) w) : w = some (.Vlong (lr n)) := h.elim nofun And.left
theorem Is.q_r {E : Env} {n : Nat} {w : Option val} (h : Is E (.r n) w) : w = some (val' E (.r n)) := h.elim nofun And.left
theorem ta_of {i : Nat} (t : Rt (Ea rb ob) (lk (La a z count i)) le) : Tmp le (Ta ob a z count) := by
  intro x hx; simp only [Ta, List.mem_cons, List.not_mem_nil, or_false] at hx
  rcases hx with rfl | rfl | rfl | rfl
  · exact Is.q_r (t (idOf 83))
  · exact Is.q_l (t (idOf 4))
  · exact Is.q_l (t (idOf 12))
  · exact Is.q_l (t (idOf 13))

set_option maxRecDepth 100000 in
/-- Up to the empty lines. -/
theorem front_ok (H : Runs A ge e (lexF s [] [idOf 64]) (Ea rb ob) (Ja A tb rb ob s m₁)) (hz : z ≤ s.length) (hsm : s.length < 2 ^ 31) (haz : a ≤ z)
    (k : K (Ea rb ob) (Ja A tb rb ob s m₁) [(idOf 62, .r 0), (idOf 83, .r 1), (idOf 4, .l a), (idOf 12, .l z), (idOf 13, .l count)] (lk []) le m)
    (h1 : upto isEol s z a = z → ∀ m', Sq.Step A tb (fun _ => False) (Span rb 8 4112) m₁ m' → (∃ a n, Win A tb rb s m' a n) → Out ge e R (.Vint (ir 0)) m')
    (h2 : upto isEol s z a ≠ z → ∀ le' m', Tmp le' (Ta ob a z count) → Sq.Step A tb (fun _ => False) (Span rb 8 4112) m₁ m' → (∃ a n, Win A tb rb s m' a n) → Go A ge sp.fn.add (Ad 3) N B R e le' m') :
    Go A ge sp.fn.add (Ad 0) N B R e le m := by
  atm 0 1
  refine go_seq (go_to (H) k (l' := La a z count a) (x' := lk []) ?_ fun le m2 k => ?_)
  · ta []
  atm 1 2
  refine go_seq (go_scanw H (s := s) (z := z) haz (P := isEol) (L := fun j => La a z count j) (M := fun j => (idOf 192, bi (decide (j < z) && isEol (ch s j))) :: La a z count j) k (fun j h1 h2 => ⟨?_, ?_⟩) (fun j h1 h2 => ?_) fun le m3 k => ?_)
  · ta [isEol]
    by_cases h : ch s j = 10 <;> simp [h]
  · ra []
  · ta []
  have hi := upto_le (P := isEol) (s := s) haz
  generalize upto isEol s z a = i at k hi h1 h2
  atm 2 3
  refine go_seq (go_cnd H k (l' := La a z count i) (x' := lk []) (c := .Sskip) (p := decide (i = z)) ?_ ?_ (fun h le m' k => ?_) fun h le m' k => go_skip ?_)
  · ta []
  · ra []
  · obtain ⟨m'', hf, hr⟩ := h1 (of_decide_eq_true h) _ k.i.step k.i.win
    exact go_s (go_ret (v := .Vint (ir 0)) rfl rfl hf hr)
  · refine h2 (of_decide_eq_false h) _ _ ?_ k.i.step k.i.win
    exact ta_of k.t

set_option maxRecDepth 100000 in
theorem add_ok (L : LayB ge) (hB : Has xi ge A tb rb s k0 [] (idOf 64)) (KR : ∀ d s n, Calls xi ge (idOf 79) [vp, tulong] vp (growSpec A tb d s n)) (d : Dat) (cap : Nat) (bs : List Batch) (a z count : Nat) :
    Satisfies xi ge (.Internal sp.fn.add) (addSpec A tb rb ob s d cap bs a z count) := by
  refine funcv (le := PTree.set (idOf 13) (.Vlong (lr count)) (PTree.set (idOf 12) (.Vlong (lr z)) (PTree.set (idOf 4) (.Vlong (lr a)) (PTree.set (idOf 62) (.Vptr rb (ofs 0)) (PTree.set (idOf 83) (.Vptr ob (ofs 0)) (create_undef_temps sp.fn.add.fn_temps)))))) (by decide) (by decide) (by decide) rfl ?_
  rintro m ⟨⟨a', n, w⟩, haz, hz, hn, h, hor, hdr, hb⟩ e m₁ V E
  have hsm := w.small
  have ix : (idOf 84, tB) ∈ sp.fn.add.fn_vars := .head _
  have h40 : intOfZ (sizeof ge.genv_cenv tB) = 40 := by rw [L.size]; rfl
  obtain ⟨s1, hmn⟩ := E.enter w.conn (by intro x hx; cases List.mem_singleton.1 hx; show 0 < intOfZ (sizeof ge.genv_cenv tB); omega)
  have w1 := w.keep s1 (fun _ _ => False.elim)
  have H := runsA (A := A) (ob := ob) (E.none (idOf 64) (by decide)) hB m₁
  have k : K (Ea rb ob) (Ja A tb rb ob s m₁) [(idOf 62, .r 0), (idOf 83, .r 1), (idOf 4, .l a), (idOf 12, .l z), (idOf 13, .l count)] (lk []) (PTree.set (idOf 13) (.Vlong (lr count)) (PTree.set (idOf 12) (.Vlong (lr z)) (PTree.set (idOf 4) (.Vlong (lr a)) (PTree.set (idOf 62) (.Vptr rb (ofs 0)) (PTree.set (idOf 83) (.Vptr ob (ofs 0)) (create_undef_temps sp.fn.add.fn_temps)))))) m₁ := by
    refine ⟨fun i => ?_, ⟨⟨fun _ _ _ h => (nomatch h), Held.nil _ _ _⟩, .refl s1.conn, ⟨a', n, w1⟩, fun _ _ _ h => (nomatch h), fun h => (nomatch h)⟩⟩
    show Is _ (if i = idOf 62 then _ else if i = idOf 83 then _ else if i = idOf 4 then _ else if i = idOf 12 then _ else if i = idOf 13 then _ else _) _
    split
    · subst_vars; rw [temps_gso _ _ (by decide), temps_gso _ _ (by decide), temps_gso _ _ (by decide), temps_gss]; exact .inr ⟨rfl, show (0 : Nat) < 2 ^ 32 by decide⟩
    · split
      · subst_vars; rw [temps_gso _ _ (by decide), temps_gso _ _ (by decide), temps_gso _ _ (by decide), temps_gso _ _ (by decide), temps_gss]; exact .inr ⟨rfl, show (0 : Nat) < 2 ^ 32 by decide⟩
      · split
        · subst_vars; rw [temps_gso _ _ (by decide), temps_gso _ _ (by decide), temps_gss]; exact is_l rfl (by omega)
        · split
          · subst_vars; rw [temps_gso _ _ (by decide), temps_gss]; exact is_l rfl (by omega)
          · split
            · subst_vars; rw [temps_gss]; exact is_l rfl (by omega)
            · exact .u
  generalize PTree.set (idOf 13) _ _ = le at k
  have hvd : ¬ d.gone (V (idOf 84)) := fun ⟨c, e⟩ => E.new _ ix (h.some _ c e).2.2.1.valid
  have hvo : V (idOf 84) ≠ ob := E.old h.mine.valid ix
  have hvr : V (idOf 84) ≠ rb := E.old w.mine.valid ix
  have nb : ¬ d.gone ob := fun ⟨c, e⟩ => (h.some ob c e).2.2.2 rfl
  have hv2 : ∀ {b}, Mem.valid_block m b → ¬ Sq.Var sp.fn.add.fn_vars V b := fun hb ⟨x, hx, h⟩ => E.old hb hx h
  have b1 := h.step s1 id (fun _ _ => id) (fun _ _ => id) fun _ _ _ => id
  -- leaving
  have out : ∀ {m' d' cap' bs' v}, Sq.Step A tb d.gone (fun b i => (Span rb 8 4112 b i ∨ Span ob 0 24 b i) ∨ b = V (idOf 84)) m₁ m' → Bat A tb m' ob d' cap' bs' → Sq.Moved m₁ d d' → (∃ a n, Win A tb rb s m' a n) → (v = .Vint (ir 0) ∧ bs' = bs ++ part s a z count ∨ v = .Vint (ir (-1)) ∧ bs' = bs) →
      Out ge e (fun v m' => (∃ a n, Win A tb rb s m' a n) ∧ ∃ d' N', Sq.Moved m d d' ∧ Sq.Step A tb d.gone (fun b i => Span rb 8 4112 b i ∨ Span ob 0 24 b i) m m' ∧
        ((v = .Vint (ir 0) ∧ Bat A tb m' ob d' N' (bs ++ part s a z count)) ∨ (v = .Vint (ir (-1)) ∧ Bat A tb m' ob d' N' bs))) v m' := by
    intro m' d' cap' bs' v st hb' mv ⟨a2, n2, w2⟩ hv
    obtain ⟨m'', hf, st'⟩ := E.exit hmn st (fun x hx g => by cases List.mem_singleton.1 hx; exact hvd g)
    have hq : ∀ q, d'.gone q → ¬ Sq.Var sp.fn.add.fn_vars V q := fun q ⟨c, g⟩ hx => (mv q c g).elim (fun ⟨c, g⟩ => hv2 (h.some q c g).2.2.1.valid hx) fun nv => by
      obtain ⟨x, hx, e⟩ := hx; cases List.mem_singleton.1 hx; exact nv (e ▸ (hmn _ ix).valid)
    have hB := hb'.step st' (hv2 h.mine.valid) hq (fun _ _ => id) fun _ _ _ => id
    refine ⟨m'', hf, ⟨a2, n2, w2.keep st' (fun _ _ => False.elim) (hv2 w.mine.valid)⟩, d', cap', (Sq.Moved.refl d).trans mv fun _ => s1.valid, ?_, by rcases hv with ⟨h1, rfl⟩ | ⟨h1, rfl⟩; exact .inl ⟨h1, hB⟩; exact .inr ⟨h1, hB⟩⟩
    exact ((s1.mono (F' := d.gone) (fun _ _ => False.elim) fun _ _ _ => False.elim).trans st (fun _ _ => id) fun b i hb h => h.elim id fun h => (E.old hb ix h.symm).elim).trans st' (fun b hb h => (hv2 hb h).elim) fun _ _ _ => False.elim
  rw [sp.fn.add.fn_body_eq]
  have hp : part s a z count = if upto isEol s z a = z then [] else [⟨a, z, count⟩] := rfl
  refine front_ok H hz hsm haz k (fun h1 m' st w' => ?_) fun h1 le3 m3 g st w' => ?_
  · exact out (v := .Vint (ir 0)) (st.mono (fun _ _ => False.elim) fun _ _ _ h => .inl (.inl h)) (b1.step st id (fun _ _ => id) (fun _ _ h => hor h.1) fun q i g h => hdr (h.1 ▸ g)) (.refl d) w' (.inl ⟨rfl, by rw [hp, ite_eq_left h1, List.append_nil]⟩)
  have b4 := b1.step st id (fun _ _ => id) (fun _ _ h => hor h.1) fun q i g h => hdr (h.1 ▸ g)
  obtain ⟨a3, n3, w3⟩ := w'
  show Go _ _ _ (.Ssequence (fst' (Ad 3)) (Ad 4)) _ _ _ _ _ _
  refine go_seq (grow_ok L (E.none _ (by decide)) KR g st.conn b4 hb (fun le5 m5 d5 cap5 g5 b5 hl mv s5 => ?_) fun m5 b5 s5 => ?_)
  · have mz := ((hmn _ ix).step st).step s5
    have hvd5 : ¬ d5.gone (V (idOf 84)) := fun ⟨c, e⟩ => (mv _ c e).elim hvd fun n => n ((hmn _ ix).step st).valid
    have r5 := ((hmn _ ix).step st).room s5 ((hmn _ ix).room st ((E.own _ ix).room (n := 40) h40) id) hvd
    refine push_ok L (E.get _ ix) mz r5 hvo g5 s5.conn b5 hvd5 hl (by omega) (by omega) (by omega) fun m6 b6 s6 => ?_
    refine out (v := .Vint (ir 0)) (((st.mono (F' := d.gone) (W' := fun b i => (Span rb 8 4112 b i ∨ Span ob 0 24 b i) ∨ b = V (idOf 84)) (fun _ _ => False.elim) fun _ _ _ h => .inl (.inl h)).trans s5 (fun _ _ => id) fun _ _ _ h => .inl (.inr h)).trans s6
      (fun b hv g => mv.gone (st.valid hv) g) fun _ _ _ h => h.elim (fun h => .inl (.inr h)) .inr) b6 ((Sq.Moved.refl d).trans mv fun _ => st.valid) ?_ (.inl ⟨rfl, by rw [hp, ite_eq_right h1]⟩)
    exact ⟨a3, n3, (w3.keep s5 (fun _ _ h => hor h.1.symm) hdr).keep s6 (fun _ _ h => h.elim (fun h => hor h.1.symm) fun h => hvr h.symm) fun g => hdr (mv.gone w3.mine.valid g)⟩
  · exact out (v := .Vint (ir (-1))) ((st.mono (F' := d.gone) (W' := fun b i => (Span rb 8 4112 b i ∨ Span ob 0 24 b i) ∨ b = V (idOf 84)) (fun _ _ => False.elim) fun _ _ _ h => .inl (.inl h)).trans s5 (fun _ _ => id) fun _ _ _ h => .inl (.inr h))
      b5 (.refl d) ⟨a3, n3, w3.keep s5 (fun _ _ h => hor h.1.symm) hdr⟩ (.inr ⟨rfl, rfl⟩)

end Homeros.Reader.Sp
