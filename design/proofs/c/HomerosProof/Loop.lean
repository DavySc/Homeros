import HomerosProof.BaseFn

/-! # `replay`: all the records of a journal -/

namespace Homeros.Reader

open CompCert4Lean CompCert4Lean.Cfrontend.Clight CompCert4Lean.Cfrontend.Cop CompCert4Lean.Cfrontend.Ctypes
open CompCert4Lean.Common.Values CompCert4Lean.Common.Events CompCert4Lean.Common.ExternalCalls
open CompCert4Lean.Common.Memory CompCert4Lean.Common.AST CompCert4Lean.Common.Globalenvs CompCert4Lean.Common.Memtype CompCert4Lean.Common.Memdata
open CompCert4Lean.Foundation.Numbers.Rocq.Coq CompCert4Lean.Lib.Maps CompCert4Lean.Lib.Integers
open NautyVerified NautyVerified.Logic NautyVerified.Word NautyVerified.Proofs NautyVerified.Source

/-! ## What the records say -/

/-- What was read: whose journal it is, the text, its state, the file's identity. -/
structure Got where
  name : List UInt8
  text : List UInt8
  st : Nat
  id : List (memory_chunk × Nat × val)

/-- The next record is taken for a base. -/
def isB (g : Option Got) (s : List UInt8) : Bool := g.isNone || (decide (8 ≤ s.length) && decide (s.take 7 = NAME))

/-- The file's name so far; `fn` is the one given. -/
abbrev nameOf (fn : List UInt8) (g : Option Got) : List UInt8 := g.elim fn (·.name)

/-- One record, of `n` bytes. -/
inductive Turn (fn : List UInt8) : Option Got → List UInt8 → Got → Nat → Prop
  | base {g s} : isB g s = true → Whole s → Named (nameOf fn g) (bName s) → Turn fn g s ⟨bName s, bText s, bSt s, bId s⟩ (bA s + bN s + 4)
  | edit {g s} : isB (some g) s = false → Edit s g.text →
      Turn fn (some g) s { g with text := splice g.text (ePos s) (eDel s) (eIns s), st := eSt s } (28 + eLen s + 4)

/-- `g` is what the first `k` bytes of the journal `s` say. -/
inductive Path (fn s : List UInt8) : Option Got → Nat → Prop
  | nil : Path fn s none 0
  | turn {g k g' n} : Path fn s g k → Turn fn g (s.drop k) g' n → Path fn s (some g') (k + n)

/-- No record follows. -/
def Stuck (g : Option Got) (s : List UInt8) : Prop :=
  if isB g s then ¬ Newer s ∧ ¬ Whole s else ∀ g₀ ∈ g, ¬ Edit s g₀.text

/-- What follows is not for this build or this file. -/
def Refused (fn : List UInt8) (g : Option Got) (s : List UInt8) : Prop :=
  isB g s = true ∧ (Newer s ∨ Whole s ∧ ¬ Named (nameOf fn g) (bName s))

theorem Turn.fits {fn g s g' n} (h : Turn fn g s g' n) : 0 < n ∧ n ≤ s.length := by
  cases h with
  | base _ h _ => have := h.fits; omega
  | edit _ h => have := h.whole; omega

theorem Path.le {fn s g k} (h : Path fn s g k) : k ≤ s.length := by
  induction h with
  | nil => omega
  | turn _ t ih => have := t.fits.2; rw [List.length_drop] at this; omega

/-! ## Where things are -/

/-- `replay`'s variables (`r`, `e`, `st`, `s`); the journal `j`; `*t`, `*id`,
`*state`; `errno`, `MAGIC`, the file's name, `*end`. -/
structure Pl where
  (r e st s j t i u err g fb z : block)
  (jo to io uo fo zo : Nat)

abbrev Pl.out (P : Pl) : Out := ⟨P.r, P.j, P.err, P.g, 0, fun _ _ => False⟩
abbrev Pl.dst (P : Pl) : Dst := ⟨P.t, P.i, P.u, P.to, P.io, P.uo⟩
abbrev Pl.blk (P : Pl) (x : block) : Blk := ⟨P.r, P.e, P.st, P.s, P.j, P.t, x, P.u, P.to, P.uo⟩
abbrev Pl.ours (P : Pl) (b : block) : Prop := b = P.r ∨ b = P.e ∨ b = P.st ∨ b = P.s

/-- The caller's places; they lie apart. -/
structure Places (P : Pl) (m : mem) (s fn : List UInt8) : Prop where
  held : Held m P.j P.jo s
  jv : Mem.valid_block m P.j
  file : File m P.fb P.fo fn
  tp : Mem.load Mptr m P.t (zOfInt P.to) = some NULL
  rt : Room m P.t P.to 8
  ri : Room m P.i P.io 40
  ru : Room m P.u P.uo 4
  rz : Room m P.z P.zo 8
  err : Room m P.err 0 4
  magic : Held m P.g 0 (NAME ++ [2])
  fit : P.jo + s.length + 32 < 2 ^ 64
  ej : P.err ≠ P.j
  ge : P.g ≠ P.err
  fj : P.fb ≠ P.j
  fg : P.fb ≠ P.g
  fe : P.fb ≠ P.err
  ti : P.t ≠ P.i
  tu : P.t ≠ P.u
  iu : P.i ≠ P.u
  j : P.j ≠ P.t ∧ P.j ≠ P.i ∧ P.j ≠ P.u
  g : P.g ≠ P.t ∧ P.g ≠ P.i ∧ P.g ≠ P.u
  errD : P.err ≠ P.t ∧ P.err ≠ P.i ∧ P.err ≠ P.u
  fbD : P.fb ≠ P.t ∧ P.fb ≠ P.i ∧ P.fb ≠ P.u
  z : P.z ≠ P.t ∧ P.z ≠ P.i ∧ P.z ≠ P.u ∧ P.z ≠ P.j ∧ P.z ≠ P.g ∧ P.z ≠ P.err
  zf : P.z = P.fb → P.fo + 4096 ≤ P.zo ∨ P.zo + 8 ≤ P.fo
  ta : P.to % 8 = 0
  ia : P.io % 8 = 0
  ua : P.uo % 4 = 0
  za : P.zo % 8 = 0
  tf : P.to + 8 < 2 ^ 64
  jf : P.io + 40 < 2 ^ 64
  uf : P.uo + 4 < 2 ^ 64
  zfit : P.zo + 8 < 2 ^ 64

/-- What `replay` may write that is older than it. -/
abbrev Pl.W (P : Pl) (b : block) (i : Z) : Prop := b = P.err ∨ Span P.fb P.fo 4096 b i ∨ P.dst.At b i ∨ Span P.z P.zo 8 b i

/-- `*t`, `*id` and `*state` show `g`; the text's blocks are in `N`. -/
def Shows {xi ge} (T : TextLib xi ge) (N : block → Prop) (m : mem) (P : Pl) : Option Got → Prop
  | none => Mem.load Mptr m P.t (zOfInt P.to) = some NULL
  | some g => ∃ x, Mem.load Mptr m P.t (zOfInt P.to) = some (.Vptr x (ofs 0)) ∧ T.Is m x g.text ∧ (∀ b, T.foot m x b → N b) ∧
      Flds m P.i P.io g.id ∧ Mem.load .Mint32 m P.u (zOfInt P.uo) = some (.Vint (ir g.st))

/-- A block made since, that is no variable of `replay`'s. -/
abbrev Pl.New (P : Pl) (m₀ : mem) (b : block) : Prop := ¬ Mem.valid_block m₀ b ∧ ¬ P.ours b

/-- `k` bytes of the journal `s` are read, and say `g`. -/
structure Inv {xi ge} (T : TextLib xi ge) (m₀ m : mem) (P : Pl) (s fn : List UInt8) (g : Option Got) (k : Nat) : Prop where
  path : Path fn s g k
  rd : Rd m P.r 0 P.j (P.jo + k) (s.drop k) true
  own : ∀ b n, (b, n) ∈ [(P.r, 24), (P.e, 24), (P.st, 4), (P.s, 4)] → Own m b (zOfInt (n : Nat))
  file : File m P.fb P.fo (nameOf fn g)
  shows : Shows T (P.New m₀) m P g
  thru : Thru (fun _ => False) P.W m₀ m

/-- `replay_base`, as it was proved. -/
abbrev baseFn {xi ge} (T : TextLib xi ge) (err g : block) : Prop := ∀ (O : Out) D fb fo so s fn p F, O.err = err → O.g = g →
  Calls xi ge jr.id.replay_base [tptr tRd, tptr tschar, tptr (tptr tText), tptr tuint, tptr tId] tint (baseSpec T O D fb fo so s fn p F)

section
variable {xi : ExternalCalls} {ge : genv} {f : function} {Q : Post} {e : env} {le : temp_env} {m₀ m : mem} {P : Pl} {T : TextLib xi ge} {s fn : List UInt8} {g : Option Got} {k : Nat}

/-- `!*t || (r.n >= 8 && !memcmp(r.p, MAGIC, 7))` -/
theorem wp_isB {rest : statement} (K : TextMake T) (hl : Layout ge) (hc : cmpFn xi ge) (hM : Genv.find_symbol ge.genv_genv jr.id.MAGIC = some P.g) (hv : Locals e P.r P.e P.st P.s)
    (H : Places P m₀ s fn) (I : Inv T m₀ m P s fn g k) (hg : Held m P.g 0 (NAME ++ [2])) (gT : PTree.get TP le = some (.Vptr P.t (ofs P.to)))
    (hq : ∀ le', Params le le' → PTree.get (idOf 225) le' = some (Val.of_bool (isB g (s.drop k))) → Wp xi ge f rest Q e le' m) :
    Wp xi ge f (.Ssequence (skip1 (.Sifthenelse (.Eunop .Onotbool tX tint) (.Sset (idOf 225) (ci 1 tint))
    (skip1 (.Sifthenelse (.Ebinop .Oge nX (ci 8 tint) tint)
      (.Ssequence (.Ssequence (cmpS 226 pX magicA (ci 7 tint)) (.Sset (idOf 225) (.Ecast (.Eunop .Onotbool (tmp 226 tint) tint) tbool)))
        (.Sset (idOf 225) (.Ecast (tmp 225 tint) tbool)))
      (skip1 (.Sset (idOf 225) (.Ecast (ci 0 tint) tbool))))))) rest) Q e le m := by
  have htf := H.tf
  have hfit := H.fit
  have hrd : Rd m (P.blk P.r).r 0 (P.blk P.r).j (P.jo + k) (s.drop k) true := I.rd
  have hv' : Locals e (P.blk P.r).r (P.blk P.r).e (P.blk P.r).st (P.blk P.r).s := hv
  have htX : ∀ v, Mem.load Mptr m P.t (zOfInt P.to) = some v → Exec.evalExpr ge e le m tX = some v := fun v h => by
    simp only [Exec.evalExpr, gT]
    show Mem.load _ _ _ (Ptrofs.unsigned _) = _
    rw [unsigned_ofs (by omega)]; exact h
  apply wp_seq; apply wp_seq; apply wp_skip
  cases g with
  | none =>
    refine wp_if (v := Val.of_bool true) (b := true) (eval_un (htX _ I.shows) rfl) (by simp [typeof]) ?_
    exact wp_set (v := .Vint (ir 1)) (by simp only [Exec.evalExpr]) (hq _ (Params.set (fun _ _ => rfl) _ (by decide)) (temps_gss _ _ _))
  | some g₀ =>
    obtain ⟨x, h1, h2, -⟩ := I.shows
    refine wp_if (v := Val.of_bool false) (b := false) (eval_un (htX _ h1) ?_) (by simp [typeof]) ?_
    · show (Option.map _ (if Mem.weak_valid_pointer m x (Ptrofs.unsigned (ofs 0)) = true then _ else _)) = _
      rw [ite_eq_left (K.ptr h2)]; rfl
    show Wp xi ge f (skip1 _) _ e le m
    apply wp_seq; apply wp_skip
    generalize hr : s.drop k = r at *
    have hrl : r.length < 2 ^ 64 := by have := congrArg List.length hr; rw [List.length_drop] at this; omega
    refine wp_if (v := Val.of_bool (decide (8 ≤ r.length))) (b := decide (8 ≤ r.length)) (eval_bin (eval_n (B := P.blk P.r) hl hv' hrd) (w := .Vint (ir 8)) (by simp only [Exec.evalExpr]) ?_) (by simp [typeof]) ?_
    · refine (rfl : _ = some (Val.of_bool (!Lib.Integers.Int64.ltu (lr r.length) (lr 8)))).trans ?_
      have h8 : Lib.Integers.Int64.ltu (lr r.length) (lr 8) = decide (r.length < 8) := lr_ltu (a := r.length) (b := 8) hrl (by decide)
      rw [h8]; congr 2
      by_cases h : 8 ≤ r.length
      · rw [decide_eq_true h, decide_eq_false (by omega)]; rfl
      · rw [decide_eq_false h, decide_eq_true (by omega)]; rfl
    by_cases h : 8 ≤ r.length
    · rw [decide_eq_true h]
      apply wp_seq
      have h7 : (r.take 7).length = 7 := by simp; omega
      refine wp_cmpS hc (hv.none _ (by decide)) (t := 226) (x := r.take 7) (y := NAME) (eval_p (B := P.blk P.r) hl hv' hrd) rfl (vb := .Vptr P.g (ofs 0)) ?_ rfl (vn := .Vint (ir 7)) (by simp only [Exec.evalExpr])
        (by rw [h7]; rfl) ?_ hg.split.1 h7 fun i hi => ?_
      · simp only [Exec.evalExpr, Exec.lvalOfVar, hv.none jr.id.MAGIC (by decide), hM]; rfl
      · have h3 := hrd.src
        rw [← List.take_append_drop 7 r] at h3; exact h3.split.1
      have hB : isB (some g₀) r = decide (r.take 7 = NAME) := by unfold isB; rw [decide_eq_true h]; rfl
      rw [hB] at hq
      refine wp_set (v := Val.of_bool (decide (r.take 7 = NAME))) (eval_cast (eval_un (eval_tmp (temps_gss _ _ _)) (notI i)) (by rw [hi]; exact of_boolT _)) ?_
      refine wp_set (v := Val.of_bool (decide (r.take 7 = NAME))) (eval_cast (eval_tmp (temps_gss _ _ _)) (of_boolT _)) (hq _ ?_ (temps_gss _ _ _))
      exact ((Params.set (fun _ _ => rfl) _ (by decide)).set _ (by decide)).set _ (by decide)
    · rw [decide_eq_false h]
      have hB : isB (some g₀) r = false := by unfold isB; rw [decide_eq_false h]; rfl
      rw [hB] at hq
      show Wp xi ge f (skip1 _) _ e le m
      apply wp_seq; apply wp_skip
      exact wp_set (v := .Vint (ir 0)) (by simp only [Exec.evalExpr]; rfl) (hq _ (Params.set (fun _ _ => rfl) _ (by decide)) (temps_gss _ _ _))
/-! ## Nothing of it was written -/

theorem Shows.keep' (K : TextMake T) {N : block → Prop} {W : block → Z → Prop} {m' : mem} (h : Shows T N m P g) (hu : Mem.unchanged_on (fun b i => Mem.valid_block m b ∧ ¬ W b i) m m')
    (hN : ∀ b i, N b → ¬ W b i) (vt : Mem.valid_block m P.t) (vi : Mem.valid_block m P.i) (vu : Mem.valid_block m P.u) (ht : ∀ i, ¬ W P.t i) (hi : ∀ i, ¬ W P.i i) (hU : ∀ i, ¬ W P.u i) :
    Shows T N m' P g := by
  cases g with
  | none => exact load_keep h hu fun i => ⟨vt, ht i⟩
  | some g =>
    obtain ⟨x, h1, h2, h3, h4, h5⟩ := h
    obtain ⟨h6, h7⟩ := T.keep h2 (Mem.unchanged_on_implies _ _ _ _ hu fun b i hb _ => ⟨K.old h2 hb, hN b i (h3 b hb)⟩)
    exact ⟨x, load_keep h1 hu fun i => ⟨vt, ht i⟩, h6, fun b hb => h3 b ((h7 b).1 hb), fun y hy => load_keep (h4 y hy) hu fun i => ⟨vi, hi i⟩, load_keep h5 hu fun i => ⟨vu, hU i⟩⟩

theorem Shows.keep (K : TextMake T) {N : block → Prop} {W : block → Z → Prop} {m' : mem} (h : Shows T N m P g) (hu : Thru (fun _ => False) W m m') (hN : ∀ b i, N b → ¬ W b i)
    (vt : Mem.valid_block m P.t) (vi : Mem.valid_block m P.i) (vu : Mem.valid_block m P.u) (ht : ∀ i, ¬ W P.t i) (hi : ∀ i, ¬ W P.i i) (hU : ∀ i, ¬ W P.u i) : Shows T N m' P g :=
  h.keep' K (Mem.unchanged_on_implies _ _ _ _ hu.rest fun _ _ hb _ => ⟨hb.1, id, hb.2⟩) hN vt vi vu ht hi hU

theorem File.keep {F : block → Prop} {W : block → Z → Prop} {m' : mem} {fb fo} (h : File m fb fo fn) (hu : Thru F W m m') (hF : ¬ F fb) (hW : ∀ i, Within fo 4096 i → ¬ W fb i) : File m' fb fo fn := by
  have hv : Mem.valid_block m fb := h.held.valid (by simp)
  refine ⟨h.held.keep hu.rest fun i hi => ⟨hv, hF, hW i ⟨hi.1, ?_⟩⟩, h.str, fun hn => hu.room (h.room hn) hv hF, h.short, h.fit⟩
  have h1 := hi.2; have h2 := h.short
  rw [List.length_append, List.length_singleton] at h1; omega

/-- `replay`'s variables are new, and four. -/
structure Mine4 (P : Pl) (m₀ : mem) : Prop where
  new : ∀ b, P.ours b → ¬ Mem.valid_block m₀ b
  er : P.e ≠ P.r
  tr : P.st ≠ P.r
  sr : P.s ≠ P.r
  te : P.st ≠ P.e
  se : P.s ≠ P.e
  st : P.s ≠ P.st

/-- The older blocks. -/
structure Olds (P : Pl) (m₀ : mem) : Prop where
  j : Mem.valid_block m₀ P.j
  t : Mem.valid_block m₀ P.t
  i : Mem.valid_block m₀ P.i
  u : Mem.valid_block m₀ P.u
  err : Mem.valid_block m₀ P.err
  g : Mem.valid_block m₀ P.g
  fb : Mem.valid_block m₀ P.fb
  z : Mem.valid_block m₀ P.z

theorem Places.olds (H : Places P m₀ s fn) : Olds P m₀ := ⟨H.jv, valid_room H.rt (by omega), valid_room H.ri (by omega), valid_room H.ru (by omega), valid_room H.err (by omega),
  H.magic.valid (by decide), H.file.held.valid (by simp), valid_room H.rz (by omega)⟩

/-- What holds when `replay` returns `i`; `N`: where the text may be. -/
inductive Fin' {xi ge} (T : TextLib xi ge) (N : block → Prop) (m₀ : mem) (P : Pl) (s fn : List UInt8) : Int → mem → Prop
  /-- What was read up to a record that is torn, damaged or does not apply. -/
  | stop {m : mem} {g : Option Got} {k : Nat} : Path fn s g k → Stuck g (s.drop k) → File m P.fb P.fo (nameOf fn g) → Shows T N m P g →
      (g ≠ none → Mem.load .Mint64 m P.z (zOfInt P.zo) = some (.Vlong (lr k))) → Thru (fun _ => False) P.W m₀ m → Fin' T N m₀ P s fn 0 m
  | refused {m : mem} {g : Option Got} {k : Nat} : Path fn s g k → Refused fn g (s.drop k) → Shows T N m P g → Thru (fun _ => False) P.W m₀ m → Fin' T N m₀ P s fn (-1) m
  /-- No memory; what `*t` points at can be freed. -/
  | memory {m : mem} {g : Option Got} {k : Nat} {g' : Got} {n : Nat} : Path fn s g k → Turn fn g (s.drop k) g' n → (Mem.load Mptr m P.t (zOfInt P.to) = some NULL ∨
      ∃ x t, Mem.load Mptr m P.t (zOfInt P.to) = some (.Vptr x (ofs 0)) ∧ T.Is m x t ∧ ∀ b, T.foot m x b → N b) → Thru (fun _ => False) P.W m₀ m → Fin' T N m₀ P s fn (-1) m

theorem Inv.ownAll (I : Inv T m₀ m P s fn g k) {F W} {m' : mem} (hu : Thru F W m m') (hF : ∀ b, F b → ¬ P.ours b) :
    ∀ b n, (b, n) ∈ [(P.r, 24), (P.e, 24), (P.st, 4), (P.s, 4)] → Own m' b (zOfInt (n : Nat)) := fun b n hb i hi => by
  have ho : P.ours b ∧ 0 < n := by
    simp only [List.mem_cons, List.not_mem_nil, or_false, Prod.mk.injEq] at hb
    rcases hb with ⟨rfl, rfl⟩ | ⟨rfl, rfl⟩ | ⟨rfl, rfl⟩ | ⟨rfl, rfl⟩ <;> exact ⟨by simp [Pl.ours], by omega⟩
  exact hu.perm _ _ _ _ (valid_room ((I.own b n hb).room (n := n) (intOfZ_zOfInt _)) ho.2) (fun h => hF b h ho.1) (I.own b n hb i hi)

theorem Inv.oursValid (I : Inv T m₀ m P s fn g k) {b : block} (hb : P.ours b) : Mem.valid_block m b := by
  have h := I.own
  rcases hb with rfl | rfl | rfl | rfl
  · exact valid_room ((h P.r 24 (by simp)).room (n := 24) (intOfZ_zOfInt _)) (by omega)
  · exact valid_room ((h P.e 24 (by simp)).room (n := 24) (intOfZ_zOfInt _)) (by omega)
  · exact valid_room ((h P.st 4 (by simp)).room (n := 4) (intOfZ_zOfInt _)) (by omega)
  · exact valid_room ((h P.s 4 (by simp)).room (n := 4) (intOfZ_zOfInt _)) (by omega)

/-! ## A base -/

theorem Inv.before (H : Places P m₀ s fn) (V : Mine4 P m₀) (I : Inv T m₀ m P s fn g k) :
    ∃ p F, Before T m P.out P.dst P.fb P.fo (P.jo + k) (s.drop k) (nameOf fn g) p F ∧ ∀ b, F b → P.New m₀ b := by
  have O := H.olds
  have hk := I.path.le
  have hfit := H.fit
  have nr : ∀ {b}, Mem.valid_block m₀ b → b ≠ P.r := fun hv h => V.new P.r (.inl rfl) (h ▸ hv)
  obtain ⟨p, F, hp, hw, hF⟩ : ∃ p F, Mem.load Mptr m P.t (zOfInt P.to) = some p ∧ Was T m p F ∧ ∀ b, F b → P.New m₀ b := by
    have h := I.shows
    cases g with
    | none => exact ⟨NULL, fun _ => False, h, .inl ⟨rfl, fun _ => id⟩, fun _ h => h.elim⟩
    | some g => obtain ⟨x, h1, h2, h3, -⟩ := h; exact ⟨_, _, h1, .inr ⟨x, _, rfl, h2, rfl⟩, h3⟩
  have fo : ∀ {b c}, F b → Mem.valid_block m₀ c → b ≠ c := fun h hv e => (hF _ h).1 (e ▸ hv)
  have hg : ∀ i, ¬ P.W P.g i := fun i h => by
    rcases h with h | h | (h | h | h) | h
    · exact H.ge h
    · exact H.fg h.1.symm
    · exact H.g.1 h.1
    · exact H.g.2.1 h.1
    · exact H.g.2.2 h.1
    · exact H.z.2.2.2.2.1 h.1.symm
  refine ⟨p, F, ⟨I.rd, I.file, hp, hw, I.thru.room H.rt O.t id, I.thru.room H.ri O.i id, I.thru.room H.ru O.u id, I.thru.room H.err O.err id, I.thru.held H.magic O.g id hg, I.thru.valid O.j,
    by rw [List.length_drop]; omega, fun _ _ => id, ?_⟩, hF⟩
  exact ⟨nr O.err, H.ej, nr O.g, H.ge, nr O.j, H.fj, H.fg, nr O.fb, H.fe, H.ti, H.tu, H.iu, H.j, ⟨(nr O.t).symm, (nr O.i).symm, (nr O.u).symm⟩, H.errD, H.fbD,
    fun b h => ⟨fo h O.t, fo h O.i, fo h O.u, fo h O.j, fun e => (hF b h).2 (.inl e), fo h O.fb, fo h O.err⟩, H.ta, H.ia, H.ua, H.tf, H.jf, H.uf⟩

/-- What `replay_base` leaves. -/
theorem Inv.after (H : Places P m₀ s fn) (V : Mine4 P m₀) (K : TextMake T) (I : Inv T m₀ m P s fn g k) (hb : isB g (s.drop k) = true)
    (hz : g ≠ none → Mem.load .Mint64 m P.z (zOfInt P.zo) = some (.Vlong (lr k))) {F : block → Prop} (hF : ∀ b, F b → P.New m₀ b) {i : Int} {m' : mem}
    (A : After T m P.out P.dst P.fb P.fo (P.jo + k) (s.drop k) (nameOf fn g) F i m') :
    (∀ b n, (b, n) ∈ [(P.r, 24), (P.e, 24), (P.st, 4), (P.s, 4)] → Own m' b (zOfInt (n : Nat))) ∧
    (i ≤ 0 ∧ Fin' T (P.New m₀) m₀ P s fn i m' ∨ i = 1 ∧ ∃ g' k', k < k' ∧ Inv T m₀ m' P s fn (some g') k') := by
  have O := H.olds
  have nr : ∀ {b}, Mem.valid_block m₀ b → b ≠ P.r := fun hv h => V.new P.r (.inl rfl) (h ▸ hv)
  have valid := fun {b} (h : Mem.valid_block m₀ b) => I.thru.valid h
  -- quiet or name only
  have frame : ∀ {F W} {m'}, Thru F W m m' → (∀ b, F b → P.New m₀ b) → (∀ b i, Mem.valid_block m₀ b → W b i → P.W b i) → Thru (fun _ => False) P.W m₀ m' := fun h hF hW =>
    I.thru.trans' h (fun b hv hb => (hF b hb).1 hv) hW
  have wq : ∀ b i, Mem.valid_block m₀ b → WQuiet P.out b i → P.W b i := fun b i hv h => h.elim (fun h => absurd h.1 (nr hv)) .inl
  have wn : ∀ b i, Mem.valid_block m₀ b → WName P.out P.fb P.fo b i → P.W b i := fun b i hv h => h.elim (wq b i hv) fun h => .inr (.inl h)
  have wa : ∀ b i, Mem.valid_block m₀ b → WAll P.out P.dst P.fb P.fo b i → P.W b i := fun b i hv h => h.elim (wn b i hv) fun h => .inr (.inr (.inl h))
  have offq : ∀ {b}, Mem.valid_block m₀ b → b ≠ P.err → ∀ i, ¬ WQuiet P.out b i := fun hv he i h => h.elim (fun h => nr hv h.1) he
  have offn : ∀ {b}, Mem.valid_block m₀ b → b ≠ P.err → b ≠ P.fb → ∀ i, ¬ WName P.out P.fb P.fo b i := fun hv he hf i h => h.elim (offq hv he i) fun h => hf h.1
  have newq : ∀ b i, P.New m₀ b → ¬ WName P.out P.fb P.fo b i := fun b i hN h => by
    rcases h with (h | h) | h
    · exact hN.2 (.inl h.1)
    · exact hN.1 (h ▸ O.err)
    · exact hN.1 (h.1 ▸ O.fb)
  have none' : ∀ b, (fun _ => False : block → Prop) b → ¬ P.ours b := fun _ h => h.elim
  have ours' : ∀ b, F b → ¬ P.ours b := fun b h => (hF b h).2
  cases A with
  | none h1 h2 h3 =>
    refine ⟨I.ownAll h3 none', .inl ⟨by omega, .stop I.path (by unfold Stuck; rw [hb]; exact ⟨h1, h2⟩) (I.file.keep h3 id fun i _ => offq O.fb H.fe i)
      (I.shows.keep K h3 (fun b i hN h => newq b i hN (.inl h)) (valid O.t) (valid O.i) (valid O.u) (offq O.t H.errD.1.symm) (offq O.i H.errD.2.1.symm) (offq O.u H.errD.2.2.symm))
      (fun hg => load_keep (hz hg) h3.rest fun i => ⟨valid O.z, id, offq O.z H.z.2.2.2.2.2 i⟩) (frame h3 (fun _ h => h.elim) wq)⟩⟩
  | newer h1 h3 =>
    exact ⟨I.ownAll h3 none', .inl ⟨by omega, .refused I.path ⟨hb, .inl h1⟩
      (I.shows.keep K h3 (fun b i hN h => newq b i hN (.inl h)) (valid O.t) (valid O.i) (valid O.u) (offq O.t H.errD.1.symm) (offq O.i H.errD.2.1.symm) (offq O.u H.errD.2.2.symm))
      (frame h3 (fun _ h => h.elim) wq)⟩⟩
  | other h1 h2 h3 =>
    exact ⟨I.ownAll h3 none', .inl ⟨by omega, .refused I.path ⟨hb, .inr ⟨h1, h2⟩⟩
      (I.shows.keep K h3 newq (valid O.t) (valid O.i) (valid O.u) (offn O.t H.errD.1.symm H.fbD.1.symm) (offn O.i H.errD.2.1.symm H.fbD.2.1.symm) (offn O.u H.errD.2.2.symm H.fbD.2.2.symm))
      (frame h3 (fun _ h => h.elim) wn)⟩⟩
  | memory h1 h2 h3 h4 =>
    exact ⟨I.ownAll h4 ours', .inl ⟨by omega, .memory I.path (.base hb h1 h2) (.inl h3) (frame h4 hF wa)⟩⟩
  | done h1 h2 rd hy hl hI hnew hid hst h4 =>
    obtain ⟨y, hy⟩ := hy
    have hle := h1.fits
    refine ⟨I.ownAll h4 ours', .inr ⟨rfl, _, k + (bA (s.drop k) + bN (s.drop k) + 4), by omega, .turn I.path (.base hb h1 h2), ?_, I.ownAll h4 ours', ?_,
      ⟨_, hl, hI, fun b hb => ⟨fun hv => hnew b hb (valid hv), fun ho => hnew b hb (I.oursValid ho)⟩, hid, hst⟩, frame h4 hF wa⟩⟩
    · rw [← List.drop_drop, ← Nat.add_assoc]; exact rd
    · have hf := I.file
      show File m' P.fb P.fo (bName (s.drop k))
      refine ⟨?_, ?_, fun hn => ?_, ?_, hf.fit⟩
      · rw [show bName (s.drop k) ++ 0 :: y = (bName (s.drop k) ++ [0]) ++ y by simp] at hy; exact hy.split.1
      · rcases h2 with h | h
        · rw [h]; exact hf.str
        · exact h.2.2
      · refine h4.room (hf.room ?_) (valid O.fb) (fun h => (hF _ h).1 O.fb)
        rcases h2 with h | h
        · exact h.symm.trans hn
        · exact h.1
      · rcases h2 with h | h
        · rw [h]; exact hf.short
        · exact h.2.1
end

end Homeros.Reader
