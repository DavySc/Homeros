import HomerosProof.Os

/-! # `append`: one record behind the journal (src/file/journal.c) -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m m' : mem}

/-! ## The journal's struct -/

abbrev tJ : type := .Tstruct (idOf 14) at0
abbrev JJ := idOf 32
abbrev jE : expr := .Ederef (.Etempvar JJ (tptr tJ)) tJ

/-- `struct Journal` of file.c, but for the names. -/
structure Jr where
  fd : Nat
  based : Bool
  len : Nat
  dur : Nat
  dirty : Bool
  dirs : Bool
  ms : Lib.Integers.int64

structure JLayout (ge : genv) : Prop where
  fd : Fld ge tJ (idOf 15) 0
  based : Fld ge tJ (idOf 16) 4
  len : Fld ge tJ (idOf 17) 8
  dur : Fld ge tJ (idOf 18) 16
  dirty : Fld ge tJ (idOf 19) 24
  dirs : Fld ge tJ (idOf 20) 28
  ms : Fld ge tJ (idOf 21) 32

def jvals (x : Jr) : List (memory_chunk × Nat × val) :=
  [(.Mint32, 0, .Vint (ir x.fd)), (.Mint32, 4, Val.of_bool x.based), (.Mint64, 8, .Vlong (lr x.len)), (.Mint64, 16, .Vlong (lr x.dur)),
    (.Mint32, 24, Val.of_bool x.dirty), (.Mint32, 28, Val.of_bool x.dirs), (.Mint64, 32, .Vlong x.ms)]

/-- The journal at the front of block `jb` is `x`. -/
def JAt (m : mem) (jb : block) (x : Jr) : Prop := ∀ y ∈ jvals x, Mem.load y.1 m jb (zOfInt y.2.1) = some y.2.2

macro "isin" : tactic => `(tactic| (unfold jvals; repeat (first | exact List.Mem.head _ | apply List.Mem.tail)))

section
variable {jb : block} {x : Jr}
theorem JAt.fd (h : JAt m jb x) : Mem.load .Mint32 m jb (zOfInt (0 : Nat)) = some (.Vint (ir x.fd)) := h (.Mint32, 0, _) (by isin)
theorem JAt.based (h : JAt m jb x) : Mem.load .Mint32 m jb (zOfInt (4 : Nat)) = some (Val.of_bool x.based) := h (.Mint32, 4, _) (by isin)
theorem JAt.len (h : JAt m jb x) : Mem.load .Mint64 m jb (zOfInt (8 : Nat)) = some (.Vlong (lr x.len)) := h (.Mint64, 8, _) (by isin)
theorem JAt.dur (h : JAt m jb x) : Mem.load .Mint64 m jb (zOfInt (16 : Nat)) = some (.Vlong (lr x.dur)) := h (.Mint64, 16, _) (by isin)
theorem JAt.dirty (h : JAt m jb x) : Mem.load .Mint32 m jb (zOfInt (24 : Nat)) = some (Val.of_bool x.dirty) := h (.Mint32, 24, _) (by isin)
theorem JAt.dirs (h : JAt m jb x) : Mem.load .Mint32 m jb (zOfInt (28 : Nat)) = some (Val.of_bool x.dirs) := h (.Mint32, 28, _) (by isin)

theorem jvals_in {x : Jr} {y} (h : y ∈ jvals x) : y.2.1 + (intOfZ (size_chunk y.1)).toNat ≤ 40 ∧ 0 < intOfZ (size_chunk y.1) := by
  simp only [jvals, List.mem_cons, List.not_mem_nil, or_false] at h
  rcases h with rfl | rfl | rfl | rfl | rfl | rfl | rfl <;> exact ⟨by dsimp only; decide, by dsimp only; decide⟩

theorem JAt.keep {W : block → Z → Prop} (h : JAt m jb x) (w : Only W m m') (hW : ∀ i, Within 0 40 i → ¬ W jb i) : JAt m' jb x := fun y hy => by
  have hb := jvals_in hy
  exact w.load (h y hy) (n := (intOfZ (size_chunk y.1)).toNat) (by omega) fun i hi => hW i ⟨by have := hi.1; omega, by have := hi.2; omega⟩

/-- One field is set. -/
theorem JAt.put {x' : Jr} {d n : Nat} (h : JAt m jb x) (w : Wrote jb d n m m')
    (hx : ∀ y ∈ jvals x', (y ∈ jvals x ∧ (y.2.1 + (intOfZ (size_chunk y.1)).toNat ≤ d ∨ d + n ≤ y.2.1)) ∨ Mem.load y.1 m' jb (zOfInt y.2.1) = some y.2.2) : JAt m' jb x' := fun y hy => by
  rcases hx y hy with ⟨h1, h2⟩ | h1
  · have hb := jvals_in h1
    refine w.load (h y h1) (n := (intOfZ (size_chunk y.1)).toNat) (by omega) fun i hi hs => ?_
    have := hi.1; have := hi.2; have := hs.2.1; have := hs.2.2; omega
  · exact h1

theorem JAt.putLen {n : Nat} (h : JAt m jb x) (w : Wrote jb 8 8 m m') (hL : Mem.load .Mint64 m' jb (zOfInt (8 : Nat)) = some (.Vlong (lr n))) : JAt m' jb { x with len := n } :=
  h.put w fun y hy => by
    simp only [jvals, List.mem_cons, List.not_mem_nil, or_false] at hy
    rcases hy with rfl | rfl | rfl | rfl | rfl | rfl | rfl <;> first | exact .inr hL | exact .inl ⟨by isin, by dsimp only; decide⟩
theorem JAt.putDur {n : Nat} (h : JAt m jb x) (w : Wrote jb 16 8 m m') (hL : Mem.load .Mint64 m' jb (zOfInt (16 : Nat)) = some (.Vlong (lr n))) : JAt m' jb { x with dur := n } :=
  h.put w fun y hy => by
    simp only [jvals, List.mem_cons, List.not_mem_nil, or_false] at hy
    rcases hy with rfl | rfl | rfl | rfl | rfl | rfl | rfl <;> first | exact .inr hL | exact .inl ⟨by isin, by dsimp only; decide⟩
theorem JAt.putBased {b : Bool} (h : JAt m jb x) (w : Wrote jb 4 4 m m') (hL : Mem.load .Mint32 m' jb (zOfInt (4 : Nat)) = some (Val.of_bool b)) : JAt m' jb { x with based := b } :=
  h.put w fun y hy => by
    simp only [jvals, List.mem_cons, List.not_mem_nil, or_false] at hy
    rcases hy with rfl | rfl | rfl | rfl | rfl | rfl | rfl <;> first | exact .inr hL | exact .inl ⟨by isin, by dsimp only; decide⟩
theorem JAt.putDirty {b : Bool} (h : JAt m jb x) (w : Wrote jb 24 4 m m') (hL : Mem.load .Mint32 m' jb (zOfInt (24 : Nat)) = some (Val.of_bool b)) : JAt m' jb { x with dirty := b } :=
  h.put w fun y hy => by
    simp only [jvals, List.mem_cons, List.not_mem_nil, or_false] at hy
    rcases hy with rfl | rfl | rfl | rfl | rfl | rfl | rfl <;> first | exact .inr hL | exact .inl ⟨by isin, by dsimp only; decide⟩
theorem JAt.putDirs {b : Bool} (h : JAt m jb x) (w : Wrote jb 28 4 m m') (hL : Mem.load .Mint32 m' jb (zOfInt (28 : Nat)) = some (Val.of_bool b)) : JAt m' jb { x with dirs := b } :=
  h.put w fun y hy => by
    simp only [jvals, List.mem_cons, List.not_mem_nil, or_false] at hy
    rcases hy with rfl | rfl | rfl | rfl | rfl | rfl | rfl <;> first | exact .inr hL | exact .inl ⟨by isin, by dsimp only; decide⟩
theorem JAt.putMs {n : Lib.Integers.int64} (h : JAt m jb x) (w : Wrote jb 32 8 m m') (hL : Mem.load .Mint64 m' jb (zOfInt (32 : Nat)) = some (.Vlong n)) : JAt m' jb { x with ms := n } :=
  h.put w fun y hy => by
    simp only [jvals, List.mem_cons, List.not_mem_nil, or_false] at hy
    rcases hy with rfl | rfl | rfl | rfl | rfl | rfl | rfl <;> first | exact .inr hL | exact .inl ⟨by isin, by dsimp only; decide⟩
end

/-! ## The system -/

/-- What a call does to the journal's file.  A call that failed and changed nothing does nothing. -/
inductive Op
  | write (s : List UInt8)      -- behind what is there (O_APPEND)
  | cut (n : Nat)
  | sync (ok : Bool)

/-- The system calls: `ops fd t` is what the trace `t` says was done to file `fd`.  `sig` holds, unseen by the
program, how often a signal will still interrupt a write: not for ever. -/
structure Os (xi : ExternalCalls) (ge : genv) where
  ops : Nat → trace → List Op
  nil : ∀ fd, ops fd E0 = []
  app : ∀ fd t t', ops fd (t ++ t') = ops fd t ++ ops fd t'
  sig : block
  err : block
  left : mem → Nat
  left_keep : ∀ {m m'}, Mem.unchanged_on (fun b _ => b = sig) m m' → left m' = left m
  errno : errFn xi ge err
  /-- A write puts down the front of what it was given, and says how much; of nothing it says so only when there
  was nothing.  A failed one may have put down some of it, but not all. -/
  writev : ∀ (fd : Nat) vb vo ps, Calls xi ge (idOf 139) [tint, tptr tV, tint] tlong
    { pre := fun args m => args = [.Vint (ir fd), .Vptr vb (ofs vo), .Vint (ir ps.length)] ∧ Vec m vb vo ps ∧ ps ≠ [] ∧ (cat ps).length < 2 ^ 63
      post := fun _ m t v m' => Only (fun b _ => b = sig ∨ b = err) m m' ∧
        ((∃ w : Nat, w ≤ (cat ps).length ∧ (w = 0 → cat ps = []) ∧ v = .Vlong (lr w) ∧ ops fd t = [.write ((cat ps).take w)] ∧ left m' ≤ left m) ∨
         (v = .Vlong (lr (-1)) ∧ Mem.load .Mint32 m' err (zOfInt (0 : Nat)) = some (.Vint (ir 4)) ∧ ops fd t = [] ∧ left m' < left m) ∨
         (v = .Vlong (lr (-1)) ∧ (∃ e, Mem.load .Mint32 m' err (zOfInt (0 : Nat)) = some (.Vint e) ∧ Lib.Integers.Int.eq e (ir 4) = false) ∧
           ∃ q, q <+: cat ps ∧ (q = [] ∨ q.length < (cat ps).length) ∧ ops fd t = [.write q])) }
  /-- the clock -/
  now : Calls xi ge (idOf 138) [] tlong
    { pre := fun args _ => args = []
      post := fun _ m t v m' => Only (fun b _ => b = sig ∨ b = err) m m' ∧ (∀ fd, ops fd t = []) ∧ ∃ n, v = .Vlong n }

/-! ## The body -/

abbrev WW := idOf 121
abbrev wT : expr := .Etempvar WW tlong
abbrev jf (i : Nat) (t : type) : expr := .Efield jE (idOf i) t
abbrev setJ (i : Nat) (t : type) (a : expr) : statement := skip1 (.Sassign (jf i t) a)
abbrev viB : expr := .Efield viE IB (tptr .Tvoid)
abbrev viL : expr := .Efield viE IL tulong
abbrev writeS : statement := .Ssequence (skip1 (.Scall (some (idOf 224)) (.Evar (idOf 139) (tfun [tint, tptr tV, tint] tlong)) [jf 15 tint, viP, .Ebinop .Osub kT iT tint])) (.Sset WW (tmp 224 tlong))
abbrev negW : expr := .Ebinop .Olt wT (ci 0 tint) tint
abbrev intrS : statement := .Ssequence (skip1 (.Sifthenelse negW
    (.Ssequence (skip1 (.Scall (some (idOf 226)) (.Evar (idOf 125) (tfun [] (tptr tint))) []))
      (.Sset (idOf 225) (.Ecast (.Ebinop .Oeq (.Ederef (tmp 226 (tptr tint)) tint) (ci 4 tint) tint) tbool)))
    (.Sset (idOf 225) (ci 0 tint)))) (.Sifthenelse (tmp 225 tint) .Scontinue .Sskip)
abbrev failS : statement := skip1 (.Sifthenelse negW (retS neg1) .Sskip)
abbrev growS : statement := setJ 17 tulong (.Ebinop .Oadd (jf 17 tulong) (.Ecast wT tulong) tulong)
abbrev passL : statement := .Sloop (.Ssequence (.Ssequence
      (skip1 (.Sifthenelse (.Ebinop .Olt iT kT tint) (skip1 (.Sset (idOf 227) (.Ecast (.Ebinop .Oge (.Ecast wT tulong) viL tint) tbool))) (.Sset (idOf 227) (ci 0 tint))))
      (.Sifthenelse (tmp 227 tint) .Sskip .Sbreak))
    (skip1 (.Sset WW (.Ebinop .Osub wT (.Ecast viL tlong) tlong)))) incI
abbrev restV : statement := skip1 (.Sifthenelse (.Ebinop .Olt iT kT tint)
    (.Ssequence (skip1 (.Sassign viB (.Ebinop .Oadd (.Ecast viB (tptr tschar)) wT (tptr tschar))))
      (skip1 (.Sassign viL (.Ebinop .Osub viL (.Ecast wT tulong) tulong)))) .Sskip)
abbrev dirtyS : statement := skip1 (.Sifthenelse (.Eunop .Onotbool (jf 19 tint) tint)
    (.Ssequence (setJ 19 tint (ci 1 tint)) (.Ssequence (skip1 (.Scall (some (idOf 228)) (.Evar (idOf 138) (tfun [] tlong)) []))
      (.Sassign (jf 21 tlong) (.Ebinop .Odiv (tmp 228 tlong) (ci 1000000 tint) tlong)))) .Sskip)

kernel_rfl append_body : jr.body.append = .Ssequence (.Ssequence (skip1 (.Sset II (ci 0 tint)))
    (.Sloop (.Ssequence testI (.Ssequence writeS (.Ssequence intrS (.Ssequence failS (.Ssequence growS (.Ssequence passL restV)))))) .Sskip))
  (.Ssequence dirtyS (retS (ci 0 tint)))

/-! ## Its loop -/

/-- What `append` may write. -/
abbrev AW (O : Os xi ge) (jb vb : block) (vo k : Nat) (b : block) (i : Z) : Prop := b = O.sig ∨ b = O.err ∨ Span vb vo (16 * k) b i ∨ Span jb 0 40 b i

/-- A piece lies outside `W`. -/
def Loose (W : block → Z → Prop) (p : Pc) : Prop := ∀ b o, p.v = .Vptr b (ofs o) → o + p.s.length < 2 ^ 64 → ∀ i, Within o p.s.length i → ¬ W b i

theorem PcOk.keep {W} {p : Pc} (h : PcOk m p) (hp : Loose W p) (w : Only W m m') : PcOk m' p :=
  ⟨h.ptr, h.short, h.at_.imp_right fun ⟨b, o, h1, h2, h3⟩ => ⟨b, o, h1, h2.only w fun i hi => hp b o h1 h3 i hi, h3⟩⟩

theorem Vec.keep {W} {vb vo ps} (h : Vec m vb vo ps) (w : Only W m m') (hv : ∀ i, Within vo (16 * ps.length) i → ¬ W vb i) (hp : ∀ p ∈ ps, Loose W p) : Vec m' vb vo ps :=
  ⟨fun i hi => w.load (h.base i hi) (n := 8) rfl fun j hj => hv j ⟨by have := hj.1; omega, by have := hj.2; omega⟩,
   fun i hi => w.load (h.len i hi) (n := 8) rfl fun j hj => hv j ⟨by have := hj.1; omega, by have := hj.2; omega⟩,
   fun p hm => (h.ok p hm).keep (hp p hm) w, h.fit, h.few⟩

theorem Vec.drop {vb vo ps} (h : Vec m vb vo ps) (i : Nat) (hi : i ≤ ps.length) : Vec m vb (vo + 16 * i) (ps.drop i) := by
  have hl : (ps.drop i).length = ps.length - i := List.length_drop
  have hf := h.fit; have hw := h.few
  refine ⟨fun j hj => ?_, fun j hj => ?_, fun p hp => h.ok p (List.mem_of_mem_drop hp), by omega, by omega⟩
  · have := h.base (i + j) (by omega); rw [List.getElem_drop, show vo + 16 * i + 16 * j = vo + 16 * (i + j) by omega]; exact this
  · have := h.len (i + j) (by omega); rw [List.getElem_drop, show vo + 16 * i + 16 * j = vo + 16 * (i + j) by omega]; exact this

/-- `append`'s parameters, and its `i`. -/
structure AR (le : temp_env) (jb vb : block) (vo k i : Nat) : Prop where
  j : PTree.get JJ le = some (.Vptr jb (ofs 0))
  v : PTree.get VV le = some (.Vptr vb (ofs vo))
  k : PTree.get KK le = some (.Vint (ir k))
  i : PTree.get II le = some (.Vint (ir i))

theorem AR.set {jb vb : block} {vo k i} (h : AR le jb vb vo k i) (x : ident) (v : val) (hx : [JJ, VV, KK, II].contains x = false) : AR (PTree.set x v le) jb vb vo k i := by
  have ne : ∀ y ∈ [JJ, VV, KK, II], y ≠ x := fun y hy e => by subst e; rw [List.contains_iff_mem.2 hy] at hx; cases hx
  exact ⟨by rw [temps_gso _ _ (ne _ (by simp))]; exact h.j, by rw [temps_gso _ _ (ne _ (by simp))]; exact h.v, by rw [temps_gso _ _ (ne _ (by simp))]; exact h.k,
    by rw [temps_gso _ _ (ne _ (by simp))]; exact h.i⟩

theorem AR.next {jb vb : block} {vo k i} (h : AR le jb vb vo k i) (i' : Nat) : AR (PTree.set II (.Vint (ir i')) le) jb vb vo k i' :=
  ⟨by rw [temps_gso _ _ (by decide)]; exact h.j, by rw [temps_gso _ _ (by decide)]; exact h.v, by rw [temps_gso _ _ (by decide)]; exact h.k, temps_gss _ _ _⟩

theorem cat_at {ps : List Pc} {i : Nat} (h : i < ps.length) : cat (ps.drop i) = ps[i].s ++ cat (ps.drop (i + 1)) := by rw [List.drop_eq_getElem_cons h, cat_cons]

theorem ge_lr {a b : Nat} (ha : a < 2 ^ 64) (hb : b < 2 ^ 64) : sem_binary_operation ge.genv_cenv .Oge (.Vlong (lr a)) tulong (.Vlong (lr b)) tulong m = some (Val.of_bool (decide (b ≤ a))) := by
  refine (rfl : _ = some (Val.of_bool (!Lib.Integers.Int64.ltu (lr a) (lr b)))).trans ?_
  rw [lr_ltu ha hb]; congr 2
  by_cases h : b ≤ a
  · rw [decide_eq_true h, decide_eq_false (by omega)]; rfl
  · rw [decide_eq_false h, decide_eq_true (by omega)]; rfl

theorem inc_i {i : Nat} (g : PTree.get II le = some (.Vint (ir i))) : Exec.evalExpr ge e le m (.Ebinop .Oadd iT (ci 1 tint) tint) = some (.Vint (ir ((i + 1 : Nat) : Int))) := by
  refine eval_bin (eval_tmp g) (w := .Vint (ir 1)) rfl ?_
  show sem_binary_operation _ .Oadd _ tint _ tint _ = _
  rw [Exec.add_ii, ir_add]; rfl

section
variable {jb vb : block} {vo : Nat} {ps : List Pc} {i w : Nat}

theorem eval_viL (hl : VLayout ge) (hV : Vec m vb vo ps) (g : AR le jb vb vo ps.length i) (hi : i < ps.length) : Exec.evalExpr ge e le m viL = some (.Vlong (lr ps[i].s.length)) := by
  have := hV.fit; have := hV.few
  exact (eval_fld hl.len rfl (eval_viE hl g.v g.i (by omega)) rfl (by omega)).trans (hV.len i hi)
theorem eval_viB (hl : VLayout ge) (hV : Vec m vb vo ps) (g : AR le jb vb vo ps.length i) (hi : i < ps.length) : Exec.evalExpr ge e le m viB = some ps[i].v := by
  have := hV.fit; have := hV.few
  exact (eval_fld hl.base rfl (eval_viE hl g.v g.i (by omega)) rfl (by omega)).trans (hV.base i hi)
theorem eval_test (hV : Vec m vb vo ps) (g : AR le jb vb vo ps.length i) (hi : i ≤ ps.length) :
    Exec.evalExpr ge e le m (.Ebinop .Olt iT kT tint) = some (Val.of_bool (decide (i < ps.length))) := by
  have := hV.few
  exact eval_bin (eval_tmp g.i) (eval_tmp g.k) (lt_ir (by omega) (by omega))

/-- Where a write of `w` bytes stopped: in piece `i'`, `w'` bytes on. -/
structure Stop (ps : List Pc) (i w i' w' : Nat) : Prop where
  from_ : i ≤ i'
  to_ : i' ≤ ps.length
  rest : (cat (ps.drop i)).drop w = (cat (ps.drop i')).drop w'
  len : (cat (ps.drop i)).length + w' = (cat (ps.drop i')).length + w
  fits : w' ≤ w

/-- The pieces that are written whole are passed. -/
theorem wp_pass (hl : VLayout ge) (hV : Vec m vb vo ps) (hs : (cat (ps.drop i)).length < 2 ^ 63) (hi : i ≤ ps.length) (hw : w ≤ (cat (ps.drop i)).length)
    (g : AR le jb vb vo ps.length i) (gW : PTree.get WW le = some (.Vlong (lr w)))
    (hq : ∀ le' i' w', Stop ps i w i' w' → (∀ h : i' < ps.length, w' < ps[i'].s.length) → AR le' jb vb vo ps.length i' → PTree.get WW le' = some (.Vlong (lr w')) → Q.normal E0 e le' m) :
    Wp xi ge f passL Q e le m := by
  let Inv := fun (le' : temp_env) (i' w' : Nat) => Stop ps i w i' w' ∧ AR le' jb vb vo ps.length i' ∧ PTree.get WW le' = some (.Vlong (lr w'))
  refine wp_loop (I := fun n t e' le' m' => t = E0 ∧ e' = e ∧ m' = m ∧ ∃ i' w', n = ps.length - i' ∧ Inv le' i' w')
    (J := fun n t e' le' m' => t = E0 ∧ e' = e ∧ m' = m ∧ ∃ i' w', n = ps.length - i' ∧ i' < ps.length ∧ Stop ps i w (i' + 1) w' ∧ AR le' jb vb vo ps.length i' ∧ PTree.get WW le' = some (.Vlong (lr w')))
    ?_ ?_ (n := ps.length - i) ⟨rfl, rfl, rfl, i, w, rfl, ⟨by omega, hi, rfl, rfl, by omega⟩, g, gW⟩
  · rintro n t e' le1 m' ⟨rfl, rfl, rfl, i', w', rfl, S, g, gW⟩
    have hS := S.to_; have hf := S.fits; have hle := S.len
    apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
    suffices H : ∀ le2 (b : Bool), (b = decide (∃ h : i' < ps.length, ps[i'].s.length ≤ w')) → AR le2 jb vb vo ps.length i' → PTree.get WW le2 = some (.Vlong (lr w')) →
        PTree.get (idOf 227) le2 = some (Val.of_bool b) → Wp xi ge f (.Sifthenelse (tmp 227 tint) .Sskip .Sbreak) _ e' le2 m' by
      refine wp_if (v := Val.of_bool (decide (i' < ps.length))) (b := decide (i' < ps.length)) (eval_test hV g hS) (by simp [typeof]) ?_
      by_cases h : i' < ps.length
      · rw [decide_eq_true h]
        have hp := (hV.ok _ (List.getElem_mem h)).short
        apply wp_seq; apply wp_skip
        refine wp_set (v := Val.of_bool (decide (ps[i'].s.length ≤ w'))) (eval_cast (eval_bin (eval_cast (eval_tmp gW) rfl) (eval_viL hl hV g h) (ge_lr (by omega) (by omega))) (of_boolT _)) ?_
        exact H _ _ (by congr 1; exact propext ⟨fun h' => ⟨h, h'⟩, fun h' => h'.2⟩) (g.set _ _ (by decide)) (by rw [temps_gso _ _ (by decide)]; exact gW) (temps_gss _ _ _)
      · rw [decide_eq_false h]
        exact wp_set (v := Val.of_bool false) rfl (H _ _ (by rw [decide_eq_false]; exact fun h' => h h'.1) (g.set _ _ (by decide)) (by rw [temps_gso _ _ (by decide)]; exact gW) (temps_gss _ _ _))
    intro le2 b hb g gW g217
    refine wp_if (v := Val.of_bool b) (b := b) (eval_tmp g217) (by simp [typeof]) ?_
    by_cases h : ∃ h : i' < ps.length, ps[i'].s.length ≤ w'
    · rw [hb, decide_eq_true h]
      obtain ⟨h1, h2⟩ := h
      apply wp_skip; apply wp_seq; apply wp_skip
      have hc := cat_at h1
      have hcl := congrArg List.length hc
      rw [List.length_append] at hcl
      refine wp_set (v := .Vlong (lr ((w' - ps[i'].s.length : Nat) : Int))) (eval_bin (eval_tmp gW) (eval_cast (eval_viL hl hV g h1) rfl) ?_)
        ⟨rfl, rfl, rfl, i', w' - ps[i'].s.length, rfl, h1, ⟨by have := S.from_; omega, h1, ?_, by omega, by omega⟩, g.set _ _ (by decide), temps_gss _ _ _⟩
      · refine (rfl : _ = some (Common.Values.val.Vlong (Lib.Integers.Int64.sub _ _))).trans ?_
        rw [lr_sub, show ((w' : Int) - (ps[i'].s.length : Nat)) = ((w' - ps[i'].s.length : Nat) : Int) by omega]
      · rw [S.rest, hc, List.drop_append, List.drop_of_length_le h2, List.nil_append]
    · rw [hb, decide_eq_false h]
      apply wp_break
      exact hq le2 i' w' S (fun h1 => Nat.lt_of_not_le fun h2 => h ⟨h1, h2⟩) g gW
  · rintro n t e' le1 m' ⟨rfl, rfl, rfl, i', w', rfl, hi', S, g, gW⟩
    apply wp_seq; apply wp_skip
    exact wp_set (inc_i g.i) ⟨ps.length - (i' + 1), by omega, rfl, rfl, rfl, i' + 1, w', rfl, S, g.next _, by rw [temps_gso _ _ (by decide)]; exact gW⟩
end

theorem ptr_plus (b : block) (o w : Nat) : sem_binary_operation ge.genv_cenv .Oadd (.Vptr b (ofs o)) (tptr tschar) (.Vlong (lr w)) tlong m = some (.Vptr b (ofs (o + w))) := by
  refine (rfl : _ = some (Common.Values.val.Vptr b (Ptrofs.add (ofs o) (Ptrofs.mul (Ptrofs.repr (zOfInt 1)) (Ptrofs.of_int64 (lr w)))))).trans ?_
  congr 2
  apply bvp_inj.1
  rw [bvp_add, bvp_mul, bvp_repr, bvp_repr, bvp_repr, bvp_of_int64, bv64_repr, intOfZ_zOfInt, intOfZ_zOfInt, intOfZ_zOfInt, intOfZ_zOfInt, ← BitVec.ofInt_mul, ← BitVec.ofInt_add]
  congr 1; omega

theorem ofs_inj {a b : Nat} (h : ofs a = ofs b) (ha : a < 2 ^ 64) (hb : b < 2 ^ 64) : a = b := by
  have := congrArg (fun x => intOfZ (Ptrofs.unsigned x)) h
  simp only [unsigned_ofs ha, unsigned_ofs hb, intOfZ_zOfInt] at this
  omega

section
variable {jb vb : block} {vo : Nat} {ps : List Pc} {i w : Nat}

/-- What `append` leaves of the array when a write stopped in the middle of piece `i`: it starts there. -/
theorem wp_rest (hl : VLayout ge) (hV : Vec m vb vo ps) (hr : Room m vb vo (16 * ps.length)) (ha : vo % 8 = 0) (hp : ∀ p ∈ ps, Loose (Span vb vo (16 * ps.length)) p)
    (hi : i ≤ ps.length) (hw : ∀ h : i < ps.length, w < ps[i].s.length) (g : AR le jb vb vo ps.length i) (gW : PTree.get WW le = some (.Vlong (lr w)))
    (hq : ∀ m' ps', ps'.length = ps.length → cat (ps'.drop i) = (cat (ps.drop i)).drop w → Vec m' vb vo ps' → Only (Span vb vo (16 * ps.length)) m m' →
      (∀ W, (∀ p ∈ ps, Loose W p) → ∀ p ∈ ps', Loose W p) → (i < ps.length → cat (ps'.drop i) ≠ []) → Q.normal E0 e le m') : Wp xi ge f restV Q e le m := by
  have hf := hV.fit; have hk := hV.few
  apply wp_seq; apply wp_skip
  refine wp_if (v := Val.of_bool (decide (i < ps.length))) (b := decide (i < ps.length)) (eval_test hV g hi) (by simp [typeof]) ?_
  by_cases h : i < ps.length
  case neg =>
    rw [decide_eq_false h]
    refine wp_skip (hq m ps rfl ?_ hV (Only.refl _ _) (fun _ h => h) fun h' => absurd h' h)
    rw [List.drop_of_length_le (by omega)]; exact List.drop_nil.symm
  rw [decide_eq_true h]
  have hw := hw h
  have ok := hV.ok _ (List.getElem_mem h)
  have hlen := ok.short
  obtain ⟨b, o, hv, hh, hb⟩ := ok.at_.resolve_left fun e => by rw [e] at hw; simp at hw
  have hlo := hp _ (List.getElem_mem h) b o hv hb
  have sub : ∀ {d n b i'}, d + n ≤ 16 → Span vb (vo + 16 * i + d) n b i' → Span vb vo (16 * ps.length) b i' := fun hd hs => ⟨hs.1, by have := hs.2.1; omega, by have := hs.2.2; omega⟩
  apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_sfld (n := 8) (v := .Vptr b (ofs (o + w))) hl.base rfl (eval_viE hl g.v g.i (by omega)) rfl rfl ?_ (fun j hj => hr j ?_) (by omega)
    (eval_bin (eval_cast ((eval_viB hl hV g h).trans (congrArg some hv)) rfl) (eval_tmp gW) (ptr_plus b o w)) rfl rfl fun m1 w1 l1 => ?_
  · show (vo + 16 * i + 0) % 8 = 0; omega
  · exact (sub (d := 0) (n := 8) (by omega) ⟨rfl, hj⟩).2
  have hV1 : Exec.evalExpr ge e le m1 viL = some (.Vlong (lr ps[i].s.length)) := by
    refine (eval_fld hl.len rfl (eval_viE hl g.v g.i (by omega)) rfl (by omega)).trans (w1.load (hV.len i h) (n := 8) rfl fun j hj hs => ?_)
    have := hj.1; have := hs.2.2; omega
  apply wp_seq; apply wp_skip
  refine wp_sfld (n := 8) (v := .Vlong (lr ((ps[i].s.length - w : Nat) : Int))) hl.len rfl (eval_viE hl g.v g.i (by omega)) rfl rfl ?_ (Room.keep (m := m) (fun j hj => hr j ?_) w1) (by omega)
    (eval_bin (x := .Vlong (lr ((ps[i].s.length - w : Nat) : Int))) hV1 (eval_cast (eval_tmp gW) rfl) ?_) rfl rfl fun m2 w2 l2 => ?_
  · show (vo + 16 * i + 8) % 8 = 0; omega
  · exact (sub (d := 8) (n := 8) (by omega) ⟨rfl, hj⟩).2
  · show sem_binary_operation _ .Osub _ tulong _ tulong _ = _
    refine (rfl : _ = some (Common.Values.val.Vlong (Lib.Integers.Int64.sub _ _))).trans ?_
    rw [lr_sub, show ((ps[i].s.length : Int) - (w : Nat)) = ((ps[i].s.length - w : Nat) : Int) by omega]
  have hu : Only (Span vb vo (16 * ps.length)) m m2 := (w1.mono fun _ _ => sub (d := 0) (by omega)).trans (w2.mono fun _ _ => sub (d := 8) (by omega))
  have hset : (ps.set i ⟨.Vptr b (ofs (o + w)), ps[i].s.drop w⟩).drop i = ⟨.Vptr b (ofs (o + w)), ps[i].s.drop w⟩ :: ps.drop (i + 1) := by
    rw [List.drop_eq_getElem_cons (by rw [List.length_set]; exact h), List.getElem_set_self, List.drop_set_of_lt (by omega)]
  have hsplit : ps[i].s = ps[i].s.take w ++ ps[i].s.drop w := (List.take_append_drop ..).symm
  have hcat : cat ((ps.set i ⟨.Vptr b (ofs (o + w)), ps[i].s.drop w⟩).drop i) = (cat (ps.drop i)).drop w := by
    rw [hset, cat_cons, cat_at h, List.drop_append_of_le_length (by omega)]
  have far : ∀ j, j ≠ i → ∀ {d n i'}, d + n ≤ 16 → Within (vo + 16 * j + d) n i' → ¬ Span vb (vo + 16 * i + 0) 8 vb i' ∧ ¬ Span vb (vo + 16 * i + 8) 8 vb i' := fun j hj d n i' hd hi' => by
    have h1 := hi'.1; have h2 := hi'.2
    constructor <;> (intro hs; have h3 := hs.2.1; have h4 := hs.2.2; omega)
  refine hq m2 _ (List.length_set ..) hcat ⟨fun j hj => ?_, fun j hj => ?_, fun p hm => ?_, by rw [List.length_set]; exact hf, by rw [List.length_set]; exact hk⟩ hu ?_ fun _ e => ?_
  · rw [List.length_set] at hj
    by_cases e : j = i
    · subst e; rw [List.getElem_set_self]
      exact w2.load l1 (n := 8) rfl fun i' hi' hs => by have := hi'.2; have := hs.2.1; omega
    · rw [List.getElem_set_ne (Ne.symm e)]
      exact w2.load (w1.load (hV.base j hj) (n := 8) rfl fun i' hi' => (far j e (d := 0) (n := 8) (by omega) hi').1) (n := 8) rfl fun i' hi' => (far j e (d := 0) (n := 8) (by omega) hi').2
  · rw [List.length_set] at hj
    by_cases e : j = i
    · subst e; rw [List.getElem_set_self, List.length_drop]; exact l2
    · rw [List.getElem_set_ne (Ne.symm e)]
      exact w2.load (w1.load (hV.len j hj) (n := 8) rfl fun i' hi' => (far j e (d := 8) (n := 8) (by omega) hi').1) (n := 8) rfl fun i' hi' => (far j e (d := 8) (n := 8) (by omega) hi').2
  · rcases List.mem_or_eq_of_mem_set hm with hm | rfl
    · exact (hV.ok p hm).keep (hp p hm) hu
    · refine ⟨.inl ⟨b, _, rfl⟩, by rw [List.length_drop]; omega, .inr ⟨b, o + w, rfl, ?_, by rw [List.length_drop]; omega⟩⟩
      have h1 := hh.only hu hlo
      rw [hsplit] at h1
      have := h1.split.2
      rwa [List.length_take, Nat.min_eq_left (by omega)] at this
  · intro W hW p hm
    rcases List.mem_or_eq_of_mem_set hm with hm | rfl
    · exact hW p hm
    · intro b' o' hv' hf' i' hi'
      simp only [Common.Values.val.Vptr.injEq] at hv'
      obtain ⟨rfl, hv'⟩ := hv'
      rw [List.length_drop] at hf' hi'
      have : o + w = o' := ofs_inj hv' (by omega) (by omega)
      have h1 := hi'.1; have h2 := hi'.2
      exact hW _ (List.getElem_mem h) b o hv hb i' ⟨by omega, by omega⟩
  · rw [hset, cat_cons] at e
    have := congrArg List.length e
    rw [List.length_append, List.length_drop] at this
    simp only [List.length_nil] at this; omega
end

/-! ## The function -/

/-- What `append` is given: the journal `x` at `jb`, the pieces `ps` at `vo` in `vb`, none of them in its way. -/
structure Given (O : Os xi ge) (m : mem) (jb : block) (x : Jr) (vb : block) (vo : Nat) (ps : List Pc) : Prop where
  j : JAt m jb x
  room : Room m jb 0 40
  vec : Vec m vb vo ps
  vroom : Room m vb vo (16 * ps.length)
  align : vo % 8 = 0
  loose : ∀ p ∈ ps, Loose (AW O jb vb vo ps.length) p
  js : jb ≠ O.sig
  je : jb ≠ O.err
  jv : jb ≠ vb
  vs : vb ≠ O.sig
  ve : vb ≠ O.err
  short : (cat ps).length < 2 ^ 63

/-- The bytes `s` went to the file, in one write or more. -/
def Put (O : Os xi ge) (fd : Nat) (t : trace) (s : List UInt8) : Prop := ∃ ws : List (List UInt8), O.ops fd t = ws.map .write ∧ ws.flatten = s

theorem div_ms (n : Lib.Integers.int64) : ∃ v, sem_binary_operation ge.genv_cenv .Odiv (.Vlong n) tlong (.Vint (ir 1000000)) tint m = some (.Vlong v) := by
  refine ⟨Lib.Integers.Int64.divs n (cast_int_long .Signed (ir 1000000)), ?_⟩
  show (if (Lib.Integers.Int64.eq (cast_int_long .Signed (ir 1000000)) Lib.Integers.Int64.zero ||
    (Lib.Integers.Int64.eq n (Lib.Integers.Int64.repr Lib.Integers.Int64.min_signed) && Lib.Integers.Int64.eq (cast_int_long .Signed (ir 1000000)) Lib.Integers.Int64.mone)) = true then none else _) = _
  rw [show Lib.Integers.Int64.eq (cast_int_long .Signed (ir 1000000)) Lib.Integers.Int64.zero = false from by decide +kernel,
    show Lib.Integers.Int64.eq (cast_int_long .Signed (ir 1000000)) Lib.Integers.Int64.mone = false from by decide +kernel, Bool.and_false]; rfl

theorem signed_lr' {a : Int} (h1 : -2 ^ 63 ≤ a) (h2 : a < 2 ^ 63) : intOfZ (Lib.Integers.Int64.signed (lr a)) = a := by
  rw [intOfZ_Int64_signed, bv64_repr, intOfZ_zOfInt, BitVec.toInt_ofInt]
  apply Int.bmod_eq_of_le <;> omega

theorem lt0 {a : Int} (h1 : -2 ^ 63 ≤ a) (h2 : a < 2 ^ 63) : sem_binary_operation ge.genv_cenv .Olt (.Vlong (lr a)) tlong (.Vint (ir 0)) tint m = some (Val.of_bool (decide (a < 0))) := by
  refine (rfl : _ = some (Val.of_bool (Lib.Integers.Int64.lt (lr a) (cast_int_long .Signed (ir 0))))).trans ?_
  have h0 : intOfZ (Lib.Integers.Int64.signed (cast_int_long .Signed (ir 0))) = 0 := by decide +kernel
  have hs := signed_lr' h1 h2
  congr 2
  have hl : ∀ x y : Lib.Integers.int64, Lib.Integers.Int64.lt x y = decide ((bv64 x).toInt < (bv64 y).toInt) := fun x y => toBV_lt (by decide) x y
  rw [hl, ← intOfZ_Int64_signed, ← intOfZ_Int64_signed, hs, h0]

/-- `append`: all of it and 0, or a part of it, not all, and -1. -/
def appendSpec (O : Os xi ge) (jb : block) (x : Jr) (vb : block) (vo : Nat) (ps : List Pc) : FunSpec where
  pre args m := args = [.Vptr jb (ofs 0), .Vptr vb (ofs vo), .Vint (ir ps.length)] ∧ Given O m jb x vb vo ps
  post _ m t v m' := Only (AW O jb vb vo ps.length) m m' ∧
    ((v = .Vint (ir 0) ∧ Put O x.fd t (cat ps) ∧ ∃ ms, JAt m' jb { x with len := x.len + (cat ps).length, dirty := true, ms := ms }) ∨
     (v = .Vint (ir (-1)) ∧ ∃ q l, Put O x.fd t q ∧ q <+: cat ps ∧ (q = [] ∨ q.length < (cat ps).length) ∧ JAt m' jb { x with len := l }))

/-- At the head of the loop: `ws` are written, what is left starts at piece `i` of `ps'`. -/
structure AInv (O : Os xi ge) (m₀ : mem) (jb : block) (x : Jr) (vb : block) (vo : Nat) (ps : List Pc) (n : Nat) (t : trace) (le : temp_env) (m : mem) (i : Nat) (ps' : List Pc) (ws : List (List UInt8)) : Prop where
  count : ps'.length = ps.length
  le_ : i ≤ ps.length
  n : n = (ps.length - i) + (cat (ps'.drop i)).length + O.left m
  did : O.ops x.fd t = ws.map .write
  all : cat ps = ws.flatten ++ cat (ps'.drop i)
  more : i < ps.length → cat (ps'.drop i) ≠ [] ∨ ws.flatten = []
  vec : Vec m vb vo ps'
  loose : ∀ p ∈ ps', Loose (AW O jb vb vo ps.length) p
  ar : AR le jb vb vo ps.length i
  j : JAt m jb { x with len := x.len + ws.flatten.length }
  only : Only (AW O jb vb vo ps.length) m₀ m

theorem append_ok (O : Os xi ge) (hl : VLayout ge) (hj : JLayout ge) (jb : block) (x : Jr) (vb : block) (vo : Nat) (ps : List Pc) :
    Satisfies xi ge (.Internal jr.fn.append) (appendSpec O jb x vb vo ps) := by
  let le0 := PTree.set KK (.Vint (ir ps.length)) (PTree.set VV (.Vptr vb (ofs vo)) (PTree.set JJ (.Vptr jb (ofs 0)) (create_undef_temps jr.fn.append.fn_temps)))
  refine satisfies_internal (Entry := fun _ m₀ e le m => e = empty_env ∧ le = le0 ∧ m = m₀) ?_ ?_
  · rintro args m ⟨rfl, -⟩
    exact ⟨empty_env, le0, m, ⟨.nil _, norepet_of_nodup (by decide), fun x y hx hy => (by decide : ∀ x ∈ _, ∀ y ∈ _, x ≠ y) x hx y hy, .nil _ _, rfl⟩, rfl, rfl, rfl⟩
  rintro args m₀ ⟨rfl, G⟩
  rw [triple_iff_wp]
  rintro e le m ⟨rfl, rfl, rfl⟩
  have hfew := G.vec.few
  have hfit := G.vec.fit
  have hsh := G.short
  have wsys : ∀ {m1 m2}, Only (fun b _ => b = O.sig ∨ b = O.err) m1 m2 → Only (AW O jb vb vo ps.length) m1 m2 := fun h => h.mono fun _ _ h => h.elim .inl fun h => .inr (.inl h)
  have ej : ∀ {le1 m1}, PTree.get JJ le1 = some (.Vptr jb (ofs 0)) → Exec.evalExpr ge empty_env le1 m1 jE = some (.Vptr jb (ofs 0)) := fun h => by simp only [Exec.evalExpr, h]; rfl
  rw [jr.fn.append.fn_body_eq, append_body]
  apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
  refine wp_set (v := .Vint (ir (0 : Nat))) rfl ?_
  refine wp_loop (I := fun n t e' le' m' => e' = empty_env ∧ ∃ i ps' ws, AInv O m jb x vb vo ps n t le' m' i ps' ws)
    (J := fun n t e' le' m' => e' = empty_env ∧ ∃ n' i ps' ws, n' < n ∧ AInv O m jb x vb vo ps n' t le' m' i ps' ws) ?_ ?_
    (n := (ps.length - 0) + (cat ps).length + O.left m) ⟨rfl, 0, ps, [], rfl, by omega, by simp, O.nil _, by simp, fun _ => .inr rfl, G.vec, G.loose,
      ⟨?_, ?_, ?_, temps_gss _ _ _⟩, G.j, Only.refl _ _⟩
  · rintro n t e' le1 m1 ⟨rfl, i, ps', ws, I⟩
    have hc := I.count; have hi := I.le_
    apply wp_seq; apply wp_seq; apply wp_skip
    refine wp_if (v := Val.of_bool (decide (i < ps'.length))) (b := decide (i < ps'.length)) (eval_test I.vec (hc.symm ▸ I.ar) (by omega)) (by simp [typeof]) ?_
    by_cases h : i < ps'.length
    case neg =>
      -- all is written
      rw [decide_eq_false h]; apply wp_break
      have hall := I.all
      rw [List.drop_of_length_le (by omega), show cat ([] : List Pc) = [] from rfl, List.append_nil] at hall
      have hJ := I.j
      rw [← hall] at hJ
      have put : Put O x.fd t (cat ps) := ⟨ws, I.did, hall.symm⟩
      have ret0 : ∀ {m2 t2}, O.ops x.fd t2 = O.ops x.fd t → Only (AW O jb vb vo ps.length) m m2 → (∃ ms, JAt m2 jb { x with len := x.len + (cat ps).length, dirty := true, ms := ms }) →
          ∃ m', Mem.free_list m2 (blocks_of_env ge empty_env) = some m' ∧ (appendSpec O jb x vb vo ps).post [] m t2 (.Vint (ir 0)) m' := fun {m2 t2} ht ho hJ =>
        ⟨m2, free_empty _, ho, .inl ⟨rfl, ⟨ws, by rw [ht]; exact I.did, hall.symm⟩, hJ⟩⟩
      apply wp_seq; apply wp_seq; apply wp_skip
      have g19 : Exec.evalExpr ge empty_env le1 m1 (jf 19 tint) = some (Val.of_bool x.dirty) := (eval_fld hj.dirty rfl (ej I.ar.j) rfl (by omega)).trans hJ.dirty
      refine wp_if (v := Val.of_bool (!x.dirty)) (b := !x.dirty) (eval_un g19 (by cases x.dirty <;> rfl)) (by simp [typeof]) ?_
      have sub : ∀ {d n b i'}, d + n ≤ 40 → Span jb d n b i' → AW O jb vb vo ps.length b i' := fun hd hs => .inr (.inr (.inr ⟨hs.1, by have := hs.2.1; omega, by have := hs.2.2; omega⟩))
      have hroom := G.room.keep I.only
      have rj : ∀ {m2 d n}, Only (AW O jb vb vo ps.length) m1 m2 → d + n ≤ 40 → Room m2 jb d n := fun ho hd => (Room.keep (m := m1) (fun j hj => hroom j ⟨by omega, by have := hj.2; omega⟩) ho)
      cases hd : x.dirty with
      | true =>
        apply wp_skip
        refine wp_ret rfl (by simp only [Exec.evalExpr]) rfl (ret0 ?_ I.only ⟨x.ms, ?_⟩)
        · simp only [O.app, O.nil, List.append_nil, List.nil_append]
        · obtain ⟨fd, based, len, dur, dirty, dirs, ms⟩ := x
          cases hd; exact hJ
      | false =>
        apply wp_seq; apply wp_seq; apply wp_skip
        refine wp_sfld (n := 4) (v := .Vint (ir 1)) hj.dirty rfl (ej I.ar.j) rfl rfl (by decide) (rj (Only.refl _ _) (by omega)) (by omega) (by simp only [Exec.evalExpr]; rfl) rfl rfl fun m2 w2 l2 => ?_
        have hJ2 := hJ.putDirty (b := true) w2 l2
        have o2 : Only (AW O jb vb vo ps.length) m1 m2 := w2.mono fun _ _ => sub (by omega)
        apply wp_seq
        refine wp_calls O.now (PTree.gempty _ _) rfl rfl ?_
        rintro t3 v3 m3 ⟨w3, ht3, n3, rfl⟩
        have hJ3 := hJ2.keep w3 fun i _ h => h.elim G.js G.je
        have o3 : Only (AW O jb vb vo ps.length) m1 m3 := o2.trans (wsys w3)
        obtain ⟨q, hq⟩ := div_ms (ge := ge) (m := m3) n3
        refine wp_sfld (n := 8) (v := .Vlong q) hj.ms rfl (ej ?_) rfl rfl (by decide) (rj o3 (by omega)) (by omega) (eval_bin (eval_tmp (temps_gss _ _ _)) (w := .Vint (ir 1000000)) (by simp only [Exec.evalExpr]) hq) rfl rfl fun m4 w4 l4 => ?_
        · show PTree.get _ (PTree.set _ _ _) = _
          rw [temps_gso _ _ (by decide)]; exact I.ar.j
        refine wp_ret rfl (by simp only [Exec.evalExpr]) rfl (ret0 ?_ (I.only.trans (o3.trans (w4.mono fun _ _ => sub (by omega)))) ⟨q, hJ3.putMs w4 l4⟩)
        simp only [O.app, O.nil, ht3, List.append_nil, List.nil_append]
    rw [decide_eq_true h]; apply wp_skip
    have hV := I.vec
    have g : AR le1 jb vb vo ps'.length i := hc.symm ▸ I.ar
    have hdl : (ps'.drop i).length = ps'.length - i := List.length_drop
    have hall := congrArg List.length I.all
    rw [List.length_append] at hall
    have hrest : (cat (ps'.drop i)).length < 2 ^ 63 := by omega
    have hvb : ∀ {n j}, n ≤ 16 * ps.length → Within vo n j → AW O jb vb vo ps.length vb j := fun hn hj => .inr (.inr (.inl ⟨rfl, hj.1, by have := hj.2; omega⟩))
    -- the write
    apply wp_seq; apply wp_seq
    refine wp_calls (O.writev x.fd vb (vo + 16 * i) (ps'.drop i)) (PTree.gempty _ _)
      (argsC ((eval_fld hj.fd rfl (ej g.j) rfl (by omega)).trans I.j.fd) rfl (argsC (eval_viP hl g.v g.i (by omega)) rfl (args1 (w := .Vint (ir (ps'.drop i).length)) (eval_bin (eval_tmp g.k) (eval_tmp g.i) rfl) ?_)))
      ⟨rfl, hV.drop i (by omega), fun e => by rw [e] at hdl; simp at hdl; omega, hrest⟩ ?_
    · show some (Common.Values.val.Vint (Lib.Integers.Int.sub (ir ps'.length) (ir i))) = _
      rw [ir_sub, hdl, show ((ps'.length : Int) - (i : Nat)) = ((ps'.length - i : Nat) : Int) by omega]
    rintro t2 v2 m2 ⟨o2, hcase⟩
    have hJ2 := I.j.keep o2 fun _ _ h => h.elim G.js G.je
    -- the writes beside the array
    let W0 : block → Z → Prop := fun b i => b = O.sig ∨ b = O.err ∨ Span jb 0 40 b i
    have w0 : ∀ {b i}, W0 b i → AW O jb vb vo ps.length b i := fun h => h.elim .inl fun h => .inr (h.elim .inl fun h => .inr (.inr h))
    have keep0 : ∀ {m3 m4}, Vec m3 vb vo ps' → Only W0 m3 m4 → Vec m4 vb vo ps' := fun hV w =>
      hV.keep w (fun j _ hh => hh.elim G.vs fun hh => hh.elim G.ve fun hh => G.jv hh.1.symm) fun p hp b o hv hf j hj hh => I.loose p hp b o hv hf j hj (w0 hh)
    have hV2 : Vec m2 vb vo ps' := keep0 hV (o2.mono fun _ _ h => h.elim .inl fun h => .inr (.inl h))
    have O2 := I.only.trans (wsys o2)
    refine wp_set (v := v2) (eval_tmp (temps_gss _ _ _)) ?_
    have g2 := (g.set (idOf 224) v2 (by decide)).set WW v2 (by decide)
    have gW : PTree.get WW (PTree.set WW v2 (PTree.set (idOf 224) v2 le1)) = some v2 := temps_gss _ _ _
    show Wp xi ge _ _ _ empty_env (PTree.set WW v2 (PTree.set (idOf 224) v2 le1)) m2
    revert g2 gW; generalize PTree.set WW v2 (PTree.set (idOf 224) v2 le1) = le2; intro g2 gW
    rcases hcase with ⟨w, hw, hw0, rfl, ht2, hleft⟩ | hbad
    · -- `w` bytes are down
      have hneg : ∀ {le3 m3}, PTree.get WW le3 = some (.Vlong (lr w)) → Exec.evalExpr ge empty_env le3 m3 negW = some (Val.of_bool false) := fun h3 =>
        eval_bin (eval_tmp h3) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) ((lt0 (by omega) (by omega)).trans (by rw [decide_eq_false (by omega)]))
      apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
      refine wp_if (v := Val.of_bool false) (b := false) (hneg gW) (by simp [typeof]) ?_
      refine wp_set (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]) ?_
      have g3 := g2.set (idOf 225) (.Vint (ir 0)) (by decide)
      have gW3 : PTree.get WW (PTree.set (idOf 225) (.Vint (ir 0)) le2) = some (.Vlong (lr w)) := by rw [temps_gso _ _ (by decide)]; exact gW
      refine wp_if (v := Val.of_bool false) (b := false) (eval_tmp (temps_gss _ _ _)) (by simp [typeof]) ?_
      apply wp_skip
      show Wp xi ge _ _ _ empty_env (PTree.set (idOf 225) (.Vint (ir 0)) le2) m2
      revert g3 gW3; generalize PTree.set (idOf 225) (.Vint (ir 0)) le2 = le3; intro g3 gW3
      apply wp_seq; apply wp_seq; apply wp_skip
      refine wp_if (v := Val.of_bool false) (b := false) (hneg gW3) (by simp [typeof]) ?_
      apply wp_skip
      -- the journal is longer
      apply wp_seq; apply wp_seq; apply wp_skip
      have hroom : Room m2 jb 8 8 := Room.keep (m := m) (fun j hj => G.room j ⟨by have := hj.1; omega, by have := hj.2; omega⟩) O2
      refine wp_sfld (n := 8) (v := .Vlong (lr ((x.len + ws.flatten.length + w : Nat) : Int))) hj.len rfl (ej g3.j) rfl rfl (by decide) hroom (by omega)
        (eval_bin (x := .Vlong (lr ((x.len + ws.flatten.length + w : Nat) : Int))) ((eval_fld hj.len rfl (ej g3.j) rfl (by omega)).trans hJ2.len) (eval_cast (eval_tmp gW3) rfl) ?_) rfl rfl fun m3 w3 l3 => ?_
      · refine (rfl : _ = some (Common.Values.val.Vlong (Lib.Integers.Int64.add _ _))).trans ?_
        rw [lr_add]; rfl
      have hJ3 := hJ2.putLen w3 l3
      have w0' : Only W0 m2 m3 := w3.mono fun _ _ hs => .inr (.inr ⟨hs.1, by have := hs.2.1; omega, by have := hs.2.2; omega⟩)
      have w3' : Only (AW O jb vb vo ps.length) m2 m3 := w0'.mono fun _ _ => w0
      have hV3 : Vec m3 vb vo ps' := keep0 hV2 w0'
      -- what is written whole is passed, and the piece it stopped in cut
      apply wp_seq
      refine wp_pass hl hV3 hrest (by omega) hw g3 gW3 fun le4 i' w' S hin g4 gW4 => ?_
      refine wp_rest hl hV3 (Room.keep (m := m) (hc.symm ▸ G.vroom) (O2.trans w3')) G.align (fun p hp => ?_) S.to_ hin g4 gW4 fun m4 ps'' hc4 hcat hV4 o4 hlo hne => ?_
      · exact fun b o hv hf j hj hh => I.loose p hp b o hv hf j hj (.inr (.inr (.inl (hc ▸ hh))))
      have hL := S.len; have hf4 := S.from_; have ht4 := S.to_
      have hcl := congrArg List.length hcat
      rw [List.length_drop] at hcl
      have hdone : (ws ++ [(cat (ps'.drop i)).take w]).flatten ++ cat (ps''.drop i') = cat ps := by
        rw [hcat, ← S.rest, I.all, List.flatten_append, List.append_assoc]; simp
      have hfl : (ws ++ [(cat (ps'.drop i)).take w]).flatten.length = ws.flatten.length + w := by
        rw [List.flatten_append, List.length_append]; simp only [List.flatten_cons, List.flatten_nil, List.append_nil, List.length_take]; omega
      have o4' : Only (AW O jb vb vo ps.length) m3 m4 := o4.mono fun _ _ hh => .inr (.inr (.inl (hc ▸ hh)))
      have hJ4 := hJ3.keep o4 fun j hj hh => G.jv hh.1
      have hleft4 : O.left m4 = O.left m2 := by
        rw [O.left_keep (Mem.unchanged_on_implies _ _ _ _ o4.rest fun b _ hb _ hh => G.vs (hh.1.symm.trans hb)),
          O.left_keep (Mem.unchanged_on_implies _ _ _ _ w3.rest fun b _ hb _ hh => G.js (hh.1.symm.trans hb))]
      refine ⟨rfl, _, i', ps'', ws ++ [(cat (ps'.drop i)).take w], ?_, hc4.trans hc, by omega, rfl, ?_, hdone.symm, fun hi' => .inl (hne (by omega)), hV4, ?_, hc ▸ g4, ?_, O2.trans (w3'.trans o4')⟩
      · rw [I.n, hcl, hleft4]
        by_cases hw00 : w = 0
        · have := hw0 hw00
          have : i < i' := by
            refine Nat.lt_of_le_of_ne hf4 fun e => ?_
            subst e
            have h1 := hin h
            have h2 := congrArg List.length (cat_at h)
            rw [List.length_append, this, List.length_nil] at h2
            have := S.len
            omega
          omega
        · omega
      · simp only [O.app, O.nil, ht2, I.did, List.append_nil, List.nil_append, List.map_append, List.map_cons, List.map_nil]
      · exact hlo _ I.loose
      · rw [hfl, ← Nat.add_assoc]; exact hJ4
    · -- it failed
      have hv2 : v2 = .Vlong (lr (-1)) := hbad.elim (·.1) (·.1)
      subst hv2
      have hneg : ∀ {le3 m3}, PTree.get WW le3 = some (.Vlong (lr (-1))) → Exec.evalExpr ge empty_env le3 m3 negW = some (Val.of_bool true) := fun h3 =>
        eval_bin (eval_tmp h3) (w := .Vint (ir 0)) (by simp only [Exec.evalExpr]) ((lt0 (by omega) (by omega)).trans (by rw [decide_eq_true (by omega)]))
      apply wp_seq; apply wp_seq; apply wp_seq; apply wp_skip
      refine wp_if (v := Val.of_bool true) (b := true) (hneg gW) (by simp [typeof]) ?_
      apply wp_seq
      refine wp_calls O.errno (PTree.gempty _ _) (vargs := []) rfl rfl ?_
      rintro _ _ m3 ⟨rfl, hm, rfl⟩
      obtain rfl : m2 = m3 := hm.symm
      obtain ⟨e, he, hbad⟩ : ∃ e, Mem.load .Mint32 m2 O.err (zOfInt (0 : Nat)) = some (.Vint e) ∧ ((Lib.Integers.Int.eq e (ir 4) = true ∧ O.ops x.fd t2 = [] ∧ O.left m2 < O.left m1) ∨
          (Lib.Integers.Int.eq e (ir 4) = false ∧ ∃ q, q <+: cat (ps'.drop i) ∧ (q = [] ∨ q.length < (cat (ps'.drop i)).length) ∧ O.ops x.fd t2 = [.write q])) := by
        rcases hbad with ⟨-, h1, h2, h3⟩ | ⟨-, ⟨e, h1, h2⟩, h3⟩
        · exact ⟨ir 4, h1, .inl ⟨by decide +kernel, h2, h3⟩⟩
        · exact ⟨e, h1, .inr ⟨h2, h3⟩⟩
      refine wp_set (v := Val.of_bool (Lib.Integers.Int.eq e (ir 4))) (eval_cast (eval_bin (v := .Vint e) (w := .Vint (ir 4)) ?_ (by simp only [Exec.evalExpr]) rfl) (of_boolT _)) ?_
      · refine Eq.trans ?_ he
        show Exec.evalExpr ge empty_env (PTree.set _ _ le2) m2 (.Ederef (tmp 226 (tptr tint)) tint) = _
        simp only [Exec.evalExpr, temps_gss]
        rfl
      have g3 := (g2.set (idOf 226) (.Vptr O.err (ofs 0)) (by decide)).set (idOf 225) (Val.of_bool (Lib.Integers.Int.eq e (ir 4))) (by decide)
      refine wp_if (v := Val.of_bool (Lib.Integers.Int.eq e (ir 4))) (b := Lib.Integers.Int.eq e (ir 4)) (eval_tmp (temps_gss _ _ _)) (by simp [typeof]) ?_
      rcases hbad with ⟨h4, ht2, hlt⟩ | ⟨h4, q, hq1, hq2, ht2⟩
      · -- by a signal: again
        have g3 : AR _ jb vb vo ps'.length i := h4 ▸ g3
        rw [h4]
        apply wp_continue
        refine ⟨rfl, _, i, ps', ws, ?_, hc, hi, rfl, ?_, I.all, I.more, hV2, I.loose, hc ▸ g3, hJ2, O2⟩
        · rw [I.n]; omega
        · simp only [O.app, O.nil, ht2, I.did, List.append_nil]
      · rw [h4]; apply wp_skip
        apply wp_seq; apply wp_seq; apply wp_skip
        refine wp_if (v := Val.of_bool true) (b := true) (hneg ?_) (by simp [typeof]) ?_
        · show PTree.get _ (PTree.set _ _ (PTree.set _ _ _)) = _
          rw [temps_gso _ _ (by decide), temps_gso _ _ (by decide)]; exact gW
        have hall' : cat ps = ws.flatten ++ cat (ps'.drop i) := I.all
        refine wp_ret (i := ir (-1)) rfl (by simp only [Exec.evalExpr]; rfl) rfl ⟨m2, free_empty _, O2, .inr ⟨rfl, ws.flatten ++ q, _, ⟨ws ++ [q], ?_, ?_⟩, ?_, ?_, hJ2⟩⟩
        · simp only [O.app, O.nil, ht2, I.did, List.append_nil, List.nil_append, List.map_append, List.map_cons, List.map_nil]
        · rw [List.flatten_append]; simp
        · rw [hall']; exact (List.prefix_append_right_inj _).2 hq1
        · rw [List.length_append]
          rcases hq2 with rfl | hq2
          · rcases I.more (by omega) with hm | hm
            · right
              have := List.length_pos_iff.2 hm
              simp only [List.length_nil]; omega
            · left; rw [hm]; rfl
          · right; omega
  · rintro n t e' le1 m1 ⟨rfl, n', i, ps', ws, hn, I⟩
    exact wp_skip ⟨n', hn, rfl, i, ps', ws, by rw [show t ++ E0 = t from List.append_nil t]; exact I⟩
  all_goals simp (config := {decide := true}) only [le0, temps_gso, temps_gss]

#print axioms append_ok

end Homeros.Reader
